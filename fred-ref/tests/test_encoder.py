"""Encoding: JSON compatibility, options, and round trips."""

import datetime as dt
import json
import math
import string
from decimal import Decimal

import pytest
from hypothesis import given, settings
from hypothesis import strategies as st

import fred_ref
from envelope import same
from fred_ref import Config, Tag

JSON_DATA = [
    None, True, False, 0, -1, 10**30, 1.5, -0.0, 1e300, "", "a\"b\\c\né\U0001f600",
    [], {}, [1, [2, [3]]], {"a": {"b": [None, {"c": "d"}]}, "é": 1},
]


@pytest.mark.parametrize("value", JSON_DATA)
@pytest.mark.parametrize("indent", [None, 2, "\t"])
@pytest.mark.parametrize("ensure_ascii", [True, False])
def test_default_output_is_json_dumps(value, indent, ensure_ascii):
    config = Config(indent=indent, ensure_ascii=ensure_ascii)
    assert fred_ref.dumps(value, config=config) == json.dumps(value, indent=indent, ensure_ascii=ensure_ascii)


def test_sort_keys():
    value = {"b": 1, "a": {"d": 2, "c": 3}}
    assert fred_ref.dumps(value, config=Config(sort_keys=True)) == json.dumps(value, sort_keys=True)


def test_fred_types():
    value = [
        math.inf, -math.inf, math.nan, Decimal("1.50"), Decimal("-Infinity"),
        dt.date(1989, 10, 14), dt.time(14, 35, 54, 830000), dt.datetime(1989, 10, 14, 14, 35),
        dt.datetime(2026, 12, 11, 3, tzinfo=dt.timezone(dt.timedelta(hours=-3))),
        b"hi", Tag("None"), Tag("Some", 3), Tag("img", meta={"src": "a.png"}), Tag("a", Tag("b", 1)),
    ]
    assert fred_ref.dumps(value) == (
        "[inf, -inf, nan, 1.50, -inf, 1989-10-14, 14:35:54.830000, 1989-10-14T14:35:00, "
        '2026-12-11T03:00:00-03:00, #"aGk=", .None, Some 3, .img ("src"="a.png"), a b 1]'
    )


def test_bare_keys_and_no_commas():
    value = {"a": 1, "my-key": [1, 2], "1x": 3, "null": 4, "": 5, "x": Tag("t", 1, {"k": 2})}
    out = fred_ref.dumps(value, config=Config(bare_keys=True, commas=False))
    assert out == '{a: 1 my-key: [1 2] "1x": 3 "null": 4 "": 5 x: t (k: 2) 1}'.replace("k: 2", "k=2")
    assert fred_ref.loads(out) == value


def test_indent_without_commas():
    out = fred_ref.dumps({"a": [1, 2]}, config=Config(indent=2, commas=False, bare_keys=True))
    assert out == "{\n  a: [\n    1\n    2\n  ]\n}"


def test_standard_tags():
    assert fred_ref.dumps([Tag("@ref", "/a"), Tag("@unset"), Tag("@null", 1)]) == '[@ref "/a", .@unset, @null 1]'
    assert fred_ref.loads('[@ref "/a", .@unset, @null 1]') == [Tag("@ref", "/a"), Tag("@unset"), Tag("@null", 1)]
    assert fred_ref.dumps({"@id": 1}, config=Config(bare_keys=True)) == "{@id: 1}"


@pytest.mark.parametrize("value, error", [
    ({1: 2}, TypeError),
    (object(), TypeError),
    (Tag("true", 1), ValueError),
    (Tag("a b", 1), ValueError),
    (Tag(".a", 1), ValueError),
    (Tag("a`b", 1), ValueError),
    (dt.time(1, tzinfo=dt.timezone.utc), ValueError),
    (dt.datetime(2000, 1, 1, tzinfo=dt.timezone(dt.timedelta(seconds=30))), ValueError),
    (Decimal("sNaN"), ValueError),
])
def test_unencodable(value, error):
    with pytest.raises(error):
        fred_ref.dumps(value)


def test_circular():
    a = []
    a.append(a)
    with pytest.raises(ValueError):
        fred_ref.dumps(a)


def test_default_hook():
    class Encoder(fred_ref.FredEncoder):
        def default(self, o):
            if isinstance(o, set):
                return Tag("set", sorted(o))
            return super().default(o)

    assert Encoder().encode({"s": {2, 1}}) == '{"s": set [1, 2]}'


# --- round trips -------------------------------------------------------------

names = st.text(string.ascii_letters + "_", min_size=1, max_size=8).filter(fred_ref.is_name)
offsets = st.integers(-23 * 60 - 59, 23 * 60 + 59).map(lambda m: dt.timezone(dt.timedelta(minutes=m)))
scalars = (
    st.none() | st.booleans() | st.integers() | st.floats() | st.text() | st.binary()
    | st.dates() | st.times() | st.datetimes() | st.datetimes(timezones=offsets)
    | st.decimals().map(lambda d: d if not d.is_snan() else Decimal("NaN"))
)


def values(leaves):
    return st.recursive(
        leaves,
        lambda inner: st.lists(inner, max_size=4)
        | st.dictionaries(st.text(max_size=5), inner, max_size=4)
        | st.builds(Tag, names, inner, st.dictionaries(names, inner, max_size=2)),
        max_leaves=12,
    )


@settings(max_examples=300)
@given(values(scalars.filter(lambda v: not isinstance(v, Decimal))))
@pytest.mark.parametrize("config", [
    Config(),
    Config(bare_keys=True, commas=False),
    Config(indent=2, commas=False, ensure_ascii=False),
])
def test_round_trip(config, value):
    assert same(fred_ref.loads(fred_ref.dumps(value, config=config)), value)


@settings(max_examples=200)
@given(values(st.decimals().filter(lambda d: not d.is_snan()) | st.integers() | st.text()))
def test_round_trip_decimal(value):
    back = fred_ref.loads(fred_ref.dumps(value), config=Config(decimal=True))
    # A Decimal without fraction or exponent ("12") reads back as int.
    assert same(back, _ints(value))


def _ints(v):
    if isinstance(v, Decimal) and v.is_finite() and v == v.to_integral_value() and "E" not in str(v).upper() and "." not in str(v):
        return int(v)
    if isinstance(v, list):
        return [_ints(x) for x in v]
    if isinstance(v, dict):
        return {k: _ints(x) for k, x in v.items()}
    if isinstance(v, Tag):
        return Tag(v.name, _ints(v.value), _ints(v.meta))
    return v
