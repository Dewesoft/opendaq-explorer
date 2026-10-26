"""Themed modal dialogs, the error surface and the copyable text, table and value-tree views."""

from __future__ import annotations

import collections
from dataclasses import dataclass, field
from typing import Any, Callable

import wx

from .. import theme
from .paint import Painted, draw_text, ellipsize, measure, set_font, wrap_lines
from .popup import MenuItem, popup_at_pointer, tips
from .widgets import Box, Button, Label, ScrollArea, TextField, apply_theme
from . import glyphs


def copy_text(text: str) -> None:
    if wx.TheClipboard.Open():
        wx.TheClipboard.SetData(wx.TextDataObject(text))
        wx.TheClipboard.Close()


class DialogState:
    """Counts open modal dialogs so background errors wait and dialogs never stack."""

    open = 0
    listeners: list[Callable[[], None]] = []

    @classmethod
    def changed(cls) -> None:
        for fn in list(cls.listeners):
            fn()


class ThemedDialog(wx.Dialog):
    def __init__(self, parent: wx.Window, title: str, width: int = 520) -> None:
        super().__init__(parent, title=title, style=wx.DEFAULT_DIALOG_STYLE)
        self.token = "Panel"
        self.SetBackgroundColour(theme.colour("Panel"))
        self.SetFont(theme.font())
        self.width = theme.px(width)
        self.body = wx.BoxSizer(wx.VERTICAL)
        self.buttons = wx.BoxSizer(wx.HORIZONTAL)
        outer = wx.BoxSizer(wx.VERTICAL)
        outer.Add(self.body, 1, wx.EXPAND | wx.ALL, theme.px(14))
        outer.Add(self.buttons, 0, wx.ALIGN_RIGHT | wx.LEFT | wx.RIGHT | wx.BOTTOM, theme.px(14))
        self.SetSizer(outer)
        self.Bind(wx.EVT_CHAR_HOOK, self._char_hook)
        self.on_theme = lambda: apply_theme(self)
        theme.on_change(self._theme_changed)

    def _theme_changed(self) -> None:
        if self:
            apply_theme(self)

    def _char_hook(self, evt: wx.KeyEvent) -> None:
        if evt.GetKeyCode() == wx.WXK_ESCAPE:
            self.EndModal(wx.ID_CANCEL)
            return
        evt.Skip()

    def add_button(self, label: str, action: Callable[[], None], primary: bool = False) -> Button:
        b = Button(self, label, action)
        self.buttons.Add(b, 0, wx.LEFT, theme.px(8))
        return b

    def close(self, code: int = wx.ID_CANCEL) -> None:
        if self.IsModal():
            self.EndModal(code)

    def refit(self) -> None:
        """Fit the content while keeping the dialog's designed width."""
        self.Layout()
        self.Fit()
        size = self.GetSize()
        if size.width < self.width:
            self.SetSize((self.width, size.height))
            self.Layout()

    def run(self) -> int:
        self.refit()
        self.CentreOnParent()
        DialogState.open += 1
        DialogState.changed()
        try:
            return self.ShowModal()
        finally:
            DialogState.open -= 1
            self.Destroy()
            DialogState.changed()


