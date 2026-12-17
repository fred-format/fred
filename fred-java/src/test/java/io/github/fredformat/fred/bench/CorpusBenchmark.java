package io.github.fredformat.fred.bench;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.concurrent.TimeUnit;

import io.github.fredformat.fred.FredMapper;
import io.github.fredformat.fred.FredWriteFeature;
import org.openjdk.jmh.annotations.Benchmark;
import org.openjdk.jmh.annotations.BenchmarkMode;
import org.openjdk.jmh.annotations.Fork;
import org.openjdk.jmh.annotations.Measurement;
import org.openjdk.jmh.annotations.Mode;
import org.openjdk.jmh.annotations.OutputTimeUnit;
import org.openjdk.jmh.annotations.Param;
import org.openjdk.jmh.annotations.Scope;
import org.openjdk.jmh.annotations.Setup;
import org.openjdk.jmh.annotations.State;
import org.openjdk.jmh.annotations.Warmup;
import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.databind.ObjectMapper;
import tools.jackson.databind.json.JsonMapper;

/**
 * FRED against the original Jackson, with the corpus of {@code fred-rs}
 * ({@code fred-rs/fetch-corpus.sh}). {@code jackson} and {@code fred} read
 * the same JSON; {@code bare} reads it with unquoted keys.
 */
@State(Scope.Benchmark)
@BenchmarkMode(Mode.AverageTime)
@OutputTimeUnit(TimeUnit.MICROSECONDS)
@Fork(1)
@Warmup(iterations = 4, time = 1)
@Measurement(iterations = 5, time = 1)
public class CorpusBenchmark
{
    @Param({"twitter", "citm_catalog", "canada", "github_events", "update-center", "twitterescaped"})
    public String file;

    @Param({"jackson", "fred", "bare"})
    public String format;

    private ObjectMapper mapper;
    private byte[] bytes;
    private String text;
    private Object value;

    @Setup
    public void setup() throws IOException {
        final Path corpus = Path.of(System.getProperty("corpus", "../fred-rs/data"));
        bytes = Files.readAllBytes(corpus.resolve(file + ".json"));
        value = new JsonMapper().readValue(bytes, Object.class);
        mapper = switch (format) {
            case "jackson" -> new JsonMapper();
            case "fred" -> new FredMapper();
            default -> FredMapper.builder().enable(FredWriteFeature.BARE_KEYS).build();
        };
        bytes = mapper.writeValueAsBytes(value); // without the white space
        text = new String(bytes, StandardCharsets.UTF_8);
        if (!mapper.readValue(bytes, Object.class).equals(value)) {
            throw new IllegalStateException("wrong result");
        }
    }

    private static int tokens(JsonParser p) {
        int sum = 0;
        try (p) {
            for (JsonToken t; (t = p.nextToken()) != null; ) {
                switch (t) {
                case PROPERTY_NAME -> sum += p.currentName().length();
                case VALUE_STRING -> sum += p.getStringLength();
                case VALUE_NUMBER_INT -> sum += (int) p.getLongValue();
                case VALUE_NUMBER_FLOAT -> sum += (int) p.getDoubleValue();
                default -> { }
                }
            }
        }
        return sum;
    }

    @Benchmark
    public int tokensBytes() { return tokens(mapper.createParser(bytes)); }

    @Benchmark
    public int tokensString() { return tokens(mapper.createParser(text)); }

    @Benchmark
    public Object readObject() { return mapper.readValue(bytes, Object.class); }

    @Benchmark
    public Object readTree() { return mapper.readTree(bytes); }

    @Benchmark
    public byte[] write() { return mapper.writeValueAsBytes(value); }
}
