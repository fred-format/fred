"""The expected `.json` files of `test-suite/fred/` write FRED-only values as
envelopes (`{"$tag": ...}`, `{"$date": ...}`). `from_envelope` turns them
into the Python values the decoder returns; `same` compares two values
strictly (bool is not int, nan equals nan)."""

import base64
import datetime as dt
import math
from decimal import Decimal

import fred_ref


def from_envelope(v):
    if isinstance(v, list):
        return [from_envelope(x) for x in v]
    if not isinstance(v, dict):
        return v
    if "$tag" in v:
        meta = {k: from_envelope(x) for k, x in v.get("$meta", {}).items()}
        return fred_ref.Tag(v["$tag"], from_envelope(v["$value"]), meta)
    if len(v) == 1:
        (key, text), = v.items()
        if key in ("$date", "$time", "$datetime"):
            # The decoder reads FRED literals; reuse it for the expected text.
            return fred_ref.loads(text)
        if key == "$bytes":
            return base64.b64decode(text, validate=True)
        if key == "$float":
            return {"inf": math.inf, "-inf": -math.inf, "nan": math.nan}[text]
    return {k: from_envelope(x) for k, x in v.items()}


def same(a, b) -> bool:
    if type(a) is not type(b):
        return False
    if isinstance(a, float):
        return a == b or (math.isnan(a) and math.isnan(b))
    if isinstance(a, Decimal):
        return a == b or (a.is_nan() and b.is_nan())
    if isinstance(a, list):
        return len(a) == len(b) and all(map(same, a, b))
    if isinstance(a, dict):
        return list(a) == list(b) and all(same(a[k], b[k]) for k in a)
    if isinstance(a, fred_ref.Tag):
        return a.name == b.name and same(a.value, b.value) and same(a.meta, b.meta)
    if isinstance(a, dt.datetime):
        return a == b and a.utcoffset() == b.utcoffset()
    return a == b
