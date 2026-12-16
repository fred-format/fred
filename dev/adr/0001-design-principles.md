---
type: adr
status: accepted
tags: [language, performance, process]
relatedTo: []
created: 2026-12-11
decided: 2026-12-11
deciders: [fabio, claude]
---

# FRED is a JSON superset grown one feature at a time on simd-json

## Context

FRED is being redesigned from scratch. The old grammar and implementations
(in `archived/`) are a dead project. The new language must be easy for
humans to write, easy to implement, and must not make high-performance
parsers impossible.

Performance is not the first criterion: if it were, FRED would be a binary
format. But JSON can be parsed at gigabytes per second (simdjson), and FRED
should not throw that away for documents that do not need its extra
features.

## Options

- Design the whole grammar on paper, then implement it.
- Start from a fast JSON parser and add one feature at a time, measuring
  each change.

## Decision

1. Every JSON document is a FRED document with the same meaning.
2. Keep the language simple. Accept "ugly" documents when that makes the
   grammar or the implementation simpler.
3. Pay for what you use. A document written as plain JSON (quoted keys, no
   comments) parses as fast as JSON. Documents that use FRED features may
   pay more. The author picks the style: parse speed, size, or human
   ergonomics.
4. The fast parser in `fred-rs/` is a fork of simd-json 0.19.0 (imported
   unchanged in commit `59b5d81`). Each language feature is one change,
   benchmarked against the `upstream` Criterion baseline before the next
   one starts.
5. `spec/grammar.lark` is the executable language definition. It must
   load in Lark's LALR mode without conflicts, and `spec/test_grammar.py`
   runs it against JSONTestSuite and the FRED suite (`test-suite/fred/`).
   Every proposal is validated there before it reaches the fast parser.
6. The Python reference implementation is written from scratch on Lark 1.x
   in LALR mode. It favors precision over speed and defines the
   implementation-defined cases (`i_` in JSONTestSuite) through documented
   modes.

## Acceptance criteria (for every feature ADR)

- JSONTestSuite: all `y_` cases accepted; every `n_` case rejected unless
  listed in `test-suite/json/valid-fred.txt` with the feature that makes
  it valid.
- `spec/grammar.lark` stays LALR without conflicts, and its tests pass.
- The simd-json test suite passes.
- The pure-JSON corpus (`fred-rs/fetch-corpus.sh`) shows no regression beyond
  noise against the `upstream` baseline in `cargo bench --features
  bench-all`: at most 2% on any file of `to_tape` (measured noise is
  0.5% to 1%).
  Exception, accepted on 2026-12-16: with every feature in, the parser
  takes 4% to 6% more cycles than upstream on this corpus
  (`dev/notes/2026-12-16-stage2-sweep.md`). The limit still holds for
  each new change.
- The cost on documents that use the feature is measured and recorded in
  the ADR, not used as a veto.

## Consequences

- The fast parser constrains the grammar: a feature whose detection needs
  context beyond the string/non-string state must have a cheap way to send
  the block to a slow path.
- The test suite needs a FRED corpus (the JSON corpus rewritten with each
  feature) to measure the cost of using a feature.
