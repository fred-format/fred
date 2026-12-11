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

from .config import DEFAULT, Config
from .types import FredDecodeError, Tag

GRAMMAR = resources.files(__package__).joinpath("grammar.lark").read_text()
PARSER = Lark(GRAMMAR, parser="lalr", propagate_positions=True)

_WS = re.compile(r"[ \t\n\r]")
_SURROGATE = re.compile("[\ud800-\udfff]")
_TIME = re.compile(r"(\d\d):(\d\d):(\d\d)(?:\.(\d+))?")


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
        if s.startswith("﻿"):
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
        value = json.loads(token)
        if self.config.lone_surrogates == "error" and _SURROGATE.search(value):
            self.error("lone surrogate in string", token.start_pos)
        return value

    def number(self, items):
        token: Token = items[0]
        text = str(token)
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
        text = _WS.sub("", str(token)[2:-1])
        b64 = text.rstrip("=")
        # Padding is optional; when present it completes the last group.
        if "=" in b64 or (b64 != text and (len(text) % 4 or len(text) - len(b64) > 2)):
            self.error("invalid base64 padding", token.start_pos)
        if len(b64) % 4 == 1:
            self.error("invalid base64 length", token.start_pos)
        try:
            return base64.b64decode(b64 + "=" * (-len(b64) % 4), validate=True)
        except ValueError:
            self.error("invalid base64", token.start_pos)

    # --- dates and times (ADR 0007) -------------------------------------

    def date(self, items):
        return self._date(items[0], str(items[0]))

    def time(self, items):
        token = items[0]
        return self._time(token, str(token))

    def datetime(self, items):
        token = items[0]
        text = str(token)
        day = self._date(token, text[:10])
        rest = text[11:]
        tz = None
        if rest[-1] in "Zz":
            rest, tz = rest[:-1], dt.timezone.utc
        elif len(rest) > 6 and rest[-6] in "+-":
            rest, offset = rest[:-6], rest[-6:]
            hours, minutes = int(offset[1:3]), int(offset[4:6])
            if hours > 23 or minutes > 59:
                self.error("offset out of range", token.start_pos)
            delta = dt.timedelta(hours=hours, minutes=minutes)
            tz = dt.timezone(-delta if offset[0] == "-" else delta)
        clock = self._time(token, rest)
        return dt.datetime.combine(day, clock, tzinfo=tz)

    def _date(self, token, text):
        try:
            return dt.date(int(text[:4]), int(text[5:7]), int(text[8:10]))
        except ValueError as e:
            self.error(f"invalid date: {e}", token.start_pos)

    def _time(self, token, text):
        hour, minute, second, frac = _TIME.fullmatch(text).groups()
        hour, minute, second = int(hour), int(minute), int(second)
        frac = frac or ""
        micro = int((frac + "000000")[:6])
        if len(frac) > 6 and frac[6:].strip("0") and self.config.subsecond == "error":
            self.error("fractional seconds beyond microseconds", token.start_pos)
        if second == 60:
            if self.config.leap_second == "error":
                self.error("leap second", token.start_pos)
            second, micro = 59, 999999
        try:
            return dt.time(hour, minute, second, micro)
        except ValueError as e:
            self.error(f"invalid time: {e}", token.start_pos)
