"""The third Configuration column: instances of a host with their previews, or a component's previews."""

from __future__ import annotations

from typing import TYPE_CHECKING

import wx

from .. import fmt, theme
from ..controller import HISTORY_CHOICES
from ..tree_model import INPUT_PORT, Node, signal_labels
from . import glyphs
from .chart import Chart
from .dialogs import ConfirmDialog, DialogState, TypePickerDialog
from .paint import Painted, ellipsize, measure, set_font
from .popup import tips
from .splitter import Splitter
from .widgets import Box, Button, Dropdown, Label, TextField

if TYPE_CHECKING:
    from ..controller import Controller

NOT_CONNECTED = "— (not connected)"


class SectionHeader(Painted):
    def __init__(self, parent: wx.Window, column: "PreviewColumn", inst: Node, removable: bool) -> None:
        super().__init__(parent)
        self.column = column
        self.inst = inst
        self.removable = removable
        self.hover_x = False
        self.background = "Field"
        self.SetMinSize((-1, theme.row_height(parent) + theme.px(4)))
        self.Bind(wx.EVT_LEFT_UP, self._click)
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: (setattr(self, "hover_x", False), tips.hide(), self.Refresh()))

    def _xrect(self) -> wx.Rect:
        w, h = self.GetClientSize()
        s = h
        return wx.Rect(w - s, 0, s, h)

    def _motion(self, evt: wx.MouseEvent) -> None:
        on = self.removable and self._xrect().Contains(evt.GetPosition())
        if on != self.hover_x:
            self.hover_x = on
            self.Refresh()

    def _click(self, evt: wx.MouseEvent) -> None:
        if self.removable and self._xrect().Contains(evt.GetPosition()) and DialogState.open == 0:
            if not self.column.controller.is_busy(f"rminst:{self.inst.key}"):
                self.column.remove_instance(self.inst)

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        set_font(gc, "Text", bold=True)
        avail = w - theme.px(12) - (h if self.removable else 0)
        t = ellipsize(gc, self.inst.name, avail)
        th = measure(gc, t)[1]
        gc.DrawText(t, theme.px(8), (h - th) / 2)
        if self.removable:
            busy = self.column.controller.is_busy(f"rminst:{self.inst.key}")
            r = self._xrect()
            token = "TextDisabled" if busy else ("Accent" if self.hover_x else "TextDim")
            glyphs.cross(gc, r.x + r.width / 2, h / 2, token)


class PreviewPanel(Box):
    """Port rows, then one chart per output signal sharing the height equally."""

    def __init__(self, parent: wx.Window, column: "PreviewColumn", component: Node, signals: list[Node], total: int) -> None:
        super().__init__(parent, "Panel")
        self.column = column
        self.component = component
        self.ports: list[tuple[Node, Label, Dropdown]] = []
        self.charts: list[tuple[Node, Chart]] = []
        s = wx.BoxSizer(wx.VERTICAL)
        if component.kind in ("functionBlock", "channel"):
            for port in [c for c in component.children if c.kind == INPUT_PORT]:
                row = wx.BoxSizer(wx.HORIZONTAL)
                label = Label(self, port.name, "Text", ellipsis=True)
                label.SetMinSize((theme.px(70), theme.text_height(self)))
                dd = Dropdown(self, lambda key, port=port: self.column.choose_signal(port, key))
                row.Add(label, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(8))
                row.Add(dd, 1, wx.ALIGN_CENTER_VERTICAL)
                s.Add(row, 0, wx.EXPAND | wx.LEFT | wx.RIGHT | wx.TOP, theme.px(6))
                self.ports.append((port, label, dd))
        if total > len(signals):
            s.Add(Label(self, f"Previewing {len(signals)} of {total} signals", "TextDim"), 0, wx.ALL, theme.px(6))
        if not signals:
            empty = "This component has no signals"
            s.Add(Label(self, empty, "TextDisabled", align="center"), 1, wx.EXPAND | wx.ALL, theme.px(8))
        for sig in signals:
            chart = Chart(self)
            s.Add(chart, 1, wx.EXPAND | wx.ALL, theme.px(6))
            self.charts.append((sig, chart))
        self.SetSizer(s)

    def update(self, labels: list[tuple[str, str, str]], by_gid: dict[str, str]) -> None:
        """Re-resolve the panel's nodes in the current model by path key, then show their state."""
        c = self.column.controller
        nodes = c.nodes
        self.component = nodes.get(self.component.key, self.component)
        self.ports = [(nodes.get(port.key, port), label, dd) for port, label, dd in self.ports]
        self.charts = [(nodes.get(sig.key, sig), chart) for sig, chart in self.charts]
        dev = c.owning_device(self.component)
        writable = dev is not None and not dev.view_only and not dev.locked and dev.state == "Connected"
        for port, label, dd in self.ports:
            missing = port.requires_signal and not port.connected_gid
            label.set(port.name, "ErrText" if missing else "Text")
            if not port.connected_gid:
                text = NOT_CONNECTED
            else:
                text = by_gid.get(port.connected_gid, "(current)")
            dd.set([("", NOT_CONNECTED, "")] + labels, text)
            dd.set_state(enabled=writable, busy=c.is_busy(f"port:{port.key}"))

    def draw_charts(self) -> None:
        c = self.column.controller
        for sig, chart in self.charts:
            feed = c.pool.feed("preview", sig.gid or str(id(sig.ref)))
            chart.show(feed, sig.name)


