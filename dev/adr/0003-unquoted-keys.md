---
type: adr
status: proposed
tags: [language, syntax]
relatedTo: [0001-design-principles, 0005-tags-and-new-types]
created: 2026-12-11
---

# Unquoted object keys (identifiers)

## Context

Quoting every key is the most common complaint about writing JSON by hand.
The same identifier rule will also be used for tag names (ADR 0005).

## Options

- ASCII identifiers, `[A-Za-z_][A-Za-z0-9_]*`. Familiar, but rejects
  `my-key`, `a.b` and non-ASCII names.
- Identifiers defined by exclusion: any run of bytes that are not
  whitespace or delimiters (`{ } [ ] : , " ' / ( ) = ;` and control
  characters), not starting with a digit, `-` or `+`. Non-ASCII bytes are
  allowed as they are, so no Unicode tables are needed.
- Unicode identifiers (XID_Start/XID_Continue). Precise, but every
  implementation needs Unicode tables, and the check is slow.

## Decision (proposed)

Identifiers defined by exclusion. A key is a quoted string or an
identifier, and both denote the same string: `{a: 1}` equals `{"a": 1}`.
`true`, `false` and `null` are valid keys, since the position tells them
apart. Identifiers have no escapes.

Forbidding a leading digit, `-` or `+` keeps `{1: x}` invalid and leaves
room for numeric keys later. Excluding `'` keeps single-quoted keys
invalid instead of turning `'a'` into a key with quotes in it.

## Implementation notes

In stage 1 an identifier is a scalar like `true`: its first byte becomes a
pseudo-structural. In stage 2, at a key position, a byte other than `"`
means an identifier: scan to the first whitespace or delimiter. The key is
a slice of the input with nothing to unescape. Pure JSON never takes this
branch.

## Acceptance criteria

- JSONTestSuite: `n_object_unquoted_key.json` becomes valid;
  `n_object_non_string_key*.json`, `n_object_key_with_single_quotes.json`
  and `n_object_single_quote.json` stay invalid.
- Tests: identifiers at block boundaries, non-ASCII identifiers,
  identifiers followed directly by `:` or `//`, keywords as keys.
- No regression on the pure-JSON corpus. Cost measured on the corpus with
  every possible key unquoted.

## Open questions

- Exact delimiter set (reserve `@`, `#`, `$`, `=` for future syntax?).
