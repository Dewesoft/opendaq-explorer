"""Themed popups: the list used by drop-downs and context menus, and tooltips.

Platform menus and tooltips cannot take the theme's colours, so both are
painted here on the UI library's own popup containers.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Callable

import wx

from .. import theme
from .paint import draw_text, ellipsize, measure, set_font, wrap_lines

MAX_ROWS = 16
TIP_DELAY_MS = 500
TIP_WIDTH = 420


@dataclass
class MenuItem:
    text: str
    action: Callable[[], None] | None = None
    enabled: bool = True
    tip: str = ""
    checked: bool = False


class PopupList(wx.PopupTransientWindow):
    open_count = 0

    def __init__(self, parent: wx.Window, items: list[MenuItem], min_width: int = 0) -> None:
        super().__init__(parent, wx.BORDER_NONE)
        self.items = items
        self.hover = -1
        self.offset = 0
        self.row_h = theme.row_height(parent) + theme.px(4)
        self.pad = theme.px(10)
        self.panel = wx.Window(self, style=wx.BORDER_NONE | wx.WANTS_CHARS)
        self.panel.SetBackgroundStyle(wx.BG_STYLE_PAINT)
        dc = theme.measurer(parent)
        widest = max([dc.GetTextExtent(i.text)[0] for i in items] + [0])
        display = wx.Display(max(0, wx.Display.GetFromWindow(parent))).GetClientArea()
        w = min(max(widest + 2 * self.pad + theme.px(2), min_width), int(display.width * 0.8))
        self.visible_rows = min(len(items), MAX_ROWS)
        h = self.visible_rows * self.row_h + theme.px(2)
        self.panel.SetSize((w, h))
        self.SetSize((w, h))
        self.panel.Bind(wx.EVT_PAINT, self._paint)
        self.panel.Bind(wx.EVT_MOTION, self._motion)
        self.panel.Bind(wx.EVT_LEFT_UP, self._click)
        self.panel.Bind(wx.EVT_LEAVE_WINDOW, self._leave)
        self.panel.Bind(wx.EVT_MOUSEWHEEL, self._wheel)
        self.panel.Bind(wx.EVT_KEY_DOWN, self._key)
        self.panel.Bind(wx.EVT_CHAR_HOOK, self._key)

    def show_at(self, screen_pt: wx.Point, above_h: int = 0) -> None:
        w, h = self.GetSize()
        idx = wx.Display.GetFromPoint(screen_pt)
        area = wx.Display(idx if idx != wx.NOT_FOUND else 0).GetClientArea()
        x = min(max(screen_pt.x, area.x), area.x + area.width - w)
        y = screen_pt.y
        if y + h > area.y + area.height:
            y = max(area.y, screen_pt.y - above_h - h)
        self.Position(wx.Point(x, y), wx.Size(0, 0))
        PopupList.open_count += 1
        self.Popup(focus=self.panel)
        self.panel.SetFocus()

    def OnDismiss(self) -> None:
        PopupList.open_count = max(0, PopupList.open_count - 1)
        tips.hide()

    def _row_at(self, y: int) -> int:
        i = (y - theme.px(1)) // self.row_h + self.offset
        return i if 0 <= i < len(self.items) else -1

    def _paint(self, _evt: wx.PaintEvent) -> None:
        dc = wx.AutoBufferedPaintDC(self.panel)
        w, h = self.panel.GetClientSize()
        dc.SetBackground(wx.Brush(theme.colour("Panel")))
        dc.Clear()
        gc = wx.GraphicsContext.Create(dc)
        set_font(gc, "Text")
        gc.SetPen(wx.Pen(theme.colour("Separator")))
        gc.SetBrush(wx.TRANSPARENT_BRUSH)
        gc.DrawRectangle(0, 0, w - 1, h - 1)
        for vis in range(self.visible_rows):
            i = vis + self.offset
            if i >= len(self.items):
                break
            item = self.items[i]
            y = theme.px(1) + vis * self.row_h
            if i == self.hover and item.enabled:
                gc.SetPen(wx.TRANSPARENT_PEN)
                gc.SetBrush(wx.Brush(theme.colour("Accent", 70)))
                gc.DrawRectangle(1, y, w - 2, self.row_h)
            token = "Text" if item.enabled else "TextDisabled"
            if item.checked:
                token = "Accent" if item.enabled else token
            text = ellipsize(gc, item.text, w - 2 * self.pad)
            th = measure(gc, text)[1]
            draw_text(gc, text, self.pad, y + (self.row_h - th) / 2, token)
        if len(self.items) > self.visible_rows:
            total = len(self.items)
            bar_h = max(theme.px(16), h * self.visible_rows / total)
            bar_y = (h - bar_h) * self.offset / max(1, total - self.visible_rows)
            gc.SetPen(wx.TRANSPARENT_PEN)
            gc.SetBrush(wx.Brush(theme.colour("Separator")))
            gc.DrawRoundedRectangle(w - theme.px(6), bar_y, theme.px(4), bar_h, theme.px(2))

    def _motion(self, evt: wx.MouseEvent) -> None:
        i = self._row_at(evt.GetY())
        if i != self.hover:
            self.hover = i
            self.panel.Refresh()
        tip = self.items[i].tip if i >= 0 else ""
        tips.hover(self.panel, tip)

    def _leave(self, _evt: wx.MouseEvent) -> None:
        self.hover = -1
        tips.hide()
        self.panel.Refresh()

    def _wheel(self, evt: wx.MouseEvent) -> None:
        steps = -evt.GetWheelRotation() // max(1, evt.GetWheelDelta())
        top = max(0, len(self.items) - self.visible_rows)
        self.offset = min(top, max(0, self.offset + steps * 3))
        self.panel.Refresh()

    def _click(self, evt: wx.MouseEvent) -> None:
        i = self._row_at(evt.GetY())
        if i < 0:
            return
        item = self.items[i]
        if not item.enabled or item.action is None:
            return
        self.Dismiss()
        wx.CallAfter(item.action)

    def _key(self, evt: wx.KeyEvent) -> None:
        if evt.GetKeyCode() == wx.WXK_ESCAPE:
            self.Dismiss()
        else:
            evt.Skip()


def popup_below(owner: wx.Window, items: list[MenuItem]) -> PopupList:
    p = PopupList(owner, items, min_width=owner.GetSize().width)
    pt = owner.ClientToScreen(wx.Point(0, owner.GetSize().height))
    p.show_at(pt, above_h=owner.GetSize().height)
    return p


def popup_at_pointer(owner: wx.Window, items: list[MenuItem]) -> PopupList:
    p = PopupList(owner, items)
    p.show_at(wx.GetMousePosition())
    return p


class _TipWindow(wx.PopupWindow):
    def __init__(self, parent: wx.Window, text: str) -> None:
        super().__init__(parent, wx.BORDER_NONE)
        self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
        dc = theme.measurer(parent)
        self.pad = theme.px(6)
        self.lines = wrap_lines(dc, text, theme.px(TIP_WIDTH))
        lh = dc.GetTextExtent("Ag")[1]
        w = max([dc.GetTextExtent(line)[0] for line in self.lines] + [0]) + 2 * self.pad
        self.lh = lh
        self.SetSize((w, lh * len(self.lines) + 2 * self.pad))
        self.Bind(wx.EVT_PAINT, self._paint)

    def _paint(self, _evt: wx.PaintEvent) -> None:
        dc = wx.AutoBufferedPaintDC(self)
        w, h = self.GetClientSize()
        dc.SetBackground(wx.Brush(theme.colour("Panel")))
        dc.Clear()
        gc = wx.GraphicsContext.Create(dc)
        gc.SetPen(wx.Pen(theme.colour("Separator")))
        gc.SetBrush(wx.TRANSPARENT_BRUSH)
        gc.DrawRectangle(0, 0, w - 1, h - 1)
        for i, line in enumerate(self.lines):
            draw_text(gc, line, self.pad, self.pad + i * self.lh, "Text")


class TipManager:
    """Shows one themed tooltip after the pointer rests on a region that has one."""

    def __init__(self) -> None:
        self.window: _TipWindow | None = None
        self.owner: wx.Window | None = None
        self.text = ""
        self.timer: wx.Timer | None = None

    def hover(self, owner: wx.Window, text: str) -> None:
        if text == self.text and owner is self.owner:
            return
        self.hide()
        self.owner, self.text = owner, text
        if not text:
            return
        if self.timer is None:
            self.timer = wx.Timer()
            self.timer.Bind(wx.EVT_TIMER, self._show)
        self.timer.StartOnce(TIP_DELAY_MS)

    def hide(self) -> None:
        if self.timer is not None:
            self.timer.Stop()
        if self.window is not None:
            try:
                self.window.Destroy()
            except RuntimeError:
                pass
            self.window = None
        self.text = ""
        self.owner = None

    def _show(self, _evt: wx.TimerEvent) -> None:
        owner = self.owner
        if owner is None or not self.text:
            return
        try:
            top = wx.GetTopLevelParent(owner)
        except RuntimeError:
            return
        if top is None or not owner.IsShownOnScreen():
            return
        self.window = _TipWindow(top, self.text)
        pt = wx.GetMousePosition()
        idx = wx.Display.GetFromPoint(pt)
        area = wx.Display(idx if idx != wx.NOT_FOUND else 0).GetClientArea()
        w, h = self.window.GetSize()
        x = min(pt.x + theme.px(12), area.x + area.width - w)
        y = pt.y + theme.px(18)
        if y + h > area.y + area.height:
            y = pt.y - h - theme.px(6)
        self.window.Position(wx.Point(x, y), wx.Size(0, 0))
        self.window.Show()


tips = TipManager()
