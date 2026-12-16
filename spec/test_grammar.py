"""Checks spec/grammar.lark: LALR without conflicts, JSON conformance and
the shared FRED test suite.

Run from the repository root:
    uv run --no-project --with lark --with pytest pytest spec
"""

import base64
import datetime as dt
import io
import re
import json
import logging
from decimal import Decimal
from pathlib import Path

import pytest
from lark import Lark, Transformer, logger
from lark.exceptions import LarkError

ROOT = Path(__file__).resolve().parent.parent
GRAMMAR = ROOT / "spec" / "grammar.lark"
JSON_SUITE = ROOT / "test-suite" / "json" / "jsontestsuite" / "test_parsing"
VALID_FRED = ROOT / "test-suite" / "json" / "valid-fred.txt"
FRED_SUITE = ROOT / "test-suite" / "fred"


class ToPython(Transformer):
    """FRED tree to Python values. A tag becomes the envelope used by the
    expected `.json` files: {"$tag": name, "$meta": {...}, "$value": v},
    with "$meta" left out when empty.
    """

    def start(self, items):
        return items[0]

    def list_stream(self, items):
        first, *appended = items
        return first + appended

    def object_stream(self, items):
        first, *appended = items
        return first | dict(appended)

    def object(self, pairs):
        return dict(pairs)

    def name(self, items):
        return str(items[0])

    def tagged(self, items):
        name, meta, value = items
        out = {"$tag": str(name)}
        if meta:
            out["$meta"] = meta
        out["$value"] = value
        return out

    def void(self, items):
        name, meta = items
        return self.tagged([str(name)[1:], meta, None])

    def meta(self, attrs):
        return dict(attrs)

    def attr(self, items):
        return tuple(items)


    def pair(self, items):
        return tuple(items)

    def array(self, items):
        return list(items)

    def string(self, items):
        token = items[0]
        return raw_content(str(token)) if token.type == "RAW" else json.loads(token)

    def number(self, items):
        text = str(items[0]).replace("_", "")
        if text[:2] in ("0x", "0o", "0b"):
            return int(text, 0)
        return json.loads(text, parse_float=Decimal)

    def true(self, _):
        return True

    def false(self, _):
        return False

    def null(self, _):
        return None

    # ADR 0008. JSON has no such numbers; the expected files use an envelope.
    def inf(self, _):
        return {"$float": "inf"}

    def neginf(self, _):
        return {"$float": "-inf"}

    def nan(self, _):
        return {"$float": "nan"}

    # ADR 0007. Envelopes keep the text as written; ranges are checked here,
    # as an implementation would.
    def date(self, items):
        check_date(items[0])
        return {"$date": str(items[0])}

    def time(self, items):
        check_time(items[0])
        return {"$time": str(items[0])}

    def datetime(self, items):
        text = str(items[0])
        check_date(text[:10])
        check_time(text[11:19])
        if text[-6] in "+-":
            check_time(text[-5:] + ":00")
        return {"$datetime": text}

    def bytes(self, items):
        b64 = check_base64(str(items[0])[2:-1])
        b64 += "=" * (-len(b64) % 4)
        return {"$bytes": base64.b64encode(base64.b64decode(b64, validate=True)).decode()}


def check_base64(text):
    """Return the base64 text without whitespace or padding. Padding is
    optional; when present it completes the last group of four."""
    b64 = re.sub(r"[ \t\n\r]", "", text)
    data = b64.rstrip("=")
    if "=" in data or (data != b64 and (len(b64) % 4 or len(b64) - len(data) > 2)):
        raise ValueError("bad base64 padding")
    if len(data) % 4 == 1:
        raise ValueError("bad base64 length")
    return data


