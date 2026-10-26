"""A themed splitter with any number of panes, positions held as fractions."""

from __future__ import annotations

from typing import Callable

import wx

from .. import theme


class Splitter(wx.Panel):
    """Panes laid out along one axis with 4-point sashes between them.

    The resize pointer is shown only over a sash and cleared on leaving it,
    since a cursor set here is inherited by the panes.
    """

    def __init__(self, parent: wx.Window, vertical: bool, on_drag_end: Callable[[list[float]], None] | None = None,
                 token: str = "Background") -> None:
        super().__init__(parent, style=wx.BORDER_NONE)
        self.token = token
        self.SetBackgroundColour(theme.colour(token))
        self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
        self.vertical = vertical
        self.on_drag_end = on_drag_end
        self.panes: list[wx.Window] = []
        self.fractions: list[float] = []
        self.hover = -1
        self.drag: tuple[int, int, list[float]] | None = None
        self.Bind(wx.EVT_SIZE, lambda e: self.relayout())
        self.Bind(wx.EVT_PAINT, self._paint)
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_LEFT_UP, self._up)
        self.Bind(wx.EVT_LEAVE_WINDOW, self._leave)
        self.Bind(wx.EVT_MOUSE_CAPTURE_LOST, self._lost)


    def set_panes(self, panes: list[wx.Window], fractions: list[float] | None = None) -> None:
        self.panes = panes
        n = len(panes)
        if fractions is None or len(fractions) != n or any(f <= 0 for f in fractions):
            fractions = [1.0 / n] * n if n else []
        total = sum(fractions) or 1.0
        self.fractions = [f / total for f in fractions]
        self.relayout()

    def _sash(self) -> int:
        return theme.px(theme.SPLITTER)

    def _length(self) -> int:
        w, h = self.GetClientSize()
        return w if self.vertical else h

    def _sizes(self) -> list[int]:
        n = len(self.panes)
        avail = max(0, self._length() - self._sash() * max(0, n - 1))
        sizes = [int(round(f * avail)) for f in self.fractions]
        if sizes:
            sizes[-1] = avail - sum(sizes[:-1])
        return sizes

    def relayout(self) -> None:
        w, h = self.GetClientSize()
        pos = 0
        for pane, size in zip(self.panes, self._sizes()):
            if self.vertical:
                pane.SetSize(pos, 0, max(0, size), h)
            else:
                pane.SetSize(0, pos, w, max(0, size))
            pos += size + self._sash()
        self.Refresh()

    def _sash_rects(self) -> list[wx.Rect]:
        w, h = self.GetClientSize()
        rects = []
        pos = 0
        sizes = self._sizes()
        for size in sizes[:-1]:
            pos += size
            rects.append(wx.Rect(pos, 0, self._sash(), h) if self.vertical else wx.Rect(0, pos, w, self._sash()))
            pos += self._sash()
        return rects

    def _paint(self, _evt: wx.PaintEvent) -> None:
        dc = wx.AutoBufferedPaintDC(self)
        dc.SetBackground(wx.Brush(theme.colour(self.token)))
        dc.Clear()
        for i, r in enumerate(self._sash_rects()):
            active = i == self.hover or (self.drag is not None and self.drag[0] == i)
            dc.SetPen(wx.TRANSPARENT_PEN)
            dc.SetBrush(wx.Brush(theme.colour("Accent" if active else "Separator")))
            dc.DrawRectangle(r)

    def _hit(self, pt: wx.Point) -> int:
        for i, r in enumerate(self._sash_rects()):
            if r.Contains(pt):
                return i
        return -1

    def _set_cursor(self, on: bool) -> None:
        shape = wx.CURSOR_SIZEWE if self.vertical else wx.CURSOR_SIZENS
        self.SetCursor(wx.Cursor(shape) if on else wx.NullCursor)

    def _motion(self, evt: wx.MouseEvent) -> None:
        pt = evt.GetPosition()
        if self.drag is not None:
            self._drag_to(pt)
            return
        i = self._hit(pt)
        if i != self.hover:
            self.hover = i
            self._set_cursor(i >= 0)
            self.Refresh()

    def _leave(self, _evt: wx.MouseEvent) -> None:
        if self.drag is None:
            self.hover = -1
            self._set_cursor(False)
            self.Refresh()

    def _down(self, evt: wx.MouseEvent) -> None:
        i = self._hit(evt.GetPosition())
        if i < 0:
            return
        start = evt.GetX() if self.vertical else evt.GetY()
        self.drag = (i, start, list(self.fractions))
        self.CaptureMouse()
        self.Refresh()

    def _drag_to(self, pt: wx.Point) -> None:
        assert self.drag is not None
        i, start, base = self.drag
        n = len(self.panes)
        avail = max(1, self._length() - self._sash() * (n - 1))
        minimum = theme.px(theme.MIN_PANE) / avail
        delta = ((pt.x if self.vertical else pt.y) - start) / avail
        pair = base[i] + base[i + 1]
        a = min(max(base[i] + delta, minimum), pair - minimum)
        if pair < 2 * minimum:
            a = pair / 2
        fr = list(base)
        fr[i], fr[i + 1] = a, pair - a
        self.fractions = fr
        self.relayout()

    def _up(self, _evt: wx.MouseEvent) -> None:
        if self.drag is None:
            return
        self.drag = None
        if self.HasCapture():
            self.ReleaseMouse()
        self.Refresh()
        if self.on_drag_end:
            self.on_drag_end(list(self.fractions))

    def _lost(self, _evt: wx.MouseCaptureLostEvent) -> None:
        self.drag = None
        self.Refresh()
