---
type: adr
status: accepted
tags: [language, syntax, types]
relatedTo: [0001-design-principles, 0005-tags]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# inf, -inf and nan

## Context

JSON cannot represent IEEE 754 infinities and NaN, and every ecosystem
fills the gap differently: Python's `json.dumps` writes the invalid
tokens `NaN`, `Infinity` and `-Infinity`; JavaScript's `JSON.stringify`
writes `null` without an error; Go's `encoding/json` fails. Scientific
data, metrics and sensor readings need these values, and today each
project invents a string.

## Options

- TOML spelling: `inf`, `+inf`, `-inf`, `nan`, `+nan`, `-nan`.
- JavaScript/Python spelling: `NaN`, `Infinity`, `-Infinity`. Would make
  Python's default output valid FRED.
- Both, with a linter picking one.

## Decision

Three keywords, lowercase like `true`, `false` and `null`:

```
[inf -inf nan]
```

- Strict: `Infinity`, `NaN`, `Inf`, `+inf`, `-nan` and `+nan` are not
  accepted. One spelling, symmetric with the JSON keywords. NaN has a
  single value: no sign, no payload.
- `-inf` is one token. A name never starts with `-` (ADR 0003), so it
  cannot be confused with an identifier; like any scalar it must end at
  whitespace, a comma, a structural character or a comment (`[1-inf]` is
  an error, `[x -inf]` is the tag `x` applied to `-inf`).
- Like the other keywords, `inf` and `nan` are valid keys but not tag
  names (ADR 0005): `inf 1` and `.nan` are errors. Names that only start
  with them (`infinity`, `nancy`) are plain identifiers.
- FRED defines no equality between values, so `nan != nan` is a concern
  of each implementation, which documents it. A decimal mode without
  these values (Java's `BigDecimal`) reports an error.

In the expected JSON of the test suites they are
`{"$float": "inf"}`, `{"$float": "-inf"}` and `{"$float": "nan"}`.

## Implementation notes

All three are error paths in plain JSON: `nan` fails the `null` check,
`-inf` fails the number parser at `i`, and no JSON value starts with
`i`. Plain JSON pays nothing.

## Acceptance criteria

- `spec/grammar.lark` stays LALR without conflicts.
- `test-suite/fred/*/floats-*` pass; the JSONTestSuite `NaN`/`Infinity`
  cases stay invalid.
- No regression on the pure-JSON corpus.
