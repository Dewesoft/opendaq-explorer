"""The one chart component: time, spectrum, array and value modes, drawn from a feed."""

from __future__ import annotations

import math

import numpy as np
import wx

from .. import fmt, theme
from ..streaming import Feed, decimate
from .paint import Painted, draw_text, ellipsize, measure, set_font
from .popup import tips

AXIS_TEXT = 12
MARKER_R = 3.5
SEPARATE_PX = 8


def value_text(v: float, unit: str, digits: int = 6) -> str:
    return fmt.with_unit(v, unit, digits)


def freq_text(f: float, khz: bool, digits: int = 6) -> str:
    return f"{fmt.sig(f / 1000.0, digits)} kHz" if khz else f"{fmt.sig(f, digits)} Hz"


def format_last(value: object, unit: str) -> list[str]:
    """Last-value lines by kind: numbers with unit, struct fields, complex, range, text, binary."""
    if value is None:
        return [""]
    if isinstance(value, bool):
        return ["true" if value else "false"]
    if isinstance(value, (int, float)):
        return [value_text(float(value), unit)]
    if isinstance(value, (bytes, bytearray)):
        try:
            return [value.decode("utf-8")]
        except UnicodeDecodeError:
            return [f"{len(value)} bytes"]
    if isinstance(value, complex):
        sign = "+" if value.imag >= 0 else "-"
        return [f"{fmt.sig(value.real)} {sign} {fmt.sig(abs(value.imag))} i"]
    if isinstance(value, list):
        if value and all(isinstance(x, tuple) and len(x) == 2 for x in value):
            return [f"{k}: {format_inline(v, unit)}" for k, v in value]
        return [format_inline(value, unit)]
    return [str(value)]


def format_inline(value: object, unit: str) -> str:
    if isinstance(value, float):
        return fmt.sig(value)
    if isinstance(value, list):
        if value and all(isinstance(x, tuple) and len(x) == 2 for x in value):
            return "{" + ", ".join(f"{k}: {format_inline(v, unit)}" for k, v in value) + "}"
        return "[" + ", ".join(format_inline(x, unit) for x in value) + "]"
    return str(value)


