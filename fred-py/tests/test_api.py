"""The json-compatible API: hooks, options, errors."""

import io
import json
import math
from collections import OrderedDict
from decimal import Decimal

import pytest
from hypothesis import given
from hypothesis import strategies as st

import fred
from fred import FredDecodeError, Tag

json_values = st.recursive(
    st.none() | st.booleans() | st.integers() | st.floats(allow_nan=False, allow_infinity=False) | st.text(),
    lambda inner: st.lists(inner, max_size=4) | st.dictionaries(st.text(max_size=6), inner, max_size=4),
    max_leaves=12,
)
json_options = st.fixed_dictionaries({
    "indent": st.none() | st.integers(0, 3) | st.just("\t"),
    "sort_keys": st.booleans(),
    "ensure_ascii": st.booleans(),
    "separators": st.none() | st.just((",", ":")),
})


@given(json_values, json_options)
def test_json_data_encodes_as_json(value, options):
    assert fred.dumps(value, **options) == json.dumps(value, **options)


@given(json_values)
def test_json_text_decodes_as_json(value):
    text = json.dumps(value)
    assert fred.loads(text) == json.loads(text)


def test_hooks():
    assert fred.loads("{b: 1, a: 2}", object_pairs_hook=list) == [("b", 1), ("a", 2)]
    assert fred.loads("{a: 1} * b: 2", object_pairs_hook=OrderedDict) == OrderedDict(a=1, b=2)
    assert fred.loads("[{a: 1}]", object_hook=len) == [1]
    assert fred.loads("[1.5, 0xff, 1_000]", parse_float=Decimal, parse_int=str) == [Decimal("1.5"), "0xff", "1000"]
    assert fred.loads("[inf, -inf, nan]", parse_constant=str) == ["inf", "-inf", "nan"]
    value = fred.loads("[.None, Some Some 3, x (k=1) 1]", tag_hook=lambda t: (t.name, t.value))
    assert value == [("None", None), ("Some", ("Some", 3)), ("x", 1)]


def test_decimal():
    value = fred.loads("[1.5, 1e400, inf, nan]", parse_float=Decimal, parse_constant=Decimal)
    assert value[:3] == [Decimal("1.5"), Decimal("1e400"), Decimal("Infinity")]
    assert value[3].is_nan()
    assert fred.dumps([Decimal("1.5"), Decimal("-Infinity"), Decimal("NaN")]) == "[1.5, -inf, nan]"


def test_json_behaviors():
    assert fred.loads("[1e400, -1e400]") == [math.inf, -math.inf]
    assert fred.loads('{"a": 1, a: 2}') == {"a": 2}
    assert fred.loads(r'"\ud800"') == "\ud800"
    assert fred.dumps({1: True, None: 2.5, False: 0}) == '{"1": true, "null": 2.5, "false": 0}'
    assert fred.dumps({(1,): 1}, skipkeys=True) == "{}"
    with pytest.raises(ValueError):
        fred.dumps(math.inf, allow_nan=False)


def test_fred_encoding():
    value = {"a": [1, Tag("Some", 2)], "b c": Tag("None"), "d": b"hi"}
    assert fred.dumps(value, bare_keys=True, commas=False) == '{a: [1 Some 2] "b c": .None d: #"aGk="}'
    assert fred.dumps([1, [2]], indent=1, commas=False) == "[\n 1\n [\n  2\n ]\n]"
    assert fred.dumps(Tag("img", None, {"src": "a.png"})) == '.img ("src"="a.png")'


def test_default_and_cls():
    assert fred.dumps({1, 2}, default=sorted) == "[1, 2]"

    class Encoder(fred.FredEncoder):
        def default(self, o):
            return Tag("set", sorted(o))

    assert fred.dumps({2, 1}, cls=Encoder) == "set [1, 2]"
    with pytest.raises(TypeError):
        fred.dumps({1})


def test_circular():
    a = []
    a.append(a)
    with pytest.raises(ValueError, match="Circular"):
        fred.dumps(a)


def test_files():
    out = io.StringIO()
    fred.dump({"a": [1, 2]}, out, bare_keys=True)
    assert out.getvalue() == "{a: [1, 2]}"
    assert fred.load(io.StringIO(out.getvalue())) == {"a": [1, 2]}
    assert fred.load(io.BytesIO(b"[1 2]")) == [1, 2]


def test_raw_decode():
    assert fred.FredDecoder().raw_decode("[1] * 2 rest") == ([1, 2], 7)


def test_error_position():
    with pytest.raises(FredDecodeError) as e:
        fred.loads('{\n  "a": 1,\n  "b": 1 2\n}')
    assert (e.value.lineno, e.value.colno) == (3, 10)
    assert isinstance(e.value, json.JSONDecodeError)


@pytest.mark.parametrize("doc", [b"\xff", "\ufeff{}", "", "[1,,2]", "a", "a ()", ".true", "[NaN]", "1 * 2", "[1/x]", "[1/x 2]", "{a:/x 1}", "[1,/2]"])
def test_rejected_input(doc):
    with pytest.raises(FredDecodeError):
        fred.loads(doc)


def test_deep_nesting_is_an_error():
    with pytest.raises(FredDecodeError, match="depth"):
        fred.loads("[" * 100_000 + "]" * 100_000)


def test_sort_keys_keeps_metadata_order():
    # Regression (fred-py, 2026-12-12): sort_keys also sorted tag metadata,
    # unlike fred-ref; metadata is not an object.
    assert fred.dumps(Tag("x", 1, {"b": 1, "a": 2}), sort_keys=True) == 'x ("b"=1, "a"=2) 1'
