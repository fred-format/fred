"""FRED value scanner, ported from `json/scanner.py` (`py_make_scanner`).

`make_scanner(context)` returns `scan_once(string, idx)`, which decodes the
value that starts at `idx` and returns `(value, end)`, or raises
`StopIteration(idx)` when no value starts there. The regular expressions
are the lexical rules of `spec/grammar.lark`.

Derived from CPython's Lib/json/scanner.py, Copyright (c) 2001 Python
Software Foundation, under the PSF License Agreement (see LICENSE-PSF.txt).
Changes: the FRED values (raw strings, bytes, dates and times, tags,
`inf`/`-inf`/`nan`, digit separators and integer bases); no C accelerator.
"""

import re

# A scalar ends at whitespace, a comma, a structural character, the start
# of a comment or the end of the input (spec/grammar.lark).
END = r"(?=[ \t\n\r,{}\[\]:/()=*]|\Z)"
END_CHARS = frozenset(" \t\n\r,{}[]:/()=*") | {""}

# ADR 0011: `_` between digits, and 0x/0o/0b for non-negative integers.
# Group 1 is the fraction, group 2 the exponent.
NUMBER_RE = re.compile(
    r"(?:0x[0-9a-fA-F](?:_?[0-9a-fA-F])*|0o[0-7](?:_?[0-7])*|0b[01](?:_?[01])*"
    r"|-?(?:0|[1-9](?:_?[0-9])*)(\.[0-9](?:_?[0-9])*)?([eE][+-]?[0-9](?:_?[0-9])*)?)" + END
)

# ADR 0008: `inf`, `-inf`, `nan` next to the JSON keywords.
CONSTANT_RE = re.compile(r"(?:true|false|null|inf|-inf|nan)" + END)
KEYWORDS = frozenset({"true", "false", "null", "inf", "nan"})

# ADR 0007: RFC 3339 shapes; the decoder checks the ranges.
DATETIME_RE = re.compile(
    r"([0-9]{4}-[0-9]{2}-[0-9]{2})[Tt]([0-9]{2}:[0-9]{2}:[0-9]{2}(?:\.[0-9]+)?)"
    r"([Zz]|[+-][0-9]{2}:[0-9]{2})?" + END
)
DATE_RE = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}" + END)
TIME_RE = re.compile(r"[0-9]{2}:[0-9]{2}:[0-9]{2}(?:\.[0-9]+)?" + END)

# ADR 0007: base64 bytes, JSON whitespace ignored.
BYTES_RE = re.compile(r'#"([A-Za-z0-9+/= \t\n\r]*)"')

# ADR 0009: backtick fences; raw C0 controls other than tab and newline
# are errors (CR only before LF).
RAW_RE = re.compile(r"(?P<fence>`+)(?!`)(?:[^\x00-\x08\x0b-\x1f]|\r\n)*?(?<!`)(?P=fence)(?!`)")

# ADR 0003: identifiers by exclusion. Never whitespace, controls, the
# delimiters and `\`; not at the start: digits, `+ - .` and the sigils.
_EXCLUDED = r"\x00-\x20\x7f-\xa0\u1680\u2000-\u200b\u2028\u2029\u202f\u205f\u3000\ufeff{}\[\]:,\"'/()=;*\\`"
NAME_RE = re.compile(rf"[^{_EXCLUDED}0-9+\-.#$!?&|<>~%^][^{_EXCLUDED}]*")
VOID_RE = re.compile(rf"\.({NAME_RE.pattern})")


