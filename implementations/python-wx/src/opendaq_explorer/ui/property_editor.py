"""The property editor: a two-column form drawn from the property snapshot.

The field the user is typing in belongs to the user: a snapshot rebuild
updates every other field and leaves that one's text alone.
"""

from __future__ import annotations

from typing import TYPE_CHECKING, Any, Callable

import wx

from .. import fmt, theme
from .. import property_model as pm
from ..settings import SEP
from ..worker import Result
from . import glyphs
from .dialogs import InspectDialog, ThemedDialog, ValueTree, WrapText
from .paint import Painted, measure, set_font, ellipsize
from .popup import MenuItem, popup_at_pointer
from .widgets import Box, Button, CheckBox, Dropdown, Label, ScrollArea, TextField, field_height

if TYPE_CHECKING:
    from ..controller import Controller
    from ..tree_model import Node

LABEL_W = 140
INDENT = 14


def metadata_menu(owner: wx.Window, row: pm.Row) -> None:
    """Non-clickable metadata items, read now and held while the menu stays open."""
    items = [MenuItem(f"{k}: {v}", None, enabled=False) for k, v in pm.metadata(row)]
    popup_at_pointer(owner, items)


class GroupHeader(Painted):
    def __init__(self, parent: wx.Window, text: str, depth: int, expanded: bool, on_toggle: Callable[[], None]) -> None:
        super().__init__(parent)
        self.text = text
        self.depth = depth
        self.expanded = expanded
        self.on_toggle = on_toggle
        self.background = "Panel"
        self.SetMinSize((-1, field_height(parent)))
        self.Bind(wx.EVT_LEFT_DOWN, lambda e: self.on_toggle())

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        gc.SetPen(wx.TRANSPARENT_PEN)
        gc.SetBrush(wx.Brush(theme.colour("Field")))
        gc.DrawRoundedRectangle(0, 1, w, h - 2, theme.px(2))
        x = theme.px(4) + self.depth * theme.px(INDENT)
        glyphs.triangle(gc, self.expanded, x, h / 2)
        set_font(gc, "Accent")
        t = ellipsize(gc, self.text, w - x - theme.px(20))
        th = measure(gc, t)[1]
        gc.DrawText(t, x + theme.px(14), (h - th) / 2)


class RowPanel(Box):
    """One form row: label, field widgets and the inline message beneath."""

    def __init__(self, parent: wx.Window, editor: "PropertyEditor", row: pm.Row, depth: int) -> None:
        super().__init__(parent, "Panel")
        self.editor = editor
        self.row = row
        self.depth = depth
        self.fields: list[Any] = []
        self.message = WrapText(self, "", "ErrText", theme.px(300))
        self.message.Hide()
        outer = wx.BoxSizer(wx.VERTICAL)
        line = wx.BoxSizer(wx.HORIZONTAL)
        self.line = line
        outer.Add(line, 0, wx.EXPAND)
        outer.Add(self.message, 0, wx.EXPAND | wx.LEFT, theme.px(LABEL_W))
        self.SetSizer(outer)
        if row.kind != "callable":
            lw = theme.px(LABEL_W) - depth * theme.px(INDENT)
            self.label = Label(self, row.name, "Text", ellipsis=True)
            self.label.SetMinSize((lw - theme.px(8), theme.text_height(self)))
            line.Add((depth * theme.px(INDENT), 1))
            line.Add(self.label, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(8))
        self.Bind(wx.EVT_RIGHT_UP, self._menu)

    def bind_menu(self) -> None:
        def bind(win: wx.Window) -> None:
            if isinstance(win, wx.TextCtrl):
                win.Bind(wx.EVT_CONTEXT_MENU, lambda e: metadata_menu(self, self.row))
            else:
                win.Bind(wx.EVT_RIGHT_UP, self._menu)
            for c in win.GetChildren():
                bind(c)

        bind(self)

    def _menu(self, _evt: wx.MouseEvent) -> None:
        metadata_menu(self, self.row)

    def set_message(self, text: str, token: str) -> None:
        shown = bool(text)
        if text != self.message.text or token != self.message.token or shown != self.message.IsShown():
            self.message.wrap_width = max(theme.px(100), self.GetSize().width - theme.px(LABEL_W))
            self.message.set(text, token)
            self.message.Show(shown)
            self.InvalidateBestSize()
            self.Layout()
            self.GetParent().Layout()
            self.editor.relayout_soon()


