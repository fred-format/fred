package io.github.fredformat.fred;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertInstanceOf;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.ObjectInputStream;
import java.io.ObjectOutputStream;
import java.math.BigDecimal;
import java.time.Instant;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.OffsetDateTime;
import java.time.ZoneOffset;
import java.time.ZonedDateTime;
import java.util.Arrays;
import java.util.Calendar;
import java.util.Date;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.ServiceLoader;

import com.fasterxml.jackson.annotation.JsonFormat;
import com.fasterxml.jackson.annotation.JsonSubTypes;
import com.fasterxml.jackson.annotation.JsonTypeInfo;
import com.fasterxml.jackson.annotation.JsonTypeName;
import org.junit.jupiter.api.Test;
import tools.jackson.core.JacksonException;
import tools.jackson.core.TokenStreamFactory;
import tools.jackson.core.type.TypeReference;
import tools.jackson.databind.DatabindException;
import tools.jackson.databind.DeserializationFeature;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.ObjectMapper;
import tools.jackson.databind.cfg.DateTimeFeature;
import tools.jackson.databind.json.JsonMapper;
import tools.jackson.databind.node.ArrayNode;
import tools.jackson.databind.node.ObjectNode;
import tools.jackson.databind.node.POJONode;
import tools.jackson.databind.util.TokenBuffer;

class FredMapperTest
{
    private static final FredMapper MAPPER = FredMapper.shared();

    private static final FredMapper BARE = FredMapper.builder().enable(FredWriteFeature.BARE_KEYS).build();

    @JsonTypeInfo(use = JsonTypeInfo.Id.NAME)
    @JsonSubTypes({@JsonSubTypes.Type(Dog.class), @JsonSubTypes.Type(Cat.class), @JsonSubTypes.Type(Nobody.class)})
    interface Animal { }

    @JsonTypeName("dog")
    record Dog(String name, LocalDate born) implements Animal { }

    @JsonTypeName("cat")
    record Cat(int lives, List<Animal> friends) implements Animal { }

    @JsonTypeName("Nobody")
    record Nobody() implements Animal { }

    record Owner(String name, Animal pet) { }

    // ---- Polymorphism

    @Test
    void tagsSelectTheSubtype() {
        assertEquals(new Dog("Rex", LocalDate.of(2020, 5, 1)),
                MAPPER.readValue("dog {name: \"Rex\" born: 2020-05-01}", Animal.class));
        assertEquals(new Owner("Ana", new Cat(9, List.of(new Dog("Rex", null), new Nobody()))),
                MAPPER.readValue("{name: \"Ana\" pet: cat {lives: 9 friends: [dog {name: \"Rex\"} Nobody {}]}}", Owner.class));
        assertThrows(DatabindException.class, () -> MAPPER.readValue("fish {}", Animal.class));
    }

    @Test
    void aNullaryTagIsASubtypeWithoutProperties() {
        assertEquals(new Nobody(), MAPPER.readValue(".Nobody", Animal.class));
        assertEquals(new Owner("Ana", new Nobody()), MAPPER.readValue("{name: \"Ana\" pet: .Nobody}", Owner.class));
        assertEquals(new Owner("Ana", null), MAPPER.readValue("{name: \"Ana\" pet: null}", Owner.class));
    }

    @Test
    void subtypesAreWrittenAsTags() {
        Owner owner = new Owner("Ana", new Cat(9, List.of(new Dog("Rex", LocalDate.of(2020, 5, 1)), new Nobody())));
        String text = "{name:\"Ana\",pet:cat {lives:9,friends:[dog {name:\"Rex\",born:2020-05-01},Nobody {}]}}";
        assertEquals(text, BARE.writeValueAsString(owner));
        assertEquals(owner, BARE.readValue(text, Owner.class));
        assertEquals(owner, MAPPER.readValue(MAPPER.writeValueAsBytes(owner), Owner.class));
        String pretty = MAPPER.writerWithDefaultPrettyPrinter().writeValueAsString(owner);
        assertTrue(pretty.contains("cat {"), pretty);
        assertEquals(owner, MAPPER.readValue(pretty, Owner.class));
    }

    @Test
    void jsonWithAPropertyForTheTypeIsRead() {
        assertEquals(new Dog("Rex", null), MAPPER.readValue("{\"@type\": \"dog\", \"name\": \"Rex\"}", Animal.class));
    }

    record External(@JsonTypeInfo(use = JsonTypeInfo.Id.NAME, include = JsonTypeInfo.As.EXTERNAL_PROPERTY,
            property = "kind") Animal pet, int age) { }

