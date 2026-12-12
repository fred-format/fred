---
type: adr
status: accepted
tags: [language, streaming]
relatedTo: [0001-design-principles, 0004-commas]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# Append-only documents with the `*` operator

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
- **Append operator**: a top-level array or object followed by `* item`
  appends to it. `[X] * Y * Z` is `[X, Y, Z]`; `{a: 1} * b: 2` is
  `{a: 1, b: 2}`. The writer starts the file with `[]` or `{}`, which
  fixes the type and is a valid document on its own.

Symbol for the operator:

- `-`: clashes with negative numbers.
- `+`: reads as "append", but would make a future `+inf` confusing
  (`[] +inf`) and must be a scalar-like token so that `1e+5` is untouched.
- `*`: never appears in JSON outside strings, so it can be a structural
  character in stage 1, and leaves `+` free for number signs. In a
  formatted document it reads as a Markdown list. On a single line
  (`[1] * 2`) it looks like multiplication; a linter can flag that.

## Decision

Append operator `*`, at the top level only.

```
start: list_stream | object_stream | scalar
list_stream: array ("*" value)*
object_stream: object ("*" pair)*
```

```
[]
* {"level": "info", "msg": "start"}
* {"level": "warn", "msg": "disk 91%"}
```
```
{}
* user: "eric"
* retries: 3
* retries: 4   // the last one wins
```

- `*` is a structural character: `[1]*2*3` is `[1, 2, 3]`.
- Only a top-level array or object takes appends: `[[1] * 2]`, `1 * 2`
  and `person [1] * 2` are errors.
- Appended items follow the container's kind: values after an array,
  pairs after an object.
- In an object, a later pair overrides an earlier one with the same key,
  so an object stream reads as a log of updates.
- `*` may appear anywhere whitespace may at the top level, but writers
  should start each append on its own line.
- An empty file is invalid, as in JSON. An empty stream is `[]` or `{}`.

The grammar above, with bare keys and bare tags, loads in Lark LALR
without conflicts (tested with `+`; the symbol does not change the
automaton).

## Item boundaries without parsing

(ADR 0009 amends this: multiline raw strings contain raw newlines, so
the guarantee below holds only for writers that do not use them.)

A raw newline cannot appear inside a string, a comment ends at the
newline, and `*` appears nowhere else outside strings. So a newline
followed by optional spaces and `*` is always a top-level append. A reader
can split a buffer into items with a byte search:

- after a torn write, only the last item is broken, and it is isolated;
- the fast parser can parse items in parallel.

## Implementation notes

Stage 1 adds `*` to the structural characters. Pure JSON has no `*`
outside strings, so its structural index does not change. Stage 2, after
the top-level array or object closes, accepts `*` followed by an item
instead of the end of input.

## Acceptance criteria

- After each append and flush, the file is a valid FRED document whose
  value is the container with every item appended so far.
- A writer appends without reading or rewriting the file.
- Plain JSON documents keep their meaning; no `n_` case of JSONTestSuite
  becomes valid.
- No regression on the pure-JSON corpus (ADR 0001).
