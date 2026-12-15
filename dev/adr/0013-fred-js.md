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

`npm run bench` on Node 22.23.3 with a load of 3 on 12 CPUs, best time, in
MB/s. "Bare keys" is the same document with its keys unquoted, which
`JSON.parse` does not read.

| document | `JSON.parse` | `parse` | json5 | `parse`, bare keys | json5, bare keys |
|---|---|---|---|---|---|
| small config (0.2 KB) | 190 | 177 | 8.1 | 58 | 7.5 |
| apache_builds | 471 | 472 | 10.2 | 123 | 10.2 |
| canada | 163 | 164 | 7.3 | 59 | 7.3 |
| citm_catalog | 593 | 593 | 10.8 | 105 | 10.6 |
| github_events | 530 | 535 | 10.6 | 130 | 10.4 |
| twitter | 484 | 486 | 10.2 | 109 | 10.0 |

JSON documents run at the speed of `JSON.parse`. The FRED parser is 8 to 13
times as fast as json5, and 3 to 6 times slower than `JSON.parse` on the
same data.
