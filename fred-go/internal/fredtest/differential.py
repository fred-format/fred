"""fred-go against fred-ref: both accept the same documents and decode them
to the same values, and fred-ref reads back what fred-go writes.

Run from `fred-go/`:
    uv run --project ../fred-ref --with hypothesis pytest internal/fredtest/differential.py
"""

import base64
import json
import math
import os
import re
import subprocess
from pathlib import Path

import fred_ref
import pytest
from hypothesis import example, given, settings
from hypothesis import strategies as st

# The tokens of fred-go keep the text of numbers and dates, which Python cannot
# always hold: the reference reads both sides with the same losses.
LOSSY = {"float_out_of_range": "round", "leap_second": "clamp", "subsecond": "truncate"}
STRICT = fred_ref.Config(**LOSSY, duplicate_keys="error", lone_surrogates="error")
LENIENT = fred_ref.Config(**LOSSY)

TOKENS = [
    "true", "false", "null", "inf", "-inf", "nan", "NaN", "Infinity",
    "0", "1", "-", "12", "1.5", "1e5", "1E-3", "_", "0x", "ff", "0o", "0b",
    "2026-12-11", "T", "12:00:00", "23:59:60", ".5", ".123456789", "Z", "+03:00", "-00:00",
    '"', '"a"', '"\\n"', '"\\u00e9"', '"\\ud800"', "\\", "'",
    '#"', '#"aGk="', '#"aG k"', "=", "`", "```", "`a`", "```\n  x\n  ```",
    "{", "}", "[", "]", "(", ")", ":", ",", "*", ".", "#", "@",
    " ", "\n", "\t", "\r\n", "//", "// c\n", "/",
    "a", "b", "Some", ".None", ".true", "@ref", "x1", "é", "\U0001f600",
]
noise = st.lists(st.sampled_from(TOKENS) | st.text(max_size=2), max_size=24).map("".join)

# Documents that are mostly valid, so that whole structures are compared.
blank = st.sampled_from(["", " ", "\n", " // c\n", "\r\n"])
name = st.sampled_from(["a", "b", "Some", "@ref", "x-1", "é", "\U0001f600", "info", "nan1"])
key = name | st.sampled_from(['"a"', '"k k"', "null", "inf", "`r`", '"\\u0061"', '"1"'])
scalar = st.sampled_from(TOKENS[:6] + [
    "0", "-0", "-12", "1_000", "0xF_f", "0o17", "0b101", "1.5", "-0.0", "1e400", "12345678901234567890", "1.5e-7",
    "2026-12-11", "2024-02-29", "2023-02-29", "12:00:00", "23:59:60.5", "2026-12-11t12:00:00.1234567z",
    "2026-12-11T12:00:00", "2026-12-11T12:00:00-03:30", "2016-12-31T23:59:60Z", "0001-01-01T00:00:00+23:59", '"a\\u00e9\\ud83d\\ude00"', '"\\ud800"', '""',
    '#"aGk"', '#""', '#"YR=="', "`a\\b`", "``a`b``", "```\n  x\n\n   y\n  ```",
]) | st.text(max_size=5).map(json.dumps) | st.floats(allow_nan=False, allow_infinity=False).map(repr) | st.integers().map(str)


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
stream = st.tuples(items(value).map(lambda s: f"[{s}]"), st.lists(value.map(lambda s: f"\n* {s}"), max_size=3).map("".join)).map("".join)
object_stream = st.tuples(pairs(value, ":").map(lambda s: f"{{{s}}}"), st.lists(
    st.tuples(st.just("\n* "), key, st.just(": "), value).map("".join), max_size=3).map("".join)).map("".join)
documents = noise | value | stream | object_stream


# Valid values that Unmarshal rejects for an any value, since no Go type holds
# them: a number out of range, a leap second with an offset, and
# a time with more precision than nanoseconds.
NOT_IN_GO = re.compile(r"e\+?\d{3}|:60(\.\d+)?[zZ+-]|\.\d{9}\d*[1-9]", re.IGNORECASE)


