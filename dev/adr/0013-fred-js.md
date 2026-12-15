---
type: adr
status: accepted
tags: [implementations, javascript]
relatedTo: [0001-design-principles, 0005-tags, 0007-dates-and-bytes, 0012-implementations]
created: 2026-12-15
decided: 2026-12-15
deciders: [fabio, claude]
---

# fred-js: a TypeScript fork of json5

## Context

ADR 0012 bases each everyday implementation on the usual JSON library of
its language. JavaScript has `JSON` in the engine, with nothing to fork.
It also lacks types that FRED has: 64-bit integers are not a `number`,
`Date` is only an instant, and nothing represents a tag.

## Decision

- `fred-js/` forks json5 2.2.3 (MIT), converted to strict TypeScript before
  any FRED change. It has no dependencies, is published as ESM only, and
  runs on Node 20.19+, Deno, Bun and browsers. The json5 CLI and `require`
  hook are dropped.
- **JSON documents go to `JSON.parse`.** Every JSON document means the same
  in FRED, so `parse` tries the native parser first and runs the FRED
  parser when it fails. A FRED document pays for the native attempt up to
  its first character that is not JSON, and about 6 µs for the exception.
  A document that starts with a comment or an unquoted key skips the
  attempt.
- **Integers** are a `number` and round beyond 2^53, as in `JSON.parse`.
  With `integers: 'bigint'`, every integer is a `bigint`. An integer is a
  literal with no fraction or exponent, as in `fred-py`.
- **Dates and times** are four classes: `LocalDate`, `LocalTime`,
  `LocalDateTime` and `OffsetDateTime`. They hold every valid value (year
  0, second 60, any number of fraction digits) and convert with
  `toTemporal()` and `OffsetDateTime.toDate()`.
- **Tags** are a class, `Tag {name, value, meta}`, with `meta` a plain
  object. The `reviver` receives them, so there is no separate tag hook.
- **Bytes** are a `Uint8Array`.
- `stringify` keeps the layout of json5 (unquoted keys, trailing commas
  when indented) and writes strings as JSON does. `Date` and `Temporal`
  values are written as FRED dates, not strings.

## Alternatives considered

- `bigint` only for integers beyond 2^53: loses nothing, but the type
  depends on the value, and `x + 1` fails only for large numbers.
- `Temporal` as the date type: needs Node 26, Chrome 144, Firefox 139 or
  Safari 27.3; reads second 60 as 59 and stops at nanoseconds.
- `Date`: cannot hold a date without a time or a time without a date, and
  drops the offset.
- A `tagHook` option, as in `fred-py`: duplicates the `reviver`.

## Consequences

- JavaScript objects put integer-like keys first, so `{b: 1, "1": 2}` does
  not keep the order of its members (spec, section 4). `JSON.parse` has
  the same behavior.
- `stringify` writes `1.0` as `1`, since both are the same `number`.

## Results

Best of 15 runs on Node 22, in MB/s, against the json5 import (`ab9e985`):

| file | json5 | `parse` | FRED parser alone |
|---|---|---|---|
| apache_builds | 10 | 453 | 122 |
| canada | 8 | 162 | 61 |
| citm_catalog | 11 | 583 | 117 |
| twitter | 10 | 484 | 103 |

With unquoted keys (`nokeyquotes`), `parse` runs at the speed of the FRED
parser: 126, 60, 113 and 103 MB/s.
