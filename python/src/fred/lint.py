"""FRED linter: reports what is valid FRED but risky or not portable.

The spec (`spec/fred.md`) leaves these to tools: characters that change
how a document is displayed (section 15), repeated keys (4), numbers a
binary64 reader cannot hold (6), lone surrogates (8.2), temporal values
many parsers cannot hold (10), non-canonical base64 (11) and appends that
do not start a line (14). A document that is not valid FRED gets a single
`syntax-error`.
"""

import base64
import bisect
import json
import re
from dataclasses import dataclass
from decimal import Decimal

from lark import Token, Tree
from lark.exceptions import UnexpectedCharacters, UnexpectedInput

from . import checks
from .decoder import PARSER

BIDI = {
    "\u202a": "LEFT-TO-RIGHT EMBEDDING",
    "\u202b": "RIGHT-TO-LEFT EMBEDDING",
    "\u202c": "POP DIRECTIONAL FORMATTING",
    "\u202d": "LEFT-TO-RIGHT OVERRIDE",
    "\u202e": "RIGHT-TO-LEFT OVERRIDE",
    "\u2066": "LEFT-TO-RIGHT ISOLATE",
    "\u2067": "RIGHT-TO-LEFT ISOLATE",
    "\u2068": "FIRST STRONG ISOLATE",
    "\u2069": "POP DIRECTIONAL ISOLATE",
}

# Characters that render as nothing. U+200C and U+200D are left out:
# emoji sequences and several scripts need them. Raw C0 controls can only
# appear in comments (tab is fine); C1 controls anywhere.
INVISIBLE = re.compile("[\x00-\x08\x0b\x0c\x0e-\x1f\x7f-\x9f\u00ad\u180e\u200b\u2060-\u2064\ufeff]")

MAX_SAFE_INTEGER = 2**53 - 1
MAX_FLOAT_DIGITS = 17
MAX_FRACTION_DIGITS = 9  # nanoseconds: the finest most languages hold

_ESCAPE = re.compile(r"\\(u[0-9a-fA-F]{4}|.)")
_WHERE = {"STRING": "a string", "RAW": "a string", "COMMENT": "a comment", "NAME": "an identifier", "VOID": "an identifier"}


@dataclass(frozen=True)
class Diagnostic:
    code: str
    message: str
    pos: int
    line: int
    column: int

    def __str__(self) -> str:
        return f"{self.line}:{self.column}: {self.code}: {self.message}"


def lint(s: str | bytes) -> list[Diagnostic]:
    """Diagnostics for a FRED document, in text order."""
    if isinstance(s, bytes):
        try:
            s = s.decode("utf-8")
        except UnicodeDecodeError as e:
            return [Diagnostic("syntax-error", f"invalid UTF-8 ({e.reason})", 0, 1, 1)]
    return _Linter(s).run()