class WrapText(Painted):
    """Wrapped text whose height follows its width; right-click copies it."""

    def __init__(self, parent: wx.Window, text: str, token: str = "Text", width: int = 300,
                 bg: str = "Panel", copy_label: str = "Copy") -> None:
        super().__init__(parent)
        self.text = text
        self.token = token
        self.background = bg
        self.copy_label = copy_label
        self.wrap_width = width
        self._lines: list[str] = []
        self._measure(width)
        self.Bind(wx.EVT_SIZE, self._size)
        self.Bind(wx.EVT_RIGHT_UP, self._menu)

    def set(self, text: str, token: str | None = None) -> None:
        self.text = text
        if token:
            self.token = token
        self._measure(self.wrap_width)
        self.InvalidateBestSize()
        self.Refresh()

    def _measure(self, width: int) -> None:
        dc = theme.measurer(self)
        self._lines = wrap_lines(dc, self.text, max(10, width))
        lh = dc.GetTextExtent("Ag")[1]
        self.SetMinSize((min(width, theme.px(40)), lh * max(1, len(self._lines))))

    def _size(self, evt: wx.SizeEvent) -> None:
        w = evt.GetSize().width
        if w > 0 and abs(w - self.wrap_width) > 1:
            self.wrap_width = w
            before = self.GetMinSize().height
            self._measure(w)
            if self.GetMinSize().height != before:
                wx.CallAfter(self._relayout_parents)
        evt.Skip()

    def _relayout_parents(self) -> None:
        if not self:
            return
        p = self.GetParent()
        while p is not None:
            p.Layout()
            if isinstance(p, (ScrollArea, wx.Dialog)):
                if isinstance(p, ScrollArea):
                    p.relayout()
                break
            p = p.GetParent()

    def _menu(self, _evt: wx.MouseEvent) -> None:
        popup_at_pointer(self, [MenuItem(self.copy_label, lambda: copy_text(self.text))])

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        set_font(gc, self.token)
        lh = measure(gc, "Ag")[1]
        for i, line in enumerate(self._lines):
            gc.DrawText(line, 0, i * lh)


