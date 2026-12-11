# fred (Python reference implementation)

Pure Python, built on [Lark](https://github.com/lark-parser/lark) with the
grammar of `spec/grammar.lark`. It favors precision and documented behavior
over speed: it is the implementation the language and the shared test
suite are checked against.

```python
import fred

fred.loads('{level: .Warn, at: 2026-12-11T03:00:00Z, data: #"aGk="}')
# {'level': Tag(name='Warn', value=None, meta={}),
#  'at': datetime.datetime(2026, 12, 11, 3, 0, tzinfo=datetime.timezone.utc),
#  'data': b'hi'}

fred.dumps({"a": [1, 2]}, config=fred.Config(bare_keys=True, commas=False))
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
| string | `str` |
| integer | `int` |
| number with fraction or exponent | `float`, or `Decimal` with `Config(decimal=True)` |
| `inf`, `-inf`, `nan` | `float` (or `Decimal`) infinities and NaN |
| `true`, `false`, `null` | `True`, `False`, `None` |
| date, local time | `datetime.date`, `datetime.time` |
| local / offset date-time | naive / aware `datetime.datetime` |
| `#"..."` | `bytes` |
| `name (meta) value`, `.name` | `fred.Tag(name, value, meta)` |

A stream (`[...] * a * b`, `{...} * k: v`) decodes to the list or object it
builds.

## Configuration

`fred.Config` holds every behavior with more than one reasonable answer.
By default a conversion that would lose information is an error. See the
docstrings in `src/fred/config.py` for each option:

- decoding: `decimal`, `float_out_of_range`, `duplicate_keys`,
  `lone_surrogates`, `subsecond`, `leap_second`, `tag_hook`;
- encoding: `indent`, `sort_keys`, `ensure_ascii`, `bare_keys`, `commas`.

For data JSON can hold, the default output of `dumps` equals `json.dumps`.

## Development

```sh
uv run pytest
```

`src/fred/grammar.lark` is a copy of `spec/grammar.lark`; a test fails when
they differ.
