"""Documented behaviors of the reference implementation.

FRED fixes the syntax; some mappings to Python values have more than one
reasonable answer (how to read `1.5`, what to do with `1e400`). Each one is
an option here. The defaults favor precision: a conversion that would lose
information is an error unless an option allows it.
"""

from collections.abc import Callable
from dataclasses import dataclass
from typing import Any, Literal

from .types import Tag


@dataclass(frozen=True, kw_only=True)
class Config:
    # --- decoding -----------------------------------------------------

    decimal: bool = False
    """Read numbers with a fraction or exponent as `decimal.Decimal`
    instead of `float`. Integers are always `int`. With `decimal`, `inf`,
    `-inf` and `nan` are `Decimal("Infinity")`, `Decimal("-Infinity")` and
    `Decimal("NaN")`."""

    float_out_of_range: Literal["error", "round"] = "error"
    """A number too large for a float (`1e400`) or that rounds to zero
    (`1e-400`). `"error"` rejects it; `"round"` keeps the IEEE 754 result
    (`inf`, `0.0`), as Python's `json` does. Ignored with `decimal`."""

    duplicate_keys: Literal["last", "error"] = "last"
    """A key repeated in one object or one metadata block. `"last"` keeps
    the last value, as Python's `json` does. Appends in a stream (`* k: v`)
    always replace earlier keys (ADR 0006)."""

    lone_surrogates: Literal["keep", "error"] = "keep"
    """`"\\ud800"` without its pair. `"keep"` returns a `str` with the lone
    surrogate, as Python's `json` does; `"error"` rejects it."""

    subsecond: Literal["error", "truncate"] = "error"
    """Fractional seconds beyond microseconds (`12:00:00.123456789`),
    which `datetime` cannot hold. `"truncate"` drops the extra digits."""

    leap_second: Literal["error", "clamp"] = "error"
    """Second 60 (`23:59:60`), valid in RFC 3339 but not in `datetime`.
    `"clamp"` reads it as second 59 with 999999 microseconds."""

    tag_hook: Callable[[Tag], Any] | None = None
    """Called with each decoded `Tag`, innermost first; its result replaces
    the tag. Lets an application give tags a meaning (ADR 0005)."""

    # --- encoding -----------------------------------------------------

    indent: int | str | None = None
    """As in `json.dumps`: `None` writes one line, an int or string
    indents nested values on new lines."""

    sort_keys: bool = False
    """Write object keys in sorted order."""

    ensure_ascii: bool = True
    """Escape non-ASCII characters in strings, as `json.dumps` does."""

    bare_keys: bool = False
    """Write keys that are valid identifiers without quotes (ADR 0003)."""

    commas: bool = True
    """Separate items with commas. Without them, items are separated by a
    space or a new line (ADR 0004)."""


DEFAULT = Config()
