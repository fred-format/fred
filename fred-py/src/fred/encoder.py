"""Python to FRED, ported from `json/encoder.py`.

For data JSON can hold, the default output equals `json.dumps`, so it is
valid JSON too.

Derived from CPython's Lib/json/encoder.py, Copyright (c) 2001 Python
Software Foundation, under the PSF License Agreement (see LICENSE-PSF.txt).
Changes: `inf`/`-inf`/`nan`, Decimal, bytes, dates and times, tags,
unquoted keys and commas as options; the accelerator is optional and
encodes whole documents.
"""

import base64
import datetime as dt
import re
from decimal import Decimal

from .scanner import KEYWORDS, NAME_RE
from .types import Tag

try:
    from _fred_native import dumps as native_dumps  # fred-format[native]
except ImportError:
    native_dumps = None

__all__ = ["FredEncoder", "is_name"]

ESCAPE = re.compile(r'[\x00-\x1f\\"\b\f\n\r\t]')
ESCAPE_ASCII = re.compile(r'([\\"]|[^\ -~])')
ESCAPE_DCT = {
    "\\": "\\\\",
    '"': '\\"',
    "\b": "\\b",
    "\f": "\\f",
    "\n": "\\n",
    "\r": "\\r",
    "\t": "\\t",
}
for i in range(0x20):
    ESCAPE_DCT.setdefault(chr(i), f"\\u{i:04x}")
del i

INFINITY = float("inf")


def encode_basestring(s):
    """A FRED (and JSON) string for `s`."""

    def replace(match):
        return ESCAPE_DCT[match.group(0)]

    return '"' + ESCAPE.sub(replace, s) + '"'


def encode_basestring_ascii(s):
    """An ASCII-only FRED (and JSON) string for `s`."""

    def replace(match):
        s = match.group(0)
        try:
            return ESCAPE_DCT[s]
        except KeyError:
            n = ord(s)
            if n < 0x10000:
                return f"\\u{n:04x}"
            n -= 0x10000  # surrogate pair
            s1 = 0xD800 | ((n >> 10) & 0x3FF)
            s2 = 0xDC00 | (n & 0x3FF)
            return f"\\u{s1:04x}\\u{s2:04x}"

    return '"' + ESCAPE_ASCII.sub(replace, s) + '"'


def is_name(s):
    """Whether `s` can be written as an unquoted key or a tag name."""
    return NAME_RE.fullmatch(s) is not None and s not in KEYWORDS


class FredEncoder:
    """FRED encoder, with the interface of `json.JSONEncoder`.

    Supports these objects by default:

    | Python                             | FRED                       |
    |------------------------------------|----------------------------|
    | dict, list, tuple                  | object, array              |
    | str                                | string                     |
    | int, float, Decimal                | number, `inf`, `-inf`, `nan` |
    | True, False, None                  | `true`, `false`, `null`    |
    | bytes, bytearray                   | `#"..."` (base64)          |
    | datetime.date, .time, .datetime    | dates and times            |
    | fred.Tag                           | `name (meta) value`, `.name` |

    Override `default` to encode other types.
    """

    item_separator = ", "
    key_separator = ": "

    def __init__(self, *, skipkeys=False, ensure_ascii=True, check_circular=True,
                 allow_nan=True, sort_keys=False, indent=None, separators=None,
                 default=None, bare_keys=False, commas=True):
        """The options of `json.JSONEncoder`, with these changes:

        `allow_nan` (true by default) writes FRED's `inf`, `-inf` and `nan`;
        when false, they are a ValueError, as in `json`.

        `bare_keys` writes keys that are identifiers without quotes
        (ADR 0003). `commas=False` separates items with a space, or a new
        line with `indent` (ADR 0004); `separators` overrides both.
        """
        self.skipkeys = skipkeys
        self.ensure_ascii = ensure_ascii
        self.check_circular = check_circular
        self.allow_nan = allow_nan
        self.sort_keys = sort_keys
        self.indent = indent
        self.bare_keys = bare_keys
        if separators is not None:
            self.item_separator, self.key_separator = separators
        elif not commas:
            self.item_separator = "" if indent is not None else " "
        elif indent is not None:
            self.item_separator = ","
        if default is not None:
            self.default = default

    def default(self, o):
        """Return an encodable value for `o`, or raise TypeError."""
        raise TypeError(f"Object of type {o.__class__.__name__} is not FRED serializable")

    def is_native(self):
        """Whether `encode` runs in `fred-format[native]`: it does unless a
        subclass replaces `iterencode`, which is always pure Python."""
        return native_dumps is not None and type(self).iterencode is FredEncoder.iterencode

    def encode(self, o):
        """Return the FRED text of `o`."""
        if self.is_native():
            indent = self.indent
            if indent is not None and not isinstance(indent, str):
                indent = " " * indent
            return native_dumps(
                o, self.default, indent, self.item_separator, self.key_separator,
                self.ensure_ascii, self.check_circular, self.allow_nan,
                self.sort_keys, self.skipkeys, self.bare_keys,
            )
        if isinstance(o, str):
            return encode_basestring_ascii(o) if self.ensure_ascii else encode_basestring(o)
        return "".join(self.iterencode(o))

    def iterencode(self, o):
        """Encode `o` and yield each piece of text as it is available."""
        markers = {} if self.check_circular else None
        _encoder = encode_basestring_ascii if self.ensure_ascii else encode_basestring

        def floatstr(o, allow_nan=self.allow_nan, _repr=float.__repr__, _inf=INFINITY, _neginf=-INFINITY):
            if o != o:
                text = "nan"
            elif o == _inf:
                text = "inf"
            elif o == _neginf:
                text = "-inf"
            else:
                return _repr(o)
            if not allow_nan:
                raise ValueError("Out of range float values are not JSON compliant: " + repr(o))
            return text

        def keystr(key):
            if self.bare_keys and is_name(key):
                return key
            return _encoder(key)

        indent = self.indent
        if indent is not None and not isinstance(indent, str):
            indent = " " * indent
        _iterencode = _make_iterencode(
            markers, self.default, _encoder, keystr, indent, floatstr,
            self.key_separator, self.item_separator, self.sort_keys, self.skipkeys,
            self.allow_nan,
        )
        return _iterencode(o, 0)


