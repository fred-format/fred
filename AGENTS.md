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

- `spec/` (from the repository root): `uv run --no-project --with lark
  --with pytest pytest spec`. Checks that the grammar is LALR without
  conflicts and runs it against the shared suites.
- `python/`: `uv run pytest`. Runs the shared suites (JSON and FRED)
  and the tests of the reference implementation.
- `rust/`: `RUSTC_WRAPPER= cargo test --release` (`RUSTC_WRAPPER=` skips
  sccache, which the sandbox blocks). `./fetch-corpus.sh` downloads the
  benchmark corpus into `rust/data/` before `cargo bench`.

## Map

- `rust/`: the FRED parser, a fork of simd-json 0.19.0 (commit
  `00a71f6`, imported unchanged in `59b5d81`). Every FRED change is
  measured against that import. `tests/jsontestsuite.rs` runs the JSON
  conformance suite.
- `python/`: the reference implementation (pure Python, Lark). Precision
  and documented behavior over speed; every behavior with more than one
  reasonable answer is an option of `fred.Config`. `src/fred/grammar.lark`
  is a copy of `spec/grammar.lark`, checked by a test.
- `spec/`: the language definition. `grammar.lark` is the executable
  grammar (LALR, Lark 1.x); `test_grammar.py` tests it.
- `test-suite/json/`: vendored JSON conformance suites (JSONTestSuite and
  the simd-json pass/fail/crash cases). See its README. `valid-fred.txt`
  lists the JSON-invalid cases that FRED accepts, with the feature.
- `test-suite/fred/`: FRED cases shared by every implementation.
  `valid/<feature>-<case>.fred` with the expected `.json`, and
  `invalid/<feature>-<case>.fred`. The prefix is the feature name used in
  `valid-fred.txt`. A case that needs several features takes the prefix
  of the one implemented last (tags and append after comments and
  commas), so an implementation can run every case whose prefix it
  supports.
- `dev/`: issues, ADRs, RFCs and notes.
- `archived/` (git-ignored): the old FRED code, a dead project kept only
  as inspiration and removed piece by piece.

## Rules

Conventions no linter or test checks.

## Standing orders

Maintenance an agent may do without an approved issue, such as updating
dependencies or fixing lint warnings.
