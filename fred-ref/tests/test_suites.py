"""The shared suites: JSON conformance and the FRED corpus."""

import json
from decimal import Decimal
from pathlib import Path

import pytest

import fred_ref
from envelope import from_envelope, same

ROOT = Path(__file__).resolve().parents[2]
JSON_SUITE = ROOT / "test-suite" / "json" / "jsontestsuite" / "test_parsing"
VALID_FRED = ROOT / "test-suite" / "json" / "valid-fred.txt"
FRED_SUITE = ROOT / "test-suite" / "fred"

# Valid FRED the default configuration rejects, with the option that
# accepts it. Python cannot represent these values exactly.
NEEDS_CONFIG = {
    "dates-leap-second.fred": fred_ref.Config(leap_second="clamp"),
    "dates-nanoseconds.fred": fred_ref.Config(subsecond="truncate"),
}
# Cases whose value the option changes, so the expected JSON cannot match.
INEXACT = set(NEEDS_CONFIG)
# Valid FRED that Python cannot hold under any option: always an error.
UNSUPPORTED = {"dates-year-zero.fred"}  # datetime.date starts at year 1


def test_grammar_is_the_spec_grammar():
    packaged = Path(fred_ref.__file__).with_name("grammar.lark")
    assert packaged.read_text(encoding="utf-8") == (ROOT / "spec" / "grammar.lark").read_text(encoding="utf-8")


def cases(directory: Path, prefix: str, suffix: str):
    return sorted(p.name for p in directory.iterdir() if p.name.startswith(prefix) and p.suffix == suffix)


def valid_fred_json():
    names = set()
    for line in VALID_FRED.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            names.add(line.split()[0])
    return names


@pytest.mark.parametrize("name", cases(JSON_SUITE, "y_", ".json"))
def test_json_valid(name):
    data = (JSON_SUITE / name).read_bytes()
    expected = json.loads(data, parse_float=Decimal)
    assert same(fred_ref.loads(data, config=fred_ref.Config(decimal=True)), expected)


@pytest.mark.parametrize("name", cases(JSON_SUITE, "n_", ".json"))
def test_json_invalid(name):
    data = (JSON_SUITE / name).read_bytes()
    if name in valid_fred_json():
        fred_ref.loads(data)
    else:
        with pytest.raises(fred_ref.FredDecodeError):
            fred_ref.loads(data)


@pytest.mark.parametrize("name", cases(JSON_SUITE, "i_", ".json"))
def test_json_implementation_defined(name):
    """Either a value or a FredDecodeError, never another exception."""
    try:
        fred_ref.loads((JSON_SUITE / name).read_bytes())
    except fred_ref.FredDecodeError:
        pass


@pytest.mark.parametrize("name", sorted(set(cases(FRED_SUITE / "valid", "", ".fred")) - UNSUPPORTED))
def test_fred_valid(name):
    path = FRED_SUITE / "valid" / name
    config = NEEDS_CONFIG.get(name, fred_ref.Config())
    value = fred_ref.loads(path.read_bytes(), config=config)
    if name in INEXACT:
        return
    expected = from_envelope(json.loads(path.with_suffix(".json").read_text(encoding="utf-8")))
    assert same(value, expected), (value, expected)


@pytest.mark.parametrize("name", sorted(NEEDS_CONFIG.keys() | UNSUPPORTED))
def test_fred_valid_needs_config(name):
    with pytest.raises(fred_ref.FredDecodeError):
        fred_ref.loads((FRED_SUITE / "valid" / name).read_bytes())


@pytest.mark.parametrize("name", cases(FRED_SUITE / "invalid", "", ".fred"))
def test_fred_invalid(name):
    with pytest.raises(fred_ref.FredDecodeError):
        fred_ref.loads((FRED_SUITE / "invalid" / name).read_bytes())
