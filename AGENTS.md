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
- `fred-ref/`: `uv run pytest`. Runs the shared suites (JSON and FRED)
  and the tests of the reference implementation.
- `fred-py/`: `uv run pytest`. Runs the shared suites and compares the
  output with `fred-ref` on generated documents (hypothesis).
  `FRED_REQUIRE_NATIVE=1 RUSTC_WRAPPER= uv run --extra native pytest` runs
  the same suite on the native code, plus `tests/test_native*.py`.
- `fred-js/`: `npm ci`, then `npm test` (type check, shared suites and unit
  tests). `uv run --project ../fred-ref --with hypothesis pytest
  test/differential.py` compares it with `fred-ref` on generated documents.
- `fred-java/`: `./mvnw test` (shared suites and unit tests; Java 17+).
  `uv run --project ../fred-ref --with hypothesis pytest
  src/test/python/differential.py`, after it, compares it with `fred-ref` on
  generated documents; `MAVEN_REPOSITORY` is the local repository when it is
  not `~/.m2/repository`. `./mvnw test-compile exec:exec` runs the
  benchmarks (`-Djmh.args=...` for the options of JMH).
- `fred-c/`: `cmake -S . -B build -DFRED_BUILD_TESTS=ON`, `cmake --build
  build`, then `ctest --test-dir build` (shared suites, unit tests and the
  example of the README). `-DFRED_SANITIZER=address` adds ASan and UBSan.
  `FRED_CONFORM=$PWD/build/conform uv run --project ../fred-ref --with
  hypothesis pytest test/differential.py` compares it with `fred-ref` on
  generated documents.
- `fred-go/`: `go vet ./...` and `go test ./...` (shared suites, unit tests
  and the tests that came from Go; Go 1.27+). `uv run --project ../fred-ref
  --with hypothesis pytest internal/fredtest/differential.py` compares it
  with `fred-ref` on generated documents. `go test . -run '^$' -bench
  Corpus` compares its speed with `encoding/json/v2`.
- `fred-hs/`: `cabal test` (shared suites, unit tests and the tests that came
  from aeson; GHC 9.6+). `FRED_HS_TESTS=$(cabal list-bin fred-tests) uv run
  --project ../fred-ref --with hypothesis pytest tests/differential.py`,
  after it, compares it with `fred-ref` on generated documents. `cabal run
  fred-bench` in `bench/` compares its speed with aeson. To update
  `tests/golden/`: `cabal test --test-options=--accept`.
- `fred-rs/`: `RUSTC_WRAPPER= cargo test --release` (`RUSTC_WRAPPER=` skips
  sccache, which the sandbox blocks). `./fetch-corpus.sh` downloads the
  benchmark corpus into `fred-rs/data/` before `cargo bench`.

## Map

- `fred-rs/`: the fast FRED parser (Rust; crate `fred-format`, import
  `fred_format`), a fork of simd-json 0.19.0 (commit
  `00a71f6`, imported unchanged in `59b5d81`). Every FRED change is
  measured against that import. `tests/jsontestsuite.rs` runs the JSON
  conformance suite.
- `fred-rs/python/`: the native decoder and encoder of `fred-py` (package
  `fred-format-native`, PyO3, built by maturin). `loads` raises for any
  document it does not handle, and `fred-py` decodes it in pure Python;
  `dumps` handles every value and option itself.
- `fred-ref/`: the reference implementation (pure Python, Lark; package
  `fred-ref`, import `fred_ref`). Precision and documented behavior over
  speed; every behavior with more than one reasonable answer is an option
  of `fred_ref.Config`. Other implementations are checked against it; it
  is not for daily use (ADR 0012). `src/fred_ref/grammar.lark` is a copy
  of `spec/grammar.lark`, checked by a test. `src/fred_ref/lint.py` is the
  linter (`fred-ref lint FILE`); `src/fred_ref/checks.py` holds the value
  rules (date ranges, base64) shared by the decoder and the linter.
- `fred-py/`: the everyday Python implementation (package `fred-format`,
  import `fred`), a port of CPython's pure Python `json` module with the
  same API and no dependencies. `src/fred/checks.py` copies the value
  rules of `fred-ref`.