def raw_content(token):
    """The string a RAW token denotes (ADR 0009)."""
    fence = len(token) - len(token.lstrip("`"))
    body = token[fence:-fence]
    if "\n" not in body:
        return body
    body = body.replace("\r\n", "\n")
    if not body.startswith("\n"):
        raise ValueError("a raw string with newlines starts with a newline")
    *lines, indent = body[1:].split("\n")
    if indent.strip(" \t"):
        raise ValueError("the closing fence is not on its own line")
    out = []
    for line in lines:
        if line.startswith(indent):
            out.append(line[len(indent):])
        elif line.strip(" \t"):
            raise ValueError("line not indented like the closing fence")
        else:
            out.append("")
    return "\n".join(out)


def check_date(text):
    """Proleptic Gregorian, years 0000-9999 (RFC 3339)."""
    y, m, d = int(text[0:4]), int(text[5:7]), int(text[8:10])
    leap = y % 4 == 0 and (y % 100 != 0 or y % 400 == 0)
    days = [31, 29 if leap else 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
    if not (1 <= m <= 12 and 1 <= d <= days[m - 1]):
        raise ValueError(f"date out of range: {text}")


def check_time(text):
    h, m, s = int(text[0:2]), int(text[3:5]), int(text[6:8])
    if h > 23 or m > 59 or s > 60:
        raise ValueError(f"time out of range: {text}")


def build_parser():
    """Build the LALR parser and return it with the conflicts Lark logged.

    Lark raises on reduce/reduce conflicts but resolves shift/reduce
    conflicts as shift, only logging them in debug mode.
    """
    log = io.StringIO()
    handler = logging.StreamHandler(log)
    logger.addHandler(handler)
    level = logger.level
    logger.setLevel(logging.DEBUG)
    try:
        parser = Lark(GRAMMAR.read_text(encoding="utf-8"), parser="lalr", debug=True)
    finally:
        logger.removeHandler(handler)
        logger.setLevel(level)
    conflicts = [line for line in log.getvalue().splitlines() if "conflict" in line]
    return parser, conflicts


PARSER, CONFLICTS = build_parser()


def test_grammar_is_lalr_without_conflicts():
    assert CONFLICTS == []


def parse(data: bytes):
    """Parse a FRED document given as bytes; raise ValueError if invalid."""
    try:
        text = data.decode("utf-8")  # strict: invalid UTF-8 is an error
    except UnicodeDecodeError as e:
        raise ValueError(e) from e
    try:
        tree = PARSER.parse(text)
        return ToPython().transform(tree)
    except LarkError as e:  # a ValueError in the transformer comes as VisitError
        raise ValueError(e) from e


def load_valid_fred():
    """Map of JSONTestSuite `n_` files that are valid FRED to their feature."""
    cases = {}
    for line in VALID_FRED.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            name, feature = line.split()
            cases[name] = feature
    return cases


def json_cases(prefix):
    return sorted(p.name for p in JSON_SUITE.glob(f"{prefix}*.json"))


@pytest.mark.parametrize("name", json_cases("y_"))
def test_json_valid(name):
    data = (JSON_SUITE / name).read_bytes()
    assert parse(data) == json.loads(data, parse_float=Decimal)


@pytest.mark.parametrize("name", json_cases("n_"))
def test_json_invalid(name):
    data = (JSON_SUITE / name).read_bytes()
    if name in load_valid_fred():
        parse(data)
    else:
        with pytest.raises((ValueError, RecursionError)):
            parse(data)


def fred_cases(kind):
    return sorted(p.name for p in (FRED_SUITE / kind).glob("*.fred"))


@pytest.mark.parametrize("name", fred_cases("valid"))
def test_fred_valid(name):
    doc = FRED_SUITE / "valid" / name
    expected = doc.with_suffix(".json").read_bytes()
    assert parse(doc.read_bytes()) == json.loads(expected, parse_float=Decimal)


@pytest.mark.parametrize("name", fred_cases("invalid"))
def test_fred_invalid(name):
    with pytest.raises(ValueError):
        parse((FRED_SUITE / "invalid" / name).read_bytes())
