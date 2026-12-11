#!/usr/bin/env python3
"""Write data/nocommas/: the benchmark corpus with every comma outside a
string replaced by a space (ADR 0004). Same size in bytes, so times compare
directly with the original corpus. Stdlib only."""

from pathlib import Path

DATA = Path(__file__).resolve().parents[1] / "data"


def strip_commas(doc: bytes) -> bytes:
    out = bytearray(doc)
    in_string = escaped = False
    for i, b in enumerate(doc):
        if in_string:
            if escaped:
                escaped = False
            elif b == 0x5C:  # backslash
                escaped = True
            elif b == 0x22:
                in_string = False
        elif b == 0x22:
            in_string = True
        elif b == 0x2C:
            out[i] = 0x20
    return bytes(out)


def main():
    target = DATA / "nocommas"
    target.mkdir(exist_ok=True)
    for src in sorted(DATA.glob("*.json")):
        dst = target / src.name
        if not dst.exists():
            dst.write_bytes(strip_commas(src.read_bytes()))


if __name__ == "__main__":
    main()
