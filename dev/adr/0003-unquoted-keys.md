---
type: adr
status: accepted
tags: [language, syntax]
relatedTo: [0001-design-principles, 0005-tags]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# Identifiers: unquoted keys and tag names

## Context

Quoting every key is the most common complaint about writing JSON by hand.
The same identifier rule is used for tag names (ADR 0005).

## Options

- ASCII identifiers, `[A-Za-z_][A-Za-z0-9_.-]*`. Predictable, but rejects
  names with accents and other non-ASCII text.
- Identifiers defined by exclusion: any run of characters that are not
  whitespace, controls or delimiters. Non-ASCII passes as is, so no
  Unicode tables are needed.
- Unicode identifiers (XID_Start/XID_Continue). Precise, but every
  implementation needs Unicode tables, and the check is slow.

## Decision

Identifiers defined by exclusion:

- Never in an identifier: whitespace, controls (U+0000..U+0020, U+007F),
  the delimiters `{ } [ ] : , " ' / ( ) = ; *` and the escape `\`.
- Not as the first character: digits, `+`, `-`, `.`, and the sigils `@ # $ ! ? & | < > ~ % ^` and the backtick,
  reserved for future syntax.
  They are allowed after the first character: `my-key`, `geo.point`,
  `x@y`, `ação`, `名前`.
- A leading `.` always starts a nullary tag (`.Warn`, ADR 0005), so a
  key that starts with a dot is quoted: `{".gitignore": 1}`. One reading
  of `.x` everywhere keeps a single rule for names in every
  implementation.

A key is a quoted string or an identifier, and both denote the same
string: `{a: 1}` equals `{"a": 1}`. Identifiers have no escapes.
`true`, `false`, `null`, `inf` and `nan` are valid keys (the position tells them apart)
but not tag names (ADR 0005).

A leading digit, `-` or `+` keeps `{1: x}` invalid and leaves room for
numbers. Excluding `'` keeps `{'a': 1}` invalid instead of reading a key
with quotes in it. Excluding `\` keeps `[ "a"]` invalid instead of
reading a tag named ` `.

## Implementation notes

In stage 1 an identifier is a scalar like `true`: its first byte is a
pseudo-structural. In stage 2, at a key position, a byte other than `"`
means an identifier: scan to the first whitespace or delimiter. The key is
a slice of the input with nothing to unescape. Pure JSON never takes this
branch.

## Acceptance criteria

- JSONTestSuite: `n_object_unquoted_key.json` and
  `n_object_repeated_null_null.json` become valid; the single-quote,
  numeric-key and escaped-whitespace cases stay invalid.
- `test-suite/fred/*/identifiers-*` pass, including identifiers at block
  boundaries in the Rust tests.
- No regression on the pure-JSON corpus. Cost measured on the corpus with
  every possible key unquoted.
