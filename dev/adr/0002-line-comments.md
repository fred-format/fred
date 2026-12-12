---
type: adr
status: accepted
tags: [language, syntax]
relatedTo: [0001-design-principles]
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# Line comments with `//`

## Context

JSON has no comments. Configuration files and hand-written data need them.

## Options

- `//` line comments: JSON's JavaScript lineage; JSONC, JSON5, tsconfig and
  VS Code settings use them, so editors already highlight them.
- `#` line comments: YAML, TOML, Python. Isolated in the JSON ecosystem.
- Both, as Hjson does: more grammar for a matter of taste.
- `/* */` block comments: need a decision on nesting and more stage-1
  state. Rejected.

`//` and `#` cost the same in the fast parser: outside strings a single `/`
can only start a comment, so detection needs one byte, and the second `/`
is checked only in the slow path.

## Decision

A comment starts with `//` outside a string and ends before the next `\n`
or at the end of the input. A comment may appear wherever whitespace may.
It behaves as whitespace, including right after an atom (`[1// c\n]`).
A `/` outside a string that is not followed by `/` is an error. A document
made only of comments has no value and is invalid.

## Implementation

Stage 1 computes the string mask as usual. The first `/` outside a string
in a block is always a real comment start, since nothing before it was
affected by a comment. If `slash & ~in_string` is zero (and no comment
carries over from the previous block), the block is done: pure JSON pays
one compare, one and-not and one branch per 64 bytes.

Otherwise a cold path resolves comments one at a time: find the comment
start, the next `\n`, drop the quotes in between, recompute the string mask
and repeat. Comment bytes become whitespace for the structural masks. A
comment carried across blocks and a `//` split at a block boundary are
carried in `CommentState`.

In stage 2, `/` is an atom terminator, which is safe because stage 1 has
already validated every `/` outside strings.

## Acceptance criteria

- `fred-rs/tests/comments.rs` passes, with every case shifted by 0 to 130
  bytes to cross block boundaries.
- JSONTestSuite: `n_object_trailing_comment_slash_open.json` becomes valid;
  the `/* */` and lone `/` cases stay invalid.
- No regression on the pure-JSON corpus (ADR 0001).

## Results

Nightly benchmark of 2026-12-12 (`.r2/reports/bench-2026-12-12.md`):
`to_tape` throughput on the JSON corpus (no comments) against upstream
(`59b5d81`), paired per round, median of 7 rounds.

| file | change |
|---|---|
| apache_builds | -2.92% |
| canada | -1.48% |
| citm_catalog | -3.74% |
| event_stacktrace_10kb | -5.54% |
| github_events | -3.49% |
| log | -2.38% |
| twitter | -2.74% |

Six of seven files exceed the 2% limit of ADR 0001, so the first
implementation was not merged.

`perf stat` showed why: per 64-byte block, the check cost 22 instructions
and 2 branches instead of about 4 and 1. `comments.inside` had a branch of
its own, and the comment mask, zero on the fast path, was merged after the
branch and spilled registers. Three changes brought it to 13 instructions
and 1 branch per block:

- the shufti tables classify `/` as both structural and whitespace, so
  the slash mask is `structurals & whitespace` (no compare);
- the slow path is a cold free function that takes the chunk and the
  state by value, so no hot value lives in memory for it;
- `CommentState` is a bit set tested in the same branch as the slash
  mask, and the slow branch applies the comment mask itself.

Final measurement (`perf stat`, cycles, median of 3 interleaved rounds,
unpinned machine), throughput change of comments alone (against the
commas commit):

| file | change |
|---|---|
| apache_builds | -0.9% |
| canada | -0.4% |
| citm_catalog | -1.9% |
| event_stacktrace_10kb | -4.7% (instructions: +5.3%) |
| github_events | -1.9% |
| log | -1.4% |
| twitter | -1.8% |

Files where stage 1 dominates (`event_stacktrace_10kb` spends about 80
cycles per block) stay above the 2% limit: even the minimal check costs
close to 2% there. Accepted as is on 2026-12-12: a cheaper check would
need a different design, not tuning.

## Consequences

- JSON-with-comments files (JSONC) that use only `//` are valid FRED.
- `/* */` can still be added later without breaking any document.
