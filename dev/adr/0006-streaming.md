---
type: adr
status: proposed
tags: [language, streaming]
relatedTo: [0001-design-principles, 0004-commas]
created: 2026-12-11
---

# Append-only documents with the `+` operator

## Context

Target use cases are append-only writers: log files and messages over a
socket. A writer appends items without reading or rewriting what is there.
There is no separate stream reader: the file must be a valid FRED document
after every flush, read by the ordinary parser.

## Options

- **`- item` markers** (YAML-like). An empty document is ambiguous (empty
  list or empty object?), and needs a special empty marker. `-` also
  clashes with negative numbers (`- 1` vs `-1`).
- **Implicit top-level sequence** of juxtaposed values. Not
  self-describing, same empty-document problem.
- **Append operator**: a top-level array or object followed by `+ item`
  appends to it. `[X] + Y + Z` is `[X, Y, Z]`; `{a: 1} + b: 2` is
  `{a: 1, b: 2}`. The writer starts the file with `[]` or `{}`, which
  fixes the type and is a valid document on its own.

Symbol for the operator:

- `-`: clashes with negative numbers.
- `+`: JSON numbers never start with `+`, so a `+` that starts a token is
  always the operator. Reads as "append".
- `*`: never appears in JSON outside strings; reads as a bullet, not as
  an append.

## Decision (proposed)

Append operator `+`, at the top level only.

```
start: list_stream | object_stream | scalar
list_stream: array ("+" value)*
object_stream: object ("+" pair)*
```

```
[]
+ {"level": "info", "msg": "start"}
+ {"level": "warn", "msg": "disk"}
```
```
{}
+ user: "eric"
+ retries: 3
```

- `+` is a token like a scalar: it must follow whitespace, a comma, a
  structural character or a comment. `[1] +2 +3` is `[1, 2, 3]`; `[1] +2+3`
  is an error. So `1e+5` is untouched and stage 1 needs no change.
- Only a top-level array or object takes appends: `[[1] + 2]`, `1 + 2`
  and `person [1] + 2` are errors.
- Appended items follow the container's kind: values after an array,
  pairs after an object.
- In an object, a later pair overrides an earlier one with the same key,
  so an object stream reads as a log of updates.
- `+` may appear anywhere whitespace may at the top level (`[] + 1 + 2`),
  but writers should start each append on its own line.
- An empty file is invalid, as in JSON. An empty stream is `[]` or `{}`.

The grammar above, with bare keys and bare tags, loads in Lark LALR
without conflicts.

## Item boundaries without parsing

A raw newline cannot appear inside a string, a comment ends at the
newline, identifiers cannot start with `+`, and inside a number `+` only
follows `e`/`E`. So a newline followed by optional spaces and `+` is
always a top-level append. A reader can split a buffer into items with a
byte search:

- after a torn write, only the last item is broken, and it is isolated;
- the fast parser can parse items in parallel.

## Implementation notes

Stage 1 is unchanged: a `+` after whitespace or a structural character is
a pseudo-structural, like the first byte of a scalar. Stage 2, after the
top-level array or object closes, accepts `+` followed by an item instead
of the end of input. Pure JSON never gets there.

## Acceptance criteria

- After each append and flush, the file is a valid FRED document whose
  value is the container with every item appended so far.
- A writer appends without reading or rewriting the file.
- Plain JSON documents keep their meaning; no `n_` case of JSONTestSuite
  becomes valid (`n_number_+1.json` stays invalid: `[+1]` is inside an
  array).
