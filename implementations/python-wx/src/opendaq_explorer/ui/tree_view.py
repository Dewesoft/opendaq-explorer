"""A painted tree drawn from the node model; it makes no SDK call."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Callable

import wx

from .. import theme
from ..session import CONNECTED
from ..tree_model import CHANNEL, DEVICE, FOLDER, FUNCTION_BLOCK, INPUT_PORT, SIGNAL, ExpansionStore, Node
from . import glyphs
from .paint import Painted, ellipsize, measure, set_font
from .popup import tips
from .widgets import ScrollBar

INDENT = 16
DOT_KINDS = {CHANNEL, FUNCTION_BLOCK, INPUT_PORT, SIGNAL}


@dataclass
class Row:
    node: Node
    depth: int
    has_children: bool


class _Canvas(Painted):
    def __init__(self, tree: "TreeView") -> None:
        super().__init__(tree)
        self.tree = tree
        self.background = tree.token
        self.Bind(wx.EVT_LEFT_DOWN, tree._down)
        self.Bind(wx.EVT_LEFT_DCLICK, tree._dclick)
        self.Bind(wx.EVT_MOTION, tree._motion)
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: tips.hide())
        self.Bind(wx.EVT_MOUSEWHEEL, tree._wheel)

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        self.tree.paint_rows(gc, w, h)


class TreeView(wx.Panel):
    def __init__(self, parent: wx.Window, store: ExpansionStore, children_of: Callable[[Node], list[Node]],
                 on_select: Callable[[Node], None], on_toggle: Callable[[Node, bool], None],
                 show_dots: bool, token: str = "Panel") -> None:
        super().__init__(parent, style=wx.BORDER_NONE)
        self.token = token
        self.SetBackgroundColour(theme.colour(token))
        self.store = store
        self.children_of = children_of
        self.on_select = on_select
        self.on_toggle = on_toggle
        self.show_dots = show_dots
        self.roots: list[Node] = []
        self.rows: list[Row] = []
        self.selected_key: str | None = None
        self.empty_text = ""
        self.offset = 0
        self.canvas = _Canvas(self)
        self.bar = ScrollBar(self, self.scroll_to, token)
        self.Bind(wx.EVT_SIZE, lambda e: self._relayout())


    def row_h(self) -> int:
        return theme.row_height(self)

    def set_roots(self, roots: list[Node], empty_text: str = "") -> None:
        self.roots = roots
        self.empty_text = empty_text
        self._rebuild_rows()

    def set_selected(self, key: str | None) -> None:
        if key != self.selected_key:
            self.selected_key = key
            self.canvas.Refresh()

    def _rebuild_rows(self) -> None:
        rows: list[Row] = []

        def visit(node: Node, depth: int) -> None:
            kids = self.children_of(node)
            rows.append(Row(node, depth, bool(kids)))
            if kids and self.store.expanded(node):
                for k in kids:
                    visit(k, depth + 1)

        for r in self.roots:
            visit(r, 0)
        self.rows = rows
        self._relayout()

    def _relayout(self) -> None:
        w, h = self.GetClientSize()
        total = len(self.rows) * self.row_h()
        need = total > h
        bw = theme.px(10) if need else 0
        self.canvas.SetSize(0, 0, w - bw, h)
        self.bar.Show(need)
        if need:
            self.bar.SetSize(w - bw, 0, bw, h)
        self.offset = max(0, min(self.offset, total - h)) if need else 0
        self.bar.set_range(total, h, self.offset)
        self.canvas.Refresh()

    def scroll_to(self, pos: int) -> None:
        h = self.GetClientSize().height
        total = len(self.rows) * self.row_h()
        self.offset = max(0, min(pos, total - h))
        self.bar.set_range(total, h, self.offset)
        self.canvas.Refresh()

    def _wheel(self, evt: wx.MouseEvent) -> None:
        lines = -evt.GetWheelRotation() / max(1, evt.GetWheelDelta()) * evt.GetLinesPerAction()
        self.scroll_to(int(self.offset + lines * self.row_h()))

    def _row_at(self, y: int) -> int:
        i = (y + self.offset) // self.row_h()
        return i if 0 <= i < len(self.rows) else -1

    def _x_of(self, row: Row) -> int:
        return theme.px(4) + row.depth * theme.px(INDENT)

    def _parts(self, row: Row) -> dict[str, tuple[int, int]]:
        """Horizontal extents of a row's triangle, dot, glyph and name."""
        x = self._x_of(row)
        parts: dict[str, tuple[int, int]] = {}
        tri_w = theme.px(glyphs.TRIANGLE_SIZE) + theme.px(4)
        parts["triangle"] = (x - theme.px(2), x + tri_w)
        x += tri_w
        if self.show_dots and row.node.kind in DOT_KINDS:
            dw = theme.px(glyphs.DOT_SIZE)
            parts["dot"] = (x - theme.px(2), x + dw + theme.px(2))
            x += dw + theme.px(4)
        gw = theme.px(glyphs.NODE_SIZE)
        parts["glyph"] = (x, x + gw)
        x += gw + theme.px(6)
        parts["name"] = (x, x)
        return parts

    def paint_rows(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        rh = self.row_h()
        if not self.rows:
            if self.empty_text:
                set_font(gc, "TextDisabled")
                text = ellipsize(gc, self.empty_text, w - theme.px(16))
                tw, th = measure(gc, text)
                gc.DrawText(text, (w - tw) / 2, (h - th) / 2)
            return
        first = self.offset // rh
        last = min(len(self.rows), (self.offset + h) // rh + 1)
        for i in range(first, last):
            row = self.rows[i]
            node = row.node
            y = i * rh - self.offset
            cy = y + rh / 2
            if node.key == self.selected_key:
                gc.SetPen(wx.TRANSPARENT_PEN)
                gc.SetBrush(wx.Brush(theme.colour("Accent", 46)))
                gc.DrawRectangle(0, y, w, rh)
            parts = self._parts(row)
            dim = node.dimmed and node.kind != DEVICE
            if row.has_children:
                glyphs.triangle(gc, self.store.expanded(node), parts["triangle"][0] + theme.px(2), cy,
                                "TextDisabled" if dim else "Accent")
            if "dot" in parts and node.dot:
                glyphs.dot(gc, "TextDisabled" if dim else node.dot, parts["dot"][0] + theme.px(2), cy)
            kind = node.kind
            glyph_kind = {DEVICE: "device", FOLDER: "folder", CHANNEL: "channel", FUNCTION_BLOCK: "functionBlock",
                          INPUT_PORT: "inputPort", SIGNAL: "signal"}[kind]
            glyphs.node(gc, glyph_kind, parts["glyph"][0], cy, "TextDisabled" if dim else "TextDim")
            x = parts["name"][0]
            is_device = kind == DEVICE
            token = "TextDisabled" if dim else ("Accent" if is_device else "Text")
            set_font(gc, token)
            avail = w - x - theme.px(6)
            show_state = is_device and node.state != CONNECTED
            if show_state:
                avail -= theme.px(glyphs.STATE_SIZE) + theme.px(8)
            name = ellipsize(gc, node.name, avail)
            tw, th = measure(gc, name)
            gc.DrawText(name, x, cy - th / 2)
            if show_state:
                glyphs.state(gc, node.state if node.state in glyphs.STATE_TIPS else "Disconnected",
                             x + tw + theme.px(6), cy)

    def _down(self, evt: wx.MouseEvent) -> None:
        if not self.IsEnabled():
            return
        i = self._row_at(evt.GetY())
        if i < 0:
            return
        row = self.rows[i]
        tri = self._parts(row)["triangle"]
        if row.has_children and tri[0] <= evt.GetX() <= tri[1]:
            self._toggle(row.node)
            return
        self.on_select(row.node)

    def _dclick(self, evt: wx.MouseEvent) -> None:
        i = self._row_at(evt.GetY())
        if i < 0:
            return
        row = self.rows[i]
        tri = self._parts(row)["triangle"]
        if row.has_children and not (tri[0] <= evt.GetX() <= tri[1]):
            self._toggle(row.node)

    def _toggle(self, node: Node) -> None:
        expanded = not self.store.expanded(node)
        self.store.set(node, expanded)
        self.on_toggle(node, expanded)
        self._rebuild_rows()

    def _motion(self, evt: wx.MouseEvent) -> None:
        i = self._row_at(evt.GetY())
        tip = ""
        if i >= 0:
            row = self.rows[i]
            parts = self._parts(row)
            x = evt.GetX()
            if "dot" in parts and parts["dot"][0] <= x <= parts["dot"][1]:
                tip = row.node.dot_tip
            elif row.node.kind == DEVICE and row.node.state != CONNECTED:
                dc = theme.measurer(self)
                nx = parts["name"][0] + dc.GetTextExtent(row.node.name)[0] + theme.px(6)
                if nx <= x <= nx + theme.px(glyphs.STATE_SIZE):
                    tip = row.node.state
        tips.hover(self.canvas, tip)
