"""The main window: a painted tab strip with the theme combo, and the three tabs."""

from __future__ import annotations

from typing import TYPE_CHECKING, Callable

import wx

from .. import theme
from .config_tab import ConfigTab
from .devices_tab import DevicesTab
from .dialogs import ErrorSurface
from .live_tab import LiveTab
from .paint import Painted, measure, set_font
from .popup import tips
from .widgets import Box, Dropdown, apply_theme

if TYPE_CHECKING:
    from ..controller import Controller

TABS = ["Devices", "Configuration", "Live View"]
MIN_W, MIN_H = 1024, 640
GEOMETRY_SETTLE_MS = 400


class Tabs(Painted):
    def __init__(self, parent: wx.Window, on_select: Callable[[int], None]) -> None:
        super().__init__(parent)
        self.selected = 0
        self.hover = -1
        self.on_select = on_select
        self.SetMinSize((theme.px(330), theme.row_height(parent) + theme.px(14)))
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: (setattr(self, "hover", -1), self.Refresh()))

    def _rects(self) -> list[wx.Rect]:
        dc = theme.measurer(self)
        h = self.GetClientSize().height
        x = theme.px(12)
        out = []
        for name in TABS:
            w = dc.GetTextExtent(name)[0] + theme.px(28)
            out.append(wx.Rect(x, theme.px(6), w, h - theme.px(6)))
            x += w + theme.px(8)
        return out

    def _down(self, evt: wx.MouseEvent) -> None:
        if not self.IsEnabled():
            return
        for i, r in enumerate(self._rects()):
            if r.Contains(evt.GetPosition()) and i != self.selected:
                self.on_select(i)

    def _motion(self, evt: wx.MouseEvent) -> None:
        hit = next((i for i, r in enumerate(self._rects()) if r.Contains(evt.GetPosition())), -1)
        if hit != self.hover:
            self.hover = hit
            self.Refresh()

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        for i, (r, name) in enumerate(zip(self._rects(), TABS)):
            sel = i == self.selected
            gc.SetPen(wx.Pen(theme.colour("Accent" if sel else "Separator"), max(1, theme.px(1))))
            gc.SetBrush(wx.Brush(theme.colour("Accent", 46) if sel else theme.colour("Field")))
            gc.DrawRoundedRectangle(r.x + 0.5, r.y + 0.5, r.width - 1, r.height + theme.px(4), theme.px(4))
            token = "Accent" if sel else ("Text" if i == self.hover else "TextDim")
            set_font(gc, token)
            tw, th = measure(gc, name)
            gc.DrawText(name, r.x + (r.width - tw) / 2, r.y + (r.height - th) / 2)
            if sel:
                gc.SetPen(wx.Pen(theme.colour("Accent"), theme.px(2)))
                gc.StrokeLine(r.x, h - theme.px(1), r.x + r.width, h - theme.px(1))
        gc.SetPen(wx.Pen(theme.colour("Separator"), 1))


