"""Painting helpers and the base class for every custom-drawn control."""

from __future__ import annotations

import wx

from .. import theme


def set_font(gc: wx.GraphicsContext, token: str, size: float = theme.BASE_TEXT, bold: bool = False) -> None:
    gc.SetFont(gc.CreateFont(theme.font(size, bold), theme.colour(token)))


def measure(gc: wx.GraphicsContext, text: str) -> tuple[float, float]:
    w, h = gc.GetTextExtent(text or "Ag")
    if not text:
        w = 0
    return w, h


def draw_text(gc: wx.GraphicsContext, text: str, x: float, y: float, token: str,
              size: float = theme.BASE_TEXT, bold: bool = False) -> float:
    set_font(gc, token, size, bold)
    gc.DrawText(text, x, y)
    return gc.GetTextExtent(text)[0] if text else 0


def ellipsize(gc: wx.GraphicsContext, text: str, max_w: float) -> str:
    """Fit text to max_w with a trailing ellipsis, using the font currently set on gc."""
    if max_w <= 0:
        return ""
    if gc.GetTextExtent(text)[0] <= max_w:
        return text
    lo, hi = 0, len(text)
    while lo < hi:
        mid = (lo + hi + 1) // 2
        if gc.GetTextExtent(text[:mid] + "…")[0] <= max_w:
            lo = mid
        else:
            hi = mid - 1
    return text[:lo] + "…" if lo > 0 else "…"


def wrap_lines(dc: wx.DC | wx.GraphicsContext, text: str, max_w: float) -> list[str]:
    """Break text into lines no wider than max_w, breaking long words where needed."""
    out: list[str] = []
    for para in (text or "").split("\n"):
        if not para:
            out.append("")
            continue
        line = ""
        for word in para.split(" "):
            candidate = word if not line else f"{line} {word}"
            if dc.GetTextExtent(candidate)[0] <= max_w:
                line = candidate
                continue
            if line:
                out.append(line)
                line = ""
            while word and dc.GetTextExtent(word)[0] > max_w:
                cut = len(word)
                while cut > 1 and dc.GetTextExtent(word[:cut])[0] > max_w:
                    cut -= 1
                out.append(word[:cut])
                word = word[cut:]
            line = word
        out.append(line)
    return out


def rounded(gc: wx.GraphicsContext, x: float, y: float, w: float, h: float, r: float,
            fill: str | None, stroke: str | None, fill_alpha: int = 255) -> None:
    gc.SetPen(wx.Pen(theme.colour(stroke), max(1, theme.px(1))) if stroke else wx.TRANSPARENT_PEN)
    gc.SetBrush(wx.Brush(theme.colour(fill, fill_alpha)) if fill else wx.TRANSPARENT_BRUSH)
    gc.DrawRoundedRectangle(x + 0.5, y + 0.5, w - 1, h - 1, r)


class Painted(wx.Window):
    """A non-focusable window drawn entirely by `draw` from theme tokens."""

    background = "Panel"

    def __init__(self, parent: wx.Window, size: wx.Size = wx.DefaultSize, style: int = 0) -> None:
        super().__init__(parent, size=size, style=wx.BORDER_NONE | wx.FULL_REPAINT_ON_RESIZE | style)
        self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
        self.SetCanFocus(False)
        self.Bind(wx.EVT_PAINT, self._on_paint)

    def AcceptsFocusFromKeyboard(self) -> bool:
        return False

    def _on_paint(self, _evt: wx.PaintEvent) -> None:
        dc = wx.AutoBufferedPaintDC(self)
        w, h = self.GetClientSize()
        bg = self.background_token()
        dc.SetBackground(wx.Brush(theme.colour(bg)))
        dc.Clear()
        gc = wx.GraphicsContext.Create(dc)
        if gc is None:
            return
        set_font(gc, "Text")
        self.draw(gc, w, h)

    def background_token(self) -> str:
        return self.background

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        raise NotImplementedError
