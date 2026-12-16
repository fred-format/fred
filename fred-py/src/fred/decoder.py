"""FRED to Python, ported from `json/decoder.py`.

A recursive descent parser: `scanner.make_scanner` dispatches on the first
character of a value, and the functions below parse strings, objects,
arrays and the FRED values whose content needs checks.

Derived from CPython's Lib/json/decoder.py, Copyright (c) 2001 Python
Software Foundation, under the PSF License Agreement (see LICENSE-PSF.txt).
Changes: line comments, unquoted keys, optional commas, tags and their
metadata, append streams, raw strings, bytes, dates and times; strings are
always strict; the accelerator is optional and decodes whole documents.
"""

import base64
import datetime as dt
import re
from typing import NoReturn

from . import checks, scanner
from .types import FredDecodeError, Tag

try:
    from _fred_native import loads as native_loads  # fred-format[native]
except ImportError:
    native_loads = None

__all__ = ["FredDecoder", "FredDecodeError"]

FLAGS = re.VERBOSE | re.MULTILINE | re.DOTALL

BOM = "\ufeff"


def _error(msg, doc, pos) -> NoReturn:
    raise FredDecodeError(msg, doc, pos) from None


HEXDIGITS = re.compile(r"[0-9A-Fa-f]{4}", FLAGS)
STRINGCHUNK = re.compile(r'(.*?)(["\\\x00-\x1f])', FLAGS)
BACKSLASH = {
    '"': '"', "\\": "\\", "/": "/",
    "b": "\b", "f": "\f", "n": "\n", "r": "\r", "t": "\t",
}


def _decode_uXXXX(s, pos, _m=HEXDIGITS.match):
    esc = _m(s, pos + 1)
    if esc is not None:
        try:
            return int(esc.group(), 16)
        except ValueError:
            pass
    _error("Invalid \\uXXXX escape", s, pos)


def scanstring(s, end, _b=BACKSLASH, _m=STRINGCHUNK.match):
    """Scan the string `s` for a FRED string. `end` is the index of the
    character after the opening quote. Returns the decoded string and the
    index after the closing quote. As in JSON, raw control characters are
    errors and lone surrogates (`\\ud800`) are kept."""
    chunks = []
    _append = chunks.append
    begin = end - 1
    while 1:
        chunk = _m(s, end)
        if chunk is None:
            _error("Unterminated string starting at", s, begin)
        end = chunk.end()
        content, terminator = chunk.groups()
        if content:
            _append(content)
        if terminator == '"':
            break
        elif terminator != "\\":
            _error(f"Invalid control character {terminator!r} at", s, end)
        try:
            esc = s[end]
        except IndexError:
            _error("Unterminated string starting at", s, begin)
        if esc != "u":
            try:
                char = _b[esc]
            except KeyError:
                _error(f"Invalid \\escape: {esc!r}", s, end)
            end += 1
        else:
            uni = _decode_uXXXX(s, end)
            end += 5
            if 0xD800 <= uni <= 0xDBFF and s[end:end + 2] == "\\u":
                uni2 = _decode_uXXXX(s, end + 1)
                if 0xDC00 <= uni2 <= 0xDFFF:
                    uni = 0x10000 + (((uni - 0xD800) << 10) | (uni2 - 0xDC00))
                    end += 6
            char = chr(uni)
        _append(char)
    return "".join(chunks), end


# ADR 0002: comments are whitespace.
WHITESPACE = re.compile(r"[ \t\n\r]*(?://[^\n]*[ \t\n\r]*)*", FLAGS)


def skip(s, end, _w=WHITESPACE.match, _starts=" \t\n\r/"):
    """The index of the first character after whitespace and comments."""
    if s[end:end + 1] not in _starts:
        return end
    return _w(s, end).end()


def scanraw(s, idx):
    """A raw string (ADR 0009) at `s[idx]`, the opening backtick."""
    m = scanner.RAW_RE.match(s, idx)
    if m is None:
        _error("Unterminated raw string starting at", s, idx)
    try:
        return checks.raw_content(m.group()), m.end()
    except ValueError as e:
        _error(str(e), s, idx)


