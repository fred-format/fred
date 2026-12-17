"""fred-java against fred-ref: both accept the same documents and decode them
to the same values, and fred-ref reads back what `FredMapper` writes.

Run from `fred-java/`, after `./mvnw test-compile`:
    uv run --project ../fred-ref --with hypothesis pytest src/test/python/differential.py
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

# fred-java rounds numbers as Jackson does, and holds nanoseconds, which Python
# does not: the reference reads both sides with the same losses.
REF = fred_ref.Config(float_out_of_range="round", leap_second="clamp", subsecond="truncate")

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
    "2026-12-11T12:00:00", "2026-12-11T12:00:00-03:30", '"a\\u00e9\\ud83d\\ude00"', '"\\ud800"', '""',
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


# Valid dates that java.time cannot hold: an error in fred-java.
NOT_IN_JAVA = re.compile(r":60|\.\d{9}\d*[1-9]|[+-](18:(?!00)|19:|2[0-3]:)")


@pytest.fixture(scope="module")
def decode_java():
    project = Path(__file__).parents[3]
    maven = os.environ.get("MAVEN_REPOSITORY", "~/.m2/repository")
    jars = [jar for group in ("tools/jackson", "com/fasterxml/jackson") for jar in Path(maven).expanduser().glob(f"{group}/**/*.jar")]
    classpath = [project / "target/classes", project / "target/test-classes", *jars]
    command = ["java", "-cp", os.pathsep.join(map(str, classpath)), "io.github.fredformat.fred.Conform"]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8") as process:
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
            return fred_ref.loads(text, config=REF)
        if kind == "$bytes":
            return base64.b64decode(text, validate=True)
    return {k: from_envelope(x) for k, x in v.items()}


def same(a, b):
    """Strict equality, with the order of the members."""
    if type(a) is not type(b):
        return False
    if isinstance(a, float):
        return (a == b and math.copysign(1, a) == math.copysign(1, b)) or (a != a and b != b)
    if isinstance(a, list):
        return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    if isinstance(a, dict):
        return list(a) == list(b) and all(same(a[k], b[k]) for k in a)
    if isinstance(a, fred_ref.Tag):
        return a.name == b.name and same(a.value, b.value) and same(a.meta, b.meta)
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
def test_same_decoding(decode_java, text):
    result = decode_java(text)
    try:
        expected = fred_ref.loads(text, config=REF)
    except fred_ref.FredDecodeError as error:
        if "year 0" in str(error):
            return
        assert "error" in result
        return
    if "error" in result and "java.time" in result["error"]:
        assert NOT_IN_JAVA.search(text)
        return
    assert "error" not in result
    assert same(from_envelope(result["value"]), expected)
    for written in result["texts"]:
        assert same(fred_ref.loads(written, config=REF), expected)
