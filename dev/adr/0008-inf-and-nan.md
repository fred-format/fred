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

## Results

fred-rs reads the keywords only on those error paths, through a cold
function. `perf stat` on the JSON corpus (user-space, median of 5
interleaved rounds, pinned to one core, machine under load), change
against `b7334bb` (identifiers):

| file | cycles | instructions |
|---|---|---|
| apache_builds | +0.07% | -0.86% |
| canada | -0.23% | +0.87% |
| citm_catalog | -2.26% | -1.54% |
| event_stacktrace_10kb | +0.58% | +0.04% |
| github_events | -0.24% | -0.45% |
| log | +0.32% | +0.34% |
| twitter | -1.14% | -1.05% |

All within noise; the instruction changes come from code layout. No
corpus variant: the corpus has no non-finite floats.

Three cases that also need tags (`floats-tagged`, `floats-in-meta`,
`floats-prefix-names`) moved to the `tags-` prefix, since tags come
after floats in the implementation order.
