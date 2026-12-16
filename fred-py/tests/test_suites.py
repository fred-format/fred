"""The shared suites: JSON conformance and the FRED corpus."""

import json
from decimal import Decimal
from pathlib import Path

import pytest

import fred
from envelope import from_envelope, same

ROOT = Path(__file__).resolve().parents[2]
JSON_SUITE = ROOT / "test-suite" / "json" / "jsontestsuite" / "test_parsing"
VALID_FRED = ROOT / "test-suite" / "json" / "valid-fred.txt"
FRED_SUITE = ROOT / "test-suite" / "fred"

# Valid FRED that Python cannot hold: always an error (see README.md).
UNSUPPORTED = {"dates-year-zero.fred", "dates-leap-second.fred", "dates-nanoseconds.fred"}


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
    assert same(fred.loads(data, parse_float=Decimal, parse_constant=Decimal), expected)


@pytest.mark.parametrize("name", cases(JSON_SUITE, "n_", ".json"))
def test_json_invalid(name):
    data = (JSON_SUITE / name).read_bytes()
    if name in valid_fred_json():
        fred.loads(data)
    else:
        with pytest.raises(fred.FredDecodeError):
            fred.loads(data)


@pytest.mark.parametrize("name", cases(JSON_SUITE, "i_", ".json"))
def test_json_implementation_defined(name):
    try:
        fred.loads((JSON_SUITE / name).read_bytes())
    except fred.FredDecodeError:
        pass


@pytest.mark.parametrize("name", sorted(set(cases(FRED_SUITE / "valid", "", ".fred")) - UNSUPPORTED))
def test_fred_valid(name):
    path = FRED_SUITE / "valid" / name
    value = fred.loads(path.read_bytes())
    expected = from_envelope(json.loads(path.with_suffix(".json").read_text(encoding="utf-8")))
    assert same(value, expected)


@pytest.mark.parametrize("name", sorted(UNSUPPORTED))
def test_fred_unsupported(name):
    with pytest.raises(fred.FredDecodeError):
        fred.loads((FRED_SUITE / "valid" / name).read_bytes())


@pytest.mark.parametrize("name", cases(FRED_SUITE / "invalid", "", ".fred"))
def test_fred_invalid(name):
    with pytest.raises(fred.FredDecodeError):
        fred.loads((FRED_SUITE / "invalid" / name).read_bytes())
