"""Checks spec/grammar.lark: LALR without conflicts, JSON conformance and
the shared FRED test suite.

Run from the repository root:
    uv run --no-project --with lark --with pytest pytest spec
"""

import io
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

    def meta(self, attrs):
        return dict(attrs)

    def attr(self, items):
        return tuple(items)


    def pair(self, items):
        return tuple(items)

    def array(self, items):
        return list(items)

    def string(self, items):
        return json.loads(items[0])

    def number(self, items):
        return json.loads(items[0], parse_float=Decimal)

    def true(self, _):
        return True

    def false(self, _):
        return False

    def null(self, _):
        return None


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
        parser = Lark(GRAMMAR.read_text(), parser="lalr", debug=True)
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
    except LarkError as e:
        raise ValueError(e) from e
    value = ToPython().transform(tree)
    return value


def load_valid_fred():
    """Map of JSONTestSuite `n_` files that are valid FRED to their feature."""
    cases = {}
    for line in VALID_FRED.read_text().splitlines():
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