def scankey(s, end):
    """An object key or a metadata name: a string, a raw string or an
    identifier (ADR 0003). Keywords are valid keys."""
    nextchar = s[end:end + 1]
    if nextchar == '"':
        return scanstring(s, end + 1)
    if nextchar == "`":
        return scanraw(s, end)
    m = scanner.NAME_RE.match(s, end)
    if m is None:
        _error("Expecting property name", s, end)
    return m.group(), m.end()


def scanpairs(s, end, scan_once, memo, close, delimiter,
              _w=WHITESPACE.match, _ws=" \t\n\r/", _name=scanner.NAME_RE.match):
    """The pairs of an object (`}` and `:`) or of tag metadata (`)` and
    `=`), after the opening bracket. Commas are optional (ADR 0004): at
    most one between pairs, and a trailing one is allowed.

    As in `json`, whitespace is skipped inline, and the regular expression
    runs only when a blank or a comment can start at the position."""
    pairs = []
    pairs_append = pairs.append
    memo_get = memo.setdefault
    nextchar = s[end:end + 1]
    if nextchar in _ws:
        end = _w(s, end).end()
        nextchar = s[end:end + 1]
    if nextchar == close:
        return pairs, end + 1
    while True:
        if nextchar == '"':
            key, end = scanstring(s, end + 1)
        elif nextchar == "`":
            key, end = scanraw(s, end)
        else:
            m = _name(s, end)
            if m is None:
                _error("Expecting property name", s, end)
            key, end = m.group(), m.end()
        key = memo_get(key, key)
        if s[end:end + 1] != delimiter:
            end = _w(s, end).end()
            if s[end:end + 1] != delimiter:
                _error(f"Expecting {delimiter!r} delimiter", s, end)
        end += 1
        nextchar = s[end:end + 1]
        if nextchar in _ws:
            end = end + 1 if nextchar != "/" and s[end + 1:end + 2] not in _ws else _w(s, end).end()
        try:
            value, end = scan_once(s, end)
        except StopIteration as err:
            _error("Expecting value", s, err.value)
        pairs_append((key, value))
        nextchar = s[end:end + 1]
        if nextchar in _ws:
            end = end + 1 if nextchar != "/" and s[end + 1:end + 2] not in _ws else _w(s, end).end()
            nextchar = s[end:end + 1]
        if nextchar == ",":
            end += 1
            nextchar = s[end:end + 1]
            if nextchar in _ws:
                end = end + 1 if nextchar != "/" and s[end + 1:end + 2] not in _ws else _w(s, end).end()
                nextchar = s[end:end + 1]
        if nextchar == close:
            return pairs, end + 1
        if not nextchar:
            _error(f"Expecting {close!r} delimiter", s, end)


def _make_object(pairs, object_hook, object_pairs_hook):
    if object_pairs_hook is not None:
        return object_pairs_hook(pairs)
    pairs = dict(pairs)
    if object_hook is not None:
        pairs = object_hook(pairs)
    return pairs


def FredObject(s_and_end, scan_once, object_hook, object_pairs_hook, memo=None):
    s, end = s_and_end
    if memo is None:
        memo = {}
    pairs, end = scanpairs(s, end, scan_once, memo, "}", ":")
    if object_pairs_hook is not None:
        return object_pairs_hook(pairs), end
    pairs = dict(pairs)
    if object_hook is not None:
        pairs = object_hook(pairs)
    return pairs, end


def FredArray(s_and_end, scan_once, _w=WHITESPACE.match, _ws=" \t\n\r/"):
    s, end = s_and_end
    values = []
    nextchar = s[end:end + 1]
    if nextchar in _ws:
        end = _w(s, end).end()
        nextchar = s[end:end + 1]
    if nextchar == "]":
        return values, end + 1
    _append = values.append
    while True:
        try:
            value, end = scan_once(s, end)
        except StopIteration as err:
            _error("Expecting value", s, err.value)
        _append(value)
        nextchar = s[end:end + 1]
        if nextchar in _ws:
            end = end + 1 if nextchar != "/" and s[end + 1:end + 2] not in _ws else _w(s, end).end()
            nextchar = s[end:end + 1]
        if nextchar == ",":
            end += 1
            nextchar = s[end:end + 1]
            if nextchar in _ws:
                end = end + 1 if nextchar != "/" and s[end + 1:end + 2] not in _ws else _w(s, end).end()
                nextchar = s[end:end + 1]
        if nextchar == "]":
            return values, end + 1
        if not nextchar:
            _error("Expecting ']' delimiter", s, end)


