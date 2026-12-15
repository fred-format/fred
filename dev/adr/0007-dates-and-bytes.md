---
type: adr
status: accepted
tags: [language, syntax, types]
relatedTo: [0001-design-principles, 0005-tags]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# Dates, times and bytes

## Context

JSON has no date or binary type, so every application invents its own
string convention and has to be told which strings are dates. Both types
are common in configuration, logs and messages. The old FRED had bare
RFC 3339 dates, `#"..."` blobs and `$symbols` (`archived/spec/README.md`).
ADR 0005 rules out standard tags, so new types need their own syntax.
`nan` and `inf` are a separate ADR.

## Options

For dates:

- **Bare RFC 3339 literals** (TOML, old FRED): `1989-10-14`.
- **Prefixed strings**: `d"1989-10-14"`. Explicit, but one more string
  form to read and implement.
- **Reserved tags**: `date "1989-10-14"`. Reverses ADR 0005.

For bytes: base64 `#"..."`, hex `x"..."`, or both. Hex is easier to read
but twice the size of the data.

## Decision

Four temporal types, as in TOML, written as bare RFC 3339 literals:

| type | example |
|---|---|
| date | `1989-10-14` |
| local time | `14:35:54`, `14:35:54.83` |
| local date-time | `1989-10-14T14:35:54` |
| offset date-time | `1989-10-14T14:35:54Z`, `1989-10-14T14:35:54.83-03:00` |

- The date/time separator is `T` or `t`; `Z` may be `z` (RFC 3339). A
  space is not a separator: `1989-10-14 14:35:54` is two values. The old
  FRED's `_` is dropped.
- Seconds are required. Fractional seconds take any number of digits;
  each implementation documents how it rounds or truncates.
- Like numbers, a temporal literal ends at whitespace, a comma, a
  structural character, a comment or the end of input.
- The grammar checks the shape only. Implementations reject values out of
  range (month 13, February 30, hour 24). Dates are proleptic Gregorian
  from `0000-01-01` to `9999-12-31`, as in RFC 3339. Second 60 is
  accepted (leap second). An implementation that cannot hold a valid value
  (year 0 in Python, second 60) documents it and reports an error.
- The `-00:00` offset is accepted; RFC 3339 reads it as "offset unknown",
  and an implementation may treat it as UTC.
- Durations are left out: ISO 8601 `P1D` collides with identifiers, and a
  tag (`duration "P1D"`) works by convention.

Bytes are `#"..."` with base64 content (RFC 4648 standard alphabet,
`+` and `/`). JSON whitespace inside the quotes is ignored, so long
blobs can wrap. Padding is optional; when present it must complete the
last group of four (`YQ==`, not `YQ=` or `YQ===`), and nothing follows it.
Unused low bits of the last character are ignored (`YR==` is `YQ==`).
`#""` is empty. No space between
`#` and the quote.

In the expected JSON of the test suites, the values are envelopes, like
`$tag`: `{"$date": "1989-10-14"}`, `{"$time": ...}`,
`{"$datetime": ...}` (local and offset, as written) and
`{"$bytes": "<base64 with padding, no whitespace>"}`.

Symbols (`$name`) and void tags (`(None k=v)`) are deferred: strings and
`Tag null` cover enums and nullary constructors, and both forms are
invalid today, so adding one later changes no valid document.

## Implementation notes

All forms are errors in plain JSON, so they take paths that are error
paths today and plain JSON pays nothing:

- a date starts with digits and the number parser fails at `-`;
- a time has `:` right after a number, which stage 1 marks as
  structural; stage 2 sees the `:` where a separator or closing bracket
  was expected and checks that it touches the number;
- bytes start with `#`, which no JSON value starts with.

## Acceptance criteria

- `spec/grammar.lark` stays LALR without conflicts.
- `test-suite/fred/*/dates-*` and `bytes-*` pass.
- No regression on the pure-JSON corpus.

## Results

### fred-rs: dates and times

The tape and the value types hold the temporal values as their own
variants (`Node::Date`, `Value::Time`, ...; `fred-rs/src/fred.rs`), with
the parsed fields and no text. Fraction digits past the ninth are
truncated. `Z`, `z` and `-00:00` read as offset 0.

Both forms take error paths, as planned:

- a date fails the number parser at `-`, so the digit arms of `build_tape`
  try the temporal parser when the number fails;
- a time parses as a number up to its first `:`, which then shows up where
  a value (array) or a key (object, only right after a number) was
  expected. Stage 2 drops the number and parses the literal from its
  start.

In both cases a cold, outlined `Deserializer::temporal` parses the literal
and skips the structural characters stage 1 marked inside it (`:` and the
digits after it). Stage 1 is unchanged.

`perf stat` instructions on the JSON corpus (user-space; deterministic,
unlike cycles, which the machine load made useless), change against
`897a5ef` (numbers), with the ADT extension (dates, bytes, tags) and the
date parsing:

| file | tape | owned value | borrowed value |
|---|---|---|---|
| apache_builds | -0.43% | +0.12% | +1.47% |
| canada | +1.00% | +1.32% | +1.19% |
| citm_catalog | +0.99% | +0.71% | +1.77% |
| event_stacktrace_10kb | -0.12% | -0.20% | +0.25% |
| github_events | -0.22% | -0.22% | +1.14% |
| log | -0.71% | -0.07% | +0.39% |
| twitter | +0.01% | -0.17% | +1.15% |

Cycles are left to the nightly benchmark.

The placement mattered again. Two new states in the `build_tape` state
machine (continue after a temporal value in an array or an object) cost
+2.3% instructions. Parsing in the root arm, outside the loop, still cost
+0.8% instructions and up to +4% branches on every file, as it changed
the code of the whole function. Everything past the first check now lives
in the outlined function.

### fred-rs: bytes

`Node::Bytes` borrows the input: stage 2 decodes the base64 in place over
the literal's own text, as strings are unescaped. The `#` reaches the
`fail!()` arms of `build_tape`, which now call a cold, outlined
`Deserializer::bytes`. A document that is only a bytes literal is handled
by `root_bytes` on the error path of the callers of `build_tape`, not in
its root arm: code there moved the branch count of the whole function by
up to 3% (instructions stayed flat).

Stage 1 rejects any control character inside a string, and a wrapped blob
has newlines inside its quotes. When stage 1 finds one, a scalar pass
over the document (`control_chars_only_in_bytes`) accepts it if every
such character is a tab, CR or LF inside a bytes literal. Pure JSON pays
nothing; a document with wrapped blobs pays one scalar pass.

`perf stat` on the JSON corpus, change against `ac6b6be` (dates):

| file | tape instructions | tape branches | owned instructions |
|---|---|---|---|
| apache_builds | -0.22% | -1.92% | -0.06% |
| canada | +0.22% | 0.00% | +0.10% |
| citm_catalog | +0.14% | +1.56% | +0.06% |
| event_stacktrace_10kb | -0.78% | -0.55% | -0.61% |
| github_events | -0.46% | -1.67% | -0.24% |
| log | -0.53% | -2.10% | +0.14% |
| twitter | -0.35% | -1.10% | -0.11% |