class PropertyEditor(Box):
    def __init__(self, parent: wx.Window, controller: "Controller") -> None:
        super().__init__(parent, "Panel")
        self.controller = controller
        self.header = Label(self, "Properties", "Text", bold=True, ellipsis=True)
        self.area = ScrollArea(self, "Panel")
        s = wx.BoxSizer(wx.VERTICAL)
        s.Add(self.header, 0, wx.EXPAND | wx.ALL, theme.px(8))
        s.Add(self.area, 1, wx.EXPAND | wx.LEFT, theme.px(8))
        self.SetSizer(s)
        self.signature: tuple | None = None
        self.panels: dict[str, RowPanel] = {}
        self.messages: dict[str, tuple[str, str, Any]] = {}
        self.component_key: str | None = None
        self._relayout_pending = False
        self.empty: Label | None = None

    def relayout_soon(self) -> None:
        if not self._relayout_pending:
            self._relayout_pending = True
            wx.CallAfter(self._relayout)

    def _relayout(self) -> None:
        self._relayout_pending = False
        if self:
            self.area.relayout()

    def _device_flags(self) -> tuple[bool, bool, bool]:
        node = self.controller.config_selected
        dev = self.controller.owning_device(node)
        if dev is None:
            return False, False, False
        return dev.view_only, dev.locked, dev.state == "Reconnecting"

    def update(self) -> None:
        c = self.controller
        node = c.config_selected
        view_only, locked, reconnecting = self._device_flags()
        header = "Properties"
        if node is not None and node.kind not in ("folder", "signal"):
            if view_only:
                header = "Properties — view only"
            elif locked:
                header = "Properties — locked"
            if reconnecting:
                header += " — reconnecting"
            if not c.live_updates_ok:
                header += " — live updates unavailable"
        self.header.set(header, "Text")
        if node is None:
            text = "Select a component" if c.roots else ""
            self._show_empty(text)
            return
        if node.kind == "folder":
            self._show_empty("Folders have no properties", node.name)
            return
        if node.kind == "signal":
            self._show_empty("Signals have no properties")
            return
        if c.props_for != node.key:
            self._show_empty("")
            return
        if c.props_error and not c.props:
            self._show_empty(f"Could not read properties: {c.props_error}")
            return
        if not c.props:
            self._show_empty("No properties")
            return
        if self.component_key != node.key:
            self.messages.clear()
            self.component_key = node.key
        sig = self._signature(c.props, node, view_only, locked, reconnecting)
        if sig != self.signature:
            self._build(c.props, node, view_only, locked, reconnecting)
            self.signature = sig
        self._fill(c.props, view_only, locked, reconnecting)

    def _signature(self, rows: list[pm.Row], node: "Node", *flags: bool) -> tuple:
        out: list[Any] = [node.key, flags]

        def visit(rs: list[pm.Row]) -> None:
            for r in rs:
                collapsed = self._collapsed(node, r)
                out.append((r.path, r.kind, r.read_only, collapsed, len(r.selection or []), r.callable.invalid if r.callable else ""))
                if r.children and not collapsed:
                    visit(r.children)

        visit(rows)
        return tuple(out)

    def _collapsed(self, node: "Node", row: pm.Row) -> bool:
        return f"{node.gid}{SEP}{row.path}" in self.controller.collapsed_groups

    def _show_empty(self, text: str, title: str = "") -> None:
        self.signature = None
        self.panels = {}
        content = Box(self.area.viewport, "Panel")
        s = wx.BoxSizer(wx.VERTICAL)
        if title:
            s.Add(Label(content, title, "Text", bold=True), 0, wx.BOTTOM, theme.px(6))
        if text:
            s.Add(Label(content, text, "TextDisabled"), 0)
        content.SetSizer(s)
        self.Freeze()
        self.area.set_content(content)
        self.Thaw()

    def _build(self, rows: list[pm.Row], node: "Node", view_only: bool, locked: bool, reconnecting: bool) -> None:
        content = Box(self.area.viewport, "Panel")
        s = wx.BoxSizer(wx.VERTICAL)
        self.panels = {}

        def add(rs: list[pm.Row], depth: int) -> None:
            for r in rs:
                if r.kind in ("object", "struct"):
                    collapsed = self._collapsed(node, r)
                    key = f"{node.gid}{SEP}{r.path}"
                    header = GroupHeader(content, r.name, depth, not collapsed,
                                         lambda key=key, collapsed=collapsed: self._toggle_group(key, not collapsed))
                    header.Bind(wx.EVT_RIGHT_UP, lambda e, r=r: metadata_menu(header, r))
                    s.Add(header, 0, wx.EXPAND | wx.TOP | wx.RIGHT, theme.px(2))
                    if not collapsed:
                        add(r.children, depth + 1)
                    continue
                panel = RowPanel(content, self, r, depth)
                self._make_fields(panel, r)
                panel.bind_menu()
                self.panels[r.path] = panel
                s.Add(panel, 0, wx.EXPAND | wx.TOP | wx.RIGHT, theme.px(3))

        add(rows, 0)
        content.SetSizer(s)
        self.Freeze()
        self.area.set_content(content)
        self.Thaw()

    def _toggle_group(self, key: str, collapsed: bool) -> None:
        self.controller.set_group_collapsed(key, collapsed)
        self.update()

    def _make_fields(self, panel: RowPanel, r: pm.Row) -> None:
        line = panel.line
        k = r.kind
        path = r.path
        if k == "bool":
            cb = CheckBox(panel, bool(r.value), lambda v, path=path: self._commit_value(path, v))
            panel.fields = [cb]
            line.Add(cb, 0, wx.ALIGN_CENTER_VERTICAL)
        elif k in ("int", "float", "string", "list", "readonly"):
            choices = None
            if r.suggested:
                choices = (lambda r=r: [pm.format_value(r.kind, v) if not isinstance(v, str) else v for v in r.suggested])
            tf = TextField(panel, r.text, suffix=r.unit, choices=choices,
                           on_commit=lambda t, path=path: self._commit_text(path, t),
                           on_edit=lambda t, path=path: self._edited(path),
                           on_escape=lambda path=path: self._edited(path))
            panel.fields = [tf]
            line.Add(tf, 1, wx.ALIGN_CENTER_VERTICAL)
        elif k in ("selection", "enum"):
            dd = Dropdown(panel, lambda key, path=path: self._commit_value(path, key))
            panel.fields = [dd]
            line.Add(dd, 1, wx.ALIGN_CENTER_VERTICAL)
        elif k in ("ratio", "complex"):
            a = TextField(panel, "", on_commit=lambda t, path=path: self._commit_pair(path),
                          on_edit=lambda t, path=path: self._edited(path), width=theme.px(60))
            b = TextField(panel, "", on_commit=lambda t, path=path: self._commit_pair(path),
                          on_edit=lambda t, path=path: self._edited(path), width=theme.px(60))
            panel.fields = [a, b]
            line.Add(a, 1, wx.ALIGN_CENTER_VERTICAL)
            line.Add(Label(panel, " / " if k == "ratio" else " + ", "TextDim"), 0, wx.ALIGN_CENTER_VERTICAL)
            line.Add(b, 1, wx.ALIGN_CENTER_VERTICAL)
            if k == "complex":
                line.Add(Label(panel, " i", "TextDim"), 0, wx.ALIGN_CENTER_VERTICAL)
        elif k in ("listview", "dict"):
            summary = TextField(panel, f"{r.count} items")
            summary.set_state(read_only=True)
            btn = Button(panel, "Inspect…", lambda path=path: self._inspect(path))
            panel.fields = [summary, btn]
            line.Add(summary, 1, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, theme.px(6))
            line.Add(btn, 0, wx.ALIGN_CENTER_VERTICAL)
        elif k == "callable":
            label = r.name + ("…" if r.callable and r.callable.args else "")
            btn = Button(panel, label, lambda path=path: self._call(path), full_width=True)
            panel.fields = [btn]
            line.Add((panel.depth * theme.px(INDENT), 1))
            line.Add(btn, 1, wx.ALIGN_CENTER_VERTICAL)

    def _row(self, path: str) -> pm.Row | None:
        return pm.flatten(self.controller.props).get(path)

    def _fill(self, rows: list[pm.Row], view_only: bool, locked: bool, reconnecting: bool) -> None:
        flat = pm.flatten(rows)
        for path, panel in self.panels.items():
            r = flat.get(path)
            if r is None:
                continue
            panel.row = r
            busy = self.controller.is_busy(f"prop:{self.controller.props_for}:{path}") or \
                self.controller.is_busy(f"call:{self.controller.props_for}:{path}")
            device_ro = view_only or locked
            ro = (r.read_only and r.kind != "callable") or device_ro
            reason = ("The device is view-only" if view_only else "The device is locked" if locked else
                      "This property is read-only" if r.read_only and r.kind != "callable" else "")
            enabled = not reconnecting
            msg = self.messages.get(path)
            if msg is not None and msg[2] is not None and msg[2] != r.value:
                del self.messages[path]
                msg = None
            panel.set_message(msg[0] if msg else "", msg[1] if msg else "ErrText")
            k = r.kind
            for f in panel.fields:
                f.tip = reason
            if k == "bool":
                cb: CheckBox = panel.fields[0]
                cb.value = bool(r.value)
                cb.read_only, cb.enabled, cb.busy = ro, enabled, busy
                cb.Refresh()
            elif k in ("int", "float", "string", "list", "readonly"):
                tf: TextField = panel.fields[0]
                tf.set_value(r.text)
                tf.set_state(read_only=ro or k == "readonly", enabled=enabled, busy=busy)
            elif k == "selection":
                dd: Dropdown = panel.fields[0]
                dd.set([(key, text, "") for key, text in (r.selection or [])], r.selection_text())
                dd.set_state(enabled=enabled, read_only=ro, busy=busy)
            elif k == "enum":
                dd = panel.fields[0]
                dd.set([(n, n, "") for n in r.enum_names], str(r.value or ""))
                dd.set_state(enabled=enabled, read_only=ro, busy=busy)
            elif k == "ratio":
                a, b = panel.fields
                a.set_value(str(r.value[0]))
                b.set_value(str(r.value[1]))
                for f in (a, b):
                    f.set_state(read_only=ro, enabled=enabled, busy=busy)
            elif k == "complex":
                a, b = panel.fields
                a.set_value(fmt.sig(r.value[0]))
                b.set_value(fmt.sig(r.value[1]))
                for f in (a, b):
                    f.set_state(read_only=ro, enabled=enabled, busy=busy)
            elif k in ("listview", "dict"):
                panel.fields[0].set_value(f"{r.count} items")
                panel.fields[1].set_state(enabled=enabled)
            elif k == "callable":
                btn: Button = panel.fields[0]
                invalid = r.callable.invalid if r.callable else ""
                btn.set_state(enabled=enabled and not invalid, busy=busy, read_only=device_ro)
                btn.tip = invalid or reason

    def _edited(self, path: str) -> None:
        if path in self.messages:
            del self.messages[path]
            panel = self.panels.get(path)
            if panel is not None:
                panel.set_message("", "ErrText")

    def _set_message(self, path: str, text: str, token: str, value_at: Any) -> None:
        if text:
            self.messages[path] = (text, token, value_at)
        else:
            self.messages.pop(path, None)
        panel = self.panels.get(path)
        if panel is not None:
            panel.set_message(text, token)

    def _commit_text(self, path: str, text: str) -> None:
        r = self._row(path)
        panel = self.panels.get(path)
        if r is None or panel is None:
            return
        tf: TextField = panel.fields[0]
        try:
            if r.kind == "int":
                value: Any = pm.parse_int(text)
            elif r.kind == "float":
                value = pm.parse_float(text)
            elif r.kind == "list":
                value = pm.parse_list(r.item_core, text)
            else:
                value = text
        except pm.ParseError as exc:
            self._set_message(path, str(exc), "ErrText", None)
            tf.editing = True
            return
        note = ""
        if r.kind in ("int", "float"):
            value, note = pm.clamp(r, value)
            if r.kind == "int":
                value = int(value)
        if value == r.value:
            tf.editing = False
            tf.set_value(r.text)
            self._set_message(path, note, "WarnText", r.value)
            return
        self._write(r, value, note)

    def _commit_pair(self, path: str) -> None:
        r = self._row(path)
        panel = self.panels.get(path)
        if r is None or panel is None:
            return
        a, b = panel.fields
        try:
            value = pm.parse_ratio(a.value(), b.value()) if r.kind == "ratio" else pm.parse_complex(a.value(), b.value())
        except pm.ParseError as exc:
            self._set_message(path, str(exc), "ErrText", None)
            a.editing = b.editing = True
            return
        a.editing = b.editing = False
        if tuple(value) == tuple(r.value):
            return
        self._write(r, value, "")

    def _commit_value(self, path: str, value: Any) -> None:
        r = self._row(path)
        if r is None or value == r.value:
            return
        self._write(r, value, "")

    def _write(self, r: pm.Row, value: Any, note: str) -> None:
        path = r.path
        self._set_message(path, "", "ErrText", None)

        def done(result: Result) -> None:
            current = self._row(path)
            live = current.value if current is not None else None
            if result.ok:
                self._set_message(path, note, "WarnText", None)
            else:
                self._set_message(path, result.error, "ErrText", live)
            panel = self.panels.get(path)
            if panel is not None:
                for f in panel.fields:
                    if isinstance(f, TextField):
                        f.editing = False
            self.update()

        self.controller.write_property(r, value, done)
        self.update()

    def _inspect(self, path: str) -> None:
        r = self._row(path)
        if r is not None:
            InspectDialog(wx.GetTopLevelParent(self), r.name, r.value).run()

    def _call(self, path: str) -> None:
        r = self._row(path)
        if r is None or r.callable is None or r.callable.invalid:
            return
        if not r.callable.args:
            def done(result: Result) -> None:
                self.update()
                CallableDialog(wx.GetTopLevelParent(self), self.controller, r, result).run()

            self.controller.invoke(r, [], done)
            self.update()
            return
        CallableDialog(wx.GetTopLevelParent(self), self.controller, r, None).run()


