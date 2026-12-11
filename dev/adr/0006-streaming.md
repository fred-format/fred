---
type: adr
status: proposed
tags: [language, streaming]
relatedTo: [0001-design-principles, 0004-commas]
created: 2026-12-11
---

# Streaming for append-only data with `- item`

## Context

Target use cases are append-only: log files and messages over a socket.
A writer appends items without reading or rewriting what is there; a
reader handles each item as soon as it arrives, and must recover from a
torn last write.

## Options

- **`- item` markers** (YAML-like, but indentation has no meaning). Each
  top-level item starts with `-` followed by whitespace. Items are values
  (a list stream) or `key: value` pairs (an object stream):
  ```
  - {"level": "info", "msg": "start"}
  - {"level": "warn", "msg": "disk"}
  ```
  ```
  - user: "eric"
  - retries: 3
  ```
- **Implicit top-level sequence**: juxtaposed top-level values or pairs,
  no marker (possible because commas are whitespace, ADR 0004). Not
  self-describing: a reader cannot tell a stream of one item from a
  single document, and has no reliable split point.
- **`---` separators**: what `- ` gives, with more bytes.
- **Open container** (`[` without `]`): a torn file cannot be told apart
  from an open one.

## Decision (proposed)

`- item` markers:

```
start: value | list_stream | object_stream
list_stream: ("-" value)+
object_stream: ("-" pair)+
```

- The marker is a `-` followed by whitespace, a comma or a comment. `-1`
  is a number; `- 1` is a stream with the item `1`; `- -1` is a stream
  with the item `-1`.
- Markers are only valid at the top level: no nested streams, `[- 1]`
  stays invalid (JSONTestSuite `n_number_minus_space_1.json`).
- A stream holds only values or only pairs; mixing them is an error.
- Markers may appear wherever whitespace may (`- 1 - 2` is valid), but
  writers should start each item on its own line (see below).
- In an object stream a later pair overrides an earlier one with the same
  key, so the stream reads as a log of updates. (To confirm.)

The grammar above, with bare keys and bare tags, loads in Lark LALR
without conflicts.

## Item boundaries without parsing

A raw newline cannot appear inside a string, and a comment ends at the
newline. So in a stream, a newline followed by optional spaces and
`- ` is always the start of a top-level item. A reader can split a buffer
into items with a byte search, before stage 1:

- resync after a torn write: the broken item is isolated up to the next
  line-start marker;
- the fast parser can parse items in parallel.

## Implementation notes

`-` already starts a number, so stage 1 is unchanged. Stage 2, at the top
level only, reads `-` followed by whitespace as a marker. Pure JSON never
gets there.

## Acceptance criteria

- A reader can emit each item after reading only that item.
- A writer can append an item without reading or rewriting the file.
- Plain JSON documents keep their meaning.
- JSONTestSuite: no `n_` case becomes valid because of this feature.

## Open questions

- Is an empty input an empty stream? The grammar rejects it as a
  document; a stream reader can accept it.
- Override semantics of repeated keys in object streams.
