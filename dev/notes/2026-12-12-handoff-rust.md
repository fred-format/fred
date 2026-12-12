---
type: note
created: 2026-12-12
tags: [handoff, rust, performance]
---

# Handoff: the Rust parser, feature by feature

The language design is closed for now: ADRs 0001 to 0011 are accepted,
`spec/fred.md` and `spec/grammar.lark` describe them, and the Python
reference implementation (`python/`) implements all of them, with a
linter. What remains is the fast parser in `rust/`.

## State

- `main` (`eb12e2e`): spec, grammar, reference implementation, linter,
  shared suite. Gate: `uv run --no-project --with lark --with pytest
  pytest spec` (562 passed) and `cd python && uv run pytest` (1325
  passed).
- `feat/comments` (ADR 0002) and `feat/commas` (ADR 0004): Rust
  branches, each off `main` on its own (not stacked), based on
  `9545099`; rebase them on `main` first. Each is measured alone
  against upstream.
- The nightly benchmark of 2026-12-12 (`.r2/reports/bench-2026-12-12.md`):
  - **comments: regression beyond the 2% limit** on 6 of 7 files
    (apache_builds -2.9%, citm_catalog -3.7%, event_stacktrace -5.5%,
    github_events -3.5%, log -2.4%, twitter -2.7%; canada -1.5%). Not
    mergeable as is.
  - **commas: within noise** on the JSON corpus (-0.7% to +1.0%), and
    faster on the corpus without commas (+0.7% to +5.3%). Mergeable once
    ADR 0004 gets its Results section.

## Next steps, in order

1. Fill the Results sections of ADR 0002 and 0004 from the report.
   Merge `feat/commas` into `main`.
2. Make comments pass the 2% limit. The per-block check is one compare,
   one and-not and one branch, yet costs 2.5% to 5.5%, so look at what
   the compiler did to the stage 1 loop (register pressure, the branch
   layout, the carried `CommentState`) before trying new ideas. Idea
   from the earlier session: fold `/` into the `vpshufb` classification
   table that stage 1 already uses for structurals and whitespace, so
   detecting it costs no extra compare. Measure with
   `rust/bench/nightly.py` (paired, interleaved rounds); single
   `cargo bench` runs are too noisy (A/A gave -0.9% to -2.3%).
3. The remaining features, one branch each off `main`, in this order
   (the same order sets the suite prefixes, see `AGENTS.md`):

   | branch | ADR | where it lands |
   |---|---|---|
   | `feat/identifiers` | 0003 | stage 2, key position: a byte other than `"` scans an identifier to whitespace or a delimiter; the key is a slice of the input. Exclusions: ASCII delimiters, C0/C1 controls, and the fixed non-ASCII list (U+1680, U+2000..U+200B, U+2028, U+2029, U+202F, U+205F, U+3000, U+FEFF) |
   | `feat/floats` | 0008 | stage 2 error paths: `nan` fails the `null` check, `-inf` fails the number parser at `i`, nothing in JSON starts with `i` |
   | `feat/numbers` | 0011 | `numberparse/correct.rs`: the `err!` after a leading `0` and the end-of-number check call a `#[cold]` function that strips `_` or converts the base; also `approx.rs` and the `128bit` path |
   | `feat/dates` | 0007 | the same end-of-number check: `-` after 4 digits, `:` after 2 |
   | `feat/bytes` | 0007 | `#` starts no JSON value |
   | `feat/raw` | 0009 | stage 1, like comments: a backtick outside strings sends the block to a sequential slow path; stage 2 copies the content and applies the multiline indentation rule |
   | `feat/tags` | 0005, 0010 | `(`, `)`, `=` become structural in stage 1; an identifier at value position is a tag; `.Name` nullary |
   | `feat/append` | 0006 | `*` structural in stage 1; after the top-level container closes, stage 2 accepts `*` and an item |

   Decided (D2 of 2026-12-11): new types get their own variants in the
   tape `Node` and in the `Value` types (`Tag`, `Date`, `Time`,
   `DateTime`, `Bytes`); `inf` and `nan` are `f64`. The fork owes nothing
   to simd-json's API.

## Per-branch routine

- Add the feature to `FEATURES` in `rust/tests/jsontestsuite.rs`: it
  runs the JSON suite (with `test-suite/json/valid-fred.txt`) and every
  `test-suite/fred` case whose prefix is implemented.
- Add `rust/tests/<feature>.rs` with cases shifted across 64-byte block
  boundaries, as `rust/tests/comments.rs` does.
- `RUSTC_WRAPPER= cargo test --release` and clippy.
- Benchmark: add the branch to the nightly. Features with a cost on use
  get a corpus variant (`rust/bench/nightly.py` `VARIANTS`, like
  `nocommas.py`): unquoted keys for identifiers, for example.
- Record the measured cost in the ADR's Results section.

## Pitfalls

- The editing tools turn a typed `\uXXXX` into the raw character.
  Build such escapes in a script (`chr(92) + "u..."`); the rule is in
  `AGENTS.md` and `python/tests/test_lint.py` checks the sources.
- The root partition (`/tmp`) was full on 2026-12-11; the repository
  and the cargo target live on `/home`.
- Run `git add` by file name: the sandbox creates placeholder files
  (`.bashrc`, `.mcp.json`, ...) at the repository root.

## Open, not blocking the parser

- The content of the standard tag library (`spec/std.md`): `@ref` as a
  JSON Pointer, `@include`, `@uuid`, `@duration`...
- The media type name (spec section 16).
- Formatter and canonical form; FRED to JSON conversion.
