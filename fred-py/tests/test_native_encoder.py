"""The native encoder (`fred-format[native]`) against the pure Python one:
the same text, or the same error."""

import collections
import datetime as dt
import enum
import math
import threading
from decimal import Decimal

import pytest
from hypothesis import example, given, settings
from hypothesis import strategies as st

import fred
import test_native  # noqa: F401  (skips this module without the native package)
from fred import encoder


def pure(value, **options):
    cls = options.pop("cls", None) or fred.FredEncoder
    return "".join(cls(**options).iterencode(value))


def outcome(function, value, options):
    try:
        return function(value, **options)
    except (ValueError, TypeError) as e:
        return type(e), str(e)


class Name(str):
    pass


class Number(int):
    def __repr__(self):
        return "not this"


class Level(enum.IntEnum):
    HIGH = 3


class Point(collections.namedtuple("Point", "x y")):
    pass


# Every character class of the escapes and the names, with lone surrogates.
characters = st.sampled_from([chr(c) for c in range(0x82)] + [
    chr(c) for c in (0xA0, 0xE9, 0x1680, 0x2003, 0x200B, 0x2028, 0x3000, 0xD800, 0xDFFF, 0xFEFF, 0xFFFF, 0x10000, 0x10FFFF)
])
text = st.text(characters, max_size=20) | st.text(max_size=8)
name = text | st.sampled_from(["a", "b1", "x-y", "@ref", "true", "inf", "nan", "null", "", "1a", "a b", Name("n")])
floats = st.floats() | st.sampled_from(
    [0.0, -0.0, 1e-4, 9.999e-5, 1e-5, 1e15, 9999999999999998.0, 1e16, 1.5e16, 1e22, 1e23, 5e-324, 1.7976931348623157e308]
) | st.builds(lambda m, e: m * 10.0**e, st.integers(-9999, 9999), st.integers(-25, 25))
ints = st.integers() | st.integers(-(2**65), 2**65) | st.sampled_from(
    [2**63 - 1, 2**63, -(2**63), -(2**63) - 1, 10**30, Number(7), Level.HIGH])
offsets = st.integers(-1439, 1439).map(lambda m: dt.timezone(dt.timedelta(minutes=m)))
scalars = (
    st.none() | st.booleans() | ints | floats | text | st.decimals() | st.binary(max_size=8)
    | st.binary(max_size=4).map(bytearray) | st.dates() | st.times()
    | st.datetimes(timezones=st.none() | offsets | st.just(dt.timezone(dt.timedelta(seconds=90))))
)
keys = name | ints | floats | st.booleans() | st.none() | st.just((1,))
values = st.recursive(
    scalars | st.just({1}) | st.just(object),  # the last two need `default`
    lambda inner: st.one_of(
        st.lists(inner, max_size=4),
        st.lists(inner, max_size=3).map(tuple),
        st.builds(Point, inner, inner),
        st.dictionaries(keys, inner, max_size=4),
        st.dictionaries(text, inner, max_size=3).map(collections.OrderedDict),
        st.builds(fred.Tag, name, inner, st.dictionaries(keys, inner, max_size=2)),
    ),
    max_leaves=12,
)
separators = st.sampled_from([None, (",", ":"), (" ", "="), ("é", "\ud800")])
options = st.fixed_dictionaries({}, optional={
    "indent": st.none() | st.integers(-1, 3) | st.sampled_from(["\t", "é"]),
    "separators": separators,
    "default": st.sampled_from([lambda o: sorted(o) if isinstance(o, set) else "type", lambda o: [o], lambda o: {"a": 1.5}]),
    **{k: st.booleans() for k in (
        "skipkeys", "ensure_ascii", "check_circular", "allow_nan", "sort_keys", "bare_keys", "commas")},
})


def endless(value, options):
    """`default` that returns its own argument needs `check_circular`."""
    default = options.get("default")
    return default is not None and default(object) == [object] and not options.get("check_circular", True)


@settings(max_examples=3000, deadline=None)
@given(values, options)
@example({"b": 1, "a": {}}, {"sort_keys": True, "indent": 2})
@example({1: 1, "a": 1}, {"sort_keys": True})
@example(fred.Tag("a", None, {(1,): 1}), {"skipkeys": True})
@example({"\ud800": "\ud800"}, {"ensure_ascii": False, "bare_keys": True})
def test_native_text_is_the_pure_text(value, options):
    if endless(value, options):
        return
    expected = outcome(pure, value, options)
    assert outcome(fred.dumps, value, options) == expected


@pytest.mark.parametrize("ensure_ascii", [True, False])
def test_escapes_at_every_position(ensure_ascii):
    """Strings are scanned eight bytes at a time."""
    for c in [*map(chr, range(0x101)), "\u2028", "\U0001f600"]:
        for before in range(18):
            for after in (0, 7, 9):
                s = "a" * before + c + "~" * after
                assert fred.dumps(s, ensure_ascii=ensure_ascii) == pure(s, ensure_ascii=ensure_ascii)


def test_default_is_called_once():
    calls = []

    def default(o):
        calls.append(o)
        return [Decimal(1), dt.date(2026, 12, 16)]

    assert fred.dumps([{1}, 2**80], default=default) == f"[[1, 2026-12-16], {2**80}]"
    assert calls == [{1}]


def test_errors_of_default_are_kept():
    with pytest.raises(ZeroDivisionError):
        fred.dumps([{1}], default=lambda o: 1 / 0)


def test_default_may_change_its_parents():
    parent = {"a": {1}, "b": 2}
    assert fred.dumps(parent, default=lambda o: parent.clear()) == '{"a": null, "b": 2}'
    parent = [{1}, 2, 3]
    assert fred.dumps(parent, default=lambda o: parent.clear()) == "[null]"


def test_subclasses():
    class Chunks(fred.FredEncoder):
        def iterencode(self, o):
            yield "chunks"

    class Compact(fred.FredEncoder):
        item_separator = ","

    assert fred.dumps([1, 2], cls=Chunks) == "chunks"
    assert fred.dumps([1, 2], cls=Compact) == "[1,2]"


@pytest.mark.parametrize("circular", [True, False])
def test_deep_nesting_in_a_small_stack(circular):
    """An error, never a crash, also in a thread with a small stack."""
    deep = []
    for _ in range(100_000):
        deep = [deep]
    tag = fred.Tag("a")
    tag.value = {"k": (tag,)}
    results = []

    def run():
        for value, options in ((deep, {}), (tag, {}), ({1}, {"default": lambda o: [set(o)]})):
            try:
                fred.dumps(value, check_circular=circular, **options)
            except (RecursionError, ValueError) as e:
                results.append(e)

    old = threading.stack_size(512 * 1024)
    try:
        thread = threading.Thread(target=run)
        thread.start()
        thread.join()
    finally:
        threading.stack_size(old)
    assert len(results) == 3
    while deep:  # freeing it at once also recurses
        deep = deep.pop()


def test_dump_writes_once():
    chunks = []

    class File:
        write = chunks.append

    fred.dump([1, {"a": 2}], File(), commas=False)
    assert chunks == ['[1 {"a": 2}]']


def test_floats_as_repr():
    for exponent in range(-324, 309):
        for digits in ("1", "1.5", "9.999999999999999", "1.2345678901234567"):
            x = float(f"{digits}e{exponent}")
            if math.isfinite(x):
                assert encoder.native_dumps is not None
                assert fred.dumps(x) == repr(x)
