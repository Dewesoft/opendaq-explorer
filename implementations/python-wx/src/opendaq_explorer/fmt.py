"""Number, time and axis formatting shared by the readouts, fields and charts."""

from __future__ import annotations

import math
import time
from datetime import datetime


def sig(value: float, digits: int = 6) -> str:
    """A value with `digits` significant figures, trailing zeros stripped."""
    if value != value:
        return "NaN"
    if math.isinf(value):
        return "∞" if value > 0 else "-∞"
    if value == 0:
        return "0"
    text = f"{value:.{digits}g}"
    if "e" in text:
        mant, exp = text.split("e")
        if "." in mant:
            mant = mant.rstrip("0").rstrip(".")
        return f"{mant}e{int(exp)}"
    if "." in text:
        text = text.rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


def with_unit(value: float, unit: str, digits: int = 6) -> str:
    return f"{sig(value, digits)} {unit}" if unit else sig(value, digits)


def plain_number(value: float) -> str:
    """A number with no more precision than it carries: -100 reads -100, not -100.0."""
    if float(value).is_integer() and abs(value) < 1e15:
        return str(int(value))
    return sig(value, 12)


def time_of_day(seconds: float) -> str:
    """Absolute time in the local time zone with millisecond precision."""
    if not math.isfinite(seconds):
        return ""
    whole = math.floor(seconds)
    ms = int(round((seconds - whole) * 1000))
    if ms == 1000:
        whole += 1
        ms = 0
    lt = time.localtime(whole)
    return f"{lt.tm_hour:02d}:{lt.tm_min:02d}:{lt.tm_sec:02d}.{ms:03d}"


def seconds_ms(seconds: float) -> str:
    """Seconds and milliseconds only, for travelling time ticks."""
    whole = math.floor(seconds + 1e-9)
    ms = int(round((seconds - whole) * 1000)) % 1000
    return f"{whole % 60:02d}.{ms:03d}"


def parse_iso8601(text: str) -> float:
    """Seconds since the Unix epoch; an empty or unparseable origin counts from zero."""
    if not text:
        return 0.0
    t = text.strip().replace("Z", "+00:00")
    try:
        return datetime.fromisoformat(t).timestamp()
    except ValueError:
        return 0.0


def nice_ticks(lo: float, hi: float, target: int) -> list[float]:
    """Round tick values (1, 2 or 5 times a power of ten) inside [lo, hi]."""
    span = hi - lo
    if not (span > 0) or not math.isfinite(span) or target < 1:
        return []
    raw = span / target
    mag = 10 ** math.floor(math.log10(raw))
    step = mag
    for m in (1, 2, 5, 10):
        if m * mag >= raw:
            step = m * mag
            break
    first = math.ceil(lo / step - 1e-9) * step
    ticks = []
    v = first
    while v <= hi + step * 1e-9 and len(ticks) < 1000:
        ticks.append(0.0 if abs(v) < step * 1e-9 else v)
        v = first + len(ticks) * step
    return ticks


def tick_label(value: float, step: float) -> str:
    if step >= 1:
        return plain_number(round(value))
    decimals = max(0, -math.floor(math.log10(step) + 1e-9))
    return f"{value:.{decimals}f}"
