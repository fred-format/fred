---
type: adr
status: accepted
tags: [language, syntax, types]
relatedTo: [0001-design-principles, 0003-unquoted-keys]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# Tags, and new types as tagged literals

## Context

FRED wants more types than JSON (dates, binary blobs, maybe more) and a
way to give a value a semantic label (the old FRED's tags:
`person {name: "Eric"}`).

Every new literal syntax adds lexical rules to every implementation, and
some conflict with the fast parser: a time literal `14:35:54` contains `:`,
which stage 1 classifies as structural.

## Options

For new types:

- **Literals**: `1989-10-14`, `14:35:54`, `b"..."`. Shortest to write; each
  type adds lexical rules and conflicts with structurals.
- **Tagged literals**: a tag applied to an existing literal, e.g.
  `date "1989-10-14"`, `bytes "aGVsbG8="`. No new lexical rules; a new type
  only adds a tag name to the spec.
- Both: literals for the most common types, tags for the rest.

For tag syntax:

- **Bare tag**: `person {...}`. An identifier in value position that is
  not `true`, `false` or `null` is a tag, so no ambiguity even without
  commas: a bare identifier is never a value on its own.
- **Sigil**: `@person {...}`. The first byte alone decides; no reserved
  words; reads as an annotation.

## Decision

Tagged literals, with bare tags. A tag is an identifier (ADR 0003)
followed by a value: `person {...}`, `date "1989-10-14"`. With commas as
whitespace (ADR 0004), `date, "x"` is also a tag; a linter may flag it.

`true`, `false` and `null` cannot be tag names. This is forced by the JSON
superset rule, not a style choice: `[true, 1]` is JSON for a two-item
array, and since commas are whitespace it would otherwise also read as the
tag `true` applied to `1`. The same holds for any future keyword (`nan`,
`inf`, to be decided in their own ADR).

The spec defines a small set of standard tags (initially `date`, `time`,
`datetime`, `bytes`); any other tag name is user-defined and carried as
is.

Out of scope here: tag metadata (the old `phone (country="Brazil") "..."`),
to be decided in its own ADR.

## Implementation notes

Pure JSON never meets a tag: stage 2 only leaves the `true`/`false`/`null`
path when the bytes do not match, which today is an error.

## Acceptance criteria

- Test-suite output format for non-JSON values, e.g. tagged values as
  `{"$tag": "date", "$value": "1989-10-14"}` in the expected JSON.
- Validation of standard tags (`date "1989-13-40"` is an error) defined in
  the spec and in the reference implementation.
- No regression on the pure-JSON corpus.

## Open questions

- Initial set of standard tags and their exact formats (RFC 3339 profile,
  base64 variant).
