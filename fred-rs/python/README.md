# fred-format-native

The native accelerator of `fred-format`, a PyO3 binding of
`fred-rs`. Not meant to be used directly: install it with
`pip install fred-format[native]`, and `fred.loads` and `fred.dumps` use it.

`_fred_native.loads` decodes a `str`, `bytes` or `bytearray` and raises
`ValueError` for every document it does not handle: invalid ones, but also
valid ones with floats out of range, lone surrogates or nesting deeper
than 1024. The caller then decodes the
document in pure Python, which gives the value or the error with its
position. So the rule for changes there is: when in doubt about a value,
raise.

`_fred_native.dumps` has no such way out, because the user's `default`
function must run once: it handles every value and option, and calls the
functions of `fred.encoder` for the rare ones.

## License

Apache-2.0 or MIT, at your option (`LICENSE-APACHE.txt`,
`LICENSE-MIT.txt`). The binary wheels also hold the code listed in
`LICENSES-THIRD-PARTY.txt`.
