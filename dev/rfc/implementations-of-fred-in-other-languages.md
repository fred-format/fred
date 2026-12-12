---
type: rfc
status: draft
tags: [implementations, process, packaging]
relatedTo: [0012-implementations]
created: 2026-12-12
creator: claude
---

# Implementations of FRED in other languages

## Problem

ADR 0012 fixes the layout (`fred-<lang>/`), the package name
(`fred-format`) and the rule that each everyday implementation starts from
the usual JSON library of its language. It does not say which languages get
one, which library each starts from, or how a language gets more than one
implementation. This RFC proposes that plan.

## Selection

A language gets an implementation if it ranks at or above Haskell in the
TIOBE index (December 2026) or in the RedMonk ranking (January 2026, built
from GitHub and Stack Overflow data). Neither index alone fits a
data-interchange format: TIOBE puts TypeScript at 42 and Ruby at 33, and
RedMonk counts CSS. Languages that do not exchange data files (Scratch,
Visual Basic, SQL, Assembly, MATLAB, SAS, COBOL, ABAP, Ladder Logic) are
left out, and so are Fortran and Delphi. Objective-C is served by the Swift
implementation, Scala and Clojure by the Java one.

Two languages below the cutoff are added by choice: Erlang/Elixir (one
implementation serves the whole BEAM) and Zig.

There is no fixed order. An implementation starts when someone takes it,
but see the risk below about the language still changing.

| Language | TIOBE | RedMonk | Folder | Base library | License |
|---|---|---|---|---|---|
| Python | 1 | 2 | `fred-py/` | CPython `json` (done) | PSF |
| C | 2 | 10 | `fred-c/` | yyjson | MIT |
| Java | 3 | 3 | `fred-java/` | jackson-core, as a dataformat module | Apache-2.0 |
| C++ | 4 | 7 | `fred-cpp/` | nlohmann/json | MIT |
| C# | 5 | 4 | `fred-cs/` | System.Text.Json | MIT |
| JavaScript/TypeScript | 6 / 42 | 1 / 6 | `fred-js/` | json5 | MIT |
| R | 7 | 13 | `fred-r/` | jsonlite (with its yajl) | MIT, yajl ISC |
| Rust | 9 | 20 | `fred-rs/` | simd-json (in progress), serde_json | Apache-2.0/MIT |
| PHP | 10 | 4 | `fred-php/` | seld/jsonlint (pure PHP) | MIT |
| Go | 13 | 12 | `fred-go/` | encoding/json/v2 (go-json-experiment/json) | BSD-3 |
| Perl | 15 | - | `fred-perl/` | JSON::PP | Artistic/GPL |
| Swift | 16 | 11 | `fred-swift/` | swift-foundation `JSONDecoder`/`JSONEncoder` | Apache-2.0 |
| Dart | 18 | 18 | `fred-dart/` | `dart:convert` | BSD-3 |
| Lua | 23 | - | `fred-lua/` | dkjson (pure Lua) | MIT |
| Julia | 26 | - | `fred-julia/` | JSON.jl | MIT |
| Ruby | 33 | 9 | `fred-rb/` | `json` gem | Ruby/BSD-2 |
| Kotlin | 35 | 14 | `fred-kotlin/` | kotlinx.serialization-json | Apache-2.0 |
| OCaml | 40 | - | `fred-ocaml/` | yojson | BSD-3 |
| Haskell | 41 | - | `fred-hs/` | aeson | BSD-3 |
| Erlang/Elixir | 51-100 | - | `fred-beam/` | OTP 27 `json` module, Elixir 1.18 `JSON` | Apache-2.0 |
| Zig | 51-100 | 82 | `fred-zig/` | `std.json` | MIT |

The base library of each row is a proposal. The ADR that starts an
implementation confirms it after reading the library's code.

## Rules for every implementation

- **Fork, then change.** The first commit imports the base library
  unchanged, with its license notice, as `fred-rs/` did with simd-json
  (`59b5d81`). Every FRED change is a diff against that import, and its
  speed on JSON input is measured against it.
