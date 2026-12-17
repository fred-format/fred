package io.github.fredformat.fred;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.junit.jupiter.api.DynamicTest.dynamicTest;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Map;
import java.util.Set;
import java.util.function.BiConsumer;
import java.util.stream.Collectors;
import java.util.stream.Stream;

import io.github.fredformat.fred.Documents.Input;
import org.junit.jupiter.api.DynamicTest;
import org.junit.jupiter.api.TestFactory;
import tools.jackson.core.JacksonException;
import tools.jackson.core.TokenStreamFactory;
import tools.jackson.core.json.JsonFactory;

/** The shared suites: JSON conformance and the FRED corpus, for every kind of input. */
class SuitesTest
{
    private static final Path ROOT = Path.of("..", "test-suite");
    private static final Path JSON_SUITE = ROOT.resolve("json/jsontestsuite/test_parsing");
    private static final Path SIMD_JSON = ROOT.resolve("json/simd-json/pass");
    private static final Path FRED_SUITE = ROOT.resolve("fred");

    private static final JsonFactory JSON = new JsonFactory();

    /** Valid FRED that {@code java.time} cannot hold. */
    private static final Set<String> NOT_IN_JAVA = Set.of("dates-leap-second", "dates-offset-extremes");

    private static Stream<DynamicTest> each(Path directory, String suffix,
            BiConsumer<Path, Input> test) throws IOException
    {
        final Path[] files;
        try (Stream<Path> list = Files.list(directory)) {
            files = list.filter(file -> file.toString().endsWith(suffix)).sorted().toArray(Path[]::new);
        }
        assertTrue(files.length > 0);
        return Stream.of(files).flatMap(file -> Stream.of(Input.values())
                .filter(input -> input.isBytes() || isUtf8(bytes(file)))
                .map(input -> dynamicTest(file.getFileName() + " " + input, () -> test.accept(file, input))));
    }

    private static byte[] bytes(Path file) {
        try {
            return Files.readAllBytes(file);
        } catch (IOException e) {
            throw new java.io.UncheckedIOException(e);
        }
    }

    private static boolean isUtf8(byte[] text) {
        try {
            StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(text));
            return true;
        } catch (CharacterCodingException e) {
            return false;
        }
    }

    private static Object fred(Path file, Input input) {
        return Documents.read(Documents.FRED, input, bytes(file));
    }

    private static void rejects(Path file, Input input) {
        assertThrows(JacksonException.class, () -> fred(file, input));
    }

    private static Object outcome(TokenStreamFactory factory, Path file, Input input) {
        try {
            return Documents.read(factory, input, bytes(file));
        } catch (JacksonException e) {
            return "error";
        }
    }

    @TestFactory
    Stream<DynamicTest> jsonTestSuite() throws IOException {
        final Set<String> validFred = Files.readAllLines(ROOT.resolve("json/valid-fred.txt")).stream()
                .map(line -> line.split("[ #]", 2)[0]).filter(name -> !name.isEmpty())
                .collect(Collectors.toSet());
        return each(JSON_SUITE, ".json", (file, input) -> {
            final String name = file.getFileName().toString();
            if (name.startsWith("y_")) {
                assertEquals(Documents.read(JSON, input, bytes(file)), fred(file, input));
            } else if (validFred.contains(name)) {
                fred(file, input);
            } else if (name.startsWith("n_")) {
                rejects(file, input);
            } else if (name.matches("(?i)i_string_utf-?16.*")) {
                rejects(file, input); // FRED is UTF-8 only; Jackson detects the encoding
            } else if (name.equals("i_structure_UTF-8_BOM_empty_object.json")) {
                assertEquals(Map.of(), fred(file, input)); // Jackson ignores it only in bytes
            } else {
                assertEquals(outcome(JSON, file, input), outcome(Documents.FRED, file, input));
            }
        });
    }

    @TestFactory
    Stream<DynamicTest> simdJson() throws IOException {
        return each(SIMD_JSON, ".json", (file, input) ->
                assertEquals(Documents.read(JSON, input, bytes(file)), fred(file, input)));
    }

    @TestFactory
    Stream<DynamicTest> validFred() throws IOException {
        return each(FRED_SUITE.resolve("valid"), ".fred", (file, input) -> {
            final String name = file.getFileName().toString().replaceFirst("\\.fred$", "");
            if (NOT_IN_JAVA.contains(name)) {
                rejects(file, input);
                return;
            }
            assertEquals(Documents.expected(bytes(file.resolveSibling(name + ".json"))), fred(file, input));
        });
    }

    @TestFactory
    Stream<DynamicTest> invalidFred() throws IOException {
        return each(FRED_SUITE.resolve("invalid"), ".fred", SuitesTest::rejects);
    }
}
