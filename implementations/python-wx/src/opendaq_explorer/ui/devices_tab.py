"""The Devices tab: toolbar over the list of every known device, drawn from the registry each turn."""

from __future__ import annotations

import math
import time
from typing import TYPE_CHECKING

import wx

from .. import theme
from ..session import CONNECTED, CONNECTING, DISCONNECTED, DISCONNECTING, RECONNECTING, UNREACHABLE, Entry
from . import glyphs
from .dialogs import AddDeviceDialog, DialogState
from .paint import Painted, measure, rounded, set_font, ellipsize
from .popup import tips
from .widgets import Box, Button, Label, ScrollBar, field_height

if TYPE_CHECKING:
    from ..controller import Controller


def state_glyph(e: Entry) -> str:
    if e.state in (CONNECTED,):
        return "Connected"
    if e.state == RECONNECTING:
        return "Reconnecting"
    if e.state == UNREACHABLE:
        return "Unreachable"
    return "Disconnected"


def state_text(e: Entry) -> str:
    if e.state == CONNECTING:
        return "Connecting…"
    if e.state == DISCONNECTING:
        return "Disconnecting…"
    if e.state == RECONNECTING:
        text = "Reconnecting…"
    elif e.state == UNREACHABLE:
        left = max(0, math.ceil((e.retry_due or time.monotonic()) - time.monotonic()))
        text = f"Unreachable, retrying in {left} s"
    else:
        text = ""
    if e.view_only and e.state in (CONNECTED, RECONNECTING):
        text = f"{text}  view only" if text else "view only"
    return text


class DeviceList(Painted):
    def __init__(self, parent: wx.Window, tab: "DevicesTab") -> None:
        super().__init__(parent)
        self.tab = tab
        self.background = "Panel"
        self.hover_row = -1
        self.hover_button = -1
        self.pressed = -1
        self.offset = 0
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_LEAVE_WINDOW, self._leave)
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_LEFT_UP, self._up)
        self.Bind(wx.EVT_MOUSEWHEEL, self._wheel)

    def entries(self) -> list[Entry]:
        return self.tab.controller.session.ordered()

    def row_h(self) -> int:
        return field_height(self) + theme.px(theme.ROW_PAD)

    def _button_w(self) -> int:
        dc = theme.measurer(self)
        return max(dc.GetTextExtent(t)[0] for t in ("Connect", "Disconnect")) + theme.px(24)

    def _layout(self, w: int) -> dict[str, tuple[int, int]]:
        pad = theme.px(10)
        gx = pad
        bw = self._button_w()
        bx = w - pad - bw
        name_x = gx + theme.px(glyphs.STATE_SIZE) + theme.px(12)
        span = max(0, bx - pad - name_x)
        name_w = int(span * 0.30)
        state_w = int(span * 0.25)
        return {
            "glyph": (gx - theme.px(4), name_x - theme.px(4)),
            "name": (name_x, name_x + name_w - theme.px(8)),
            "state": (name_x + name_w, name_x + name_w + state_w - theme.px(8)),
            "conn": (name_x + name_w + state_w, bx - pad),
            "button": (bx, bx + bw),
        }

    def _row_at(self, y: int) -> int:
        i = (y + self.offset) // self.row_h()
        return i if 0 <= i < len(self.entries()) else -1

    def _part(self, x: int, w: int) -> str:
        for name, (a, b) in self._layout(w).items():
            if a <= x <= b:
                return name
        return ""

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        entries = self.entries()
        session = self.tab.controller.session
        if not entries:
            scanning = session.startup_in_flight or session.discovery_in_flight
            text = "Scanning for devices…" if scanning else \
                "No devices found. Use Rescan, or Add device… to enter a connection string."
            set_font(gc, "TextDisabled")
            text = ellipsize(gc, text, w - theme.px(20))
            tw, th = measure(gc, text)
            gc.DrawText(text, (w - tw) / 2, (h - th) / 2)
            return
        rh = self.row_h()
        lay = self._layout(w)
        selected = self.tab.controller.devices_selected
        for i, e in enumerate(entries):
            y = i * rh - self.offset
            if y + rh < 0 or y > h:
                continue
            cy = y + rh / 2
            if e.conn == selected:
                gc.SetPen(wx.TRANSPARENT_PEN)
                gc.SetBrush(wx.Brush(theme.colour("Accent", 46)))
                gc.DrawRectangle(0, y, w, rh)
            glyphs.state(gc, state_glyph(e), lay["glyph"][0] + theme.px(4), cy)
            for part, text, token in (("name", e.name, "Text"), ("state", state_text(e), "TextDim"),
                                      ("conn", e.conn, "TextDim")):
                a, b = lay[part]
                set_font(gc, token)
                t = ellipsize(gc, text, b - a)
                th = measure(gc, t)[1]
                gc.DrawText(t, a, cy - th / 2)
            bx0, bx1 = lay["button"]
            bh = field_height(self)
            by = y + (rh - bh) / 2
            busy = e.state in (CONNECTING, DISCONNECTING)
            hovered = self.hover_button == i and not busy
            rounded(gc, bx0, by, bx1 - bx0, bh, theme.px(3), "Field", "Accent" if hovered else "Separator")
            if self.pressed == i and not busy:
                rounded(gc, bx0, by, bx1 - bx0, bh, theme.px(3), "Accent", None, 40)
            label = "…" if busy else ("Connect" if e.state == DISCONNECTED else "Disconnect")
            set_font(gc, "TextDisabled" if busy else "ButtonText")
            tw, th = measure(gc, label)
            gc.DrawText(label, bx0 + (bx1 - bx0 - tw) / 2, by + (bh - th) / 2)

    def _motion(self, evt: wx.MouseEvent) -> None:
        i = self._row_at(evt.GetY())
        part = self._part(evt.GetX(), self.GetClientSize().width) if i >= 0 else ""
        hb = i if part == "button" else -1
        if (i, hb) != (self.hover_row, self.hover_button):
            self.hover_row, self.hover_button = i, hb
            self.Refresh()
        tip = ""
        if i >= 0 and part == "glyph":
            e = self.entries()[i]
            g = state_glyph(e)
            if e.state == UNREACHABLE:
                tip = f"Unreachable\n{e.last_error}\nClick to retry now." if e.last_error else "Unreachable\nClick to retry now."
            elif e.state == CONNECTING:
                tip = "Connecting"
            elif e.state == DISCONNECTING:
                tip = "Disconnecting"
            else:
                tip = g
        tips.hover(self, tip)

    def _leave(self, _evt: wx.MouseEvent) -> None:
        self.hover_row = self.hover_button = self.pressed = -1
        tips.hide()
        self.Refresh()

    def _down(self, evt: wx.MouseEvent) -> None:
        i = self._row_at(evt.GetY())
        if i < 0:
            return
        part = self._part(evt.GetX(), self.GetClientSize().width)
        if part == "button":
            self.pressed = i
            self.Refresh()

    def _up(self, evt: wx.MouseEvent) -> None:
        if not self.IsEnabled():
            return
        i = self._row_at(evt.GetY())
        pressed, self.pressed = self.pressed, -1
        if i < 0:
            self.Refresh()
            return
        e = self.entries()[i]
        part = self._part(evt.GetX(), self.GetClientSize().width)
        c = self.tab.controller
        if part == "button" and pressed == i:
            self._act(e, glyph=False)
        elif part == "glyph":
            self._act(e, glyph=True)
        elif part in ("name", "state", "conn", ""):
            c.select_device_row(e.conn)
        self.Refresh()

    def _act(self, e: Entry, glyph: bool) -> None:
        c = self.tab.controller
        if e.state in (CONNECTING, DISCONNECTING):
            return
        if e.state == UNREACHABLE:
            if glyph:
                c.session.retry_now(e.conn)
            else:
                c.session.disconnect(e.conn)
        elif e.state == DISCONNECTED:
            c.session.connect(e.conn, manual=True)
        else:
            c.session.disconnect(e.conn)
        c.wake()

    def _wheel(self, evt: wx.MouseEvent) -> None:
        lines = -evt.GetWheelRotation() / max(1, evt.GetWheelDelta()) * evt.GetLinesPerAction()
        self.tab.scroll_to(int(self.offset + lines * self.row_h()))


