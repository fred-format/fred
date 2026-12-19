# FRED

FRED (Flexible REpresentation of Data) is a data-interchange format: a
strict superset of JSON that is easier for people to read and edit, with
more types, tags and append-only streams. Every JSON document is a FRED
document with the same value.

```fred
// a service configuration
{
  name: "api"
  level: .Warn                      // nullary tag, an enum value
  started: 2026-12-11T03:00:00Z     // date-time with offset
  timeout: inf
  key: #"c2VjcmV0"                  // base64 bytes
  replicas: [
    host (zone="sa-east-1a") "10.0.0.1"
    host (zone="sa-east-1b") "10.0.0.2",
  ]
}
* level: .Debug                     // append: replaces `level`
```

What FRED adds to JSON, each with its decision record in `dev/adr/`:

| feature | example | ADR |
|---|---|---|
| line comments | `// note` | 0002 |
| unquoted keys | `{name: "x"}` | 0003 |
| optional commas | `[1 2, 3,]` | 0004 |
| tags with metadata | `Some 3`, `div (class="x") [...]`, `.None` | 0005 |
| append-only streams | `[] * 1 * 2`, `{} * a: 1` | 0006 |
| dates, times, bytes | `1989-10-14`, `14:35:54`, `#"aGk="` | 0007 |
| `inf`, `-inf`, `nan` | `[inf -inf nan]` | 0008 |
| raw strings, multiline | `` `\d+` ``, ```` ```...``` ```` | 0009 |
| standard tags | `@ref "/a"`, `.@unset` | 0010 |
| digit separators, integer bases | `1_000`, `0xFF`, `0o755`, `0b1010` | 0011 |

ADR 0001 states the design principles: a LALR grammar, leniency, and no
cost for plain JSON in a fast parser (at most 2% on the benchmark corpus).

## Repository

- `spec/`: the language definition. `fred.md` is the specification,
  modeled on RFC 8259 (JSON); `grammar.lark` is the executable grammar
  (Lark, LALR), checked by `test_grammar.py`.
- `fred-ref/`: the reference implementation, pure Python on Lark. Precision
  and documented behavior over speed; the other implementations are
  checked against it. Includes a linter (`fred-ref lint`).
- `fred-py/`: FRED for everyday Python (`pip install fred-format`,
  `import fred`), a port of the standard `json` module with the same API.
- `fred-js/`: FRED for JavaScript and TypeScript, a fork of json5 with the
  API of `JSON`.
- `fred-java/`: FRED for Java, a data format module of Jackson 3.
- `fred-c/`: FRED for C, a fork of yyjson: one header and one source file.
- `fred-go/`: FRED for Go, a fork of `encoding/json/v2` with the same API.
- `fred-hs/`: FRED for Haskell, a fork of aeson with the same API.
- `fred-rs/`: the fast parser, a fork of simd-json that adds one feature at a
  time and measures the cost of each (`fred-rs/bench/`).
- `test-suite/`: the suites every implementation runs. `json/` holds the
  vendored JSON conformance suites; `fred/` holds FRED cases, valid ones
  with their expected value as JSON.
- `dev/`: ADRs, issues, RFCs and notes.

How to run each project is in `AGENTS.md`.

## License

Apache-2.0 or MIT, at your option (`LICENSE-APACHE`, `LICENSE-MIT`). Code
that comes from other projects keeps their notices: `fred-py/` derives from
CPython's `json` (PSF-2.0), `fred-js/` from json5 (MIT, the license of the
whole package), `fred-java/` from Jackson (Apache-2.0, the license of the
whole package), `fred-c/` from yyjson (MIT, the license of the whole
library), `fred-go/` from Go's `encoding/json/v2` (BSD-3-Clause, the license
of the whole module), `fred-hs/` from aeson (BSD-3-Clause, the license of
the whole package), `fred-rs/` from simd-json (Apache-2.0 or MIT), and
`test-suite/json/` from JSONTestSuite (MIT) and simd-json.

## Status

The language is being designed; nothing is released. The grammar and every
implementation cover every accepted ADR.