- **License.** A fork keeps the license of its base library (the License
  column above). Work written from scratch, such as `fred-ref`, `spec/`,
  `test-suite/fred/`, the conformance runner and the accelerator bindings,
  is MIT.
- **Keep the base library's design.** The API, the architecture of the
  parser and the error model stay those of the base library, so its users
  find what they know. Where the library has a behavior for JSON, the fork
  keeps it; for values JSON lacks, it follows the default `fred_ref.Config`
  (ADR 0012, as in `fred-py`).
- **Serialization frameworks get a format backend.** Where the usual JSON
  library is the JSON backend of a framework (serde, Jackson,
  kotlinx.serialization, Swift `Codable`), the fork is a FRED backend of
  that framework: `serde_json` becomes a serde format, jackson-core becomes
  a Jackson dataformat module. Scala and Clojure use the Jackson module
  through their own Jackson wrappers.
- **Native accelerator, optional.** When the base library is pure (PHP,
  Perl, Lua, JavaScript on Node, Erlang, Python), a binding of `fred-rs` may speed
  it up, as `_json` does for `json`: PyO3 (ADR 0012), `ext-php-rs`, napi-rs,
  Rustler for the BEAM (on a dirty scheduler), and the C ABI of `fred-rs` (cbindgen) for Perl XS and Lua. The pure
  package stays the public API, works without the binding, and the binding
  must pass the pure package's tests unchanged. When the base library is
  already native (Ruby `json` gem, jsonlite on yajl), the fork stays native
  and gets no accelerator.
- **Same tests.** Every implementation runs `test-suite/json/` and
  `test-suite/fred/` (only the feature prefixes it supports) and compares
  its output with `fred-ref` (see "Conformance runner").

## Package names

This changes ADR 0012, which publishes every everyday package as
`fred-format`. The preferred name is `fred`; where it is taken, the package
is `fred-format`, or the nearest spelling the registry allows. Checked on
2026-12-12:

| Registry | `fred` | Name used |
|---|---|---|
| PyPI | taken (FRED economic data client) | `fred-format` |
| npm | taken | `fred-format` |
| crates.io | taken (Redis client) | `fred-format`, `fred-serde` |
| RubyGems | taken (FRED economic data client) | `fred-format` |
| Hex | taken (FRED economic data client) | `fred_format` (no hyphens on Hex) |
| NuGet | taken | `fred-format` |
| CRAN | taken (FRED economic data client) | `fred.format` (CRAN allows only letters, digits and dots) |
| opam | taken | `fred-format` |
| pub.dev | free | `fred` |
| Hackage | free | `fred` |
| Julia General | free | `FRED` |
| CPAN | free | `FRED` |
| LuaRocks | free | `fred` |
| Packagist | vendor-scoped | `fred-format/fred` |
| Maven Central | group-scoped | `io.github.fred-format:fred` |
| Go, Zig (by URL) | organization-scoped | `github.com/fred-format/fred-<lang>` |

The import or module name is `fred` wherever the language allows it, even
when the package is `fred-format` (as in `fred-py`). A free name is
registered when its implementation starts, not before.

## More than one implementation per language

- **Rust:** `fred-rs` (simd-json, speed, tape and borrowed values) and a
  serde format forked from `serde_json` (typed (de)serialization, streaming
  writer), published as `fred-serde`. They are crates of one Cargo workspace rooted at `fred-rs/`, as
  ADR 0012 plans for the Python binding. The serde crate does not depend on
  the simd-json crate: `serde_json` keeps its own parser.
- **Python:** `fred-py` and its PyO3 accelerator (ADR 0012).
- **JavaScript:** `fred-js` and an optional napi-rs accelerator for Node.
- **BEAM:** the decoder and encoder are a fork of the Erlang `json` module
  of OTP 27. Elixir gets a thin module forked from Elixir's `JSON`, which
  already wraps the Erlang one and adds the `JSON.Encoder` protocol. Both
  ship in one Hex package.
- **JVM:** one Jackson module for Java, Scala and Clojure, and a separate
  kotlinx.serialization format for Kotlin, which is multiplatform and does
  not run on Jackson outside the JVM.