def make_scanner(context):
    parse_object = context.parse_object
    parse_array = context.parse_array
    parse_string = context.parse_string
    parse_raw = context.parse_raw
    parse_bytes = context.parse_bytes
    parse_meta = context.parse_meta
    parse_date = context.parse_date
    parse_time = context.parse_time
    parse_datetime = context.parse_datetime
    parse_float = context.parse_float
    parse_int = context.parse_int
    parse_constant = context.parse_constant
    object_hook = context.object_hook
    object_pairs_hook = context.object_pairs_hook
    make_tag = context.make_tag
    memo = context.memo
    skip = context.skip
    error = context.error
    match_number = NUMBER_RE.match
    match_constant = CONSTANT_RE.match
    _END = END_CHARS
    match_name = NAME_RE.match

    def _scan_once(string, idx):
        try:
            nextchar = string[idx]
        except IndexError:
            raise StopIteration(idx) from None

        if nextchar == '"':
            return parse_string(string, idx + 1)
        elif nextchar == "{":
            return parse_object((string, idx + 1), _scan_once, object_hook, object_pairs_hook, memo)
        elif nextchar == "[":
            return parse_array((string, idx + 1), _scan_once)
        elif nextchar == "`":
            return parse_raw(string, idx)
        elif nextchar == "#":
            return parse_bytes(string, idx)
        elif nextchar == ".":
            return _void(string, idx)

        # As in `json`, the keywords are compared as slices.
        if nextchar == "n":
            if string[idx:idx + 4] == "null" and string[idx + 4:idx + 5] in _END:
                return None, idx + 4
            if string[idx:idx + 3] == "nan" and string[idx + 3:idx + 4] in _END:
                return parse_constant("nan"), idx + 3
        elif nextchar == "t":
            if string[idx:idx + 4] == "true" and string[idx + 4:idx + 5] in _END:
                return True, idx + 4
        elif nextchar == "f":
            if string[idx:idx + 5] == "false" and string[idx + 5:idx + 6] in _END:
                return False, idx + 5

        # A date or time wins over the number it starts with (`12` in
        # `12:00:00`, where `:` ends a scalar).
        if "0" <= nextchar <= "9" and (string[idx + 4:idx + 5] == "-" or string[idx + 2:idx + 3] == ":"):
            m = DATETIME_RE.match(string, idx)
            if m is not None:
                return parse_datetime(string, idx, *m.groups()), m.end()
            m = DATE_RE.match(string, idx)
            if m is not None:
                return parse_date(string, idx, m.group()), m.end()
            m = TIME_RE.match(string, idx)
            if m is not None:
                return parse_time(string, idx, m.group()), m.end()

        m = match_number(string, idx)
        if m is not None:
            text = m.group()
            if "_" in text:
                text = text.replace("_", "")
            if m.group(1) or m.group(2):
                return parse_float(text), m.end()
            try:
                return parse_int(text), m.end()
            except ValueError as e:  # over sys.get_int_max_str_digits()
                error(str(e), string, idx)

        if nextchar in "i-":
            m = match_constant(string, idx)
            if m is not None:
                return parse_constant(m.group()), m.end()

        m = match_name(string, idx)
        if m is not None and m.group() not in KEYWORDS:
            return _tag(string, m.group(), m.end())
        raise StopIteration(idx)

    def _tag(string, name, end):
        """`name (meta) value` (ADR 0005)."""
        meta, end = _meta(string, skip(string, end))
        try:
            value, end = _scan_once(string, end)
        except StopIteration as err:
            error("Expecting value", string, err.value)
        return make_tag(name, value, meta), end

    def _void(string, idx):
        """`.name (meta)`, the same value as `name (meta) null`."""
        m = VOID_RE.match(string, idx)
        if m is None or m.group(1) in KEYWORDS:
            raise StopIteration(idx)
        end = m.end()
        after = skip(string, end)
        if string[after:after + 1] == "(":
            end = after
        meta, end = _meta(string, end)
        return make_tag(m.group(1), None, meta), end

    def _meta(string, end):
        if string[end:end + 1] != "(":
            return {}, end
        pairs, end = parse_meta(string, end + 1, _scan_once, memo)
        return dict(pairs), skip(string, end)

    def scan_once(string, idx):
        try:
            return _scan_once(string, idx)
        finally:
            memo.clear()

    return scan_once
