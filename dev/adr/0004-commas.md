---
type: adr
status: accepted
tags: [language, syntax]
relatedTo: [0001-design-principles]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# Commas between items

## Context

JSON forbids a trailing comma, which makes editing lists by hand and
generating them with simple code annoying. Some formats drop commas
altogether (EDN: `[1 2 3]`).

## Options

- **Trailing comma allowed** (JSON5): a comma is still required between
  items. Strictest; JSON's error checking is kept.
- **Optional separator**: items are separated by whitespace or by one
  comma; a trailing comma is allowed. `[1 2]`, `[1, 2,]` are valid;
  `[1,,2]` and `[,]` are not.
- **Commas are whitespace** (the old FRED, Clojure): `[1,,2]`, `[,]` and
  `{"a",: 1}` are valid. The simplest grammar and stage 2: commas leave the
  structural index entirely, so pure JSON documents produce fewer
  structurals.

## Decision

Commas are whitespace, as in the old FRED. Items are juxtaposed; any
number of commas may appear wherever whitespace may, so `[1 2]`, `[1,,2]`,
`[,]` and `{"a":, 1}` are valid. A scalar must still be followed by
whitespace, a comma, a structural character, a comment or the end of the
input: `[1true]` and `[1"a"]` are errors, while `[3[4]]` is `[3, [4]]`.

If a later feature makes the grammar ambiguous because of this rule, the
LALR check in `spec/` will show it, and this ADR is revisited.

## Implementation notes

- Commas as whitespace: stage 1 moves `,` from the structural mask to the
  whitespace mask; stage 2 loses its comma states, and after a value
  accepts the start of another value or the closing bracket.
- Optional separator: stage 2 accepts a comma or a value start after a
  value, and a closing bracket after a comma.
- Either way, two scalars must be separated (`[1 2]`, not `[12]`, which is
  one number), which pseudo-structurals already guarantee.

## Acceptance criteria

- JSONTestSuite: the list of `n_` cases that become valid is recorded in
  `VALID_FRED`. Cases with missing colons, unclosed brackets or garbage stay
  invalid.
- No regression on the pure-JSON corpus. Cost measured on the corpus
  rewritten without commas.

## Consequences

- With commas as whitespace, the parser accepts odd documents such as
  `[1,,2]`, `{"a":, 1}` or `date, "x"` (a tag, ADR 0005). Flagging them is
  the job of a linter, which has no throughput requirement, while the
  parser must handle large volumes of machine-generated data.
- This rule shapes the rest of the grammar (tags, streams), so it is the
  next feature to implement in `rust/` after comments.
