package io.github.fredformat.fred;

import java.io.ByteArrayInputStream;
import java.io.InputStream;
import java.io.Reader;
import java.io.StringReader;
import java.math.BigInteger;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

import tools.jackson.core.JsonParser;
import tools.jackson.core.JsonToken;
import tools.jackson.core.ObjectReadContext;
import tools.jackson.core.TokenStreamFactory;
import tools.jackson.databind.DeserializationFeature;
import tools.jackson.databind.json.JsonMapper;

/** Reads documents with the streaming API alone, and the envelopes of the shared suite. */
final class Documents
{
    private Documents() { }

    static final FredFactory FRED = new FredFactory();

    private static final JsonMapper JSON = JsonMapper.builder()
            .enable(DeserializationFeature.USE_BIG_INTEGER_FOR_INTS).build();

    /** The ways to give a document to a parser; each one takes different code paths. */
    enum Input
    {
        BYTES {
            @Override JsonParser open(TokenStreamFactory factory, byte[] text) {
                return factory.createParser(ObjectReadContext.empty(), text);
            }
        },
        CHARS {
            @Override JsonParser open(TokenStreamFactory factory, byte[] text) {
                return factory.createParser(ObjectReadContext.empty(),
                        new String(text, StandardCharsets.UTF_8).toCharArray());
            }
        },
        /** Every token is split between two reads. */
        STREAM {
            @Override JsonParser open(TokenStreamFactory factory, byte[] text) {
                return factory.createParser(ObjectReadContext.empty(), slow(text, 1));
            }
        },
        STREAM_7 {
            @Override JsonParser open(TokenStreamFactory factory, byte[] text) {
                return factory.createParser(ObjectReadContext.empty(), slow(text, 7));
            }
        },
        READER {
            @Override JsonParser open(TokenStreamFactory factory, byte[] text) {
                return factory.createParser(ObjectReadContext.empty(),
                        slow(new String(text, StandardCharsets.UTF_8), 1));
            }
        },
        READER_7 {
            @Override JsonParser open(TokenStreamFactory factory, byte[] text) {
                return factory.createParser(ObjectReadContext.empty(),
                        slow(new String(text, StandardCharsets.UTF_8), 7));
            }
        };

        /** Whether the parser itself decodes UTF-8. */
        boolean isBytes() { return this == BYTES || this == STREAM || this == STREAM_7; }

        abstract JsonParser open(TokenStreamFactory factory, byte[] text);
    }

    private static InputStream slow(byte[] text, int chunk) {
        return new ByteArrayInputStream(text) {
            @Override
            public synchronized int read(byte[] buffer, int offset, int length) {
                return super.read(buffer, offset, Math.min(length, chunk));
            }
        };
    }

    private static Reader slow(String text, int chunk) {
        return new StringReader(text) {
            @Override
            public int read(char[] buffer, int offset, int length) throws java.io.IOException {
                return super.read(buffer, offset, Math.min(length, chunk));
            }
        };
    }

    /** The whole document, with integers as {@link BigInteger} and bytes as {@link ByteBuffer}. */
    static Object read(TokenStreamFactory factory, Input input, byte[] text) {
        try (JsonParser p = input.open(factory, text)) {
            p.nextToken();
            Object value = value(p);
            if (p.nextToken() != null) {
                throw new AssertionError("content after the document");
            }
            return value;
        }
    }

    static Object read(String text) {
        return read(FRED, Input.CHARS, text.getBytes(StandardCharsets.UTF_8));
    }

    private static Object value(JsonParser p) {
        final TagHeader tags = (TagHeader) p.getTypeId();
        final JsonToken token = p.currentToken();
        final Object value = switch (token) {
            case START_ARRAY -> {
                List<Object> list = new ArrayList<>();
                while (p.nextToken() != JsonToken.END_ARRAY) {
                    list.add(value(p));
                }
                yield list;
            }
            case START_OBJECT -> {
                Map<String, Object> map = new LinkedHashMap<>();
                for (String name; (name = p.nextName()) != null; ) {
                    p.nextToken();
                    map.put(name, value(p));
                }
                yield map;
            }
            case VALUE_STRING -> p.getString();
            case VALUE_NUMBER_INT -> p.getBigIntegerValue();
            case VALUE_NUMBER_FLOAT -> p.getDoubleValue();
            case VALUE_TRUE -> true;
            case VALUE_FALSE -> false;
            case VALUE_NULL -> null;
            case VALUE_EMBEDDED_OBJECT -> p.getEmbeddedObject();
            default -> throw new AssertionError("unexpected " + token);
        };
        if (value instanceof Tag) {
            return comparable(value); // a tagged null holds its tags
        }
        return comparable((tags == null) ? value : tags.wrap(value));
    }

    /** Gives the values an {@code equals()}, at every level of the tags and the metadata. */
    static Object comparable(Object value) {
        if (value instanceof byte[] bytes) {
            return ByteBuffer.wrap(bytes);
        }
        if (value instanceof Integer || value instanceof Long) {
            return BigInteger.valueOf(((Number) value).longValue());
        }
        if (value instanceof List<?> list) {
            return list.stream().map(Documents::comparable).collect(
                    ArrayList::new, ArrayList::add, ArrayList::addAll);
        }
        if (value instanceof Map<?, ?> map) {
            Map<String, Object> result = new LinkedHashMap<>();
            map.forEach((key, item) -> result.put((String) key, comparable(item)));
            return result;
        }
        if (value instanceof Tag<?> tag) {
            @SuppressWarnings("unchecked")
            Map<String, Object> meta = (Map<String, Object>) comparable(tag.meta());
            return new Tag<>(tag.name(), meta, comparable(tag.value()));
        }
        return value;
    }

    /** The value of an expected {@code .json} file, where FRED values are envelopes. */
    static Object expected(byte[] json) {
        return unwrap(JSON.readValue(json, Object.class));
    }

    private static Object unwrap(Object value) {
        if (value instanceof List<?> list) {
            return list.stream().map(Documents::unwrap).collect(
                    ArrayList::new, ArrayList::add, ArrayList::addAll);
        }
        if (!(value instanceof Map<?, ?> map)) {
            return value;
        }
        if (map.get("$tag") instanceof String name) {
            @SuppressWarnings("unchecked")
            Map<String, Object> meta = (Map<String, Object>) unwrap(map.get("$meta"));
            return new Tag<>(name, meta, unwrap(map.get("$value")));
        }
        if (map.size() == 1) {
            Map.Entry<?, ?> item = map.entrySet().iterator().next();
            if (item.getValue() instanceof String text) {
                switch ((String) item.getKey()) {
                case "$date", "$time", "$datetime":
                    return Temporals.parse(text);
                case "$bytes":
                    return ByteBuffer.wrap(java.util.Base64.getDecoder().decode(text));
                case "$float":
                    return switch (text) {
                        case "inf" -> Double.POSITIVE_INFINITY;
                        case "-inf" -> Double.NEGATIVE_INFINITY;
                        default -> Double.NaN;
                    };
                default:
                }
            }
        }
        Map<String, Object> result = new LinkedHashMap<>();
        map.forEach((key, item) -> result.put((String) key, unwrap(item)));
        return result;
    }
}
