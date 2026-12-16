# fred-format-native

The native decoder of [`fred-format`](../../fred-py), a PyO3 binding of
`fred-rs`. Not meant to be used directly: install it with
`pip install fred-format[native]`, and `fred.loads` uses it.

It has one function, `_fred_native.loads`, which decodes a `str`, `bytes`
or `bytearray` and raises `ValueError` for every document it does not
handle: invalid ones, but also valid ones with integers beyond 64 bits,
floats out of range, lone surrogates or nesting deeper than 1024. The
caller then decodes the document in pure Python, which gives the value or
the error with its position. So the rule for changes here is: when in
doubt about a value, raise.
