# fred-java (FRED for Java)

The everyday Java implementation of FRED, to be published as
`io.github.fred-format:fred-format`. It is a data format module of
[Jackson](https://github.com/FasterXML/jackson) 3, with parsers forked from
jackson-core 3.3.1. Needs Java 17.

```java
record Service(String name, OffsetDateTime started, List<Event> events) { }

@JsonTypeInfo(use = Id.NAME)
@JsonSubTypes({@Type(Started.class), @Type(Failed.class)})
interface Event { }

@JsonTypeName("started") record Started() implements Event { }
@JsonTypeName("failed") record Failed(int code) implements Event { }

FredMapper mapper = FredMapper.shared();

Service service = mapper.readValue("""
        {
          name: "api"
          started: 2026-12-11T03:00:00Z     // a date, without quotes
          events: [.started, failed {code: 0xFF}]
        }
        """, Service.class);
// Service[name=api, started=2026-12-11T03:00Z, events=[Started[], Failed[code=255]]]

mapper.writeValueAsString(service);
// {"name":"api","started":2026-12-11T03:00:00Z,"events":[started {},failed {"code":255}]}
```

`FredMapper` is an `ObjectMapper`: its annotations, modules and
configuration work as in JSON. `FredFactory` is the streaming API.

## Types

| FRED | `Object` | `JsonNode` | token |
|---|---|---|---|
| object, array, string, `true`, `null` | as in Jackson | as in Jackson | as in JSON |
| number, `inf`, `-inf`, `nan` | as in Jackson | as in Jackson | `VALUE_NUMBER_*` |
| date | `LocalDate` | `POJONode` | `VALUE_EMBEDDED_OBJECT` |
| local time | `LocalTime` | `POJONode` | `VALUE_EMBEDDED_OBJECT` |
| local, offset date-time | `LocalDateTime`, `OffsetDateTime` | `POJONode` | `VALUE_EMBEDDED_OBJECT` |
| `#"..."` | `byte[]` | `BinaryNode` | `VALUE_EMBEDDED_OBJECT` |
| `name (meta) value` | `Tag` | `POJONode` with a `Tag` of a `JsonNode` | the value, with a type id |
| `.name` | `Tag` of `null` | `POJONode` with a `Tag` | `VALUE_EMBEDDED_OBJECT` with a `Tag` |

A stream (`[...] * a * b`, `{...} * k: v`) is read as the array or object
it builds.

### Tags

- On a polymorphic type (`@JsonTypeInfo` with `Id.NAME`), the tag is the
  type id, whatever the `include`, except `EXTERNAL_PROPERTY` and
  `EXISTING_PROPERTY`. A nullary tag (`.started`) is the subtype without
  properties. The form of JSON, with a property for the type, is also read.
- A type id that is not a FRED identifier (a class name, with `Id.CLASS`)
  is written as in JSON.
- `Tag<T>` is a tag with its name, its metadata and a value of type `T`.
- Any other type ignores the tag: `Some 3` is the `int` 3, and `.None` is
  `null`.

### Dates

- A FRED date is read into any date type of Java that Jackson supports. An
  `OffsetDateTime` keeps the offset of the document.
- Dates are written without quotes. With `@JsonFormat`,
  `WRITE_DATES_AS_TIMESTAMPS` or `WRITE_DATES_WITH_ZONE_ID`, they are
  written as in JSON.
- What `java.time` cannot hold is an error, never rounded: second 60, more
  than 9 digits in the fraction of a second, offsets beyond 18 hours.

## Writing

Keys have quotes, so a value with nothing that JSON lacks is written as
JSON. For unquoted keys:

```java
FredMapper bare = FredMapper.builder().enable(FredWriteFeature.BARE_KEYS).build();
```

## Differences from Jackson

- There are no read features: the parsers accept exactly FRED.
- Input is UTF-8 only. Jackson also detects UTF-16 and UTF-32.
- A document ends at the end of its input, so several documents in a row
  are an error, and the parser reads past the last `]` or `}` before it
  reports it: a `*` may follow.
- There is no non-blocking parser.
- `ObjectMapper.convertValue()` and `treeToValue()` keep tags.
  `ObjectReader.treeToValue()` does not read them as type ids.
- The limits are those of Jackson (`StreamReadConstraints`): nesting of 500
  levels, numbers of 1000 digits.

A number too large for a `double` becomes infinite, and a repeated key
keeps the last value, as in Jackson.

## Development

```sh
./mvnw test       # shared suites and unit tests
./mvnw package    # target/fred-format-<version>.jar
uv run --project ../fred-ref --with hypothesis pytest src/test/python/differential.py
./mvnw test-compile exec:exec    # against Jackson; needs ../fred-rs/fetch-corpus.sh
```

The third command compares `fred-java` with `fred-ref` on generated
documents.

## License

Apache-2.0, as Jackson. See `LICENSE` and `NOTICE`.
