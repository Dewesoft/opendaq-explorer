"""The Configuration tab: toolbar over the device tree, the property editor and the preview column."""

from __future__ import annotations

from typing import TYPE_CHECKING

import wx

from .. import theme
from ..tree_model import FOLDER, FUNCTION_BLOCK, Node
from .dialogs import BusyDialog, ConfirmDialog, DialogState, InfoDialog, TypePickerDialog
from .preview import PreviewColumn
from .property_editor import PropertyEditor
from .splitter import Splitter
from .tree_view import TreeView
from .widgets import Box, Button, Dropdown, Label, VSeparator

if TYPE_CHECKING:
    from ..controller import Controller


def primary_status(node: Node) -> tuple[str, str] | None:
    if not node.statuses:
        return None
    pick = next((s for s in node.statuses if s[0] == "ComponentStatus"), node.statuses[0])
    return pick[1], pick[2] or pick[1]


class ConfigTab(Box):
    def __init__(self, parent: wx.Window, controller: "Controller") -> None:
        super().__init__(parent, "Background")
        self.controller = controller
        self.toolbar = Box(self, "Panel")
        tb = self.toolbar
        self.mode_label = Label(tb, "Mode", "TextDim")
        self.mode = Dropdown(tb, self._mode, width=theme.px(130))
        self.lock = Button(tb, "Lock", self._lock, labels=["Lock", "Unlock"])
        self.add_fb = Button(tb, "Add function block…", self._add_fb)
        self.remove_fb = Button(tb, "Remove function block", self._remove_fb)
        self.load = Button(tb, "Load…", self._load)
        self.save = Button(tb, "Save…", self._save)
        self.active = Button(tb, "Active", self._active, labels=["Active", "Inactive"])
        self.info = Button(tb, "Info…", self._info)
        self.status = Button(tb, "Status", self._status, width=theme.px(220))
        wrap = wx.WrapSizer(wx.HORIZONTAL, 0)
        gap = theme.px(6)

        def group(items: list[wx.Window]) -> wx.BoxSizer:
            g = wx.BoxSizer(wx.HORIZONTAL)
            for i, it in enumerate(items):
                g.Add(it, 0, wx.ALIGN_CENTER_VERTICAL | (wx.LEFT if i else 0), gap)
            return g

        wrap.Add(group([self.mode_label, self.mode, self.lock]), 0, wx.ALL, gap)
        wrap.Add(VSeparator(tb), 0, wx.EXPAND | wx.TOP | wx.BOTTOM, gap)
        wrap.Add(group([self.add_fb, self.remove_fb, self.load, self.save]), 0, wx.ALL, gap)
        wrap.Add(VSeparator(tb), 0, wx.EXPAND | wx.TOP | wx.BOTTOM, gap)
        wrap.Add(group([self.active, self.info, self.status]), 0, wx.ALL, gap)
        tb.SetSizer(wrap)
        self.split = Splitter(self, vertical=True, on_drag_end=self._columns_dragged)
        tree_pane = Box(self.split, "Panel")
        self.tree = TreeView(tree_pane, controller.config_store, lambda n: n.children, self._select, self._toggled, True)
        ts = wx.BoxSizer(wx.VERTICAL)
        ts.Add(Label(tree_pane, "Device tree", "Text", bold=True), 0, wx.ALL, theme.px(8))
        ts.Add(self.tree, 1, wx.EXPAND)
        tree_pane.SetSizer(ts)
        self.editor = PropertyEditor(self.split, controller)
        self.preview = PreviewColumn(self.split, controller)
        self.split.set_panes([tree_pane, self.editor, self.preview], self._column_fractions())
        s = wx.BoxSizer(wx.VERTICAL)
        s.Add(self.toolbar, 0, wx.EXPAND)
        s.Add(self.split, 1, wx.EXPAND)
        self.SetSizer(s)
        DialogState.listeners.append(lambda: self.update(True))

    def _column_fractions(self) -> list[float]:
        pos = self.controller.settings.get_floats("layout/configColumns", 2)
        if pos is None or not (0 < pos[0] < pos[1] < 1):
            return [0.2, 0.4, 0.4]
        return [pos[0], pos[1] - pos[0], 1 - pos[1]]

    def _columns_dragged(self, fr: list[float]) -> None:
        self.controller.settings.set_list("layout/configColumns", [f"{fr[0]:.4f}", f"{fr[0] + fr[1]:.4f}"])
        self.controller.settings.save()

    def _select(self, node: Node) -> None:
        self.controller.publish(node, "config")

    def _toggled(self, node: Node, expanded: bool) -> None:
        self.controller.save_tree_state()

    def selected(self) -> Node | None:
        return self.controller.config_selected

    def device(self) -> Node | None:
        return self.controller.owning_device(self.selected())

    def _target(self) -> Node | None:
        node = self.selected()
        if node is not None and node.is_host:
            return node
        return self.device()

    def update(self, light: bool = False) -> None:
        c = self.controller
        node = self.selected()
        roots_text = "" if c.roots else "No devices connected. Connect one on the Devices tab."
        if not light:
            self.tree.set_roots(c.roots, roots_text)
        self.tree.set_selected(node.key if node else None)
        dev = self.device()
        no_dialog = DialogState.open == 0
        has = node is not None
        view_only = bool(dev and dev.view_only)
        locked = bool(dev and dev.locked)
        reconnecting = bool(dev and dev.state == "Reconnecting")
        writes = has and dev is not None and not view_only and not locked and not reconnecting
        if dev is not None and dev.modes:
            self.mode.Show()
            self.mode_label.Show()
            self.mode.set([(m, m, "") for m in dev.modes], dev.mode)
            self.mode.set_state(enabled=has and not view_only and not reconnecting, busy=c.is_busy(f"mode:{dev.key}"))
        else:
            self.mode.Hide()
            self.mode_label.Hide()
        self.lock.set_label("Unlock" if locked else "Lock")
        self.lock.set_state(enabled=has and dev is not None and not view_only and not reconnecting,
                            busy=bool(dev and c.is_busy(f"lock:{dev.key}")), pair="Warn" if locked else None)
        target = self._target()
        self.add_fb.set_state(enabled=writes and no_dialog and bool(target and target.types), busy=c.is_busy("addfb"))
        self.remove_fb.set_state(enabled=writes and no_dialog and node is not None and node.kind == FUNCTION_BLOCK,
                                 busy=c.is_busy("removefb"))
        file_busy = c.is_busy("config-file")
        self.load.set_state(enabled=writes and no_dialog and not file_busy)
        self.save.set_state(enabled=has and dev is not None and not reconnecting and no_dialog and not file_busy)
        component = has and node.kind != FOLDER
        is_active = bool(node and node.active)
        self.active.set_label("Active" if is_active else "Inactive")
        self.active.set_state(enabled=writes and component, busy=bool(node and c.is_busy(f"active:{node.key}")),
                              pair="Ok" if (is_active and component) else None)
        self.info.set_state(enabled=component and no_dialog)
        ps = primary_status(node) if component else None
        if ps is None:
            self.status.set_label("Status")
            self.status.set_state(enabled=False, pair=None)
        else:
            value, message = ps
            self.status.set_label(f"Status: {message}")
            self.status.tip = f"Status: {message}"
            pair = {"Ok": "Ok", "Warning": "Warn", "Error": "Err"}.get(value)
            self.status.set_state(enabled=no_dialog and not reconnecting, pair=pair)
        self.toolbar.Layout()
        self.Layout()
        if not light:
            self.editor.update()
            self.preview.update()
        else:
            self.preview.update()

    def draw_charts(self) -> None:
        if self.IsShownOnScreen():
            self.preview.draw_charts()

    def _mode(self, mode: str) -> None:
        dev = self.device()
        if dev is not None and mode != dev.mode:
            self.controller.set_mode(dev, mode)

    def _lock(self) -> None:
        dev = self.device()
        if dev is not None:
            self.controller.toggle_lock(dev)

    def _add_fb(self) -> None:
        target = self._target()
        if target is None or not target.types:
            return
        dlg = TypePickerDialog(wx.GetTopLevelParent(self), "Add function block", target.types)
        if dlg.run() == wx.ID_OK and dlg.choice is not None:
            self.controller.add_function_block(target, dlg.choice.id, dlg.choice.name)

    def _remove_fb(self) -> None:
        node = self.selected()
        if node is None or node.kind != FUNCTION_BLOCK:
            return
        dlg = ConfirmDialog(wx.GetTopLevelParent(self), "Remove function block",
                            f"Remove the function block “{node.name}”?", "Remove")
        if dlg.run() == wx.ID_OK:
            self.controller.remove_function_block(node)

    def _file_dialog(self, save: bool) -> str:
        style = wx.FD_SAVE | wx.FD_OVERWRITE_PROMPT if save else wx.FD_OPEN | wx.FD_FILE_MUST_EXIST
        DialogState.open += 1
        try:
            with wx.FileDialog(wx.GetTopLevelParent(self), "Save configuration" if save else "Load configuration",
                               wildcard="Configuration (*.json)|*.json", style=style) as dlg:
                return dlg.GetPath() if dlg.ShowModal() == wx.ID_OK else ""
        finally:
            DialogState.open -= 1
            DialogState.changed()

    def _busy(self, text: str) -> BusyDialog:
        top = wx.GetTopLevelParent(self)
        busy = BusyDialog(top, text)
        busy.Show()
        busy.Update()
        return busy

    def _load(self) -> None:
        dev = self.device()
        if dev is None:
            return
        path = self._file_dialog(False)
        if path:
            self.controller.load_configuration(dev, path, self._busy("Loading configuration…"))

    def _save(self) -> None:
        dev = self.device()
        if dev is None:
            return
        path = self._file_dialog(True)
        if path:
            self.controller.save_configuration(dev, path, self._busy("Saving configuration…"))

    def _active(self) -> None:
        node = self.selected()
        if node is not None and node.kind != FOLDER:
            self.controller.toggle_active(node)

    def _info(self, tab: str = "") -> None:
        node = self.selected()
        if node is None or node.kind == FOLDER:
            return
        tabs = self.controller.read_info(node) or [("Attributes", [])]
        dlg = InfoDialog(wx.GetTopLevelParent(self), node.name, node.key, tabs, tab)
        self.controller.track_info(dlg, node)
        try:
            dlg.run()
        finally:
            self.controller.track_info(None, None)

    def _status(self) -> None:
        self._info("Statuses")
