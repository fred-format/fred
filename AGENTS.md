# fred

FRED (Flexible REpresentation of Data) is a data-interchange format meant to be
easy for humans to read and write and easy to parse, with more types than
JSON, tags and metadata. This monorepo holds the language definition, its
implementations and the shared test suite.

## Language

Everything in English: code, comments, docs, commit messages and the
documents in `dev/` (issues, ADRs, RFCs, notes) and `GLOSSARY.md`.

## Commands

Each implementation is its own project; run its commands from its folder.

- `rust/`: `RUSTC_WRAPPER= cargo test --release` (`RUSTC_WRAPPER=` skips
  sccache, which the sandbox blocks). `./fetch-corpus.sh` downloads the
  benchmark corpus into `rust/data/` before `cargo bench`.

## Map

- `rust/`: the FRED parser, a fork of simd-json 0.19.0 (commit
  `00a71f6`, imported unchanged in `59b5d81`). Every FRED change is
  measured against that import. `tests/jsontestsuite.rs` runs the JSON
  conformance suite.
- `test-suite/json/`: vendored JSON conformance suites (JSONTestSuite and
  the simd-json pass/fail/crash cases). See its README.
- `dev/`: issues, ADRs, RFCs and notes.
- `archived/` (git-ignored): the old FRED code, a dead project kept only
  as inspiration and removed piece by piece.

## Rules

Conventions no linter or test checks.

## Standing orders

Maintenance an agent may do without an approved issue, such as updating
dependencies or fixing lint warnings.
