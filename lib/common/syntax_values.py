"""Scalar spelling and source locations shared by text syntax and adapters."""
from __future__ import annotations

from dataclasses import dataclass
from decimal import Decimal
from functools import lru_cache
import math
import re


Scalar = str | int | float | Decimal | bool | None
ELEMENT_NAME = r"[A-Za-z_][A-Za-z_0-9.-]*"
_NAME = re.compile(ELEMENT_NAME + r"\Z")
_SYMBOL = re.compile(r"[A-Za-z_][A-Za-z_0-9]*\Z")


@lru_cache(maxsize=1024)
def _valid_element_name(kind):
    return _NAME.fullmatch(kind) is not None


@dataclass(frozen=True, slots=True)
class SourceSpan:
    format: str
    start: int
    end: int
    source: str | None = None


@dataclass(frozen=True, slots=True)
class Value:
    value: Scalar
    kind: str
    unit: str = ""
    lexeme: str | None = None
    source: SourceSpan | None = None

    @classmethod
    def of(cls, value: Scalar | Value, *, symbol: bool = False, unit: str = "") -> Value:
        if isinstance(value, Value):
            return value
        if value is None:
            return cls(None, 'null')
        if symbol:
            if not isinstance(value, str) or not _SYMBOL.fullmatch(value):
                raise ValueError("symbols must be identifiers")
            return cls(value, "symbol")
        if isinstance(value, bool):
            return cls(value, "boolean")
        if isinstance(value, str):
            return cls(value, "string")
        if isinstance(value, Decimal) and not value.is_finite():
            raise ValueError("numbers must be finite")
        if isinstance(value, float) and not math.isfinite(value):
            raise ValueError("numbers must be finite")
        if isinstance(value, (int, float, Decimal)):
            if unit not in ("", "%"):
                raise ValueError(f"unsupported numeric unit: {unit!r}")
            return cls(value, "number", unit)
        raise TypeError(f"unsupported value: {type(value).__name__}")
