# fred-ref (FRED reference implementation)

Pure Python, built on [Lark](https://github.com/lark-parser/lark) with the
grammar of `spec/grammar.lark`. It favors precision and documented behavior
over speed: it is the implementation the language and the shared test
suite are checked against, and the one other implementations compare
their output with. It is not meant for everyday use; for that, use
`fred-py` (`../fred-py/`).

```python
import fred_ref

fred_ref.loads('{level: .Warn, at: 2026-12-11T03:00:00Z, data: #"aGk="}')
# {'level': Tag(name='Warn', value=None, meta={}),
#  'at': datetime.datetime(2026, 12, 11, 3, 0, tzinfo=datetime.timezone.utc),
#  'data': b'hi'}

fred_ref.dumps({"a": [1, 2]}, config=fred_ref.Config(bare_keys=True, commas=False))
# '{a: [1 2]}'
```

The API mirrors the standard `json` module: `loads`, `load`, `dumps`,
`dump`, `FredDecoder.decode`, `FredEncoder.encode`/`iterencode`/`default`,
and `FredDecodeError` (a `ValueError` with `msg`, `doc`, `pos`, `lineno`,
`colno`).

## Types

| FRED | Python |
|---|---|
| object, array | `dict`, `list` (tuples encode as arrays) |
| string, raw string | `str` |
| integer (`1_000`, `0xFF`, `0o755`, `0b1010`) | `int` |
| number with fraction or exponent | `float`, or `Decimal` with `Config(decimal=True)` |
| `inf`, `-inf`, `nan` | `float` (or `Decimal`) infinities and NaN |
| `true`, `false`, `null` | `True`, `False`, `None` |
| date, local time | `datetime.date`, `datetime.time` |
| local / offset date-time | naive / aware `datetime.datetime` |
| `#"..."` | `bytes` |
| `name (meta) value`, `.name`, `@name value` | `fred.Tag(name, value, meta)`; the name keeps the `@` |

A stream (`[...] * a * b`, `{...} * k: v`) decodes to the list or object it
builds.

## Configuration

`fred.Config` holds every behavior with more than one reasonable answer.
By default a conversion that would lose information is an error. See the
docstrings in `src/fred_ref/config.py` for each option:

- decoding: `decimal`, `float_out_of_range`, `duplicate_keys`,
  `lone_surrogates`, `subsecond`, `leap_second`, `tag_hook`;
- encoding: `indent`, `sort_keys`, `ensure_ascii`, `bare_keys`, `commas`.

For data JSON can hold, the default output of `dumps` equals `json.dumps`.

## Linter

`fred.lint(text)` returns a list of `fred.Diagnostic` for what is valid
FRED but risky or not portable; a document that is not valid FRED gets a
single `syntax-error`. From the shell:

```sh
uv run fred-ref lint config.fred   # or: python -m fred_ref lint config.fred
```

Each line is `path:line:column: code: message`; the exit status is 1 when
there are diagnostics. The rules follow the spec (`spec/fred.md`):

| code | reports | spec |
|---|---|---|
| `bidi-control` | U+202A..U+202E, U+2066..U+2069 anywhere (Trojan Source) | 15 |
| `invisible-char` | controls, U+00AD, U+200B, U+2060..U+2064, U+FEFF in strings or comments | 15 |
| `bom` | a byte order mark at the start | 8.1 |
| `duplicate-key` | a repeated key in an object or in metadata (not across appends) | 4 |
| `lone-surrogate` | `\ud800` escapes without a pair | 8.2 |
| `number-precision` | integers beyond 2^53 - 1, more than 17 significant digits, binary64 overflow or underflow | 6 |
| `date-portability` | year 0000, second 60, more than 9 fraction digits, offset `-00:00` | 10 |
| `bytes-canonical` | base64 without padding or with non-zero unused bits | 11 |
| `append-same-line` | a `*` that does not start its line | 14 |

The linter accepts what the spec accepts, including values this
implementation cannot decode (year 0).

## Development

```sh
uv run pytest
```

`src/fred_ref/grammar.lark` is a copy of `spec/grammar.lark`; a test fails when
they differ.

## License

Apache-2.0 or MIT, at your option (`LICENSE-APACHE`, `LICENSE-MIT`).
