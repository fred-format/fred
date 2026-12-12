"""Python types for FRED values that have no built-in counterpart."""

import json
from dataclasses import dataclass, field
from typing import Any


@dataclass
class Tag:
    """A tagged value: `name (meta) value` (ADR 0005).

    FRED gives tags no meaning. A nullary tag (`.Warn`) is the same value as
    `Warn null`: `Tag("Warn", None)`.
    """

    name: str
    value: Any = None
    meta: dict[str, Any] = field(default_factory=dict)


class FredDecodeError(json.JSONDecodeError):
    """Invalid FRED, or valid FRED that Python cannot hold (year 0, a leap
    second). A `json.JSONDecodeError`, so a `ValueError`, with the same
    attributes: `msg`, `doc`, `pos`, `lineno`, `colno`."""
