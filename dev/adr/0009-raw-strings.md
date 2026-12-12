---
type: adr
status: accepted
tags: [language, syntax, strings]
relatedTo: [0001-design-principles, 0002-line-comments, 0006-streaming]
created: 2026-12-12
decided: 2026-12-12
deciders: [fabio, claude]
---

# Raw strings with backtick fences

## Context

JSON strings are single-line and every backslash is an escape. Two
common needs suffer:

- multiline text: SQL, templates, prose, embedded code;
- text full of backslashes or quotes: regexes (`"\\d+\\.\\d+"`), Windows
  paths, LaTeX, JSON or shell embedded in a document.

How others solve it:

| format | multiline | raw | indentation |
|---|---|---|---|
| JSON5 | `\` at end of line | no | none |
| HJSON | `'''...'''` | yes | stripped to the opening column |
| YAML | `\|` and `>` blocks | `\|` | by block indentation |
| TOML | `"""..."""` | `'...'`, `'''...'''` | none |
| Swift, Java, C#, KDL v2 | `"""` | `#"..."#` (Swift, KDL) | stripped to the closing line |
| Go | backticks | backticks | none |

## Options

- **Raw newlines in ordinary strings.** No parser cost (a newline is not
  a quote), but no indentation handling, and an unclosed quote swallows
  the rest of the file instead of failing at the end of the line.
- **`"""` with escapes** (Swift, Java, KDL). Raw quotes inside break the
  quote parity that simd-json's stage 1 computes, so stage 1 needs a
  slow path; forbidding raw quotes inside makes it bad for SQL, JSON and
  HTML. `"""x"""` is valid FRED today (`["", "x", ""]`, since strings
  delimit themselves and commas are optional), so it would also change
  the meaning of valid documents.
- **`"""` plus a separate raw form.** Two features and two slow paths for
  needs that mostly come together: long embedded text rarely needs
  escapes.
- **Backtick fences, raw** (Go, Markdown code spans and fences). One
  feature for both needs. `r"..."` is already a tag applied to a string,
  `#"..."` is bytes (ADR 0007) and `'` is excluded on purpose, so the
  backtick, reserved since ADR 0003, is the free delimiter.
- **Indentation blocks** (YAML). Stage 1 would have to track lines and
  columns. Rejected.

## Decision

Raw strings are delimited by backtick fences, following the Markdown
rule for code spans:

- A fence is a run of one or more backticks, as long as possible. The
  string ends at the next run of exactly the same length. Shorter or
  longer runs are content: ``` `` a`b `` ``` is `` a`b ``.
- The content is literal: no escapes. `\`, `"` and `'` are themselves.
- The content is never empty and never starts or ends with a backtick
  (those would extend the fence). The empty string is written `""`.
- Raw C0 controls other than tab and newline are errors, as in
  ordinary strings.
- A raw string is a string: it may be a value or a key, and it denotes
  the same string as the JSON string with the same characters.
  `` `a\b` `` equals `"a\\b"`.
- The backtick is no longer allowed inside identifiers (ADR 0003 allowed
  it after the first character), so it always starts a raw string:
  `` re`\d+` `` is the tag `re` applied to `` `\d+` ``, as `re"x"` is.

```
{
  pattern: `\d+\.\d+`
  path: `C:\Users\fred`
  query: ```
    SELECT "name" FROM users
    WHERE path LIKE 'C:\%'
    ```
}
```

### Multiline form

A raw string whose opening fence is followed by a newline is multiline,
as in Swift, Java and KDL v2:

- The newline after the opening fence is not part of the content.
- The closing fence is on its own line, preceded only by spaces and
  tabs. That prefix is the indentation; the newline before it is not
  part of the content.
- Every content line starts with the indentation, which is removed.
  A line made only of spaces and tabs may be shorter, and becomes
  empty. Any other line that does not start with the indentation is an
  error. Tabs and spaces are compared literally.
- Content newlines are `\n`, also when the file uses `\r\n`.

The `query` above is `SELECT "name" FROM users\nWHERE path LIKE 'C:\%'`.
A raw string that contains a newline must use this form: a backtick,
`a`, a newline, `b` and a backtick is an error. A multiline raw string
with no content lines is the empty string.

## Append streams

ADR 0006 states that a newline followed by `*` always starts an append,
because a raw newline cannot appear in a string. Multiline raw strings
break that: a content line may start with `*` (a Markdown list). The
guarantee becomes a rule for stream writers: a writer that wants its
stream split by byte search must not write multiline raw strings.
Streams are written by programs, which escape newlines anyway.

## Implementation notes

The backtick never appears outside strings in JSON, so stage 1 handles
it like `//` (ADR 0002): one compare, one and-not and one branch per 64
bytes for pure JSON. A block with a backtick outside strings and
comments goes to a sequential slow path that finds the closing fence,
removes the quotes and slashes inside from the masks, and carries an
open fence across blocks. Stage 2 copies the content, applying the
indentation rule when needed.

## Acceptance criteria

- `spec/grammar.lark` stays LALR without conflicts.
- `test-suite/fred/*/raw-*` pass, with fences crossing block boundaries
  in the Rust tests.
- No regression on the pure-JSON corpus (ADR 0001).