class _Linter:
    def __init__(self, doc: str):
        self.doc = doc
        self.out: list[Diagnostic] = []

    def report(self, code: str, message: str, pos: int) -> None:
        line = self.doc.count("\n", 0, pos) + 1
        column = pos - (self.doc.rfind("\n", 0, pos) + 1) + 1
        self.out.append(Diagnostic(code, message, pos, line, column))

    def run(self) -> list[Diagnostic]:
        text = self.doc
        bom = text.startswith("\ufeff")
        if bom:
            text = " " + text[1:]  # parsers may ignore a leading BOM
        try:
            tree = PARSER.parse(text)
            self.tokens = list(PARSER.lex(text, dont_ignore=True))
        except UnexpectedInput as e:
            self.report("syntax-error", *_describe(e, text))
            return self.out
        self.starts = [t.start_pos for t in self.tokens]
        self.walk(tree)
        errors = [d for d in self.out if d.code == "syntax-error"]
        if errors:
            return errors[:1]
        if bom:
            self.report("bom", "byte order mark at the start; writers must not add one", 0)
        self.characters(1 if bom else 0)
        self.appends()
        self.out.sort(key=lambda d: d.pos)
        return self.out

    # --- characters -----------------------------------------------------

    def where(self, pos: int) -> str:
        i = bisect.bisect_right(self.starts, pos) - 1
        return _WHERE.get(self.tokens[i].type, "the document") if i >= 0 else "the document"

    def characters(self, start: int) -> None:
        for i in range(start, len(self.doc)):
            c = self.doc[i]
            if c in BIDI:
                self.report(
                    "bidi-control",
                    f"U+{ord(c):04X} {BIDI[c]} in {self.where(i)} can make the text display differently from how it parses",
                    i,
                )
            elif INVISIBLE.match(c):
                self.report("invisible-char", f"invisible character U+{ord(c):04X} in {self.where(i)}", i)

    def appends(self) -> None:
        for token in self.tokens:
            if token.type == "STAR":
                pos = token.start_pos
                line_start = self.doc.rfind("\n", 0, pos) + 1
                if self.doc[line_start:pos].strip(" \t"):
                    self.report("append-same-line", "start each append (`*`) on its own line", pos)

    # --- values ---------------------------------------------------------

    def walk(self, tree: Tree) -> None:
        for node in tree.iter_subtrees():
            check = getattr(self, f"on_{node.data}", None)
            if check:
                check(node)

    def on_object(self, node: Tree) -> None:
        self.unique(node, "key")

    def on_meta(self, node: Tree) -> None:
        self.unique(node, "metadata key")

    def unique(self, node: Tree, what: str) -> None:
        seen = set()
        for pair in node.children:
            key = pair.children[0]
            token = key.children[0]
            name = _string(token) if key.data == "string" else str(token)
            if name in seen:
                self.report("duplicate-key", f"repeated {what} {name!r}; the last one wins", token.start_pos)
            seen.add(name)

    def on_string(self, node: Tree) -> None:
        token: Token = node.children[0]
        if token.type == "RAW":  # no escapes; only the multiline form to check
            try:
                checks.raw_content(str(token))
            except ValueError as e:
                self.report("syntax-error", str(e), token.start_pos)
            return
        escapes = list(_ESCAPE.finditer(token))
        for i, m in enumerate(escapes):
            unit = _unit(m)
            if unit is None:
                continue
            if 0xD800 <= unit <= 0xDBFF:
                nxt = escapes[i + 1] if i + 1 < len(escapes) else None
                low = _unit(nxt) if nxt and nxt.start() == m.end() else None
                if low is not None and 0xDC00 <= low <= 0xDFFF:
                    continue
            elif 0xDC00 <= unit <= 0xDFFF:
                prev = escapes[i - 1] if i else None
                high = _unit(prev) if prev and prev.end() == m.start() else None
                if high is not None and 0xD800 <= high <= 0xDBFF:
                    continue
            else:
                continue
            self.report("lone-surrogate", f"\\{m.group(1)} is a lone surrogate", token.start_pos + m.start())

    def on_number(self, node: Tree) -> None:
        token: Token = node.children[0]
        text = str(token).replace("_", "")
        if text[:2] in ("0x", "0o", "0b") or not any(c in text for c in ".eE"):
            if abs(int(text, 0)) > MAX_SAFE_INTEGER:
                self.report("number-precision", "integer beyond ±(2^53 - 1) loses precision as a binary64 float", token.start_pos)
            return
        value = float(text)
        if value in (float("inf"), float("-inf")):
            self.report("number-precision", "number overflows a binary64 float", token.start_pos)
        elif value == 0 and Decimal(text) != 0:
            self.report("number-precision", "number underflows to 0 as a binary64 float", token.start_pos)
        elif _significant_digits(text) > MAX_FLOAT_DIGITS:
            self.report("number-precision", f"more than {MAX_FLOAT_DIGITS} significant digits lose precision as a binary64 float", token.start_pos)

    def on_date(self, node: Tree) -> None:
        token: Token = node.children[0]
        self.date(token, str(token))

    def on_time(self, node: Tree) -> None:
        token: Token = node.children[0]
        self.time(token, str(token))

    def on_datetime(self, node: Tree) -> None:
        token: Token = node.children[0]
        date, clock, offset = checks.split_datetime(str(token))
        self.date(token, date)
        self.time(token, clock)
        if offset is not None:
            if error := checks.offset_error(offset):
                self.report("syntax-error", f"invalid date-time: {error}", token.start_pos)
            elif offset == "-00:00":
                self.report("date-portability", "offset -00:00 means unknown offset; many parsers read it as UTC", token.start_pos)

    def date(self, token: Token, text: str) -> None:
        if error := checks.date_error(text):
            self.report("syntax-error", f"invalid date: {error}", token.start_pos)
        elif text.startswith("0000"):
            self.report("date-portability", "year 0000 is out of range in many languages", token.start_pos)

    def time(self, token: Token, text: str) -> None:
        if error := checks.time_error(text):
            self.report("syntax-error", f"invalid time: {error}", token.start_pos)
            return
        _, _, second, frac = checks.TIME.fullmatch(text).groups()
        if second == "60":
            self.report("date-portability", "leap second; most languages cannot hold second 60", token.start_pos)
        if frac and len(frac.rstrip("0")) > MAX_FRACTION_DIGITS:
            self.report("date-portability", f"fraction of a second beyond {MAX_FRACTION_DIGITS} digits", token.start_pos)

    def on_bytes(self, node: Tree) -> None:
        token: Token = node.children[0]
        body = checks.base64_body(str(token))
        if error := checks.bytes_error(body):
            self.report("syntax-error", error, token.start_pos)
            return
        data = body.rstrip("=")
        canonical = base64.b64encode(base64.b64decode(data + "=" * (-len(data) % 4))).decode()
        if len(body) % 4:
            self.report("bytes-canonical", "base64 without padding", token.start_pos)
        elif body != canonical:
            self.report("bytes-canonical", "unused bits of the last base64 character are not zero", token.start_pos)


def _string(token: Token) -> str:
    """The string a STRING or RAW token denotes; RAW is valid here."""
    if token.type == "RAW":
        try:
            return checks.raw_content(str(token))
        except ValueError:
            return str(token)
    return json.loads(token)


def _unit(m: re.Match | None) -> int | None:
    """The code unit of a `\\uXXXX` escape, None for other escapes."""
    if m is None or not m.group(1).startswith("u") or len(m.group(1)) != 5:
        return None
    return int(m.group(1)[1:], 16)


def _significant_digits(text: str) -> int:
    mantissa = re.split("[eE]", text)[0].lstrip("-").replace(".", "")
    return len(mantissa.strip("0"))


def _describe(e: UnexpectedInput, text: str) -> tuple[str, int]:
    """Message and position of a Lark error."""
    if isinstance(e, UnexpectedCharacters):
        return f"unexpected character {text[e.pos_in_stream]!r}", e.pos_in_stream
    token = getattr(e, "token", None)
    if token is None or token.type == "$END":
        return "unexpected end of input", len(text)
    return f"unexpected {str(token)!r}", token.start_pos
