---
type: adr
status: accepted
tags: [language, syntax, tags]
relatedTo: [0005-tags]
created: 2026-12-12
decided: 2026-12-12
deciders: [fabio, claude]
---

# Standard tags with the `@` sigil

## Context

Tags are syntax only (ADR 0005): the parser keeps the name, metadata and
value, and applications give tags their meaning. Some meanings will be
needed by many projects: references inside a document, includes, UUIDs,
durations. Without a shared definition each project invents its own
`ref "a.b"`, and the ecosystem ends up with several incompatible
versions of the same feature.

References are the motivating case. YAML expands anchors and aliases in
the parser, which allows exponential expansion attacks ("billion
laughs"). A reference the parser returns as a node, without expanding
it, is just a tag; the only thing missing is a shared definition.

Precedents: the IANA registry of CBOR tags (0 for date-times, 32 for
URIs, 37 for UUIDs), EDN tagged literals (`#inst`, `#uuid`, plus
reader-defined ones), and YAML's core schema tags. In all three the
parser only carries the tag and a separate layer gives it meaning.

## Options

- No standard: each project defines its tags.
- A standard library of bare tag names (`ref`, `include`). Collides
  with tags projects already use with another meaning.
- A standard library under a sigil: `@ref`. Bare names stay the users',
  `@` names belong to the standard.
- References in the grammar (YAML anchors). Gives nothing over a tag
  unless the parser expands them, which is the attack.

## Decision

`@` becomes an ordinary identifier character, allowed first (ADR 0003
had reserved it). By convention, tag names that start with `@` belong to
the FRED standard tag library, a document of its own (`spec/std.md`, to
be written), which defines their meaning. Users do not define `@` tags.

```
{
  base: {host: "db", port: 5432}
  replica: @ref "/base"
  id: @uuid "6f1c..."
  level: .@unset
}
```

- The grammar has no special case: `@ref` is an identifier like `ref`,
  so `@ref "/a"` is the tag `@ref` with the value `"/a"`, `.@unset` is
  a nullary tag, and `{@id: 1}` is a valid key (JSON-LD keys such as
  `@id` and `@context` need no quotes). `@`, `@@a` and `@1` are valid
  names too; the standard library will not use them.
- The convention covers tag names only. A key that starts with `@` has
  no reserved meaning.
- The parser does not interpret `@` tags and does not know which names
  the standard defines: an unknown `@` tag is not a parse error, so a
  parser never needs updating when the standard grows.
- Giving the tags their meaning is a separate, opt-in step that turns a
  value tree into another value tree (a resolver). It runs on the
  generic value of an implementation (`dict`/`list` in Python,
  `serde_json::Value`-like types in Rust), so static languages can use it
  before deserializing into typed structures.
- Every resolver enforces a budget on the size of what it produces and
  reports cycles as errors. Anything that reads files or the network
  (`@include`) is disabled unless the caller enables it.

The content of the standard is a separate decision. Candidates: `@ref`
(a JSON Pointer, RFC 6901, into the same document), `@include`,
`@uuid`, `@duration`, `@uri`, `@decimal`.

## Implementation notes

`@` never starts a JSON value, so a standard tag takes a path that is an
error in JSON, and plain JSON pays nothing. For the parser a standard
tag is a tag, and `@` is one more identifier start character.

## Acceptance criteria

- `spec/grammar.lark` stays LALR without conflicts.
- `test-suite/fred/*/tags-std-*` pass.
- No regression on the pure-JSON corpus.