    @JsonTypeInfo(use = JsonTypeInfo.Id.CLASS)
    record ByClass(int a) { }

    @Test
    void typeIdsThatAreNotTagsUseTheFormOfJson() {
        External external = new External(new Dog("Rex", null), 3);
        String text = MAPPER.writeValueAsString(external);
        assertTrue(text.contains("\"kind\":\"dog\""), text);
        assertEquals(external, MAPPER.readValue(text, External.class));
        ByClass byClass = new ByClass(1);
        assertEquals(byClass, MAPPER.readValue(MAPPER.writeValueAsString(byClass), ByClass.class));
    }

    // ---- Tag, Object and JsonNode

    @Test
    void objectTargetsReceiveTheTag() {
        Object expected = new Tag<>("dog", Map.of("a", 1), Arrays.asList(new Tag<>("x", new Tag<>("y", 2)),
                new Tag<>("None", null), Map.of("k", new Tag<>("z", null))));
        assertEquals(expected, MAPPER.readValue("dog (a=1) [x y 2, .None, {k: .z}]", Object.class));
        assertEquals(expected, MAPPER.convertValue(expected, Object.class));
        assertEquals(Map.of("k", new Tag<>("Some", 3)), MAPPER.readValue("{k: Some 3}", Map.class));
    }

    @Test
    void typedTags() {
        assertEquals(new Tag<>("point", List.of(1, 2)),
                MAPPER.readValue("point [1 2]", new TypeReference<Tag<List<Integer>>>() { }));
        assertEquals(new Tag<>("a", new Tag<>("b", LocalDate.of(2020, 1, 2))),
                MAPPER.readValue("a b 2020-01-02", new TypeReference<Tag<Tag<LocalDate>>>() { }));
        assertEquals(new Tag<>("a", null), MAPPER.readValue(".a", new TypeReference<Tag<Integer>>() { }));
        assertEquals(new Tag<>("a", null), MAPPER.readValue("a .b", new TypeReference<Tag<Integer>>() { }));
        assertEquals(new Tag<>("a", new Tag<>("b", null)),
                MAPPER.readValue("a .b", new TypeReference<Tag<Tag<Integer>>>() { }));
        assertEquals(new Tag<>("owned", new Dog("Rex", null)),
                MAPPER.readValue("owned dog {name: \"Rex\"}", new TypeReference<Tag<Animal>>() { }));
        assertEquals(new Tag<>("a", 1), MAPPER.readValue("a 1", Tag.class));
        assertThrows(DatabindException.class, () -> MAPPER.readValue("1", Tag.class));
        // From a tree and a TokenBuffer, which are not FRED parsers
        TokenBuffer buffer = TokenBuffer.forGeneration();
        MAPPER.writeValue(buffer, List.of(new Tag<>("a", new Tag<>("b", 1))));
        assertEquals(List.of(new Tag<>("a", new Tag<>("b", 1))),
                MAPPER.readValue(buffer.asParser(), new TypeReference<List<Tag<Tag<Integer>>>>() { }));
    }

    @Test
    void otherTargetsIgnoreTheTag() {
        assertEquals(3, MAPPER.readValue("Some 3", int.class));
        assertEquals(List.of("a"), MAPPER.readValue("x [y \"a\"]", new TypeReference<List<String>>() { }));
        assertEquals(new Owner("a", null), MAPPER.readValue("owner {name: n \"a\" pet: null}", Owner.class));
        assertEquals(Optional.of(3), MAPPER.readValue("Some 3", new TypeReference<Optional<Integer>>() { }));
        assertEquals(Optional.empty(), MAPPER.readValue(".None", new TypeReference<Optional<Integer>>() { }));
        for (Class<?> type : List.of(Integer.class, String.class, List.class, Map.class, Dates.class,
                LocalDate.class, Date.class, byte[].class, Boolean.class, int[].class)) {
            assertNull(MAPPER.readValue(".None", type), type.getName());
        }
        assertThrows(DatabindException.class, () -> MAPPER.readValue(".None", int.class));
        assertEquals(0, MAPPER.reader().without(DeserializationFeature.FAIL_ON_NULL_FOR_PRIMITIVES)
                .forType(int.class).<Integer>readValue(".None"));
    }