- `fred-js/`: the everyday JavaScript implementation, in TypeScript
  (package `fred-format`), a fork of json5 2.2.3 imported unchanged in
  `ab9e985` (ADR 0013). `src/parse.ts` gives JSON documents to
  `JSON.parse`; `parseFred` is the FRED parser alone.
- `fred-java/`: the everyday Java implementation (package `fred-format`),
  a data format module of Jackson 3 (ADR 0015). The parsers are a fork of
  those of jackson-core 3.3.1, imported unchanged in `8965380`; `FredParser`
  holds what is not JSON, shared by the byte and the char parser. The
  generators extend those of jackson-core, and `FredMapper` reads and writes
  tags as native type ids.
- `fred-c/`: the everyday C implementation, a fork of yyjson 0.13.0 imported
  unchanged in `bd837bd` and renamed in `00ca1e8` (ADR 0017), so the FRED work
  is the diff after that. `src/fred.h` and `src/fred.c` are the whole library.
  `test/util/fred_roundtrip.h` holds the checks that the suites and the fuzzer
  (`fuzz/fuzzer.c`) share; `bench/bench.c` compares it with yyjson.
- `fred-go/`: the everyday Go implementation (module
  `github.com/fred-format/fred/fred-go`), a fork of `encoding/json/v2`
  (package `fred`) and of `encoding/json/jsontext` (package `fredtext`) of
  Go 1.27.5, imported unchanged in `caf6c1d` (ADR 0016). What is not JSON
  is in the files `*_fred.go` and `internal/jsonwire/fred.go`.
  `internal/fredtest/` holds the differential test.
- `fred-hs/`: the everyday Haskell implementation (package `fred-format`,
  module `Data.Fred`), a fork of aeson 2.3.3.0 imported unchanged in
  `01f307c` and renamed in `52beea7` (ADR 0018), so the FRED work is the diff
  after that. The grammar is in `src/Data/Fred/Decoding/Lexer.hs` and
  `Literals.hs`, the values that JSON lacks in `Types/Scalar.hs`.
  `bench/` is a project of its own, since it needs aeson.
- `fred-<lang>/`: the pattern for every implementation (ADR 0012): based
  on the usual JSON library of the language, published as `fred-format`.
- `spec/`: the language definition. `fred.md` is the specification,
  modeled on RFC 8259; `grammar.lark` is the executable grammar (LALR,
  Lark 1.x); `test_grammar.py` tests it. A change to the language
  updates both, and the ADR that decides it.
- `test-suite/json/`: vendored JSON conformance suites (JSONTestSuite and
  the simd-json pass/fail/crash cases). See its README. `valid-fred.txt`
  lists the JSON-invalid cases that FRED accepts, with the feature.
- `test-suite/fred/`: FRED cases shared by every implementation.
  `valid/<feature>-<case>.fred` with the expected `.json`, and
  `invalid/<feature>-<case>.fred`. The prefix is the feature name used in
  `valid-fred.txt`. A case that needs several features takes the prefix
  of the one implemented last, in the Rust order: comments, commas,
  identifiers, floats, numbers, dates, bytes, raw, tags, append. So an implementation can run every case whose prefix it
  supports.
- `dev/`: issues, ADRs, RFCs and notes. `dev/notes/2026-12-16-release.md`
  says how to release.
- `.github/workflows/`: CI and the release builds. The workflows in
  `fred-rs/.github/` came with simd-json and do not run.
- `archived/` (git-ignored): the old FRED code, a dead project kept only
  as inspiration and removed piece by piece.

## Rules

Conventions no linter or test checks.

- Code and documents write invisible and bidirectional characters as
  escapes (`\u202e`, `U+202E`), never raw; only the data files under
  `test-suite/` hold them raw. Write them through a script that builds
  the escape (`chr(92) + "u..."`): the editing tools turn a typed
  `\uXXXX` into the raw character. `fred-ref/tests/test_lint.py` checks
  the sources.
- Every wrong result found while developing an implementation (a bug, a
  regression, a disagreement with `fred-ref`) becomes a case in
  `test-suite/fred/`, even when the fix is already in: an input that
  breaks one implementation often breaks the others. The case starts
  with a comment that records it: `// Regression (<implementation>,
  <date>): <what went wrong>`. A bug that no document can show (the
  encoder, an API option) gets a regression test in the implementation,
  with the same comment.

## Standing orders

Maintenance an agent may do without an approved issue, such as updating
dependencies or fixing lint warnings.
