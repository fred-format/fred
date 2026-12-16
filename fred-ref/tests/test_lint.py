"""The linter: one case per rule, the shared suites, and the CLI."""

import pytest

import fred_ref
from fred_ref.__main__ import main
from fred_ref.lint import BIDI, INVISIBLE
from test_suites import FRED_SUITE, JSON_SUITE, cases, valid_fred_json


def codes(doc):
    return [(d.code, d.line, d.column) for d in fred_ref.lint(doc)]


@pytest.mark.parametrize(
    "doc, expected",
    [
        # Section 15: display tricks.
        ('{"x": "\u202eabc"}', [("bidi-control", 1, 8)]),
        ("1 // \u2066 c", [("bidi-control", 1, 6)]),
        ("{a\u202eb: 1}", [("bidi-control", 1, 3)]),
        ('["\u200b" "\u0085"]', [("invisible-char", 1, 3), ("invisible-char", 1, 7)]),
        ("1 // \x01", [("invisible-char", 1, 6)]),
        ('["\U0001f468\u200d\U0001f469"]', []),  # joiners stay allowed
        ('"\\u202e"', []),  # an escape is visible
        ("\ufeff{}", [("bom", 1, 1)]),
        # Section 4: repeated keys.
        ('{a: 1, "a": 2}', [("duplicate-key", 1, 8)]),
        ("t (k=1 k=2) 1", [("duplicate-key", 1, 8)]),
        ("{a: {a: 1}}", []),
        ("{} * a: 1\n* a: 2", [("append-same-line", 1, 4)]),
        # Section 8.2: lone surrogates.
        ('["\\ud800", "\\udc00x"]', [("lone-surrogate", 1, 3), ("lone-surrogate", 1, 13)]),
        ('["\\ud83d\\ude00", "\\\\ud800"]', []),
        # Section 6: numbers a binary64 reader cannot hold.
        ("[9007199254740992 -9007199254740992]", [("number-precision", 1, 2), ("number-precision", 1, 19)]),
        ("[9007199254740991 0.1 1.000000000000000000000]", []),
        ("[1e400 1e-400]", [("number-precision", 1, 2), ("number-precision", 1, 8)]),
        ("1.2345678901234567890", [("number-precision", 1, 1)]),
        # Section 10: temporal values many parsers cannot hold.
        ("0000-01-01", [("date-portability", 1, 1)]),
        ("23:59:60", [("date-portability", 1, 1)]),
        ("00:00:00.1234567891", [("date-portability", 1, 1)]),
        ("00:00:00.123456789000", []),
        ("2024-01-01T00:00:00-00:00", [("date-portability", 1, 1)]),
        # Section 11: canonical base64.
        ('#"YQ"', [("bytes-canonical", 1, 1)]),
        ('#"YR=="', [("bytes-canonical", 1, 1)]),
        ('#"YQ=="', []),
        # Raw strings have no escapes.
        ("`\\ud800`", []),
        ('{`a`: 1, "a": 2}', [("duplicate-key", 1, 10)]),
        ("```\n x\n  ```", [("syntax-error", 1, 1)]),
        # Section 14: appends.
        ("[1] * 2", [("append-same-line", 1, 5)]),
        ("[]\n* 1\n  * 2 // x", []),
        # Invalid FRED: one syntax error, nothing else.
        ("[1,,2]", [("syntax-error", 1, 4)]),
        ('["\u202e", 2023-02-29]', [("syntax-error", 1, 7)]),
        ("[", [("syntax-error", 1, 2)]),
        ("{a\u200bb: 1}", [("syntax-error", 1, 3)]),
        (b"\xff", [("syntax-error", 1, 1)]),
    ],
)
def test_rules(doc, expected):
    assert codes(doc) == expected


@pytest.mark.parametrize("name", cases(FRED_SUITE / "valid", "", ".fred"))
def test_fred_valid_has_no_syntax_error(name):
    assert "syntax-error" not in {d.code for d in fred_ref.lint((FRED_SUITE / "valid" / name).read_bytes())}


@pytest.mark.parametrize("name", cases(FRED_SUITE / "invalid", "", ".fred"))
def test_fred_invalid_is_a_syntax_error(name):
    assert [d.code for d in fred_ref.lint((FRED_SUITE / "invalid" / name).read_bytes())] == ["syntax-error"]


@pytest.mark.parametrize("name", cases(JSON_SUITE, "y_", ".json") + cases(JSON_SUITE, "n_", ".json"))
def test_json_suite(name):
    found = {d.code for d in fred_ref.lint((JSON_SUITE / name).read_bytes())}
    valid = name.startswith("y_") or name in valid_fred_json()
    assert ("syntax-error" in found) != valid


def test_cli(tmp_path, capsys):
    clean, risky = tmp_path / "clean.fred", tmp_path / "risky.fred"
    clean.write_text("{a: 1}", encoding="utf-8")
    risky.write_text("{a: 1, a: 2}", encoding="utf-8")
    assert main(["lint", str(clean)]) == 0
    assert main(["lint", str(clean), str(risky)]) == 1
    assert capsys.readouterr().out == f"{risky}:1:8: duplicate-key: repeated key 'a'; the last one wins\n"
    assert main(["lint", str(tmp_path / "missing.fred")]) == 2


def test_sources_have_no_invisible_characters():
    """Code and docs write invisible and bidi characters as escapes, so a
    reviewer sees them. Only the suite data under `test-suite/` has them raw."""
    root = FRED_SUITE.parents[1]
    files = [p for d in ("fred-ref/src", "fred-ref/tests", "fred-py/src", "fred-py/tests", "spec", "dev") for p in (root / d).rglob("*") if p.suffix in {".py", ".md", ".lark"}]
    files += [root / "README.md", root / "AGENTS.md"]
    found = [
        f"{p.relative_to(root)}:{n}"
        for p in files
        for n, line in enumerate(p.read_text(encoding="utf-8").splitlines(), 1)
        if INVISIBLE.search(line) or any(c in BIDI for c in line)
    ]
    assert found == []