class Chart(Painted):
    background = "Background"

    def __init__(self, parent: wx.Window, slot: str = "main") -> None:
        super().__init__(parent)
        self.slot = slot
        self.feed: Feed | None = None
        self.name = ""
        self.gone = False
        self.level_range = (-100.0, 0.0)
        self.hover: wx.Point | None = None
        self.SetMinSize((theme.px(120), theme.px(60)))
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_LEAVE_WINDOW, self._leave)

    def show(self, feed: Feed | None, name: str = "", gone: bool = False) -> None:
        self.feed = feed
        self.name = name
        self.gone = gone
        self.Refresh()

    def _motion(self, evt: wx.MouseEvent) -> None:
        self.hover = evt.GetPosition()
        tip = ""
        if self.feed is not None and self.feed.failed and self.slot == "main":
            tip = self.feed.failed
        tips.hover(self, tip)
        self.Refresh()

    def _leave(self, _evt: wx.MouseEvent) -> None:
        self.hover = None
        tips.hide()
        self.Refresh()

    def mode(self) -> str:
        f = self.feed
        if f is None:
            return "gone" if self.gone else "nosignal"
        if f.failed:
            return "failed"
        if self.slot == "spectrum":
            if f.kind in ("array", "value"):
                return "nospectrum"
            if f.spectrum is None or f.spectrum.freqs is None:
                return "collecting"
            return "spectrum"
        if f.kind == "none" or not f.has_data:
            return "waiting"
        return f.kind

    def plot_rect(self, gc: wx.GraphicsContext, w: int, h: int) -> wx.Rect:
        set_font(gc, "TextDim", AXIS_TEXT)
        th = measure(gc, "0")[1]
        left = theme.px(54)
        bottom = int(math.ceil(th)) + theme.px(6)
        return wx.Rect(left, theme.px(4), max(10, w - left - theme.px(8)), max(10, h - bottom - theme.px(4)))

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        m = self.mode()
        rect = self.plot_rect(gc, w, h)
        if m == "value":
            self._frame(gc, wx.Rect(0, 0, w, h))
            self._draw_value(gc, w, h)
        elif m in ("time", "spectrum", "array"):
            self._frame(gc, rect)
            getattr(self, f"_draw_{m}")(gc, rect)
        else:
            self._frame(gc, rect)
            texts = {
                "nosignal": "Select a signal",
                "gone": "Signal no longer available",
                "failed": "Cannot read signal",
                "waiting": "Waiting for samples…",
                "nospectrum": "No spectrum for this signal",
            }
            if m == "collecting":
                sp = self.feed.spectrum if self.feed else None
                n = len(sp.buf) if sp is not None else 0
                total = sp.n if sp is not None else 0
                text = f"Collecting samples… {n} of {total}"
            else:
                text = texts[m]
            self._center(gc, rect, text, "TextDisabled")
        if self.feed is not None and self.feed.reconnecting:
            self._band(gc, rect if m != "value" else wx.Rect(0, 0, w, h))

    def _frame(self, gc: wx.GraphicsContext, r: wx.Rect) -> None:
        gc.SetPen(wx.Pen(theme.colour("Separator"), max(1, theme.px(1))))
        gc.SetBrush(wx.TRANSPARENT_BRUSH)
        gc.DrawRectangle(r.x + 0.5, r.y + 0.5, r.width - 1, r.height - 1)

    def _center(self, gc: wx.GraphicsContext, r: wx.Rect, text: str, token: str) -> None:
        set_font(gc, token)
        text = ellipsize(gc, text, r.width - theme.px(8))
        tw, th = measure(gc, text)
        gc.DrawText(text, r.x + (r.width - tw) / 2, r.y + (r.height - th) / 2)

    def _band(self, gc: wx.GraphicsContext, r: wx.Rect) -> None:
        text = "Connection lost, reconnecting…"
        set_font(gc, "TextDim")
        tw, th = measure(gc, text)
        bh = th + theme.px(10)
        y = r.y + (r.height - bh) / 2
        gc.SetPen(wx.TRANSPARENT_PEN)
        gc.SetBrush(wx.Brush(theme.colour("Panel")))
        gc.DrawRectangle(r.x + 1, y, r.width - 2, bh)
        text = ellipsize(gc, text, r.width - theme.px(8))
        tw, _ = measure(gc, text)
        gc.DrawText(text, r.x + (r.width - tw) / 2, y + theme.px(5))

    def _grid_y(self, gc: wx.GraphicsContext, r: wx.Rect, lo: float, hi: float, unit: str,
                fmt_label=None) -> None:
        ticks = fmt.nice_ticks(lo, hi, max(2, r.height // theme.px(40)))
        step = ticks[1] - ticks[0] if len(ticks) > 1 else (hi - lo)
        set_font(gc, "TextDim", AXIS_TEXT)
        th = measure(gc, "0")[1]
        for v in ticks:
            y = r.y + r.height - (v - lo) / (hi - lo) * r.height
            gc.SetPen(wx.Pen(theme.colour("Grid"), 1))
            gc.StrokeLine(r.x + 1, y, r.x + r.width - 1, y)
            label = fmt_label(v, step) if fmt_label else fmt.tick_label(v, step)
            tw = measure(gc, label)[0]
            ly = min(max(y - th / 2, r.y), r.y + r.height - th)
            gc.DrawText(label, r.x - tw - theme.px(4), ly)
        if unit:
            gc.PushState()
            gc.Translate(theme.px(2), r.y + r.height / 2)
            gc.Rotate(-math.pi / 2)
            uw = measure(gc, unit)[0]
            gc.DrawText(unit, -uw / 2, 0)
            gc.PopState()

    def _grid_x(self, gc: wx.GraphicsContext, r: wx.Rect, lo: float, hi: float, labeler, ends: tuple[str, str] | None,
                scale: float = 1.0) -> None:
        set_font(gc, "TextDim", AXIS_TEXT)
        th = measure(gc, "0")[1]
        ly = r.y + r.height + theme.px(3)
        reserved: list[tuple[float, float]] = []
        if ends:
            lw = measure(gc, ends[0])[0]
            rw = measure(gc, ends[1])[0]
            gc.DrawText(ends[0], r.x, ly)
            gc.DrawText(ends[1], r.x + r.width - rw, ly)
            reserved = [(r.x, r.x + lw), (r.x + r.width - rw, r.x + r.width)]
        ticks = fmt.nice_ticks(lo / scale, hi / scale, max(2, r.width // theme.px(90)))
        step = (ticks[1] - ticks[0]) if len(ticks) > 1 else 1.0
        for tv in ticks:
            v = tv * scale
            x = r.x + (v - lo) / (hi - lo) * r.width
            gc.SetPen(wx.Pen(theme.colour("Grid"), 1))
            gc.StrokeLine(x, r.y + 1, x, r.y + r.height - 1)
            label = labeler(tv, step)
            tw = measure(gc, label)[0]
            lx = min(max(x - tw / 2, r.x), r.x + r.width - tw)
            if any(not (lx + tw + theme.px(4) < a or lx > b + theme.px(4)) for a, b in reserved):
                continue
            set_font(gc, "TextDim", AXIS_TEXT)
            gc.DrawText(label, lx, ly)
            reserved.append((lx, lx + tw))

    def _y_range(self, vmin: float, vmax: float) -> tuple[float, float]:
        f = self.feed
        if not (math.isfinite(vmin) and math.isfinite(vmax)):
            return -1.0, 1.0
        fs = f.desc.full_scale if (f and f.desc) else None
        ref = fs if fs else max(abs(vmin), abs(vmax))
        min_span = 0.02 * ref if ref > 0 else 1.0
        span = vmax - vmin
        if span < min_span:
            mid = (vmax + vmin) / 2
            vmin, vmax = mid - min_span / 2, mid + min_span / 2
            span = min_span
        margin = span * 0.08
        return vmin - margin, vmax + margin

    def _polyline(self, gc: wx.GraphicsContext, xs: np.ndarray, ys: np.ndarray) -> None:
        if len(xs) < 2:
            return
        gc.SetPen(wx.Pen(theme.colour("Accent"), max(1, int(round(1.5 * theme.scale())))))
        gc.StrokeLines(list(zip(xs.tolist(), ys.tolist())))

    def _marker(self, gc: wx.GraphicsContext, x: float, y: float) -> None:
        r = MARKER_R * theme.scale()
        gc.SetPen(wx.TRANSPARENT_PEN)
        gc.SetBrush(wx.Brush(theme.colour("Accent")))
        gc.DrawEllipse(x - r, y - r, 2 * r, 2 * r)

    def _cursor(self, gc: wx.GraphicsContext, r: wx.Rect, x: float, y: float) -> None:
        gc.SetPen(wx.Pen(theme.colour("TextDim"), 1))
        gc.StrokeLine(x, r.y + 1, x, r.y + r.height - 1)
        self._marker(gc, x, min(max(y, r.y), r.y + r.height))

    def _readout(self, gc: wx.GraphicsContext, r: wx.Rect, parts: list[str]) -> wx.Rect:
        set_font(gc, "TextDim")
        text = "    ".join(p for p in parts if p)
        text = ellipsize(gc, text, r.width - theme.px(12))
        tw, th = measure(gc, text)
        gc.DrawText(text, r.x + theme.px(6), r.y + theme.px(4))
        return wx.Rect(int(r.x + theme.px(6)), int(r.y + theme.px(4)), int(tw), int(th))

    def _hovered(self, r: wx.Rect) -> bool:
        return self.hover is not None and r.Contains(self.hover)

    def _draw_time(self, gc: wx.GraphicsContext, r: wx.Rect) -> None:
        f = self.feed
        assert f is not None
        t1 = float(f.t[-1])
        t0 = t1 - f.spec.history
        lo, hi = self._y_range(f.vmin, f.vmax)
        unit = f.desc.unit if f.desc else ""
        self._grid_y(gc, r, lo, hi, unit)
        self._grid_x(gc, r, t0, t1, lambda v, s: fmt.seconds_ms(v), (fmt.time_of_day(t0), fmt.time_of_day(t1)))
        tt, vv, decimated = decimate(f.t, f.v, t0, t1, r.width)
        xs = r.x + (tt - t0) / (t1 - t0) * r.width
        ys = r.y + r.height - (vv - lo) / (hi - lo) * r.height
        gc.Clip(r.x + 1, r.y + 1, r.width - 2, r.height - 2)
        self._polyline(gc, xs, ys)
        if not decimated and len(xs):
            if len(xs) == 1:
                self._marker(gc, xs[0], ys[0])
            else:
                gaps = np.diff(xs)
                sep = theme.px(SEPARATE_PX)
                left = np.concatenate(([np.inf], gaps))
                right = np.concatenate((gaps, [np.inf]))
                for i in np.flatnonzero((left > sep) & (right > sep)):
                    self._marker(gc, xs[i], ys[i])
        parts = [self.name]
        if self._hovered(r) and len(xs):
            hx, hy = self.hover.x, self.hover.y
            i = int(np.argmin(np.abs(xs - hx)))
            if decimated:
                j = i ^ 1 if (i ^ 1) < len(xs) else i
                if abs(ys[j] - hy) < abs(ys[i] - hy):
                    i = j
            self._cursor(gc, r, xs[i], ys[i])
            parts += [fmt.time_of_day(float(tt[i])), value_text(float(vv[i]), unit)]
        gc.ResetClip()
        gc.Clip(r.x + 1, r.y + 1, r.width - 2, r.height - 2)
        self._readout(gc, r, parts)
        gc.ResetClip()

    def _draw_spectrum(self, gc: wx.GraphicsContext, r: wx.Rect) -> None:
        f = self.feed
        assert f is not None and f.spectrum is not None
        sp = f.spectrum
        freqs, levels = sp.freqs, sp.levels
        nyq = sp.nyquist if sp.nyquist > 0 else 1.0
        khz = nyq >= 2000
        lo, hi = self.level_range
        level_unit = "dBFS" if sp.has_fullscale else "dB"
        self._grid_y(gc, r, lo, hi, level_unit)
        scale = 1000.0 if khz else 1.0
        self._grid_x(gc, r, 0.0, nyq, lambda v, s: fmt.tick_label(v, s), None, scale)
        set_font(gc, "TextDim", AXIS_TEXT)
        unit_text = "kHz" if khz else "Hz"
        uw, uh = measure(gc, unit_text)
        gc.DrawText(unit_text, r.x - uw - theme.px(4), r.y + r.height + theme.px(3))
        xs_all = r.x + freqs / nyq * r.width
        ys_all = r.y + r.height - (np.clip(levels, lo - 1e3, hi + 1e3) - lo) / (hi - lo) * r.height
        tt, vv, dec = decimate(freqs, levels, 0.0, nyq, r.width)
        xs = r.x + tt / nyq * r.width
        ys = r.y + r.height - (np.clip(vv, lo - 1e3, hi + 1e3) - lo) / (hi - lo) * r.height
        gc.Clip(r.x + 1, r.y + 1, r.width - 2, r.height - 2)
        self._polyline(gc, xs, ys)
        parts = [self.name]
        if self._hovered(r) and len(freqs):
            i = int(np.argmin(np.abs(xs_all - self.hover.x)))
            self._cursor(gc, r, xs_all[i], ys_all[i])
            parts += [freq_text(float(freqs[i]), khz), f"{fmt.sig(float(levels[i]))} {level_unit}"]
        readout = self._readout(gc, r, parts)
        if 0 < sp.peak < len(freqs):
            px_, py = float(xs_all[sp.peak]), float(ys_all[sp.peak])
            py_c = min(max(py, r.y), r.y + r.height)
            self._marker(gc, px_, py_c)
            label = f"peak {freq_text(float(freqs[sp.peak]), khz, 3)}  {fmt.sig(float(levels[sp.peak]), 3)} {level_unit}"
            set_font(gc, "Accent", AXIS_TEXT)
            lw, lh = measure(gc, label)
            lx = px_ + theme.px(8)
            if lx + lw > r.x + r.width - theme.px(4):
                lx = px_ - theme.px(8) - lw
            lx = max(r.x + theme.px(4), lx)
            ly = py_c - lh / 2
            ly = min(max(ly, r.y + theme.px(2)), r.y + r.height - lh - theme.px(2))
            label_rect = wx.Rect(int(lx), int(ly), int(lw), int(lh))
            if label_rect.Intersects(readout.Inflate(theme.px(2), theme.px(2))):
                ly = readout.y + readout.height + theme.px(4)
            gc.DrawText(label, lx, ly)
        gc.ResetClip()

    def _draw_array(self, gc: wx.GraphicsContext, r: wx.Rect) -> None:
        f = self.feed
        assert f is not None
        vec = f.value if isinstance(f.value, np.ndarray) else np.empty(0)
        dim = f.desc.dimension if f.desc else None
        labels = np.asarray(dim.labels if dim and dim.labels else np.arange(len(vec)), dtype=np.float64)
        n = min(len(vec), len(labels))
        vec, labels = vec[:n], labels[:n]
        unit = f.desc.unit if f.desc else ""
        finite = vec[np.isfinite(vec)]
        lo, hi = self._y_range(float(finite.min()) if len(finite) else math.inf,
                               float(finite.max()) if len(finite) else -math.inf)
        x0 = float(labels[0]) if n else 0.0
        x1 = float(labels[-1]) if n > 1 else x0 + 1.0
        if x1 == x0:
            x1 = x0 + 1.0
        self._grid_y(gc, r, lo, hi, unit)
        self._grid_x(gc, r, x0, x1, lambda v, s: fmt.tick_label(v, s), None)
        xunit = dim.unit if dim else ""
        axis = f"{dim.name} ({xunit})" if dim and xunit else (dim.name if dim else "")
        if axis:
            set_font(gc, "TextDim", AXIS_TEXT)
            aw, ah = measure(gc, axis)
            gc.DrawText(axis, r.x + r.width - aw - theme.px(4), r.y + r.height - ah - theme.px(2))
        if n == 0:
            return
        tt, vv, _ = decimate(labels, vec, x0, x1, r.width)
        xs = r.x + (tt - x0) / (x1 - x0) * r.width
        ys = r.y + r.height - (vv - lo) / (hi - lo) * r.height
        gc.Clip(r.x + 1, r.y + 1, r.width - 2, r.height - 2)
        self._polyline(gc, xs, ys)
        parts = [self.name]
        if self._hovered(r):
            xa = r.x + (labels - x0) / (x1 - x0) * r.width
            ya = r.y + r.height - (vec - lo) / (hi - lo) * r.height
            i = int(np.argmin(np.abs(xa - self.hover.x)))
            self._cursor(gc, r, xa[i], ya[i])
            parts += [value_text(float(labels[i]), xunit), value_text(float(vec[i]), unit)]
        self._readout(gc, r, parts)
        gc.ResetClip()

    def _draw_value(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        f = self.feed
        assert f is not None
        pad = theme.px(8)
        set_font(gc, "TextDim")
        name = ellipsize(gc, self.name, w - 2 * pad)
        _, nh = measure(gc, name)
        gc.DrawText(name, pad, pad)
        lines = format_last(f.value, f.desc.unit if f.desc else "")
        when = fmt.time_of_day(f.value_time) if (f.value_time is not None and f.desc and f.desc.has_domain) else ""
        size = theme.BASE_TEXT * 1.5
        set_font(gc, "Text", size)
        lh = measure(gc, "Ag")[1]
        set_font(gc, "TextDim")
        wh = measure(gc, "Ag")[1] if when else 0
        avail = h - (pad + nh + pad) - wh - pad
        if lh * len(lines) > avail:
            size = theme.BASE_TEXT
            set_font(gc, "Text", size)
            lh = measure(gc, "Ag")[1]
        y = pad + nh + pad
        for line in lines:
            if y + lh > h - wh - pad / 2:
                break
            draw_text(gc, ellipsize(gc, line, w - 2 * pad), pad, y, "Text", size)
            y += lh
        if when:
            draw_text(gc, when, pad, y + theme.px(2), "TextDim")