def _decimalstr(o, allow_nan):
    if o.is_snan():
        raise ValueError("signaling NaN has no FRED form")
    if o.is_nan() or o.is_infinite():
        if not allow_nan:
            raise ValueError("Out of range Decimal values are not JSON compliant: " + repr(o))
        return "nan" if o.is_nan() else ("inf" if o > 0 else "-inf")
    return str(o)  # always a valid JSON number: "1.5", "1E+2", "-0"


def _scalarstr(o, allow_nan):
    """The FRED text of a value that has no items, or None."""
    if isinstance(o, Decimal):
        return _decimalstr(o, allow_nan)
    if isinstance(o, (bytes, bytearray)):
        return '#"' + base64.b64encode(o).decode() + '"'
    if isinstance(o, dt.datetime):  # before date: datetime is a date
        if o.tzinfo is not None:
            offset = o.utcoffset()
            if offset.seconds % 60 or offset.microseconds:
                raise ValueError("FRED offsets are whole minutes (ADR 0007)")
        return o.isoformat()
    if isinstance(o, dt.date):
        return o.isoformat()
    if isinstance(o, dt.time):
        if o.tzinfo is not None:
            raise ValueError("FRED times have no offset (ADR 0007)")
        return o.isoformat()
    return None


def _make_iterencode(markers, _default, _encoder, _keystr, _indent, _floatstr,
                     _key_separator, _item_separator, _sort_keys, _skipkeys, _allow_nan,
                     ## HACK: hand-optimized bytecode; turn globals into locals
                     ValueError=ValueError,
                     dict=dict,
                     float=float,
                     id=id,
                     int=int,
                     isinstance=isinstance,
                     list=list,
                     str=str,
                     tuple=tuple,
                     _intstr=int.__repr__,
                     ):

    def _items(open_, close, items, level, key_separator):
        """An array (`key_separator` is None), an object or tag metadata."""
        if not items:
            yield open_ + close
            return
        buf = open_
        if _indent is not None:
            level += 1
            newline_indent = "\n" + _indent * level
            separator = _item_separator + newline_indent
            buf += newline_indent
        else:
            newline_indent = None
            separator = _item_separator
        first = True
        for item in items:
            if first:
                first = False
            else:
                buf = separator
            if key_separator is None:
                value = item
            else:
                key, value = item
                buf += _keystr(key) + key_separator
            yield buf
            yield from _iterencode(value, level)
        if newline_indent is not None:
            level -= 1
            yield "\n" + _indent * level
        yield close

    def _iterencode_list(lst, level):
        yield from _items("[", "]", lst, level, None)

    def _keys(dct, what, sort):
        if sort:
            items = sorted(dct.items())
        else:
            items = dct.items()
        for key, value in items:
            if isinstance(key, str):
                pass
            # JavaScript is weakly typed for these, so it makes sense to
            # also allow them. Many encoders seem to do something like this.
            elif isinstance(key, float):
                key = _floatstr(key)
            elif key is True:
                key = "true"
            elif key is False:
                key = "false"
            elif key is None:
                key = "null"
            elif isinstance(key, int):
                key = _intstr(key)
            elif _skipkeys:
                continue
            else:
                raise TypeError(f"{what} must be str, int, float, bool or None, not {key.__class__.__name__}")
            yield key, value

    def _iterencode_dict(dct, level):
        yield from _items("{", "}", list(_keys(dct, "keys", _sort_keys)), level, _key_separator)

    def _iterencode_tag(tag, level):
        if not is_name(tag.name):
            raise ValueError(f"invalid tag name: {tag.name!r}")
        yield tag.name if tag.value is not None else "." + tag.name
        if tag.meta:
            yield " "
            yield from _items("(", ")", list(_keys(tag.meta, "metadata names", False)), level, "=")
        if tag.value is not None:
            yield " "
            yield from _iterencode(tag.value, level)

    def _container(o, level, encode):
        if markers is not None:
            markerid = id(o)
            if markerid in markers:
                raise ValueError("Circular reference detected")
            markers[markerid] = o
        yield from encode(o, level)
        if markers is not None:
            del markers[markerid]

    def _iterencode(o, level):
        if isinstance(o, str):
            yield _encoder(o)
        elif o is None:
            yield "null"
        elif o is True:
            yield "true"
        elif o is False:
            yield "false"
        elif isinstance(o, int):
            yield _intstr(o)
        elif isinstance(o, float):
            yield _floatstr(o)
        elif isinstance(o, (list, tuple)):
            yield from _container(o, level, _iterencode_list)
        elif isinstance(o, dict):
            yield from _container(o, level, _iterencode_dict)
        elif isinstance(o, Tag):
            yield from _container(o, level, _iterencode_tag)
        elif (text := _scalarstr(o, _allow_nan)) is not None:
            yield text
        else:
            yield from _container(o, level, lambda o, level: _iterencode(_default(o), level))

    return _iterencode
