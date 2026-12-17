package io.github.fredformat.fred;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.StringWriter;
import java.nio.charset.StandardCharsets;
import java.time.LocalDate;
import java.util.Map;
import java.util.function.Consumer;

import org.junit.jupiter.api.Test;
import tools.jackson.core.Base64Variants;
import tools.jackson.core.JacksonException;
import tools.jackson.core.JsonGenerator;
import tools.jackson.core.JsonParser;
import tools.jackson.core.ObjectReadContext;
import tools.jackson.core.ObjectWriteContext;

/** The streaming generators, without databind. */
class FredGeneratorTest
{
    private static final FredFactory BARE = FredFactory.builder().enable(FredWriteFeature.BARE_KEYS).build();

    /** Writes with both generators, which must agree. */
    private static String write(FredFactory factory, Consumer<JsonGenerator> content) {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (JsonGenerator gen = factory.createGenerator(ObjectWriteContext.empty(), bytes)) {
            content.accept(gen);
        }
        StringWriter chars = new StringWriter();
        try (JsonGenerator gen = factory.createGenerator(ObjectWriteContext.empty(), chars)) {
            content.accept(gen);
        }
        assertEquals(chars.toString(), bytes.toString(StandardCharsets.UTF_8));
        return chars.toString();
    }

    @Test
    void tagsCommasAndKeys() {
        assertEquals("{a:b c [1,d 2,.e],\"k k\":f null,\"null\":\"x\"}", write(BARE, gen -> {
            gen.writeStartObject();
            gen.writeName("a");
            gen.writeTypeId("b");
            gen.writeTypeId("c");
            gen.writeStartArray();
            gen.writeNumber(1);
            gen.writeTypeId(TagHeader.of(new Tag<>("d", 0)));
            gen.writeNumber(2);
            gen.writeEmbeddedObject(new Tag<>("e", null));
            gen.writeEndArray();
            gen.writeName("k k");
            gen.writeTypeId("f");
            gen.writeNull();
            gen.writeStringProperty("null", "x");
            gen.writeEndObject();
        }));
        assertThrows(JacksonException.class, () -> write(BARE, gen -> gen.writeTypeId("a b")));
    }

    @Test
    void embeddedValues() {
        assertEquals("[#\"aGk=\",#\"+/8=\",2020-01-02,x (a=1, b=[.y]) {\"z\":nan}]", write(new FredFactory(), gen -> {
            gen.writeStartArray();
            gen.writeBinary(new byte[] {'h', 'i'});
            // The variant of Jackson does not change the syntax of FRED
            gen.writeBinary(Base64Variants.MODIFIED_FOR_URL,
                    new ByteArrayInputStream(new byte[] {(byte) 0xfb, (byte) 0xff}), 2);
            gen.writeEmbeddedObject(LocalDate.of(2020, 1, 2));
            gen.writeEmbeddedObject(new Tag<>("x", new java.util.TreeMap<>(Map.of("a", 1, "b",
                    java.util.List.of(new Tag<>("y", null)))), Map.of("z", Double.NaN)));
            gen.writeEndArray();
        }));
    }

    @Test
    void copiesKeepTags() {
        String text = "a (k=1) {b:[c d 1.50,.e,2020-01-02,#\"aGk=\",nan],f:g {}}";
        assertEquals(text, write(BARE, gen -> {
            try (JsonParser p = BARE.createParser(ObjectReadContext.empty(), text)) {
                p.nextToken();
                gen.copyCurrentStructureExact(p);
            }
        }));
    }
}
