"""Live View: the signal tree beside a time chart over a spectrum, both fed by one reader."""

from __future__ import annotations

from typing import TYPE_CHECKING

import wx

from .. import fmt, theme
from ..controller import HISTORY_CHOICES, LINES_CHOICES
from ..tree_model import Node
from .chart import Chart
from .splitter import Splitter
from .tree_view import TreeView
from .widgets import Box, Button, Label, TextField

if TYPE_CHECKING:
    from ..controller import Controller

TREE_WIDTH = 280


class LiveTab(Box):
    def __init__(self, parent: wx.Window, controller: "Controller") -> None:
        super().__init__(parent, "Background")
        self.controller = controller
        self.split = Splitter(self, vertical=True, on_drag_end=self._tree_dragged)
        left = Box(self.split, "Panel")
        self.tree = TreeView(left, controller.live_store, controller.live_children, self._select, self._toggled, False)
        ls = wx.BoxSizer(wx.VERTICAL)
        ls.Add(Label(left, "Signals", "Text", bold=True), 0, wx.ALL, theme.px(8))
        ls.Add(self.tree, 1, wx.EXPAND)
        left.SetSizer(ls)
        self.charts = Splitter(self.split, vertical=False, on_drag_end=self._charts_dragged)
        top = Box(self.charts, "Panel")
        row = wx.BoxSizer(wx.HORIZONTAL)
        row.Add(Label(top, "History", "TextDim", size=12), 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(8))
        self.history = TextField(top, fmt.plain_number(controller.live_history), suffix="s", width=theme.px(90),
                                 choices=lambda: [fmt.plain_number(v) for v in HISTORY_CHOICES], on_commit=self._history)
        row.Add(self.history, 0, wx.ALIGN_CENTER_VERTICAL)
        self.time_chart = Chart(top)
        ts = wx.BoxSizer(wx.VERTICAL)
        ts.Add(row, 0, wx.ALL, theme.px(8))
        ts.Add(self.time_chart, 1, wx.EXPAND | wx.LEFT | wx.RIGHT | wx.BOTTOM, theme.px(8))
        top.SetSizer(ts)
        bottom = Box(self.charts, "Panel")
        row = wx.BoxSizer(wx.HORIZONTAL)
        lo, hi = controller.level_range
        self.lo = TextField(bottom, fmt.plain_number(lo), width=theme.px(64), on_commit=lambda t: self._range())
        self.hi = TextField(bottom, fmt.plain_number(hi), width=theme.px(64), on_commit=lambda t: self._range())
        self.lines = TextField(bottom, str(controller.lines), width=theme.px(90),
                               choices=lambda: [str(v) for v in LINES_CHOICES], on_commit=self._lines)
        for item in (Label(bottom, "Range", "TextDim", size=12), self.lo, Label(bottom, "to", "TextDim", size=12),
                     self.hi, Label(bottom, "dBFS", "TextDim", size=12)):
            row.Add(item, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(6))
        row.Add(Button(bottom, "Reset", self._reset), 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(18))
        row.Add(Label(bottom, "Lines", "TextDim", size=12), 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(6))
        row.Add(self.lines, 0, wx.ALIGN_CENTER_VERTICAL)
        self.range_message = Label(bottom, "", "ErrText")
        self.spectrum = Chart(bottom, "spectrum")
        self.spectrum.level_range = controller.level_range
        bs = wx.BoxSizer(wx.VERTICAL)
        bs.Add(row, 0, wx.LEFT | wx.RIGHT | wx.TOP, theme.px(8))
        bs.Add(self.range_message, 0, wx.LEFT | wx.TOP, theme.px(8))
        bs.Add(self.spectrum, 1, wx.EXPAND | wx.ALL, theme.px(8))
        bottom.SetSizer(bs)
        self.range_message.Hide()
        live_charts = controller.settings.get_floats("layout/liveCharts", 1)
        self.charts.set_panes([top, bottom], [live_charts[0], 1 - live_charts[0]] if live_charts else None)
        self.tree_fraction = controller.settings.get_floats("layout/liveTree", 1)
        self.split.set_panes([left, self.charts], [0.25, 0.75])
        self._sized = False
        self.split.Bind(wx.EVT_SIZE, self._first_size)
        s = wx.BoxSizer(wx.VERTICAL)
        s.Add(self.split, 1, wx.EXPAND)
        self.SetSizer(s)

    def _first_size(self, evt: wx.SizeEvent) -> None:
        w = evt.GetSize().width
        if not self._sized and w > 0:
            self._sized = True
            if self.tree_fraction:
                f = self.tree_fraction[0]
            else:
                f = min(0.8, theme.px(TREE_WIDTH) / max(1, w - theme.px(theme.SPLITTER)))
            self.split.fractions = [f, 1 - f]
        evt.Skip()

    def _tree_dragged(self, fr: list[float]) -> None:
        self.controller.settings.set_list("layout/liveTree", [f"{fr[0]:.4f}"])
        self.controller.settings.save()

    def _charts_dragged(self, fr: list[float]) -> None:
        self.controller.settings.set_list("layout/liveCharts", [f"{fr[0]:.4f}"])
        self.controller.settings.save()

    def _select(self, node: Node) -> None:
        self.controller.select_live(node)

    def _toggled(self, node: Node, expanded: bool) -> None:
        self.controller.save_tree_state()

    def _history(self, text: str) -> None:
        try:
            v = float(text)
        except ValueError:
            v = self.controller.live_history
        applied = self.controller.set_live_history(v)
        self.history.editing = False
        self.history.set_value(fmt.plain_number(applied))

    def _lines(self, text: str) -> None:
        try:
            v = float(text)
        except ValueError:
            v = self.controller.lines
        applied = self.controller.set_lines(v)
        self.lines.editing = False
        self.lines.set_value(str(applied))

    def _range(self) -> None:
        try:
            lo = float(self.lo.value())
            hi = float(self.hi.value())
        except ValueError:
            self._range_error("The range limits must be numbers")
            return
        if lo >= hi:
            self._range_error("The lower limit must be below the upper limit")
            return
        self.lo.editing = self.hi.editing = False
        self.range_message.Hide()
        self.Layout()
        self.controller.set_level_range(lo, hi)
        self.spectrum.level_range = (lo, hi)
        self.lo.set_value(fmt.plain_number(lo))
        self.hi.set_value(fmt.plain_number(hi))
        self.spectrum.Refresh()

    def _range_error(self, text: str) -> None:
        self.range_message.set(text, "ErrText")
        self.range_message.Show()
        self.lo.editing = self.hi.editing = True
        self.range_message.GetParent().Layout()

    def _reset(self) -> None:
        self.lo.editing = self.hi.editing = False
        self.lo.set_value("-100")
        self.hi.set_value("0")
        self._range()

    def update(self, light: bool = False) -> None:
        c = self.controller
        if not light:
            self.tree.set_roots(c.roots, "" if c.roots else "No devices connected. Connect one on the Devices tab.")
        sel = c.live_selected
        self.tree.set_selected(sel.key if sel else None)
        self.draw_charts()

    def draw_charts(self) -> None:
        c = self.controller
        sel = c.live_selected
        feed = c.pool.feed("live", sel.gid or str(id(sel.ref))) if sel is not None else None
        name = sel.name if sel is not None else ""
        if not self.IsShownOnScreen():
            return
        self.time_chart.show(feed, name, gone=c.live_gone)
        self.spectrum.show(feed, name, gone=c.live_gone)
