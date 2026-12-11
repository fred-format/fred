"""Python types for FRED values that have no built-in counterpart."""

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


class FredDecodeError(ValueError):
    """Invalid FRED, or valid FRED that the configuration does not accept.

    Same attributes as `json.JSONDecodeError`.
    """

    def __init__(self, msg: str, doc: str, pos: int):
        lineno = doc.count("\n", 0, pos) + 1
        colno = pos - doc.rfind("\n", 0, pos)
        super().__init__(f"{msg}: line {lineno} column {colno} (char {pos})")
        self.msg = msg
        self.doc = doc
        self.pos = pos
        self.lineno = lineno
        self.colno = colno

    def __reduce__(self):
        return self.__class__, (self.msg, self.doc, self.pos)
