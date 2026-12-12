"""fred-py against fred-ref: both accept the same documents and decode them
to the same values, and both encode values to the same text.

fred-ref runs with `float_out_of_range="round"`, the behavior of `json`
that fred-py keeps; its other defaults match fred-py."""

import datetime as dt
import math
import string

import fred_ref
from hypothesis import example, given, settings
from hypothesis import strategies as st

import fred
from envelope import same

REF = fred_ref.Config(float_out_of_range="round")

TOKENS = [
    "true", "false", "null", "inf", "-inf", "nan", "NaN", "Infinity",
    "0", "1", "-", "12", "1.5", "1e5", "1E-3", "_", "0x", "ff", "0o", "0b",
    "2026-12-11", "T", "12:00:00", ".5", ".123456789", "Z", "+03:00", "-00:00",
    '"', '"a"', '"\\n"', '"\\u00e9"', '"\\ud800"', "\\", "'",
    '#"', '#"aGk="', '#"aG k"', "=", "`", "```", "`a`", "```\n  x\n  ```",
    "{", "}", "[", "]", "(", ")", ":", ",", "*", ".", "#", "@",
    " ", "\n", "\t", "\r\n", "//", "// c\n", "/",
    "a", "b", "Some", ".None", ".true", "@ref", "x1", "\u00e9",
]
documents = st.lists(st.sampled_from(TOKENS) | st.text(max_size=2), max_size=24).map("".join)


def decode(module, text, **kw):
    try:
        return "ok", module.loads(text, **kw)
    except module.FredDecodeError:
        return "error", None


def from_ref(v):
    """fred-ref values as fred-py values (the Tag classes differ)."""
    if isinstance(v, fred_ref.Tag):
        return fred.Tag(v.name, from_ref(v.value), from_ref(v.meta))
    if isinstance(v, list):
        return [from_ref(x) for x in v]
    if isinstance(v, dict):
        return {k: from_ref(x) for k, x in v.items()}
    return v


def to_ref(v):
    if isinstance(v, fred.Tag):
        return fred_ref.Tag(v.name, to_ref(v.value), to_ref(v.meta))
    if isinstance(v, list):
        return [to_ref(x) for x in v]
    if isinstance(v, dict):
        return {k: to_ref(x) for k, x in v.items()}
    return v


@settings(max_examples=3000)
@given(documents)
@example("[1 2, 3,] * 4")
@example("{a: 1, a: 2} * a: 3 * b: .x (k=1)")
@example("x (a=1 a=2) [`raw`, #\"aGk\"]")
@example("[1e400, -1e-400, 0x_1]")
@example("[1/x]")
@example("{a: 1 /x}")
def test_same_decoding(text):
    status, value = decode(fred, text)
    ref_status, ref_value = decode(fred_ref, text, config=REF)
    assert status == ref_status
    assert same(value, from_ref(ref_value))


names = st.text(string.ascii_letters + "_@", min_size=1, max_size=6).filter(fred.is_name)
keys = st.text(max_size=6) | names
scalars = (
    st.none() | st.booleans() | st.integers() | st.floats() | st.text(max_size=8)
    | st.binary(max_size=8) | st.dates() | st.times()
    | st.datetimes(timezones=st.none() | st.just(dt.timezone.utc))
)
values = st.recursive(
    scalars,
    lambda inner: st.lists(inner, max_size=4)
    | st.dictionaries(keys, inner, max_size=4)
    | st.builds(fred.Tag, names, inner, st.dictionaries(names, inner, max_size=2)),
    max_leaves=12,
)
options = st.fixed_dictionaries({
    "indent": st.none() | st.integers(0, 2),
    "sort_keys": st.booleans(),
    "ensure_ascii": st.booleans(),
    "bare_keys": st.booleans(),
    "commas": st.booleans(),
})


@settings(max_examples=500)
@given(values, options)
def test_same_encoding(value, opts):
    if opts["sort_keys"] and not _sortable(value):
        opts["sort_keys"] = False
    text = fred.dumps(value, **opts)
    assert text == fred_ref.dumps(to_ref(value), config=fred_ref.Config(**opts))
    if not opts["sort_keys"]:
        assert same(fred.loads(text), value)


def _sortable(v):
    if isinstance(v, list):
        return all(map(_sortable, v))
    if isinstance(v, fred.Tag):
        return _sortable(v.value) and _sortable(v.meta)
    if isinstance(v, dict):
        return all(map(_sortable, v.values()))
    return True


def test_nan_roundtrip():
    assert math.isnan(fred.loads(fred.dumps(math.nan)))
