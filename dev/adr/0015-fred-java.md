---
type: adr
status: accepted
tags: [implementations, java]
relatedTo: [0005-tags, 0006-append-streams, 0007-dates-and-bytes, 0012-implementations]
created: 2026-12-17
decided: 2026-12-17
deciders: [fabio, claude]
---

# fred-java: a data format module of Jackson 3

## Context

ADR 0012 bases each everyday implementation on the usual JSON library of
its language. In Java that is Jackson: a streaming parser and generator
(jackson-core) under a library that maps tokens to classes
(jackson-databind). Other formats (YAML, CBOR, Smile) are modules that
replace only the streaming part.

## Decision

- `fred-java/` is a data format module of Jackson 3 and needs Java 17. It
  **forks only the parsers** of jackson-core 3.3.1: FRED changes their inner
  loops, which subclasses cannot reach. The rest of Jackson is a dependency.
- The **generators are subclasses** of those of jackson-core, since FRED
  changes only what comes before a value.
- The optional extensions of JSON (single quotes, `#` comments, missing
  values) are removed from the parsers. They accept exactly FRED.
- **Tags are native type ids**, as in YAML. With `@JsonTypeInfo`,
  `dog {name: "Rex"}` selects the subclass. A target of type `Object`,
  `JsonNode` or `Tag` receives the whole tag, with its metadata. Any other
  type ignores the tag.
- **Dates** are the types of `java.time`, and tokens of the kind
  `VALUE_EMBEDDED_OBJECT`. What those types cannot hold is an error: second
  60, more than 9 significant digits in the fraction, offsets beyond 18
  hours.
- Keys are written with quotes by default, so plain data is written as JSON.
  `FredWriteFeature.BARE_KEYS` writes them without quotes.

## Alternatives considered

- Jackson 2: more used today, but a module for it would need a port to 3
  soon after.
- Forking jackson-databind too, or a library from scratch: every annotation
  and module of Jackson would be lost or copied.
- Gson: simpler to fork, but it has no native type ids and no module system
  for formats.
- An error for a tag on a type that cannot hold it: safer, but `Some 3`
  would not be read as an `int`, and YAML in Jackson does not do it.
- Rounding dates: loses data without a warning.

## Consequences

- A `*` may follow the last `]` or `}`, so the parser reads up to the next
  token before it reports the end of the root value. Several documents in one
  input (Jackson's `readValues()`) are an error.
- There is no non-blocking parser.
- Two valid FRED documents of the shared suite are errors
  (`dates-leap-second`, `dates-offset-extremes`).
- As in Jackson, `1e400` becomes infinite. A lone surrogate written as an
  escape is kept in a value, and is an error in a key.
- `TokenBuffer` cannot hold all of a tag, so `convertValue()` and
  `treeToValue()` write a document and read it again when there are tags.
- An update of jackson-core means applying its changes to the fork by hand.

## Results

`CorpusBenchmark` (JMH) on OpenJDK 21.0.13, six documents of the corpus
without white space. Each number is the time of `fred-java` divided by the
time of Jackson 3.3.1 (geometric mean of the documents, best iteration of
six JVM runs). "Bare keys" is the same data with its keys unquoted.

| operation | JSON | bare keys |
|---|---|---|
| tokens, from bytes | 1.01 | 1.11 |
| tokens, from a `String` | 1.04 | 1.04 |
| bytes to `Object` | 1.02 | 1.11 |
| bytes to `JsonNode` | 1.05 | 1.12 |
| `Object` to bytes | 1.05 | 1.18 |

JSON documents run at about the speed of Jackson. For one document the
ratio goes from 0.91 to 1.14 and changes between JVM runs, so differences
of a few percent mean nothing. The exception is canada from a `String`, 1.31
in the only run of that case on an idle machine; five more runs, with the
CPUs busy, gave 1.02. Other processes used the CPUs during part of the
measurements, which is why the table has best times.

Bare keys cost 4 to 18% more, up to 29% when writing one document.