    @Test
    void trees() {
        JsonNode tree = MAPPER.readTree("{a: Some {b: 2020-01-02} c: [.None #\"aGk=\" 1.5 nan]}");
        assertInstanceOf(ObjectNode.class, tree);
        Tag<?> tag = (Tag<?>) ((POJONode) tree.get("a")).getPojo();
        assertEquals("Some", tag.name());
        assertEquals(LocalDate.of(2020, 1, 2), ((POJONode) ((ObjectNode) tag.value()).get("b")).getPojo());
        assertEquals(new Tag<>("None", null), ((POJONode) tree.get("c").get(0)).getPojo());
        assertArrayEquals(new byte[] {'h', 'i'}, tree.get("c").get(1).binaryValue());
        assertEquals("{a:Some {b:2020-01-02},c:[.None,#\"aGk=\",1.5,nan]}", BARE.writeValueAsString(tree));
        assertEquals(1, MAPPER.readValue("x [1]", ArrayNode.class).size());
        assertEquals(new Tag<>("x", 1), MAPPER.treeToValue(MAPPER.readTree("[x 1]"), List.class).get(0));
    }

    @Test
    void conversions() {
        Owner owner = new Owner("Ana", new Cat(1, List.of(new Dog("Rex", LocalDate.of(2020, 5, 1)), new Nobody())));
        JsonNode tree = MAPPER.valueToTree(owner);
        assertEquals("cat", ((Tag<?>) ((POJONode) tree.get("pet")).getPojo()).name());
        assertEquals(owner, MAPPER.treeToValue(tree, Owner.class));
        Map<?, ?> map = MAPPER.convertValue(owner, Map.class);
        assertEquals("cat", ((Tag<?>) map.get("pet")).name());
        assertEquals(owner, MAPPER.convertValue(map, Owner.class));
        assertEquals(new Nobody(), MAPPER.convertValue(new Tag<>("Nobody", null), Animal.class));
        External external = new External(new Dog("Rex", null), 3);
        assertEquals(external, MAPPER.convertValue(MAPPER.convertValue(external, Map.class), External.class));
        assertEquals(new Tag<>("a", new Dog("Rex", null)), MAPPER.convertValue(
                new Tag<>("a", new Dog("Rex", null)), new TypeReference<Tag<Animal>>() { }));
        assertEquals(new Tag<>("a", new Tag<>("Nobody", null)).name(),
                MAPPER.convertValue(new Tag<>("a", new Tag<>("Nobody", null)), Tag.class).name());
        Instant instant = Instant.parse("2020-01-02T06:04:00Z");
        assertEquals(instant, MAPPER.convertValue(instant, Instant.class));
        assertEquals(MAPPER.readTree("[x y 2, .z, 1]"),
                MAPPER.valueToTree(MAPPER.readValue("[x y 2, .z, 1]", Object.class)));
    }

    // ---- Dates and bytes

    record Dates(LocalDate date, LocalTime time, LocalDateTime local, OffsetDateTime offset, Instant instant,
            ZonedDateTime zoned, Date old, byte[] bytes) { }

    @Test
    void dates() {
        OffsetDateTime offset = OffsetDateTime.of(2020, 1, 2, 3, 4, 0, 0, ZoneOffset.ofHours(-3));
        Dates dates = new Dates(LocalDate.of(2020, 1, 2), LocalTime.of(3, 4), LocalDateTime.of(2020, 1, 2, 3, 4),
                offset, offset.toInstant(), offset.toZonedDateTime(), Date.from(offset.toInstant()), new byte[] {'h', 'i'});
        String text = BARE.writeValueAsString(dates);
        assertEquals("{date:2020-01-02,time:03:04:00,local:2020-01-02T03:04:00,offset:2020-01-02T03:04:00-03:00,"
                + "instant:2020-01-02T06:04:00Z,zoned:2020-01-02T03:04:00-03:00,old:2020-01-02T06:04:00Z,"
                + "bytes:#\"aGk=\"}", text);
        Dates read = MAPPER.readValue(text, Dates.class);
        assertEquals(dates.offset(), read.offset()); // keeps the offset
        assertEquals(dates.instant(), read.instant());
        assertEquals(dates.zoned().toInstant(), read.zoned().toInstant());
        assertEquals(dates.old(), read.old());
        assertEquals(dates.date(), read.date());
        assertEquals(dates.time(), read.time());
        assertEquals(dates.local(), read.local());
        assertArrayEquals(dates.bytes(), read.bytes());
        // The strings of JSON documents are still dates
        assertEquals(dates.date(), MAPPER.readValue("\"2020-01-02\"", LocalDate.class));
        assertEquals(dates.instant(), MAPPER.readValue("\"2020-01-02T06:04:00Z\"", Instant.class));
        Calendar calendar = Calendar.getInstance(java.util.TimeZone.getTimeZone("UTC"));
        calendar.setTimeInMillis(0);
        assertEquals("1970-01-01T00:00:00Z", MAPPER.writeValueAsString(calendar));
        assertEquals(0, MAPPER.readValue("1970-01-01T00:00:00Z", Calendar.class).getTimeInMillis());
        assertThrows(JacksonException.class, () -> MAPPER.writeValueAsString(LocalDate.of(10000, 1, 1)));
        assertThrows(DatabindException.class, () -> MAPPER.readValue("12:00:00", LocalDate.class));
    }

