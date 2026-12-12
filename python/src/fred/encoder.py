"""Python to FRED. For data JSON can hold, the default output equals
`json.dumps`, so it is valid JSON too."""

import base64
import datetime as dt
import math
import re
from collections.abc import Iterator
from decimal import Decimal
from json.encoder import encode_basestring, encode_basestring_ascii
from typing import Any

from .config import DEFAULT, Config
from .types import Tag

# ADR 0003: identifiers by exclusion; ADR 0008/0005: keywords are not names.
_NAME = re.compile(
    r"[^\x00-\x20\x7f-\xa0\u1680\u2000-\u200b\u2028\u2029\u202f\u205f\u3000\ufeff{}\[\]:,\"'/()=;*\\0-9+\-.@#$!?&|<>~%^`][^\x00-\x20\x7f-\xa0\u1680\u2000-\u200b\u2028\u2029\u202f\u205f\u3000\ufeff{}\[\]:,\"'/()=;*\\`]*"
)
_KEYWORDS = {"true", "false", "null", "inf", "nan"}


def is_name(s: str) -> bool:
    """Whether `s` can be written as a bare key or a tag name."""
    return _NAME.fullmatch(s) is not None and s not in _KEYWORDS


def is_tag_name(s: str) -> bool:
    """A name, or `@` and an identifier (ADR 0010; keywords allowed)."""
    if s.startswith("@"):
        return _NAME.fullmatch(s[1:]) is not None
    return is_name(s)


class FredEncoder:
    """Encode Python values as FRED, as `json.JSONEncoder` encodes JSON.

    Override `default` to encode other types.
    """

    def __init__(self, config: Config = DEFAULT):
        self.config = config

    def default(self, o: Any) -> Any:
        """Return an encodable value for `o`, or raise TypeError."""
        raise TypeError(f"Object of type {type(o).__name__} is not FRED serializable")

    def encode(self, o: Any) -> str:
        return "".join(self.iterencode(o))

    def iterencode(self, o: Any) -> Iterator[str]:
        indent = self.config.indent
        if isinstance(indent, int):
            indent = " " * indent
        return self._encode(o, indent, 0, set())

    # --- values ---------------------------------------------------------

    def _encode(self, o, indent, level, seen) -> Iterator[str]:
        if o is None:
            yield "null"
        elif o is True:
            yield "true"
        elif o is False:
            yield "false"
        elif isinstance(o, str):
            yield self._string(o)
        elif isinstance(o, int):
            yield int.__repr__(o)
        elif isinstance(o, float):
            yield _float(o)
        elif isinstance(o, Decimal):
            yield _decimal(o)
        elif isinstance(o, (bytes, bytearray)):
            yield '#"' + base64.b64encode(o).decode() + '"'
        elif isinstance(o, dt.datetime):  # before date: datetime is a date
            yield _datetime(o)
        elif isinstance(o, dt.date):
            yield o.isoformat()
        elif isinstance(o, dt.time):
            if o.tzinfo is not None:
                raise ValueError("FRED times have no offset (ADR 0007)")
            yield o.isoformat()
        elif isinstance(o, Tag):
            yield from self._container(o, indent, level, seen, self._tag)
        elif isinstance(o, dict):
            yield from self._container(o, indent, level, seen, self._object)
        elif isinstance(o, (list, tuple)):
            yield from self._container(o, indent, level, seen, self._array)
        else:
            yield from self._container(o, indent, level, seen, self._other)

    def _container(self, o, indent, level, seen, encode):
        if id(o) in seen:
            raise ValueError("Circular reference detected")
        seen.add(id(o))
        yield from encode(o, indent, level, seen)
        seen.discard(id(o))

    def _other(self, o, indent, level, seen):
        yield from self._encode(self.default(o), indent, level, seen)

    def _string(self, s: str) -> str:
        return encode_basestring_ascii(s) if self.config.ensure_ascii else encode_basestring(s)

    def _key(self, key) -> str:
        if not isinstance(key, str):
            raise TypeError(f"keys must be str, not {type(key).__name__}")
        if self.config.bare_keys and is_name(key):
            return key
        return self._string(key)

    def _tag(self, tag: Tag, indent, level, seen):
        if not is_tag_name(tag.name):
            raise ValueError(f"invalid tag name: {tag.name!r}")
        yield tag.name if tag.value is not None else "." + tag.name
        if tag.meta:
            yield " "
            yield from self._items("(", ")", list(tag.meta.items()), indent, level, seen, "=")
        if tag.value is not None:
            yield " "
            yield from self._encode(tag.value, indent, level, seen)

    def _object(self, o: dict, indent, level, seen):
        items = sorted(o.items()) if self.config.sort_keys else list(o.items())
        yield from self._items("{", "}", items, indent, level, seen, ": ")

    def _array(self, o, indent, level, seen):
        yield from self._items("[", "]", list(o), indent, level, seen, None)

    def _items(self, open_, close, items, indent, level, seen, colon):
        """Write an array (colon is None), an object or tag metadata."""
        if not items:
            yield open_ + close
            return
        if indent is None:
            sep, first, last = (", " if self.config.commas else " "), "", ""
        else:
            pad = "\n" + indent * (level + 1)
            sep = ("," if self.config.commas else "") + pad
            first, last = pad, "\n" + indent * level
        yield open_ + first
        for i, item in enumerate(items):
            if i:
                yield sep
            if colon is None:
                yield from self._encode(item, indent, level + 1, seen)
            else:
                key, value = item
                yield self._key(key) + colon
                yield from self._encode(value, indent, level + 1, seen)
        yield last + close


def _float(x: float) -> str:
    if math.isnan(x):
        return "nan"
    if math.isinf(x):
        return "inf" if x > 0 else "-inf"
    return float.__repr__(x)


def _decimal(x: Decimal) -> str:
    if x.is_snan():
        raise ValueError("signaling NaN has no FRED form")
    if x.is_nan():
        return "nan"
    if x.is_infinite():
        return "inf" if x > 0 else "-inf"
    return str(x)  # always a valid JSON number: "1.5", "1E+2", "-0"


def _datetime(x: dt.datetime) -> str:
    text = x.isoformat()
    if x.tzinfo is not None:
        offset = x.utcoffset()
        if offset.seconds % 60 or offset.microseconds:
            raise ValueError("FRED offsets are whole minutes (ADR 0007)")
    return text