class DevicesTab(Box):
    def __init__(self, parent: wx.Window, controller: "Controller") -> None:
        super().__init__(parent, "Background")
        self.controller = controller
        toolbar = Box(self, "Panel")
        self.rescan = Button(toolbar, "Rescan", self._rescan)
        self.add = Button(toolbar, "Add device…", self._add)
        self.summary = Label(toolbar, "", "TextDim", align="right")
        ts = wx.BoxSizer(wx.HORIZONTAL)
        pad = theme.px(8)
        ts.Add(self.rescan, 0, wx.ALL, pad)
        ts.Add(self.add, 0, wx.TOP | wx.BOTTOM, pad)
        ts.AddStretchSpacer(1)
        ts.Add(self.summary, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(14))
        toolbar.SetSizer(ts)
        body = Box(self, "Panel")
        self.list = DeviceList(body, self)
        self.bar = ScrollBar(body, self.scroll_to, "Panel")
        body.Bind(wx.EVT_SIZE, lambda e: self._layout_body())
        self.body = body
        s = wx.BoxSizer(wx.VERTICAL)
        s.Add(toolbar, 0, wx.EXPAND)
        s.Add(body, 1, wx.EXPAND | wx.TOP, theme.px(theme.SPLITTER) and 1)
        self.SetSizer(s)
        DialogState.listeners.append(lambda: self.update(True))

    def _layout_body(self) -> None:
        w, h = self.body.GetClientSize()
        total = len(self.controller.session.entries) * self.list.row_h()
        need = total > h
        bw = theme.px(10) if need else 0
        self.list.SetSize(0, 0, w - bw, h)
        self.bar.Show(need)
        if need:
            self.bar.SetSize(w - bw, 0, bw, h)
        self.list.offset = max(0, min(self.list.offset, total - h)) if need else 0
        self.bar.set_range(total, h, self.list.offset)

    def scroll_to(self, pos: int) -> None:
        h = self.body.GetClientSize().height
        total = len(self.controller.session.entries) * self.list.row_h()
        self.list.offset = max(0, min(pos, total - h))
        self.bar.set_range(total, h, self.list.offset)
        self.list.Refresh()

    def _rescan(self) -> None:
        self.controller.session.rescan()
        self.controller.wake()

    def _add(self) -> None:
        dlg = AddDeviceDialog(wx.GetTopLevelParent(self))
        code = dlg.result if dlg.run() == wx.ID_OK else ""
        if code:
            self.controller.session.add_typed(code)
            self.controller.wake()

    def update(self, light: bool = False) -> None:
        s = self.controller.session
        busy = s.startup_in_flight or s.discovery_in_flight
        self.rescan.set_state(enabled=not busy and DialogState.open == 0, busy=s.discovery_in_flight)
        self.add.set_state(enabled=DialogState.open == 0)
        entries = list(s.entries.values())
        connected = sum(1 for e in entries if e.has_device)
        self.summary.set(f"{len(entries)} devices, {connected} connected")
        self._layout_body()
        self.list.Refresh()

    def draw_charts(self) -> None:
        pass