    @Test
    void datesAsTextKeepTheTextOfTheDocument() {
        assertEquals("12:00:00.10", MAPPER.readValue("12:00:00.10", String.class));
        assertEquals(List.of("12:00:00"), MAPPER.readValue("[12:00:00]", new TypeReference<List<String>>() { }));
    }

    record Formatted(@JsonFormat(pattern = "dd/MM/yyyy") LocalDate pattern,
            @JsonFormat(shape = JsonFormat.Shape.STRING) LocalDate string, LocalDate plain) { }

    @Test
    void formatsOfJacksonAreRespected() {
        LocalDate date = LocalDate.of(2020, 1, 2);
        Formatted value = new Formatted(date, date, date);
        String text = BARE.writeValueAsString(value);
        assertEquals("{pattern:\"02/01/2020\",string:\"2020-01-02\",plain:2020-01-02}", text);
        assertEquals(value, MAPPER.readValue(text, Formatted.class));
        assertEquals("[2020,1,2]", FredMapper.builder().enable(DateTimeFeature.WRITE_DATES_AS_TIMESTAMPS).build()
                .writeValueAsString(date));
    }

    // ---- The mapper

    @Test
    void valuesOutsideFred() {
        assertEquals("[nan,inf,-inf,-inf]", MAPPER.writeValueAsString(new Object[] {
            Double.NaN, Double.POSITIVE_INFINITY, Float.NEGATIVE_INFINITY, Double.NEGATIVE_INFINITY}));
        assertEquals(new BigDecimal("1.10"), MAPPER.readValue("1.1_0", BigDecimal.class));
        assertEquals(255, MAPPER.readValue("0xFF", int.class));
        assertEquals(Double.POSITIVE_INFINITY, MAPPER.readValue("inf", double.class));
    }

    @Test
    void tagsCannotBeWrittenAsJson() {
        assertThrows(JacksonException.class, () -> JsonMapper.builder().addModule(new Databind()).build()
                .writeValueAsString(new Tag<>("a", 1)));
        assertEquals("\"2020-01-02\"", JsonMapper.builder().addModule(new Databind()).build()
                .writeValueAsString(LocalDate.of(2020, 1, 2)));
    }

    @Test
    void metadataOfAnyKind() {
        Map<String, Object> meta = new LinkedHashMap<>();
        meta.put("a b", List.of(1, LocalDate.of(2020, 1, 2)));
        meta.put("t", new Tag<>("x", null));
        meta.put("m", Map.of("k", true));
        Tag<Integer> tag = new Tag<>("n", meta, 1);
        for (FredMapper mapper : List.of(MAPPER, BARE)) {
            assertEquals(tag, mapper.readValue(mapper.writeValueAsString(tag), Object.class));
            assertEquals(tag, mapper.readValue(mapper.writeValueAsBytes(tag), Object.class));
            assertEquals(List.of(tag, tag), mapper.readValue(mapper.writerWithDefaultPrettyPrinter()
                    .writeValueAsString(List.of(tag, tag)), Object.class));
        }
        assertEquals("[n (\"a b\"=[1,2020-01-02], t=.x, m={k:true}) 1]", BARE.writeValueAsString(List.of(tag)));
    }

    @Test
    void rebuildCopyAndSerialization() throws Exception {
        assertEquals("{a:.x}", BARE.rebuild().build().writeValueAsString(Map.of("a", new Tag<>("x", null))));
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try (ObjectOutputStream stream = new ObjectOutputStream(out)) {
            stream.writeObject(BARE);
        }
        try (ObjectInputStream stream = new ObjectInputStream(new ByteArrayInputStream(out.toByteArray()))) {
            FredMapper mapper = (FredMapper) stream.readObject();
            assertEquals("{a:.x}", mapper.writeValueAsString(mapper.readValue("{a: .x}", Object.class)));
        }
    }

    @Test
    void services() {
        assertTrue(ServiceLoader.load(ObjectMapper.class).stream().anyMatch(p -> p.type() == FredMapper.class));
        assertTrue(ServiceLoader.load(TokenStreamFactory.class).stream().anyMatch(p -> p.type() == FredFactory.class));
    }
}