class ErrorDialog(ThemedDialog):
    def __init__(self, parent: wx.Window, title: str, message: str) -> None:
        super().__init__(parent, title, 560)
        self.message = message
        frame = Box(self, "Field")
        area = ScrollArea(frame, "Field")
        content = Box(area.viewport, "Field")
        s = wx.BoxSizer(wx.VERTICAL)
        s.Add(WrapText(content, message, "Text", self.width - theme.px(60), bg="Field", copy_label="Copy message"),
              0, wx.EXPAND | wx.ALL, theme.px(6))
        content.SetSizer(s)
        area.set_content(content)
        fs = wx.BoxSizer(wx.VERTICAL)
        fs.Add(area, 1, wx.EXPAND | wx.ALL, theme.px(1))
        frame.SetSizer(fs)
        lines = max(3, min(14, message.count("\n") + 1 + len(message) // 60))
        frame.SetMinSize((self.width - theme.px(28), theme.row_height(self) * lines + theme.px(14)))
        self.body.Add(frame, 1, wx.EXPAND)
        self.add_button("Copy", lambda: copy_text(self.message))
        self.add_button("Close", lambda: self.close(wx.ID_CLOSE))


class ErrorSurface:
    """Shows background errors one after another, regardless of the active tab, never stacking dialogs."""

    def __init__(self, parent: wx.Window) -> None:
        self.parent = parent
        self.queue: collections.deque[tuple[str, str]] = collections.deque()
        self.showing = False
        self.enabled = True
        DialogState.listeners.append(self._kick)

    def report(self, title: str, message: str) -> None:
        self.queue.append((title, message))
        self._kick()

    def _kick(self) -> None:
        if self.enabled and self.queue and not self.showing and DialogState.open == 0:
            wx.CallAfter(self._show_next)

    def _show_next(self) -> None:
        if not self.enabled or self.showing or not self.queue or DialogState.open > 0:
            return
        if not self.parent:
            return
        title, message = self.queue.popleft()
        self.showing = True
        try:
            ErrorDialog(self.parent, title, message).run()
        finally:
            self.showing = False
        self._kick()


class BusyDialog(wx.Dialog):
    """Blocks interaction with the window's content while it keeps rendering; the window stays closable."""

    def __init__(self, parent: wx.Window, text: str) -> None:
        super().__init__(parent, title="openDAQ Explorer", style=wx.CAPTION)
        self.token = "Panel"
        self.SetBackgroundColour(theme.colour("Panel"))
        s = wx.BoxSizer(wx.VERTICAL)
        s.Add(Label(self, text, "Text"), 0, wx.ALL, theme.px(24))
        self.SetSizerAndFit(s)
        self.CentreOnParent()
        self.blocked = [c for c in parent.GetChildren() if not c.IsTopLevel()]
        for c in self.blocked:
            c.Disable()
        DialogState.open += 1
        DialogState.changed()

    def finish(self) -> None:
        for c in self.blocked:
            if c:
                c.Enable()
        DialogState.open -= 1
        self.Destroy()
        DialogState.changed()


class ConfirmDialog(ThemedDialog):
    def __init__(self, parent: wx.Window, title: str, message: str, accept: str) -> None:
        super().__init__(parent, title, 420)
        self.body.Add(WrapText(self, message, "Text", self.width - theme.px(28)), 0, wx.EXPAND)
        self.add_button(accept, lambda: self.close(wx.ID_OK))
        self.add_button("Cancel", lambda: self.close(wx.ID_CANCEL))


class AddDeviceDialog(ThemedDialog):
    def __init__(self, parent: wx.Window) -> None:
        super().__init__(parent, "Add device", 460)
        self.result = ""
        self.body.Add(Label(self, "Connection string", "TextDim"), 0, wx.BOTTOM, theme.px(4))
        self.field = TextField(self, "", on_commit=self._commit, on_edit=self._edit)
        self.body.Add(self.field, 0, wx.EXPAND)
        self.connect = self.add_button("Connect", self._accept)
        self.add_button("Cancel", lambda: self.close(wx.ID_CANCEL))
        self.connect.set_state(enabled=False)
        wx.CallAfter(self._focus)

    def _focus(self) -> None:
        if self:
            self.field.ctrl.SetFocus()

    def _edit(self, text: str) -> None:
        self.connect.set_state(enabled=bool(text.strip()))

    def _commit(self, text: str) -> None:
        self.field.editing = True
        if text.strip() and wx.Window.FindFocus() is self.field.ctrl:
            self._accept()

    def _accept(self) -> None:
        text = self.field.ctrl.GetValue().strip()
        if text:
            self.result = text
            self.close(wx.ID_OK)


class _ChoiceList(Painted):
    def __init__(self, parent: wx.Window, items: list[tuple[str, str]], on_accept: Callable[[], None]) -> None:
        super().__init__(parent)
        self.items = items
        self.selected = 0 if items else -1
        self.hover = -1
        self.on_accept = on_accept
        self.rh = theme.row_height(parent) + theme.px(2)
        self.SetMinSize((theme.px(300), self.rh * max(1, min(len(items), 14))))
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_LEFT_DCLICK, lambda e: self.on_accept())
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: (setattr(self, "hover", -1), tips.hide(), self.Refresh()))

    def _index(self, y: int) -> int:
        i = y // self.rh
        return i if 0 <= i < len(self.items) else -1

    def _down(self, evt: wx.MouseEvent) -> None:
        i = self._index(evt.GetY())
        if i >= 0:
            self.selected = i
            self.Refresh()

    def _motion(self, evt: wx.MouseEvent) -> None:
        i = self._index(evt.GetY())
        if i != self.hover:
            self.hover = i
            self.Refresh()
        tips.hover(self, self.items[i][1] if i >= 0 else "")

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        for i, (name, _) in enumerate(self.items):
            y = i * self.rh
            if i == self.selected:
                gc.SetPen(wx.TRANSPARENT_PEN)
                gc.SetBrush(wx.Brush(theme.colour("Accent", 46)))
                gc.DrawRectangle(0, y, w, self.rh)
            elif i == self.hover:
                gc.SetPen(wx.TRANSPARENT_PEN)
                gc.SetBrush(wx.Brush(theme.colour("Accent", 20)))
                gc.DrawRectangle(0, y, w, self.rh)
            set_font(gc, "Text")
            text = ellipsize(gc, name, w - theme.px(12))
            th = measure(gc, text)[1]
            gc.DrawText(text, theme.px(6), y + (self.rh - th) / 2)


class TypePickerDialog(ThemedDialog):
    """Lists function block types by human-readable name with their description as a tooltip."""

    def __init__(self, parent: wx.Window, title: str, types: list[Any]) -> None:
        super().__init__(parent, title, 420)
        self.types = types
        self.choice: Any = None
        area = ScrollArea(self, "Field")
        self.list = _ChoiceList(area.viewport, [(t.name, t.description) for t in types], self._accept)
        self.list.background = "Field"
        content = self.list
        area.set_content(content)
        area.SetMinSize((self.width - theme.px(28), min(self.list.GetMinSize().height, theme.px(320))))
        self.body.Add(area, 1, wx.EXPAND)
        self.add_button("Add", self._accept)
        self.add_button("Cancel", lambda: self.close(wx.ID_CANCEL))

    def _accept(self) -> None:
        if 0 <= self.list.selected < len(self.types):
            self.choice = self.types[self.list.selected]
            self.close(wx.ID_OK)


