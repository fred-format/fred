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
