---
type: adr
status: accepted
tags: [language, syntax]
relatedTo: [0001-design-principles, 0005-tags]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# Optional commas

## Context

JSON's comma rules make hand editing error-prone: removing the last item
means removing the comma on the line before, reordering or adding items
touches neighboring lines, and diffs get noisy. The old FRED, Glue and
their tutorial (`archived/`) all argue from this editing problem; the
leading-comma style solves it but is rarely used.

## Options

- **Trailing comma allowed** (JSON5): a comma is still required between
  items. Keeps the editing problem for reordering.
- **Optional commas**: items are separated by whitespace, by one comma,
  or both; a trailing comma is allowed.
- **Commas are whitespace** (the old FRED): any number of commas
  anywhere whitespace may go. Slightly simpler grammar.

## Decision

Optional commas, in arrays, objects and tag metadata:

```
object: "{" (pair (","? pair)* ","?)? "}"
array: "[" (value (","? value)* ","?)? "]"
```

`[1 2]`, `[1, 2]`, `[1 2, 3,]` and `{a: 1 b: 2,}` are valid; `[1,,2]`,
`[,]`, `{,}` and `{"a":, 1}` are errors. A scalar must still be followed
by whitespace, a comma, a structural character, a comment or the end of
the input: `[1true]` and `[1"a"]` are errors, while `[3[4]]` is
`[3, [4]]`.

"Commas are whitespace" was accepted first and reverted the same day.
With bare tags (ADR 0005), `[None, Some 3]` read silently as
`[None(Some 3)]`, because the comma separated nothing. With commas as
separators, a tag followed by a comma has no value and is an error, with
no special rule. Every editing argument for commas as whitespace holds for
optional commas too; only a slightly simpler grammar was lost.

## Implementation notes

Commas stay structural characters, as in JSON, so stage 1 and the pure
JSON path of stage 2 do not change. After a value, stage 2 accepts a
comma, the start of another value or the closing bracket; after a comma,
a value or the closing bracket.

## Acceptance criteria

- JSONTestSuite: the `n_` cases listed under `commas` in
  `test-suite/json/valid-fred.txt` become valid (`[1 true]`, `[3[4]]`,
  `["",]`, `[1,]`, `{"id":0,}`); doubled or leading commas stay invalid.
- `test-suite/fred/*/commas-*` pass.
- No regression on the pure-JSON corpus. Cost measured on the corpus
  rewritten without commas.

## Results

Nightly benchmark of 2026-12-12 (`.r2/reports/bench-2026-12-12.md`):
`to_tape` throughput against upstream (`59b5d81`), paired per round,
median of 7 rounds.

| file | JSON corpus | corpus without commas |
|---|---|---|
| apache_builds | -0.69% | +4.79% |
| canada | +0.39% | +5.29% |
| citm_catalog | +0.04% | +0.67% |
| event_stacktrace_10kb | +1.03% | +1.31% |
| github_events | +0.16% | +2.37% |
| log | -0.56% | +2.11% |
| twitter | -0.32% | +3.13% |

On the JSON corpus every change is within the noise of upstream across
rounds (0.65% to 3.88%), so no regression. Without commas, documents are
smaller and parse faster: dropping commas costs nothing.
