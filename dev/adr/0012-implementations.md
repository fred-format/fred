---
type: adr
status: accepted
tags: [process, implementations, packaging]
relatedTo: [0001-design-principles]
created: 2026-12-12
decided: 2026-12-12
deciders: [fabio, claude]
---

# Implementations: one reference, one everyday package per language

## Context

The monorepo had two implementations: `python/`, the reference
implementation on Lark, and `rust/`, the fast parser. The Python one was
also the only way to use FRED from Python, but it is slow (about 0.4 MB/s)
and depends on Lark: it is built to define the language, not for daily
use. More languages will follow (JavaScript, Go, Java and others), and
each needs a directory and a package name.

The name `fred` is taken on PyPI (a client for the St. Louis Federal
Reserve FRED API, last release in 2015) and on npm. On 2026-12-12,
`fred-format` was free on PyPI, npm, crates.io, Hackage, RubyGems, NuGet,
Hex, pub.dev, Packagist, CRAN, LuaRocks, opam, the Julia General registry
and Maven Central, and the GitHub organization `fred-format` belongs to
the project. Go and Swift have no central registry: a module is its
repository path.

## Decision

- `fred-ref/` is the reference implementation, published as `fred-ref`
  and imported as `fred_ref`. It defines the expected behavior that other
  implementations are compared with; it is not meant for daily use. Its
  linter runs as `fred-ref lint`.
- Each language has an everyday implementation in `fred-<lang>/`:
  `fred-py/`, `fred-rs/`, and later `fred-js/`, `fred-go/`, `fred-java/`.
  It is based on the standard or most common JSON library of its
  language, so its API is the one users already know.
- Every everyday package is published as `fred-format` where the registry
  allows it (the import or module name is the language's choice: `fred`
  in Python, `fred_format` in Rust, where the crate `fred` is a Redis
  client). Go modules live under `github.com/fred-format/`.
- `fred-py/` is a port of CPython's pure Python `json` module (recursive
  descent decoder, scanner and encoder), with no dependencies. Its import
  name is `fred` and its API mirrors `json`. Where `json` has a behavior
  (a number too large for a float becomes `inf`, a repeated key keeps the
  last value, lone surrogates are kept), `fred-py` keeps it; for the
  values JSON lacks, it follows the default configuration of `fred-ref`
  (lossy conversions are errors).
- `rust/` became `fred-rs/`. The nightly benchmark still measures older
  commits from `rust/`.
- A native accelerator for Python is a PyO3 binding of `fred-rs`: a
  separate crate in a Cargo workspace rooted at `fred-rs/` (for example
  `fred-rs/python/`, built with maturin), not a new top-level folder. It
  is optional, installed by `pip install fred-format[native]`. `fred-py`
  uses it when it is installed and falls back to pure Python otherwise,
  as `json` does with `_json`, so there is one public API, in `fred-py`.
  The binding must pass the `fred-py` test suite unchanged.

Both Python packages can be installed together, so `fred-py` tests itself
against `fred-ref` on generated documents.

## Consequences

- Every implementation runs the shared suites in `test-suite/` and, where
  it can, compares its output with `fred-ref`.
- An implementation derived from a JSON library keeps that library's
  license notice (`fred-py/LICENSE-PSF.txt`).
- The repository is under Apache-2.0 or MIT, at the user's option
  (decided on 2026-12-16), as simd-json and most Rust crates are.
  `fred-js` is under MIT alone, as json5.
- The binding starts after the Rust parser has tags and dates: the
  conversion from the tape to Python values changes with every new node
  type.

## Results: the native accelerator (2026-12-16)

`fred-rs/python/` is the crate and Python package `fred-format-native`,
imported as `_fred_native`.

- `loads` of the binding returns the value or raises `ValueError`, without
  saying why. `fred-py` then decodes the document in pure Python, which
  gives the error with its position, or the value the binding does not
  handle: floats that overflow, lone surrogates, nesting deeper than 1024
  (and integers beyond 64 bits, until ADR 0014). Such a document, valid or not, pays for both.
- Hooks and subclasses of `FredDecoder` use pure Python.
- Two Cargo features of `fred-rs` exist for the binding, as the tape had
  lost what it needs to agree with pure Python: `exact-time` (more digits
  than nanoseconds are an error) and `keep-overridden` (members that an
  append overrides stay on the tape).
- The `fred-py` suite passes unchanged with and without the binding, and
  60,000 generated documents gave no different value.

Speed on the JSON corpus (17 files, geometric mean, CPython 3.13): 2.4
times the `json` module with its C accelerator, 0.7 times `orjson` and 32
times pure `fred-py`. A 17-byte document takes 1.1 us (`json`: 1.5 us,
`orjson`: 0.4 us).

The encoder has no fallback: encoding again in pure Python would call the
user's `default` function twice. So it implements every option of
`FredEncoder`, and calls the functions of `fred.encoder` for what is rare
(`Decimal`, offsets other than UTC, lone surrogates). It does not depend on
`fred-rs`, except for base64. The limit of 1024 nested levels is the one
difference from pure Python: the encoder is recursive and must not
overflow the stack. 60,000 generated pairs of value and options gave the
same text or the same error.

Speed of `dumps` on the same corpus: 2.8 times the `json` module with its
C accelerator, 0.27 times `orjson` (both writing UTF-8) and 30 times pure
`fred-py`.
