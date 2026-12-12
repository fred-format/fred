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

- Never in an identifier: whitespace, controls (C0 U+0000..U+0020,
  U+007F, and C1 U+0080..U+009F; C1 in a key is almost always
  Windows-1252 text decoded as Latin-1, and U+009B starts terminal
  escape sequences),
  the delimiters `{ } [ ] : , " ' / ( ) = ; *` and the escape `\`.
- Never in an identifier either: the other code points with the Unicode
  White_Space property (U+0085, U+00A0, U+1680, U+2000..U+200A, U+2028,
  U+2029, U+202F, U+205F, U+3000), the zero width space U+200B and the
  byte order mark U+FEFF. They render as blanks or not at all, so
  `{a b: 1}` with a no-break space would read as two words, and a BOM
  before `{}` would be a tag. The list is fixed, not a Unicode table.
  U+200C and U+200D (zero width non-joiner and joiner) stay allowed:
  emoji sequences and some scripts need them. Bidirectional controls
  also stay allowed: they matter just as much in strings and comments,
  where the grammar cannot forbid them, so a linter checks them
  everywhere.
- Not as the first character: digits, `+`, `-`, `.`, and the sigils
  `@ # $ ! ? & | < > ~ % ^` and the backtick, reserved for future syntax.
  Since then `@` starts standard tag names (ADR 0010), and the backtick
  delimits raw strings and is no longer allowed anywhere in an
  identifier (ADR 0009).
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
