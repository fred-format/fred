"""Value rules the grammar leaves to implementations (spec sections 7.1, 10
and 11): the multiline raw string form, date and time ranges, and base64
lengths and padding.

Each check takes the token text and returns an error message, or None when
the value is valid FRED. Whether Python can hold a valid value (year 0,
second 60) is a separate question, answered by the decoder.
"""

import calendar
import re

WS = re.compile(r"[ \t\n\r]")
TIME = re.compile(r"(\d\d):(\d\d):(\d\d)(?:\.(\d+))?")


def raw_content(token: str) -> str:
    """The string a RAW token denotes (ADR 0009). Raises ValueError when
    the multiline form is broken."""
    fence = len(token) - len(token.lstrip("`"))
    body = token[fence:-fence]
    if "\n" not in body:
        return body
    body = body.replace("\r\n", "\n")
    if not body.startswith("\n"):
        raise ValueError("a raw string with newlines must start with a newline after the fence")
    *lines, indent = body[1:].split("\n")
    if indent.strip(" \t"):
        raise ValueError("the closing fence of a multiline raw string must be on its own line")
    out = []
    for line in lines:
        if line.startswith(indent):
            out.append(line[len(indent):])
        elif line.strip(" \t"):
            raise ValueError("raw string line not indented like the closing fence")
        else:
            out.append("")
    return "\n".join(out)


def date_error(text: str) -> str | None:
    """`YYYY-MM-DD`, proleptic Gregorian, years 0000 to 9999."""
    year, month, day = int(text[:4]), int(text[5:7]), int(text[8:10])
    if not 1 <= month <= 12:
        return "month out of range"
    if not 1 <= day <= calendar.monthrange(year, month)[1]:
        return "day out of range"
    return None


def time_error(text: str) -> str | None:
    """`hh:mm:ss[.frac]`; second 60 is a leap second."""
    match = TIME.fullmatch(text)
    assert match, "the grammar checks the shape"
    hour, minute, second, _ = match.groups()
    if int(hour) > 23:
        return "hour out of range"
    if int(minute) > 59:
        return "minute out of range"
    if int(second) > 60:
        return "second out of range"
    return None


def offset_error(text: str) -> str | None:
    """`Z`, `z` or `+hh:mm`/`-hh:mm`."""
    if text in ("Z", "z"):
        return None
    if int(text[1:3]) > 23 or int(text[4:6]) > 59:
        return "offset out of range"
    return None


def split_datetime(text: str) -> tuple[str, str, str | None]:
    """Date, time and offset (None for a local date-time) of a DATETIME."""
    date, rest = text[:10], text[11:]
    if rest[-1] in "Zz":
        return date, rest[:-1], rest[-1]
    if len(rest) > 6 and rest[-6] in "+-":
        return date, rest[:-6], rest[-6:]
    return date, rest, None


def base64_body(token: str) -> str:
    """The base64 text of a BYTES token `#"..."`, without whitespace."""
    return WS.sub("", token[2:-1])


def bytes_error(body: str) -> str | None:
    """Padding is optional; when present it completes the last group."""
    data = body.rstrip("=")
    if "=" in data or (data != body and (len(body) % 4 or len(body) - len(data) > 2)):
        return "invalid base64 padding"
    if len(data) % 4 == 1:
        return "invalid base64 length"
    return None