class PreviewColumn(Box):
    def __init__(self, parent: wx.Window, controller: "Controller") -> None:
        super().__init__(parent, "Panel")
        self.controller = controller
        bar = Box(self, "Panel")
        self.title = Label(bar, "Preview", "Text", bold=True)
        self.add_button = Button(bar, "+ Add instance", self._add_instance)
        bs = wx.BoxSizer(wx.HORIZONTAL)
        bs.Add(self.title, 1, wx.ALIGN_CENTER_VERTICAL)
        bs.Add(self.add_button, 0, wx.ALIGN_CENTER_VERTICAL)
        bar.SetSizer(bs)
        self.history_row = Box(self, "Panel")
        hs = wx.BoxSizer(wx.HORIZONTAL)
        hs.Add(Label(self.history_row, "History", "TextDim", size=12), 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(8))
        self.history = TextField(self.history_row, fmt.plain_number(controller.preview_history), suffix="s",
                                 width=theme.px(90), choices=lambda: [fmt.plain_number(v) for v in HISTORY_CHOICES],
                                 on_commit=self._history)
        hs.Add(self.history, 0, wx.ALIGN_CENTER_VERTICAL)
        self.history_row.SetSizer(hs)
        self.message = Label(self, "", "ErrText", ellipsis=True)
        self.body = Box(self, "Panel")
        self.body.SetSizer(wx.BoxSizer(wx.VERTICAL))
        s = wx.BoxSizer(wx.VERTICAL)
        s.Add(bar, 0, wx.EXPAND | wx.ALL, theme.px(8))
        s.Add(self.history_row, 0, wx.EXPAND | wx.LEFT | wx.RIGHT | wx.BOTTOM, theme.px(8))
        s.Add(self.message, 0, wx.EXPAND | wx.LEFT | wx.RIGHT, theme.px(8))
        s.Add(self.body, 1, wx.EXPAND)
        self.SetSizer(s)
        self.signature: tuple | None = None
        self.panels: list[PreviewPanel] = []
        self.sections: Splitter | None = None
        self.host: Node | None = None

    def _history(self, text: str) -> None:
        try:
            v = float(text)
        except ValueError:
            self.history.set_value(fmt.plain_number(self.controller.preview_history))
            return
        applied = self.controller.set_preview_history(v)
        self.history.editing = False
        self.history.set_value(fmt.plain_number(applied))

    def _structure(self) -> tuple:
        c = self.controller
        node = c.config_selected
        panels, is_host = c.preview_signals()
        return (node.key if node else None, is_host, bool(c.roots), bool(node and c.is_busy(f"addinst:{node.key}")),
                tuple((p.key, tuple(x.key for x in p.children if x.kind == INPUT_PORT),
                       tuple(s.key for s in sigs), total) for p, sigs, total in panels))

    def update(self) -> None:
        c = self.controller
        node = c.config_selected
        panels, is_host = c.preview_signals()
        self.title.set("Instances & Previews" if is_host else "Preview")
        self.add_button.Show(is_host)
        self.history_row.Show(node is not None)
        self.history.set_value(fmt.plain_number(c.preview_history))
        busy = node is not None and c.is_busy(f"addinst:{node.key}")
        dev = c.owning_device(node)
        writable = dev is not None and not dev.view_only and not dev.locked and dev.state == "Connected"
        self.add_button.set_state(enabled=writable and bool(node and node.types) and DialogState.open == 0, busy=busy)
        self.message.set(c.instance_error if is_host else "")
        self.message.Show(bool(c.instance_error) and is_host)
        sig = self._structure()
        if sig != self.signature:
            self.signature = sig
            self._rebuild(node, panels, is_host)
        all_sigs = c.all_signals()
        labels = signal_labels(all_sigs)
        entries = [(s.gid, label, s.gid) for s, label in zip(all_sigs, labels)]
        by_gid = {s.gid: label for s, label in zip(all_sigs, labels)}
        for p in self.panels:
            p.update(entries, by_gid)
        self.Layout()

    def _rebuild(self, node: Node | None, panels: list, is_host: bool) -> None:
        self.Freeze()
        sizer = self.body.GetSizer()
        sizer.Clear(delete_windows=True)
        self.panels = []
        self.sections = None
        self.host = node if is_host else None
        if node is None:
            text = "Select a component to preview its signals" if self.controller.roots else ""
            sizer.Add(Label(self.body, text, "TextDisabled", align="center"), 1, wx.EXPAND | wx.ALL, theme.px(8))
        elif node.kind == "folder":
            pass
        elif is_host and not panels:
            creating = self.controller.is_busy(f"addinst:{node.key}")
            text = "Creating an instance…" if creating else "No instances"
            sizer.Add(Label(self.body, text, "TextDisabled", align="center"), 1, wx.EXPAND | wx.ALL, theme.px(8))
        elif is_host:
            split = Splitter(self.body, vertical=False, on_drag_end=self._sections_dragged, token="Panel")
            frames = []
            for inst, sigs, total in panels:
                frame = Box(split, "Panel")
                fs = wx.BoxSizer(wx.VERTICAL)
                fs.Add(SectionHeader(frame, self, inst, len(panels) > 1), 0, wx.EXPAND)
                panel = PreviewPanel(frame, self, inst, sigs, total)
                fs.Add(panel, 1, wx.EXPAND)
                frame.SetSizer(fs)
                frames.append(frame)
                self.panels.append(panel)
            split.set_panes(frames, self._section_fractions(node, len(frames)))
            self.sections = split
            sizer.Add(split, 1, wx.EXPAND | wx.LEFT | wx.RIGHT | wx.BOTTOM, theme.px(8))
        else:
            comp, sigs, total = panels[0]
            panel = PreviewPanel(self.body, self, comp, sigs, total)
            self.panels.append(panel)
            sizer.Add(panel, 1, wx.EXPAND)
        self.body.Layout()
        self.Thaw()

    def _section_entries(self) -> dict[str, str]:
        out = {}
        for item in self.controller.settings.get_list("layout/instanceSections"):
            gid, _, fr = item.rpartition("=")
            if gid:
                out[gid] = fr
        return out

    def _store_sections(self, entries: dict[str, str]) -> None:
        self.controller.settings.set_list("layout/instanceSections", [f"{g}={f}" for g, f in entries.items()])
        self.controller.settings.save()

    def _section_fractions(self, host: Node, count: int) -> list[float] | None:
        entries = self._section_entries()
        raw = entries.get(host.gid)
        if raw is None:
            return None
        try:
            fr = [float(x) for x in raw.split(",")]
        except ValueError:
            fr = []
        if len(fr) != count or any(f <= 0 for f in fr):
            del entries[host.gid]
            self._store_sections(entries)
            return None
        return fr

    def _sections_dragged(self, fractions: list[float]) -> None:
        if self.host is None:
            return
        entries = self._section_entries()
        entries[self.host.gid] = ",".join(f"{f:.4f}" for f in fractions)
        self._store_sections(entries)

    def choose_signal(self, port: Node, gid: str) -> None:
        target = None
        if gid:
            target = next((s for s in self.controller.all_signals() if s.gid == gid), None)
            if target is None:
                return
        if (target.gid if target else "") == port.connected_gid:
            return
        self.controller.connect_port(port, target)

    def _add_instance(self) -> None:
        host = self.controller.config_selected
        if host is None or not host.types:
            return
        if len(host.types) == 1:
            t = host.types[0]
        else:
            dlg = TypePickerDialog(wx.GetTopLevelParent(self), "Add instance", host.types)
            if dlg.run() != wx.ID_OK or dlg.choice is None:
                return
            t = dlg.choice
        self.controller.add_instance(host, t.id, t.name)

    def remove_instance(self, inst: Node) -> None:
        dlg = ConfirmDialog(wx.GetTopLevelParent(self), "Remove instance", f"Remove the instance “{inst.name}”?", "Remove")
        if dlg.run() == wx.ID_OK:
            self.controller.remove_instance(inst)

    def draw_charts(self) -> None:
        for p in self.panels:
            p.draw_charts()