class CallableDialog(ThemedDialog):
    """Typed argument fields, a Call button and the outcome beneath; Call may be pressed again."""

    def __init__(self, parent: wx.Window, controller: "Controller", row: pm.Row, outcome: Result | None) -> None:
        super().__init__(parent, row.name, 480)
        self.controller = controller
        self.row = row
        self.fields: list[tuple[pm.Argument, TextField, Label]] = []
        spec = row.callable
        assert spec is not None
        grid = wx.FlexGridSizer(cols=2, vgap=theme.px(4), hgap=theme.px(8))
        grid.AddGrowableCol(1)
        for arg in spec.args:
            type_name = arg.core.removeprefix("ct")
            if arg.core == "ctList":
                type_name = f"List of {arg.item_core.removeprefix('ct')}"
            grid.Add(Label(self, f"{arg.name} ({type_name})", "TextDim"), 0, wx.ALIGN_CENTER_VERTICAL)
            box = wx.BoxSizer(wx.VERTICAL)
            tf = TextField(self, "", on_commit=lambda t: self._call())
            msg = Label(self, "", "ErrText")
            msg.Hide()
            box.Add(tf, 0, wx.EXPAND)
            box.Add(msg, 0)
            grid.Add(box, 1, wx.EXPAND)
            self.fields.append((arg, tf, msg))
        if spec.args:
            self.body.Add(grid, 0, wx.EXPAND | wx.BOTTOM, theme.px(10))
            self.call_button = self.add_button("Call", self._call)
        self.outcome_title = Label(self, "Outcome", "TextDim")
        self.body.Add(self.outcome_title, 0, wx.BOTTOM, theme.px(4))
        self.outcome = wx.BoxSizer(wx.VERTICAL)
        self.body.Add(self.outcome, 0, wx.EXPAND)
        self.outcome_title.Show(outcome is not None)
        self.add_button("Close", lambda: self.close(wx.ID_CLOSE))
        if outcome is not None:
            self._show(outcome)
        if self.fields:
            wx.CallAfter(lambda: self and self.fields[0][1].ctrl.SetFocus())

    def _parse(self, arg: pm.Argument, text: str) -> Any:
        if arg.core == "ctList":
            return pm.parse_list(arg.item_core if arg.item_core != "ctUndefined" else "ctString", text)
        return pm.parse_scalar(arg.core, text)

    def _call(self) -> None:
        values = []
        failed = False
        for arg, tf, msg in self.fields:
            tf.editing = False
            try:
                values.append(self._parse(arg, tf.value()))
                msg.set("")
                msg.Hide()
            except pm.ParseError as exc:
                msg.set(str(exc), "ErrText")
                msg.Show()
                failed = True
        self.refit()
        if failed:
            return
        self.call_button.set_state(busy=True)
        self.controller.invoke(self.row, values, self._done)

    def _done(self, result: Result) -> None:
        if not self:
            return
        if hasattr(self, "call_button"):
            self.call_button.set_state(busy=False)
        self._show(result)

    def _show(self, result: Result) -> None:
        self.outcome.Clear(delete_windows=True)
        self.outcome_title.Show()
        width = self.width - theme.px(28)
        if not result.ok:
            self.outcome.Add(WrapText(self, result.error, "ErrText", width), 0, wx.EXPAND)
        elif self.row.callable and self.row.callable.returns:
            self.outcome.Add(ValueTree(self, result.value, width), 0, wx.EXPAND)
        else:
            self.outcome.Add(Label(self, "Succeeded", "OkText"), 0)
        self.refit()
