"""The native decoder (`fred-format[native]`) against the pure Python one:
where it answers, the value is the same; what it leaves to pure Python is
listed here, so that a silent fallback does not hide a slow path."""

import os
import threading

import pytest
from hypothesis import example, given, settings
from hypothesis import strategies as st

import fred
from envelope import same
from fred import decoder
from test_differential import documents as noise

if decoder.native_loads is None:
    if os.environ.get("FRED_REQUIRE_NATIVE"):
        pytest.fail("fred-format-native is not installed", pytrace=False)
    pytest.skip("fred-format-native is not installed", allow_module_level=True)

PURE = fred.FredDecoder()
PURE.native = None

# Documents that are mostly valid, so that whole structures are compared.
blank = st.sampled_from(["", " ", "\n", " // c\n", "\r\n"])
name = st.sampled_from(["a", "b", "Some", "@ref", "x-1", "\u00e9", "info", "nan1"])
key = name | st.sampled_from(['"a"', '"k k"', "null", "inf", "`r`", '"\\u0061"', '""'])
scalar = st.sampled_from([
    "true", "false", "null", "inf", "-inf", "nan",
    "0", "-0", "-12", "1_000", "0xF_f", "0o17", "0b101", "1.5", "-0.0", "1e400", "1.5e-7",
    "9223372036854775807", "9223372036854775808", "18446744073709551616", "-9223372036854775809",
    "2026-12-11", "2024-02-29", "2023-02-29", "0000-01-01", "12:00:00", "23:59:60", "23:59:59.5",
    "12:00:00.1234560000", "12:00:00.1234567", "12:00:00.1234560001", "12:00:00.0000000001",
    "2026-12-11t12:00:00.123456z", "2026-12-11T12:00:00", "2026-12-11T12:00:00-03:30",
    "2026-12-11T12:00:00+00:00", "2026-12-11T12:00:00-23:59",
    '"a\\u00e9\\ud83d\\ude00"', '"\\ud800"', '""', '"\U0001f600"',
    '#"aGk"', '#""', '#"YR=="', "`a\\b`", "``a`b``", "```\n  x\n\n   y\n  ```",
]) | st.text(max_size=40).map(fred.dumps) | st.floats(allow_nan=False).map(fred.dumps) | st.integers().map(str) | st.integers(min_value=2**60).map(hex)


@st.composite
def items(draw, item):
    text = draw(blank)
    for part in draw(st.lists(item, max_size=4)):
        text += part + draw(st.sampled_from([" ", ",", ", ", " , ", "\n", ",// c\n"]))
    return text


def pairs(value, delimiter):
    return items(st.tuples(key, blank, st.just(delimiter), blank, value).map("".join))


value = st.recursive(scalar, lambda v: st.one_of(
    items(v).map(lambda s: f"[{s}]"),
    pairs(v, ":").map(lambda s: f"{{{s}}}"),
    st.tuples(name, st.just(" "), v).map("".join),
    st.tuples(name, blank, pairs(v, "=").map(lambda s: f"({s})"), blank, v).map("".join),
    st.tuples(name, blank, pairs(v, "=").map(lambda s: f"({s})") | st.just("")).map(lambda t: "." + "".join(t)),
), max_leaves=10)
array_stream = st.tuples(items(value).map(lambda s: f"[{s}]"), st.lists(
    value.map(lambda s: f"\n* {s}"), max_size=3).map("".join)).map("".join)
object_stream = st.tuples(pairs(value, ":").map(lambda s: f"{{{s}}}"), st.lists(
    st.tuples(st.just("\n* "), key, st.just(": "), value).map("".join), max_size=3).map("".join)).map("".join)


@settings(max_examples=3000, deadline=None)
@given(noise | value | array_stream | object_stream)
@example("\ufeff1")
@example("{a: 1, b: 2, a: 3} * b: 4 * c: 5")
@example("x (a=1 a=2) 1")
# Regression (fred-rs/python, 2026-12-16): the parser dropped overridden
# members, and with them the values that Python cannot hold.
@example("{a: 0000-01-01} * a: 1")
@example("12:00:00.0000000001")
def test_native_value_is_the_pure_value(text):
    try:
        found = decoder.native_loads(text)
    except ValueError:
        return
    assert same(found, PURE.decode(text))
    assert same(found, decoder.native_loads(text.encode()))


@pytest.mark.parametrize("text", [
    '{"a": [1, -2, 1.5, true, null, "x\\n"]}', "[1 2] * 3 // c", "{a: 1} * a: 2", "[inf -inf nan]",
    "18446744073709551615", "18446744073709551616", "-9223372036854775809", "1" * 4000,
    "0x1_0000_0000_0000_0000", "0o7" + "7" * 30, "0b1" + "0" * 70, "[1_000_000_000_000_000_000_000, 1]",
    "0xff", "x (k=1) .None", "`raw`", '#"aGk="', "2026-12-11",
    "12:00:00.5", "2026-12-11T12:00:00-03:00", "[" * 200 + "]" * 200,
])
def test_handled_by_native(text):
    assert same(decoder.native_loads(text), decoder.native_loads(bytearray(text.encode())))


@pytest.mark.parametrize("text", [
    "1e400", '"\\ud800"', "1" * 5000,  # over sys.get_int_max_str_digits()
])
def test_left_to_pure_python(text):
    with pytest.raises(ValueError):
        decoder.native_loads(text)
    try:
        expected = PURE.decode(text)
    except ValueError as error:
        with pytest.raises(type(error)):
            fred.loads(text)
    else:
        assert same(fred.loads(text), expected)


@pytest.mark.parametrize("text", [
    "[" * 1025 + "]" * 1025, "a " * 100_000 + "1", "{a:" * 100_000 + "1" + "}" * 100_000,
    "[0, a(b=" * 50_000,
])
def test_deep_nesting_in_a_small_stack(text):
    """An error, never a crash, also in a thread with a small stack."""
    errors = []

    def run():
        try:
            decoder.native_loads(text)
        except ValueError as e:
            errors.append(e)

    old = threading.stack_size(512 * 1024)
    try:
        thread = threading.Thread(target=run)
        thread.start()
        thread.join()
    finally:
        threading.stack_size(old)
    assert errors


def test_records_share_their_keys():
    a, b = decoder.native_loads("[{name: 1} {name: 2}]")
    assert next(iter(a)) is next(iter(b))


def test_hooks_and_subclasses_use_pure_python():
    class Decoder(fred.FredDecoder):
        pass

    assert fred.FredDecoder().native is decoder.native_loads
    assert Decoder().native is None
    assert fred.FredDecoder(parse_int=str).native is None
