"""FRED (Flexible REpresentation of Data) for Python.

The API is the one of the standard `json` module: `loads`, `load`,
`dumps`, `dump`, `FredDecoder`, `FredEncoder` and `FredDecodeError` (a
`json.JSONDecodeError`). FRED values with no built-in Python type are
`datetime` values, `bytes` and `Tag`.

A port of CPython's pure Python `json` (a recursive descent parser), with
no dependencies. `fred-ref` is the reference implementation it is tested
against.
"""

from .decoder import FredDecoder
from .encoder import FredEncoder, is_name
from .types import FredDecodeError, Tag

__version__ = "0.1.0"
__all__ = [
    "FredDecodeError", "FredDecoder", "FredEncoder", "Tag",
    "dump", "dumps", "is_name", "load", "loads",
]

_default_encoder = FredEncoder()
_default_decoder = FredDecoder()


def dumps(obj, *, skipkeys=False, ensure_ascii=True, check_circular=True,
          allow_nan=True, cls=None, indent=None, separators=None,
          default=None, sort_keys=False, bare_keys=False, commas=True, **kw):
    """Serialize `obj` to a FRED `str`. The options are those of
    `json.dumps`, plus `bare_keys` and `commas` (see `FredEncoder`)."""
    if (not skipkeys and ensure_ascii and check_circular and allow_nan
            and cls is None and indent is None and separators is None
            and default is None and not sort_keys and not bare_keys and commas and not kw):
        return _default_encoder.encode(obj)
    if cls is None:
        cls = FredEncoder
    return cls(
        skipkeys=skipkeys, ensure_ascii=ensure_ascii, check_circular=check_circular,
        allow_nan=allow_nan, indent=indent, separators=separators, default=default,
        sort_keys=sort_keys, bare_keys=bare_keys, commas=commas, **kw,
    ).encode(obj)


def dump(obj, fp, **kw):
    """Serialize `obj` as FRED to `fp`, a text file; options as `dumps`."""
    cls = kw.pop("cls", None) or FredEncoder
    encoder = cls(**kw)
    if isinstance(encoder, FredEncoder) and encoder.is_native():
        fp.write(encoder.encode(obj))
        return
    for chunk in encoder.iterencode(obj):
        fp.write(chunk)


def loads(s, *, cls=None, object_hook=None, parse_float=None, parse_int=None,
          parse_constant=None, object_pairs_hook=None, tag_hook=None, **kw):
    """Deserialize `s` (a `str`, or `bytes` in UTF-8) holding a FRED
    document. The hooks are those of `json.loads`, plus `tag_hook` (see
    `FredDecoder`)."""
    if (cls is None and object_hook is None and parse_float is None and parse_int is None
            and parse_constant is None and object_pairs_hook is None and tag_hook is None
            and not kw):
        return _default_decoder.decode(s)
    if cls is None:
        cls = FredDecoder
    return cls(
        object_hook=object_hook, parse_float=parse_float, parse_int=parse_int,
        parse_constant=parse_constant, object_pairs_hook=object_pairs_hook,
        tag_hook=tag_hook, **kw,
    ).decode(s)


def load(fp, **kw):
    """Deserialize `fp`, a text or binary file holding a FRED document."""
    return loads(fp.read(), **kw)