class MainFrame(wx.Frame):
    def __init__(self, controller: "Controller") -> None:
        super().__init__(None, title="openDAQ Explorer")
        theme.set_scale(self.GetDPIScaleFactor())
        self.controller = controller
        self.settings = controller.settings
        self.SetIcons(theme.icon_bundle())
        self.root = Box(self, "Background")
        strip = Box(self.root, "Panel")
        self.tabs = Tabs(strip, self.select_tab)
        self.theme_combo = Dropdown(strip, self._theme, width=theme.px(130))
        ss = wx.BoxSizer(wx.HORIZONTAL)
        ss.Add(self.tabs, 1, wx.EXPAND)
        ss.Add(self.theme_combo, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT | wx.TOP, theme.px(8))
        strip.SetSizer(ss)
        self.book = wx.Simplebook(self.root)
        self.book.SetBackgroundColour(theme.colour("Background"))
        self.devices = DevicesTab(self.book, controller)
        self.config = ConfigTab(self.book, controller)
        self.live = LiveTab(self.book, controller)
        for page in (self.devices, self.config, self.live):
            self.book.AddPage(page, "")
        controller.views = [self.devices, self.config, self.live]
        rs = wx.BoxSizer(wx.VERTICAL)
        rs.Add(strip, 0, wx.EXPAND)
        rs.Add(self.book, 1, wx.EXPAND)
        self.root.SetSizer(rs)
        self.errors = ErrorSurface(self)
        controller.error_sink = self.errors.report
        self.SetMinSize((theme.px(MIN_W), theme.px(MIN_H)))
        self._geometry_timer = wx.Timer(self)
        self.Bind(wx.EVT_TIMER, self._save_geometry, self._geometry_timer)
        self._restore_geometry()
        last = self.settings.get_str("shell/lastTab", "Devices")
        self.select_tab(TABS.index(last) if last in TABS else 0, persist=False)
        self._update_theme_combo()
        theme.on_change(self._theme_changed)
        self.Bind(wx.EVT_CLOSE, self._close)
        self.Bind(wx.EVT_MOVE, self._geometry_changed)
        self.Bind(wx.EVT_SIZE, self._size)
        self.Bind(wx.EVT_MAXIMIZE, self._geometry_changed)
        self.Bind(wx.EVT_DPI_CHANGED, self._dpi_changed)
        self._track_geometry = False
        self.Bind(wx.EVT_IDLE, self._first_idle)

    def _first_idle(self, evt: wx.IdleEvent) -> None:
        """Geometry changes count as the user's only once the window has been shown and laid out."""
        if self.IsShown():
            self._track_geometry = True
            self.Unbind(wx.EVT_IDLE, handler=self._first_idle)
        evt.Skip()

    def select_tab(self, index: int, persist: bool = True) -> None:
        tips.hide()
        self.tabs.selected = index
        self.tabs.Refresh()
        self.book.ChangeSelection(index)
        if persist:
            self.settings.set("shell/lastTab", TABS[index])
            self.settings.save()
        page = self.book.GetPage(index)
        page.update(False)

    def _update_theme_combo(self) -> None:
        current = "Light" if theme.mode() == "light" else "Dark"
        self.theme_combo.set([("dark", "Dark", ""), ("light", "Light", "")], f"Theme: {current}")

    def _theme(self, key: str) -> None:
        if key != theme.mode():
            theme.set_mode(key)
            self.settings.set("shell/theme", key)
            self.settings.save()

    def _theme_changed(self) -> None:
        self._update_theme_combo()
        self.book.SetBackgroundColour(theme.colour("Background"))
        apply_theme(self)

    def _restore_geometry(self) -> None:
        s = self.settings
        w = s.get_int("window/width", 1280)
        h = s.get_int("window/height", 800)
        size = wx.Size(max(theme.px(w), theme.px(MIN_W)), max(theme.px(h), theme.px(MIN_H)))
        self.SetSize(size)
        if "window/x" in s.values and "window/y" in s.values:
            pos = display_position(s.get_int("window/x", 0), s.get_int("window/y", 0))
            if pos is not None:
                self.SetPosition(pos)
            else:
                self._centre_primary()
        else:
            self._centre_primary()
        if s.get_bool("window/maximized", False):
            self.Maximize(True)

    def _centre_primary(self) -> None:
        area = wx.Display(0).GetClientArea()
        for i in range(wx.Display.GetCount()):
            if wx.Display(i).IsPrimary():
                area = wx.Display(i).GetClientArea()
        w, h = self.GetSize()
        self.SetPosition(wx.Point(area.x + (area.width - w) // 2, area.y + (area.height - h) // 2))

    def _size(self, evt: wx.SizeEvent) -> None:
        self._geometry_changed(evt)
        evt.Skip()

    def _geometry_changed(self, evt: wx.Event) -> None:
        if self._track_geometry:
            self._geometry_timer.StartOnce(GEOMETRY_SETTLE_MS)
        evt.Skip()

    def _save_geometry(self, _evt: wx.TimerEvent | None = None) -> None:
        s = self.settings
        maximized = self.IsMaximized()
        if not maximized and not self.IsIconized():
            x, y = self.GetPosition()
            w, h = self.GetSize()
            sc = theme.scale()
            index = wx.Display.GetFromWindow(self)
            display_scale = wx.Display(index).GetScaleFactor() if index != wx.NOT_FOUND else sc
            s.set("window/x", int(round(x / display_scale)))
            s.set("window/y", int(round(y / display_scale)))
            s.set("window/width", int(round(w / sc)))
            s.set("window/height", int(round(h / sc)))
        s.set("window/maximized", maximized)
        s.save()

    def _dpi_changed(self, evt: wx.DPIChangedEvent) -> None:
        theme.set_scale(self.GetDPIScaleFactor())
        rescale(self)
        self.SetMinSize((theme.px(MIN_W), theme.px(MIN_H)))
        self.Layout()
        evt.Skip()

    def _close(self, _evt: wx.CloseEvent) -> None:
        self._geometry_timer.Stop()
        self._save_geometry()
        self.errors.enabled = False
        tips.hide()
        self.Hide()
        clean = self.controller.shutdown()
        self.Destroy()
        if not clean:
            wx.GetApp().ExitMainLoop()


def display_position(x: int, y: int) -> wx.Point | None:
    """A saved position in points converted with the scale of the display it lies on, or None when it lies on none."""
    for i in range(wx.Display.GetCount()):
        display = wx.Display(i)
        scale = display.GetScaleFactor()
        pos = wx.Point(int(round(x * scale)), int(round(y * scale)))
        if display.GetGeometry().Contains(wx.Point(pos.x + int(40 * scale), pos.y + int(10 * scale))):
            return pos
    return None


def rescale(win: wx.Window) -> None:
    """Re-apply sizes and fonts computed at the reference scale after a display change."""
    fit = getattr(win, "_fit", None)
    if callable(fit):
        fit()
    if isinstance(win, wx.TextCtrl):
        win.SetFont(theme.font())
    for child in win.GetChildren():
        rescale(child)
    if isinstance(win, wx.Panel):
        win.Layout()