@dataclass
class TableRow:
    key: str
    value: str
    token: str = "Text"


class KeyValueTable(Painted):
    """Two wrapped columns; every key and every value is copyable on its own by right-click."""

    def __init__(self, parent: wx.Window, rows: list[TableRow], width: int, bg: str = "Panel") -> None:
        super().__init__(parent)
        self.background = bg
        self.rows = rows
        self.width_hint = width
        self._layout: list[tuple[int, list[str], list[str], int]] = []
        self._measure(width)
        self.Bind(wx.EVT_SIZE, self._size)
        self.Bind(wx.EVT_RIGHT_UP, self._menu)

    def set_rows(self, rows: list[TableRow]) -> None:
        if rows != self.rows:
            self.rows = rows
            self._measure(self.GetSize().width or self.width_hint)
            self.Refresh()

    def _key_w(self, width: int) -> int:
        return max(theme.px(90), min(theme.px(200), width // 3))

    def _measure(self, width: int) -> None:
        dc = theme.measurer(self)
        lh = dc.GetTextExtent("Ag")[1]
        kw = self._key_w(width)
        vw = max(20, width - kw - theme.px(12))
        y = 0
        layout = []
        for r in self.rows:
            kl = wrap_lines(dc, r.key, kw)
            vl = wrap_lines(dc, r.value, vw)
            h = max(len(kl), len(vl), 1) * lh + theme.px(4)
            layout.append((y, kl, vl, h))
            y += h
        self._layout = layout
        before = self.GetMinSize().height
        self.SetMinSize((theme.px(200), max(y, lh)))
        if before != y:
            wx.CallAfter(self._relayout)

    def _relayout(self) -> None:
        if not self:
            return
        p = self.GetParent()
        while p is not None:
            p.Layout()
            if isinstance(p, ScrollArea):
                p.relayout()
                break
            if isinstance(p, wx.Dialog):
                break
            p = p.GetParent()

    def _size(self, evt: wx.SizeEvent) -> None:
        if evt.GetSize().width > 0 and evt.GetSize().width != self.width_hint:
            self.width_hint = evt.GetSize().width
            self._measure(self.width_hint)
        evt.Skip()

    def _menu(self, evt: wx.MouseEvent) -> None:
        y = evt.GetY()
        kw = self._key_w(self.GetSize().width)
        for (ry, _, _, h), r in zip(self._layout, self.rows):
            if ry <= y < ry + h:
                if evt.GetX() < kw + theme.px(6):
                    popup_at_pointer(self, [MenuItem("Copy name", lambda r=r: copy_text(r.key))])
                else:
                    popup_at_pointer(self, [MenuItem("Copy value", lambda r=r: copy_text(r.value))])
                return

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        kw = self._key_w(w)
        set_font(gc, "Text")
        lh = measure(gc, "Ag")[1]
        for (y, kl, vl, rh), r in zip(self._layout, self.rows):
            for i, line in enumerate(kl):
                draw_text(gc, line, 0, y + theme.px(2) + i * lh, "TextDim")
            for i, line in enumerate(vl):
                draw_text(gc, line, kw + theme.px(12), y + theme.px(2) + i * lh, r.token)
            gc.SetPen(wx.Pen(theme.colour("Separator"), 1))
            gc.StrokeLine(0, y + rh - 0.5, w, y + rh - 0.5)


@dataclass
class _VNode:
    label: str
    value: str
    children: list["_VNode"] = field(default_factory=list)
    expanded: bool = False
    depth: int = 0


def build_value_nodes(value: Any, label: str = "", depth: int = 0) -> _VNode:
    """A value tree: scalars as one line, lists by index, dicts and structs as 'name: value'."""
    if isinstance(value, list):
        if value and all(isinstance(x, tuple) and len(x) == 2 for x in value):
            kids = [build_value_nodes(v, str(k), depth + 1) for k, v in value]
        else:
            kids = [build_value_nodes(v, str(i), depth + 1) for i, v in enumerate(value)]
        return _VNode(label, f"{len(kids)} items", kids, expanded=depth < 1, depth=depth)
    if isinstance(value, bool):
        text = "true" if value else "false"
    elif isinstance(value, float):
        from .. import fmt
        text = fmt.sig(value)
    else:
        text = "" if value is None else str(value)
    return _VNode(label, text, depth=depth)


class ValueTree(Painted):
    def __init__(self, parent: wx.Window, value: Any, width: int, bg: str = "Panel") -> None:
        super().__init__(parent)
        self.background = bg
        self.root = build_value_nodes(value)
        self.width_hint = width
        self._rows: list[tuple[_VNode, int, list[str], int]] = []
        self._measure(width)
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_RIGHT_UP, self._menu)
        self.Bind(wx.EVT_SIZE, self._size)

    def set_value(self, value: Any) -> None:
        self.root = build_value_nodes(value)
        self._measure(self.GetSize().width or self.width_hint)
        self.Refresh()

    def _visible(self) -> list[_VNode]:
        out: list[_VNode] = []

        def visit(n: _VNode) -> None:
            out.append(n)
            if n.children and n.expanded:
                for c in n.children:
                    visit(c)

        if self.root.children:
            for c in self.root.children:
                visit(c)
        else:
            out.append(self.root)
        return out

    def _indent(self, n: _VNode) -> int:
        return max(0, n.depth - 1) * theme.px(16) + theme.px(14)

    def _text(self, n: _VNode) -> str:
        if n.label and n.value:
            return f"{n.label}: {n.value}"
        return n.label or n.value

    def _measure(self, width: int) -> None:
        dc = theme.measurer(self)
        lh = dc.GetTextExtent("Ag")[1]
        y = 0
        rows = []
        for n in self._visible():
            x = self._indent(n)
            lines = wrap_lines(dc, self._text(n), max(20, width - x))
            h = len(lines) * lh + theme.px(2)
            rows.append((n, y, lines, h))
            y += h
        self._rows = rows
        before = self.GetMinSize().height
        self.SetMinSize((theme.px(120), max(lh, y)))
        if before != y:
            wx.CallAfter(self._relayout)

    def _relayout(self) -> None:
        if not self:
            return
        p = self.GetParent()
        while p is not None:
            p.Layout()
            if isinstance(p, ScrollArea):
                p.relayout()
                break
            if isinstance(p, wx.Dialog):
                if hasattr(p, "refit"):
                    p.refit()
                break
            p = p.GetParent()

    def _size(self, evt: wx.SizeEvent) -> None:
        if evt.GetSize().width > 0 and evt.GetSize().width != self.width_hint:
            self.width_hint = evt.GetSize().width
            self._measure(self.width_hint)
        evt.Skip()

    def _hit(self, y: int) -> _VNode | None:
        for n, ry, _, h in self._rows:
            if ry <= y < ry + h:
                return n
        return None

    def _down(self, evt: wx.MouseEvent) -> None:
        n = self._hit(evt.GetY())
        if n is not None and n.children:
            n.expanded = not n.expanded
            self._measure(self.GetSize().width or self.width_hint)
            self.Refresh()

    def _menu(self, evt: wx.MouseEvent) -> None:
        n = self._hit(evt.GetY())
        if n is None:
            return
        items = []
        if n.label:
            items.append(MenuItem("Copy name", lambda: copy_text(n.label)))
        items.append(MenuItem("Copy value", lambda: copy_text(n.value)))
        popup_at_pointer(self, items)

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        set_font(gc, "Text")
        lh = measure(gc, "Ag")[1]
        for n, y, lines, rh in self._rows:
            x = self._indent(n)
            if n.children:
                glyphs.triangle(gc, n.expanded, x - theme.px(12), y + lh / 2)
            for i, line in enumerate(lines):
                draw_text(gc, line, x, y + i * lh, "Text")


class InfoDialog(ThemedDialog):
    """Tabs of key/value tables for a component; refreshed while open, closed when its subject vanishes."""

    def __init__(self, parent: wx.Window, title: str, subject_key: str, tabs: list[tuple[str, list[TableRow]]],
                 initial: str = "") -> None:
        super().__init__(parent, title, 600)
        self.subject_key = subject_key
        self.tabs = tabs
        self.current = next((i for i, (n, _) in enumerate(tabs) if n == initial), 0)
        self.strip = _DialogTabs(self, [n for n, _ in tabs], self._select)
        self.strip.selected = self.current
        self.body.Add(self.strip, 0, wx.EXPAND | wx.BOTTOM, theme.px(8))
        self.area = ScrollArea(self, "Panel")
        self.area.SetMinSize((self.width - theme.px(28), theme.px(360)))
        self.table = KeyValueTable(self.area.viewport, tabs[self.current][1] if tabs else [], self.width - theme.px(40))
        self.area.set_content(self.table)
        self.body.Add(self.area, 1, wx.EXPAND)
        self.add_button("Close", lambda: self.close(wx.ID_CLOSE))

    def _select(self, i: int) -> None:
        self.current = i
        self.table.set_rows(self.tabs[i][1])
        self.area.offset = 0
        self.area.relayout()

    def update_tabs(self, tabs: list[tuple[str, list[TableRow]]]) -> None:
        name = self.tabs[self.current][0] if self.tabs else ""
        self.tabs = tabs
        self.strip.set_names([n for n, _ in tabs])
        self.current = next((i for i, (n, _) in enumerate(tabs) if n == name), 0)
        self.strip.selected = self.current
        self.strip.Refresh()
        if tabs:
            self.table.set_rows(tabs[self.current][1])
            self.area.relayout()


class _DialogTabs(Painted):
    def __init__(self, parent: wx.Window, names: list[str], on_select: Callable[[int], None]) -> None:
        super().__init__(parent)
        self.names = names
        self.selected = 0
        self.on_select = on_select
        self.hover = -1
        self.SetMinSize((-1, theme.row_height(parent) + theme.px(10)))
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: (setattr(self, "hover", -1), self.Refresh()))

    def set_names(self, names: list[str]) -> None:
        self.names = names

    def _rects(self) -> list[wx.Rect]:
        dc = theme.measurer(self)
        x = 0
        h = self.GetClientSize().height
        out = []
        for n in self.names:
            w = dc.GetTextExtent(n)[0] + theme.px(20)
            out.append(wx.Rect(x, 0, w, h))
            x += w + theme.px(4)
        return out

    def _down(self, evt: wx.MouseEvent) -> None:
        for i, r in enumerate(self._rects()):
            if r.Contains(evt.GetPosition()):
                self.selected = i
                self.on_select(i)
                self.Refresh()

    def _motion(self, evt: wx.MouseEvent) -> None:
        hit = next((i for i, r in enumerate(self._rects()) if r.Contains(evt.GetPosition())), -1)
        if hit != self.hover:
            self.hover = hit
            self.Refresh()

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        for i, (r, n) in enumerate(zip(self._rects(), self.names)):
            sel = i == self.selected
            token = "Accent" if sel else ("Text" if i == self.hover else "TextDim")
            tw, th = measure(gc, n)
            draw_text(gc, n, r.x + (r.width - tw) / 2, (h - th) / 2 - theme.px(1), token)
            if sel:
                gc.SetPen(wx.Pen(theme.colour("Accent"), theme.px(2)))
                gc.StrokeLine(r.x, h - theme.px(1), r.x + r.width, h - theme.px(1))
        gc.SetPen(wx.Pen(theme.colour("Separator"), 1))
        gc.StrokeLine(0, h - 0.5, w, h - 0.5)


class InspectDialog(ThemedDialog):
    def __init__(self, parent: wx.Window, title: str, value: Any) -> None:
        super().__init__(parent, title, 520)
        area = ScrollArea(self, "Panel")
        area.SetMinSize((self.width - theme.px(28), theme.px(320)))
        tree = ValueTree(area.viewport, value, self.width - theme.px(40))
        area.set_content(tree)
        self.body.Add(area, 1, wx.EXPAND)
        self.add_button("Close", lambda: self.close(wx.ID_CLOSE))