@pytest.fixture(scope="module")
def decode_go(tmp_path_factory):
    program = tmp_path_factory.mktemp("conform") / "conform"
    subprocess.run(["go", "build", "-o", program, "./conform"], cwd=Path(__file__).parent, check=True)
    with subprocess.Popen([program], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8") as process:
        def decode(text):
            process.stdin.write(json.dumps(text) + "\n")
            process.stdin.flush()
            return json.loads(process.stdout.readline())

        yield decode
        process.stdin.close()


def from_envelope(v):
    if isinstance(v, list):
        return [from_envelope(x) for x in v]
    if not isinstance(v, dict):
        return v
    if "$tag" in v:
        meta = {k: from_envelope(x) for k, x in v.get("$meta", {}).items()}
        return fred_ref.Tag(v["$tag"], from_envelope(v["$value"]), meta)
    if len(v) == 1:
        (kind, text), = v.items()
        if kind in ("$date", "$time", "$datetime", "$float"):
            return fred_ref.loads(text, config=LENIENT)
        if kind == "$bytes":
            return base64.b64decode(text, validate=True)
    return {k: from_envelope(x) for k, x in v.items()}


def replace_surrogates(v):
    """The value as fred-go reads it with AllowInvalidUTF8."""
    if isinstance(v, str):
        return re.sub("[\ud800-\udfff]", "\ufffd", v)
    if isinstance(v, list):
        return [replace_surrogates(x) for x in v]
    if isinstance(v, dict):
        return {replace_surrogates(k): replace_surrogates(x) for k, x in v.items()}
    if isinstance(v, fred_ref.Tag):
        return fred_ref.Tag(v.name, replace_surrogates(v.value), replace_surrogates(v.meta))
    return v


def same(a, b, rewritten=False):
    """Strict equality. If a comes from a value in Go, its maps have no order,
    and the numbers that a float64 holds are not integers or floats."""
    if rewritten and {type(a), type(b)} == {int, float}:
        return a == b
    if type(a) is not type(b):
        return False
    if isinstance(a, float):
        return (a == b and math.copysign(1, a) == math.copysign(1, b)) or (a != a and b != b)
    if isinstance(a, list):
        return len(a) == len(b) and all(same(x, y, rewritten) for x, y in zip(a, b))
    if isinstance(a, dict):
        return a.keys() == b.keys() and (rewritten or list(a) == list(b)) and all(same(a[k], b[k], rewritten) for k in a)
    if isinstance(a, fred_ref.Tag):
        return a.name == b.name and same(a.value, b.value, rewritten) and same(a.meta, b.meta, rewritten)
    if hasattr(a, "utcoffset"):
        return a == b and a.utcoffset() == b.utcoffset()
    return a == b


@settings(max_examples=int(os.environ.get("EXAMPLES", 20_000)), deadline=None)
@given(documents)
@example("[1 2, 3,] * 4")
@example("{a: 1, a: 2} * a: 3 * b: .x (k=1)")
@example("x (a=1 a=2) [`raw`, #\"aGk\"]")
@example("[1e400, -1e-400, 0x_1]")
@example("[1/x]")
@example("{a: 1 /x}")
@example("true")
@example("{null 1}")
def test_same_decoding(decode_go, text):
    results = decode_go(text)
    assert isinstance(results, list), results
    for result, config in zip(results, [STRICT, LENIENT]):
        try:
            expected = replace_surrogates(fred_ref.loads(text, config=config))
        except fred_ref.FredDecodeError as error:
            if "year 0" in str(error):
                return
            assert "error" in result
            continue
        assert "error" not in result
        assert same(from_envelope(result["value"]), expected)
        if "anyError" in result:
            assert NOT_IN_GO.search(text), result["anyError"]
        for written in result["texts"]:
            # The options of fred-go for the reformatted text keep its strings.
            value = replace_surrogates(fred_ref.loads(written, config=LENIENT))
            assert same(value, expected, rewritten=True), written