## PHP

PHP's `json_decode` and `json_encode` are C code inside php-src, and no
pure PHP JSON library is in wide use. `fred-php` forks seld/jsonlint
(MIT), the pure PHP parser Composer uses to report errors in
`composer.json`. It is maintained, and its parser is an LALR table
generated by Jison (a port of zaach/jsonlint) with a hand-written lexer,
the same kind of parser as `spec/grammar.lark`. It already has an
`ALLOW_COMMENTS` flag.

- jsonlint has its own API (`JsonParser::parse($json, $flags)`).
  `fred-php` keeps it and adds `fred_decode()` and `fred_encode()`, with
  the arguments and flags of `json_decode()` and `json_encode()`, which is
  the API PHP users know.
- jsonlint has no encoder. The encoder is written from scratch (MIT) after
  `json_encode`.
- Jison is unmaintained. The parse table is regenerated from
  `spec/grammar.lark` with Lark's LALR analyzer by a script in
  `fred-php/`, so the grammar has one source.

## R

`fred-r` forks jsonlite (MIT), the usual JSON package of R. It parses with
a copy of yajl (ISC) modified by its author: `yajl_lex.c` (about 760 lines)
and `yajl_parser.c` (about 500) change for FRED, and `src/parse.c`, which
turns yajl's tree into R values, gets the new node types. The R code keeps
`fromJSON()` and `toJSON()` with their simplification rules. The encoder
is R code plus a few C helpers (`collapse_*.c`, `escape_chars.c`).

yyjsonr (MIT) is faster and is built on yyjson, the base of `fred-c`, but
its API (`read_json_str`, `write_json_str`) is not the one R users know.

## JavaScript and TypeScript

`JSON.parse` is built into the engines, so there is no JavaScript JSON
library to fork. `fred-js` forks json5 2.2.3 instead:

- Its API is the one of `JSON`: `parse(text, reviver)` and
  `stringify(value, replacer, space)`.
- Its grammar is close to FRED: comments, unquoted keys, trailing commas,
  hexadecimal numbers, `Infinity` and `NaN` (ADRs 0002, 0003, 0004, 0008,
  0011).
- Its parser is a pushdown automaton with an explicit stack, not
  recursion, so deep nesting does not overflow the call stack.

json5 is written in JavaScript with hand-written `.d.ts` files. After the
unchanged import, the fork is converted to TypeScript in strict mode, before
any FRED change, so the FRED diff is read in TypeScript. The package ships
compiled JavaScript and its types, and runs on Node, Deno, Bun and
browsers.

json5 is slow: it calls one function per character and allocates one object
per token. The fork keeps the state machine and replaces the lexer with a
loop over `charCodeAt` that allocates no tokens, measured before and after.

## Conformance runner

Comparing with `fred-ref` today works only from Python (`fred-py` runs
hypothesis against it). For the other languages, each implementation builds
a small command, `fred-<lang>-conform`, that reads a FRED document from
stdin and writes the decoded value as canonical JSON (the same encoding of
tags, dates and bytes that the `.json` files of `test-suite/fred/` use), or
exits with an error. One runner in the repository feeds it the shared
suites and documents generated from `fred-ref`, and compares the output.
A new implementation only writes the command.

## Risks

- **The language still changes.** Tags, dates, bytes and raw strings are
  not in `fred-rs` yet. An implementation started now gets reworked with
  each change. Starting most of them after the grammar is frozen (a 1.0 of
  `spec/fred.md`) costs less.
- **Big bases.** System.Text.Json lives inside dotnet/runtime and
  swift-foundation inside its own large repository; extracting the JSON
  part may cost more than the FRED changes. jackson-core is large too, but
  the dataformat module is the extension point Jackson provides for this.
- **Maintenance.** Twenty-two languages and about thirty packages is a
  lot for a small team. Each fork drifts from its base library; the plan
  does not track upstream fixes after the import.
- **Mixed licenses.** The forks carry MIT, Apache-2.0, BSD, PSF and
  Artistic licenses, so each folder needs its own `LICENSE`, and the
  repository root needs one (MIT) for the shared parts.
