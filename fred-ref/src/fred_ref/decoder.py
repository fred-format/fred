"""FRED to Python: Lark parses with the grammar in `grammar.lark` (a copy of
`spec/grammar.lark`), and a transformer built from a `Config` turns the tree
into Python values."""

import base64
import datetime as dt
import json
import math
import re
from decimal import Decimal
from importlib import resources
from typing import Any

from lark import Lark, Token, Transformer_NonRecursive, v_args
from lark.exceptions import UnexpectedCharacters, UnexpectedEOF, UnexpectedInput, VisitError

from . import checks
from .config import DEFAULT, Config
from .types import FredDecodeError, Tag

GRAMMAR = resources.files(__package__).joinpath("grammar.lark").read_text(encoding="utf-8")
PARSER = Lark(GRAMMAR, parser="lalr", propagate_positions=True)

_SURROGATE = re.compile("[\ud800-\udfff]")


class FredDecoder:
    """Decode FRED documents, as `json.JSONDecoder` decodes JSON."""

    def __init__(self, config: Config = DEFAULT):
        self.config = config

    def decode(self, s: str | bytes | bytearray) -> Any:
        if isinstance(s, (bytes, bytearray)):
            try:
                s = bytes(s).decode("utf-8")  # strict: invalid UTF-8 is an error
            except UnicodeDecodeError as e:
                raise FredDecodeError(f"invalid UTF-8 ({e.reason})", "", 0) from None
        if s.startswith("\ufeff"):
            raise FredDecodeError("unexpected byte order mark", s, 0)
        try:
            tree = PARSER.parse(s)
        except UnexpectedEOF as e:
            raise FredDecodeError("unexpected end of input", s, len(s)) from None
        except UnexpectedCharacters as e:
            raise FredDecodeError(f"unexpected character {s[e.pos_in_stream]!r}", s, e.pos_in_stream) from None
        except UnexpectedInput as e:
            token = getattr(e, "token", None)
            pos = getattr(token, "start_pos", None)
            if pos is None:  # the end-of-input token carries no position
                pos = len(s)
            what = f"unexpected {token!r}" if token else "unexpected end of input"
            raise FredDecodeError(what, s, pos) from None
        try:
            return _Builder(self.config, s).transform(tree)
        except VisitError as e:
            if isinstance(e.orig_exc, FredDecodeError):
                raise e.orig_exc from None
            raise


class _Builder(Transformer_NonRecursive):
    """Parse tree to Python values, following a `Config`."""

    def __init__(self, config: Config, doc: str):
        super().__init__()
        self.config = config
        self.doc = doc

    def error(self, msg: str, pos: int):
        raise FredDecodeError(msg, self.doc, pos)

    # --- structure ------------------------------------------------------

    def start(self, items):
        return items[0]

    def list_stream(self, items):
        first, *appended = items
        return first + appended

    def object_stream(self, items):
        first, *appended = items
        for key, value in appended:  # ADR 0006: the last key wins
            first[key] = value
        return first

    @v_args(meta=True)
    def object(self, meta, pairs):
        return self._mapping(meta, pairs)

    @v_args(meta=True)
    def meta(self, meta, attrs):
        return self._mapping(meta, attrs)

    def _mapping(self, meta, pairs):
        out = {}
        for key, value in pairs:
            if key in out and self.config.duplicate_keys == "error":
                self.error(f"duplicate key {key!r}", meta.start_pos)
            out[key] = value
        return out

    def pair(self, items):
        return tuple(items)

    attr = pair

    def array(self, items):
        return list(items)

    def tagged(self, items):
        name, meta, value = items
        return self._tag(Tag(str(name), value, meta or {}))

    def void(self, items):
        name, meta = items
        return self._tag(Tag(str(name)[1:], None, meta or {}))

    def _tag(self, tag):
        hook = self.config.tag_hook
        return hook(tag) if hook else tag

    # --- scalars --------------------------------------------------------

    def name(self, items):
        return str(items[0])

    def string(self, items):
        token = items[0]
        if token.type == "RAW":  # ADR 0009: no escapes, so no surrogates
            try:
                return checks.raw_content(str(token))
            except ValueError as e:
                self.error(str(e), token.start_pos)
        value = json.loads(token)
        if self.config.lone_surrogates == "error" and _SURROGATE.search(value):
            self.error("lone surrogate in string", token.start_pos)
        return value

    def number(self, items):
        token: Token = items[0]
        text = str(token).replace("_", "")  # ADR 0011: separators are syntax
        if text[:2] in ("0x", "0o", "0b"):
            return int(text, 0)
        if not any(c in text for c in ".eE"):
            try:
                return int(text)
            except ValueError as e:  # over sys.get_int_max_str_digits()
                self.error(str(e), token.start_pos)
        if self.config.decimal:
            return Decimal(text)
        value = float(text)
        if self.config.float_out_of_range == "error":
            if math.isinf(value):
                self.error("number too large for a float", token.start_pos)
            if value == 0 and Decimal(text) != 0:
                self.error("number too small for a float", token.start_pos)
        return value

    def true(self, _):
        return True

    def false(self, _):
        return False

    def null(self, _):
        return None

    def inf(self, _):
        return Decimal("Infinity") if self.config.decimal else math.inf

    def neginf(self, _):
        return Decimal("-Infinity") if self.config.decimal else -math.inf

    def nan(self, _):
        return Decimal("NaN") if self.config.decimal else math.nan

    def bytes(self, items):
        token = items[0]
        body = checks.base64_body(str(token))
        if error := checks.bytes_error(body):
            self.error(error, token.start_pos)
        data = body.rstrip("=")
        return base64.b64decode(data + "=" * (-len(data) % 4))

    # --- dates and times (ADR 0007) -------------------------------------

    def date(self, items):
        return self._date(items[0], str(items[0]))

    def time(self, items):
        token = items[0]
        return self._time(token, str(token))

    def datetime(self, items):
        token = items[0]
        date, clock, offset = checks.split_datetime(str(token))
        day = self._date(token, date)
        tz = None
        if offset is not None:
            if error := checks.offset_error(offset):
                self.error(error, token.start_pos)
            if offset in "Zz":
                tz = dt.timezone.utc
            else:
                delta = dt.timedelta(hours=int(offset[1:3]), minutes=int(offset[4:6]))
                tz = dt.timezone(-delta if offset[0] == "-" else delta)
        return dt.datetime.combine(day, self._time(token, clock), tzinfo=tz)

    def _date(self, token, text):
        if error := checks.date_error(text):
            self.error(f"invalid date: {error}", token.start_pos)
        if text.startswith("0000"):
            self.error("year 0 is valid FRED but not supported by Python", token.start_pos)
        return dt.date(int(text[:4]), int(text[5:7]), int(text[8:10]))

    def _time(self, token, text):
        if error := checks.time_error(text):
            self.error(f"invalid time: {error}", token.start_pos)
        hour, minute, second, frac = checks.TIME.fullmatch(text).groups()
        hour, minute, second = int(hour), int(minute), int(second)
        frac = frac or ""
        micro = int((frac + "000000")[:6])
        if len(frac) > 6 and frac[6:].strip("0") and self.config.subsecond == "error":
            self.error("fractional seconds beyond microseconds", token.start_pos)
        if second == 60:
            if self.config.leap_second == "error":
                self.error("leap second", token.start_pos)
            second, micro = 59, 999999
        return dt.time(hour, minute, second, micro)
