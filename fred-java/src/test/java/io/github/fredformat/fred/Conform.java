package io.github.fredformat.fred;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.PrintStream;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Base64;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Objects;

import io.github.fredformat.fred.Documents.Input;
import tools.jackson.core.JacksonException;
import tools.jackson.core.json.JsonWriteFeature;
import tools.jackson.databind.DeserializationFeature;
import tools.jackson.databind.json.JsonMapper;

/**
 * The decoder as a filter, for {@code differential.py}. Each input line is a
 * FRED document as a JSON string. Each output line is a JSON object:
 * {@code value}, the decoded value as an envelope (the representation of the
 * shared suite), and {@code texts}, the value written back; or {@code error}.
 * All the parsers decode the document, and must agree.
 */
final class Conform
{
    private static final JsonMapper JSON = JsonMapper.builder()
            .enable(JsonWriteFeature.ESCAPE_NON_ASCII).build();
    private static final FredMapper FRED = FredMapper.shared();
    private static final FredMapper BARE = FredMapper.builder().enable(FredWriteFeature.BARE_KEYS).build();

    private Conform() { }

    public static void main(String[] args) throws Exception {
        final BufferedReader in = new BufferedReader(new InputStreamReader(System.in, StandardCharsets.UTF_8));
        final PrintStream out = new PrintStream(System.out, true, StandardCharsets.UTF_8);
        for (String line; (line = in.readLine()) != null; ) {
            out.println(JSON.writeValueAsString(answer(JSON.readValue(line, String.class))));
        }
    }

    private static Map<String, Object> answer(String text) {
        final List<Object> values = new ArrayList<>();
        final List<String> errors = new ArrayList<>();
        final boolean encodable = StandardCharsets.UTF_8.newEncoder().canEncode(text);
        for (Input input : Input.values()) {
            if (!encodable && input.isBytes()) {
                continue;
            }
            try {
                values.add(Documents.read(Documents.FRED, input, text.getBytes(StandardCharsets.UTF_8)));
            } catch (JacksonException e) {
                errors.add(input + ": " + e.getOriginalMessage());
            }
        }
        if (values.isEmpty()) {
            return Map.of("error", errors.get(0));
        }
        if (!errors.isEmpty() || values.stream().distinct().count() != 1) {
            throw new AssertionError("The parsers disagree on " + text + ": " + values + " " + errors);
        }
        final Object value = FRED.readerFor(Object.class).with(DeserializationFeature.USE_BIG_INTEGER_FOR_INTS)
                .readValue(text);
        if (!Objects.equals(Documents.comparable(value), values.get(0))) {
            throw new AssertionError("FredMapper disagrees on " + text + ": " + value);
        }
        if (!FRED.writeValueAsString(FRED.readTree(text)).equals(FRED.writeValueAsString(FRED.readValue(text, Object.class)))) {
            throw new AssertionError("JsonNode disagrees on " + text);
        }
        final Map<String, Object> result = new LinkedHashMap<>(); // the value may be null
        result.put("value", envelope(values.get(0)));
        result.put("texts", List.of(
                FRED.writeValueAsString(value),
                new String(BARE.writeValueAsBytes(value), StandardCharsets.UTF_8),
                BARE.writerWithDefaultPrettyPrinter().writeValueAsString(value)));
        return result;
    }

    private static Object envelope(Object value) {
        if (value instanceof List<?> list) {
            return list.stream().map(Conform::envelope).toList().toArray();
        }
        if (value instanceof Map<?, ?> map) {
            final Map<Object, Object> result = new LinkedHashMap<>();
            map.forEach((key, item) -> result.put(key, envelope(item)));
            return result;
        }
        if (value instanceof Tag<?> tag) {
            final Map<String, Object> result = new LinkedHashMap<>();
            result.put("$tag", tag.name());
            result.put("$meta", envelope(tag.meta()));
            result.put("$value", envelope(tag.value()));
            return result;
        }
        if (value instanceof ByteBuffer bytes) {
            return Map.of("$bytes", Base64.getEncoder().encodeToString(bytes.array()));
        }
        if (value instanceof Double number && !Double.isFinite(number)) {
            return Map.of("$float", number.isNaN() ? "nan" : (number > 0) ? "inf" : "-inf");
        }
        if (Temporals.isWritable(value)) {
            final String text = Temporals.format(value);
            final String kind = value instanceof java.time.LocalDate ? "$date"
                    : value instanceof java.time.LocalTime ? "$time" : "$datetime";
            return Map.of(kind, text);
        }
        return value;
    }
}
