"""FRED (Flexible REpresentation of Data): reference implementation.

The API mirrors the standard `json` module: `loads`/`load`/`dumps`/`dump`,
plus `FredDecoder` and `FredEncoder`. Behaviors that have more than one
reasonable answer are options of `Config`. `lint` reports what is valid
FRED but risky or not portable.
"""

from typing import IO, Any

from .config import DEFAULT, Config
from .decoder import FredDecoder
from .encoder import FredEncoder, is_name
from .lint import Diagnostic, lint
from .types import FredDecodeError, Tag

__all__ = [
    "Config", "Diagnostic", "FredDecodeError", "FredDecoder", "FredEncoder", "Tag",
    "dump", "dumps", "is_name", "lint", "load", "loads",
]


def loads(s: str | bytes | bytearray, *, config: Config = DEFAULT) -> Any:
    return FredDecoder(config).decode(s)


def load(fp: IO, *, config: Config = DEFAULT) -> Any:
    return loads(fp.read(), config=config)


def dumps(obj: Any, *, config: Config = DEFAULT) -> str:
    return FredEncoder(config).encode(obj)


def dump(obj: Any, fp: IO[str], *, config: Config = DEFAULT) -> None:
    for chunk in FredEncoder(config).iterencode(obj):
        fp.write(chunk)