def parse_bytes(s, idx):
    """`#"..."`: base64, standard alphabet, padding optional (ADR 0007)."""
    m = scanner.BYTES_RE.match(s, idx)
    if m is None:
        raise StopIteration(idx)
    body = checks.WS.sub("", m.group(1))
    if error := checks.bytes_error(body):
        _error(error, s, idx)
    data = body.rstrip("=")
    return base64.b64decode(data + "=" * (-len(data) % 4)), m.end()


# --- dates and times (ADR 0007) ---------------------------------------------
#
# Valid FRED that `datetime` cannot hold (year 0, second 60, more than six
# fraction digits that are not zeros) is an error, as in the reference
# implementation's default configuration.


def parse_date(s, idx, text):
    if error := checks.date_error(text):
        _error(f"invalid date: {error}", s, idx)
    if text.startswith("0000"):
        _error("year 0 is valid FRED but not supported by Python", s, idx)
    return dt.date(int(text[:4]), int(text[5:7]), int(text[8:10]))


def parse_time(s, idx, text):
    if error := checks.time_error(text):
        _error(f"invalid time: {error}", s, idx)
    hour, minute, second, frac = checks.TIME.fullmatch(text).groups()
    frac = frac or ""
    if len(frac) > 6 and frac[6:].strip("0"):
        _error("fractional seconds beyond microseconds", s, idx)
    if second == "60":
        _error("leap second is valid FRED but not supported by Python", s, idx)
    return dt.time(int(hour), int(minute), int(second), int((frac + "000000")[:6]))


def parse_datetime(s, idx, date, time, offset):
    day = parse_date(s, idx, date)
    clock = parse_time(s, idx, time)
    tz = None
    if offset is not None:
        if error := checks.offset_error(offset):
            _error(error, s, idx)
        if offset in "Zz":
            tz = dt.timezone.utc
        else:
            delta = dt.timedelta(hours=int(offset[1:3]), minutes=int(offset[4:6]))
            tz = dt.timezone(-delta if offset[0] == "-" else delta)
    return dt.datetime.combine(day, clock, tzinfo=tz)


def _parse_int(text):
    return int(text, 0)  # 0x, 0o and 0b (ADR 0011)


