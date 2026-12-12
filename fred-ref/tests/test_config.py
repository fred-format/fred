"""Each decoding option of Config, with its default and its alternative."""

import datetime as dt
import math
from decimal import Decimal

import pytest

import fred_ref
from fred_ref import Config, FredDecodeError


def test_decimal():
    assert fred_ref.loads("[1, 1.5, 1e2]") == [1, 1.5, 100.0]
    value = fred_ref.loads("[1, 1.5, 1e2, inf, nan]", config=Config(decimal=True))
    assert value[:3] == [1, Decimal("1.5"), Decimal("1e2")]
    assert type(value[0]) is int
    assert value[3] == Decimal("Infinity") and value[4].is_nan()


@pytest.mark.parametrize("doc", ["1e400", "-1e400", "1e-400"])
def test_float_out_of_range(doc):
    with pytest.raises(FredDecodeError):
        fred_ref.loads(doc)
    assert fred_ref.loads(doc, config=Config(float_out_of_range="round")) in (math.inf, -math.inf, 0.0)
    assert fred_ref.loads(doc, config=Config(decimal=True)) == Decimal(doc)


def test_zero_is_not_out_of_range():
    assert fred_ref.loads("[0.0, -0e10]") == [0.0, 0.0]


def test_duplicate_keys():
    assert fred_ref.loads('{"a": 1, "a": 2}') == {"a": 2}
    with pytest.raises(FredDecodeError):
        fred_ref.loads('{"a": 1, a: 2}', config=Config(duplicate_keys="error"))
    with pytest.raises(FredDecodeError):
        fred_ref.loads("x (a=1 a=2) 0", config=Config(duplicate_keys="error"))


def test_stream_appends_always_replace():
    doc = "{a: 1} * a: 2"
    assert fred_ref.loads(doc, config=Config(duplicate_keys="error")) == {"a": 2}


def test_lone_surrogates():
    assert fred_ref.loads(r'"\ud800"') == "\ud800"
    assert fred_ref.loads(r'"😀"', config=Config(lone_surrogates="error")) == "\U0001f600"
    with pytest.raises(FredDecodeError):
        fred_ref.loads(r'"\udc00"', config=Config(lone_surrogates="error"))


def test_subsecond():
    with pytest.raises(FredDecodeError):
        fred_ref.loads("12:00:00.1234567")
    assert fred_ref.loads("12:00:00.1234560") == dt.time(12, 0, 0, 123456)
    value = fred_ref.loads("12:00:00.123456789", config=Config(subsecond="truncate"))
    assert value == dt.time(12, 0, 0, 123456)


def test_leap_second():
    with pytest.raises(FredDecodeError):
        fred_ref.loads("23:59:60")
    value = fred_ref.loads("1990-12-31T23:59:60Z", config=Config(leap_second="clamp"))
    assert value == dt.datetime(1990, 12, 31, 23, 59, 59, 999999, tzinfo=dt.timezone.utc)


def test_tag_hook():
    def hook(tag):
        if tag.name == "Some":
            return ("some", tag.value)
        if tag.name == "None":
            return ("none",)
        return tag

    config = Config(tag_hook=hook)
    assert fred_ref.loads("[.None, Some Some 3, x 1]", config=config) == [
        ("none",), ("some", ("some", 3)), fred_ref.Tag("x", 1),
    ]


def test_offsets():
    value = fred_ref.loads("2026-12-11T03:00:00.5-03:30")
    assert value.utcoffset() == -dt.timedelta(hours=3, minutes=30)
    assert value.microsecond == 500000
    with pytest.raises(FredDecodeError):
        fred_ref.loads("2026-12-11T03:00:00+24:00")


def test_error_position():
    with pytest.raises(FredDecodeError) as e:
        fred_ref.loads('{\n  "a": 1,\n  "b": 1 2\n}')
    assert (e.value.lineno, e.value.colno) == (3, 10)


@pytest.mark.parametrize("doc", [b"\xff", "\ufeff{}", ""])
def test_rejected_input(doc):
    with pytest.raises(FredDecodeError):
        fred_ref.loads(doc)


def test_deep_nesting():
    depth = 10_000
    assert fred_ref.loads("[" * depth + "]" * depth) is not None
