# fred-py (FRED for Python)

The everyday Python implementation of FRED, published as `fred-format`
and imported as `fred`. Pure Python, no dependencies. It is a port of the
standard `json` module (its pure Python recursive descent parser and
encoder), so the API is the same:

```python
import fred

fred.loads('{level: .Warn, at: 2026-12-11T03:00:00Z, data: #"aGk="}')
# {'level': Tag(name='Warn', value=None, meta={}),
#  'at': datetime.datetime(2026, 12, 11, 3, 0, tzinfo=datetime.timezone.utc),
#  'data': b'hi'}

fred.dumps({"a": [1, 2]}, bare_keys=True, commas=False)
# '{a: [1 2]}'
```

`loads`, `load`, `dumps`, `dump`, `FredDecoder` and `FredEncoder` take
the arguments of their `json` counterparts. `FredDecodeError` is a
`json.JSONDecodeError`. For data JSON can hold, `dumps` writes what
`json.dumps` writes.

`pip install fred-format[native]` adds a native decoder and encoder that
`loads`, `dumps` and `dump` use by themselves, about 30 times faster. The
results are the same, with these differences:

- Nesting is limited to 1024 levels in `dumps`, whatever Python's
  recursion limit is. `loads` reads up to 1024 levels natively and leaves
  deeper documents to pure Python.
- `dump` builds the whole text before it writes to the file.

These still run in pure Python: documents with floats out of range or
lone surrogates; `loads` with hooks or a custom decoder; `iterencode`, and encoders that replace it.

## Types

| FRED | Python |
|---|---|
| object, array | `dict`, `list` (tuples encode as arrays) |
| string, raw string | `str` |
| integer (`1_000`, `0xFF`, `0o755`, `0b1010`) | `int` |
| number with fraction or exponent | `float` |
| `inf`, `-inf`, `nan` | `float` |
| `true`, `false`, `null` | `True`, `False`, `None` |
| date, local time | `datetime.date`, `datetime.time` |
| local / offset date-time | naive / aware `datetime.datetime` |
| `#"..."` | `bytes` |
| `name (meta) value`, `.name`, `@name value` | `fred.Tag(name, value, meta)` |

A stream (`[...] * a * b`, `{...} * k: v`) decodes to the array or object
it builds.

## Differences from `json`

- Decoding:
  - `parse_int` gets the integer text without digit separators, in any
    base (`0xff`); the default is `int(text, 0)`.
  - `parse_constant` gets `inf`, `-inf` or `nan` (FRED has no `NaN` or
    `Infinity`). `parse_float=Decimal, parse_constant=Decimal` reads every
    number as a `Decimal`.
  - `tag_hook` is called with each `Tag`, innermost first, and its result
    replaces the tag.
  - There is no `strict`: raw control characters in strings are always
    errors.
- Encoding:
  - `allow_nan` writes `inf`, `-inf` and `nan`.
  - `bare_keys=True` writes identifier keys without quotes.
  - `commas=False` separates items with spaces or new lines.
  - `Decimal`, `bytes`, `datetime` values and `Tag` are encoded.

As in `json`, a number too large for a float decodes to `inf`, a repeated
key keeps the last value, and a lone surrogate (`"\ud800"`) is kept in the
string.

Valid FRED that Python cannot hold is an error: year 0, a leap second
(`23:59:60`), and fractional seconds beyond microseconds. `fred-ref` has
options for these. Nesting is limited by Python's recursion limit, as in
the pure Python `json`.

## Development

```sh
uv run pytest
FRED_REQUIRE_NATIVE=1 uv run --extra native pytest  # with the native decoder
```

The tests run the shared suites (`test-suite/`) and compare the output
with `fred-ref` on generated documents.

## License

Apache-2.0 or MIT, at your option (`LICENSE-APACHE`, `LICENSE-MIT`), except
for what derives from CPython's `Lib/json`: the decoder, scanner and
encoder hold code that is Copyright (c) 2001 Python Software Foundation,
under the PSF License Agreement in `LICENSE-PSF.txt`.