class FredDecoder:
    """FRED decoder, with the interface of `json.JSONDecoder`.

    Performs the following translations by default:

    | FRED                               | Python                   |
    |------------------------------------|--------------------------|
    | object, array                      | dict, list               |
    | string, raw string                 | str                      |
    | integer (`1_000`, `0xFF`)          | int                      |
    | number with fraction or exponent   | float                    |
    | `inf`, `-inf`, `nan`               | float                    |
    | `true`, `false`, `null`            | True, False, None        |
    | date, local time                   | datetime.date, .time     |
    | local / offset date-time           | naive / aware .datetime  |
    | `#"..."`                           | bytes                    |
    | `name (meta) value`, `.name`       | fred.Tag                 |

    A stream (`[...] * a * b`, `{...} * k: v`) decodes to the array or
    object it builds.
    """

    def __init__(self, *, object_hook=None, parse_float=None, parse_int=None,
                 parse_constant=None, object_pairs_hook=None, tag_hook=None):
        """The hooks are those of `json.JSONDecoder`, with these changes:

        `parse_int` is called with the text of every integer, without
        digit separators (`1000`, `0xff`); by default `int(text, 0)`.
        `parse_float` is called with the text of every other number,
        without digit separators; by default `float`. As in `json`, a
        number too large for a float becomes `inf`.

        `parse_constant` is called with `inf`, `-inf` or `nan`; by default
        `float`. `parse_float=Decimal, parse_constant=Decimal` reads every
        number as a `decimal.Decimal`.

        `object_pairs_hook` also receives the pairs added by an object
        stream (`{...} * k: v`), after the pairs of the object. Tag
        metadata is always a `dict`.

        `tag_hook`, if given, is called with every decoded `Tag`, innermost
        first; its result replaces the tag.
        """
        self.object_hook = object_hook
        self.parse_float = parse_float or float
        self.parse_int = parse_int or _parse_int
        self.parse_constant = parse_constant or float
        self.object_pairs_hook = object_pairs_hook
        self.tag_hook = tag_hook
        self.parse_object = FredObject
        self.parse_array = FredArray
        self.parse_string = scanstring
        self.parse_raw = scanraw
        self.parse_bytes = parse_bytes
        self.parse_meta = lambda s, end, scan_once, memo: scanpairs(s, end, scan_once, memo, ")", "=")
        self.parse_date = parse_date
        self.parse_time = parse_time
        self.parse_datetime = parse_datetime
        self.skip = skip
        self.error = _error
        self.memo = {}
        self.scan_once = scanner.make_scanner(self)
        hooks = (object_hook, parse_float, parse_int, parse_constant, object_pairs_hook, tag_hook)
        plain = type(self) is FredDecoder and all(hook is None for hook in hooks)
        self.native = native_loads if plain else None

    def make_tag(self, name, value, meta):
        tag = Tag(name, value, meta)
        return tag if self.tag_hook is None else self.tag_hook(tag)

    def decode(self, s):
        """Return the Python value of `s`, a FRED document (`str`, or
        `bytes` in UTF-8)."""
        if self.native is not None:
            # It raises for what it does not handle, valid or not: the code
            # below then gives the value, or the error with its position.
            try:
                return self.native(s)
            except ValueError:
                pass
        if isinstance(s, (bytes, bytearray)):
            try:
                s = bytes(s).decode("utf-8")
            except UnicodeDecodeError as e:
                _error(f"Invalid UTF-8 ({e.reason})", "", 0)
        if s.startswith(BOM):
            _error("Unexpected byte order mark", s, 0)
        obj, end = self.raw_decode(s, idx=skip(s, 0))
        end = skip(s, end)
        if end != len(s):
            _error("Extra data", s, end)
        return obj

    def raw_decode(self, s, idx=0):
        """Decode a FRED document, with its appends, from `s` starting at
        `idx`; return the value and the index where the document ended."""
        try:
            return self._document(s, idx)
        except StopIteration as err:
            _error("Expecting value", s, err.value)
        except RecursionError:
            _error("Maximum nesting depth exceeded", s, idx)
        finally:
            self.memo.clear()

    def _document(self, s, idx):
        """ADR 0006: a top-level array takes `* value` appends, a top-level
        object takes `* key: value` appends."""
        nextchar = s[idx:idx + 1]
        if nextchar == "[":
            values, end = FredArray((s, idx + 1), self.scan_once)
            while s[skip(s, end):skip(s, end) + 1] == "*":
                start = skip(s, skip(s, end) + 1)
                try:
                    value, end = self.scan_once(s, start)
                except StopIteration as err:
                    _error("Expecting value", s, err.value)
                values.append(value)
            return values, end
        if nextchar == "{":
            pairs, end = scanpairs(s, idx + 1, self.scan_once, self.memo, "}", ":")
            while s[skip(s, end):skip(s, end) + 1] == "*":
                key, end = scankey(s, skip(s, skip(s, end) + 1))
                end = skip(s, end)
                if s[end:end + 1] != ":":
                    _error("Expecting ':' delimiter", s, end)
                try:
                    value, end = self.scan_once(s, skip(s, end + 1))
                except StopIteration as err:
                    _error("Expecting value", s, err.value)
                pairs.append((key, value))
            return _make_object(pairs, self.object_hook, self.object_pairs_hook), end
        return self.scan_once(s, idx)
