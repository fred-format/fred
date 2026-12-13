#!/usr/bin/env python3
"""Write data/nokeyquotes/: the benchmark corpus with the quotes of every key
that is a valid identifier (ADR 0003) replaced by spaces. Same size in bytes,
so times compare directly with the original corpus. Stdlib only."""

import re
from pathlib import Path

DATA = Path(__file__).resolve().parents[1] / "data"

# ADR 0003, as in spec/grammar.lark (NAME), on the raw string content; a key
# with an escape is never unquoted.
EXCLUDED = (
    r"\x00-\x20\x7f-\xa0\u1680\u2000-\u200b\u2028\u2029\u202f\u205f\u3000\ufeff"
    r"{}\[\]:,\"'\/()=;*\\`"
)
IDENTIFIER = re.compile(rf"[^{EXCLUDED}0-9+\-.#$!?&|<>~%^][^{EXCLUDED}]*")


def unquote_keys(doc: bytes) -> bytes:
    text = doc.decode()
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        if text[i] != '"':
            i += 1
            continue
        start = i
        i += 1
        while text[i] != '"':
            i += 2 if text[i] == "\\" else 1
        end = i  # closing quote
        i += 1
        j = i
        while j < n and text[j] in " \t\n\r":
            j += 1
        if j < n and text[j] == ":" and IDENTIFIER.fullmatch(text[start + 1 : end]):
            out[start] = out[end] = " "
    return "".join(out).encode()


def main():
    target = DATA / "nokeyquotes"
    target.mkdir(exist_ok=True)
    for src in sorted(DATA.glob("*.json")):
        dst = target / src.name
        if not dst.exists():
            dst.write_bytes(unquote_keys(src.read_bytes()))


if __name__ == "__main__":
    main()
