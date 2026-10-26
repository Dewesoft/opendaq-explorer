"""One drawing routine per glyph, drawn from primitives in the 48-unit design box of the glyph sheet."""

from __future__ import annotations

import math

import wx

from .. import theme

NODE_SIZE = 12
STATE_SIZE = 10
DOT_SIZE = 6
TRIANGLE_SIZE = 8
MIN_STROKE = 1.25
SHEET_STROKE = 3.0

# Extent of each node mark in the sheet's 48-unit box: left, top, right, bottom.
NODE_EXTENTS = {
    "device": (5, 13, 43, 35),
    "folder": (6, 14, 42, 40),
    "channel": (10, 6, 38, 42),
    "functionBlock": (3, 13, 45, 35),
    "inputPort": (14, 12, 34, 44),
    "signal": (6, 15, 42, 33),
}

STATE_TIPS = {
    "Connected": "Connected",
    "Disconnected": "Disconnected",
    "Reconnecting": "Reconnecting",
    "Unreachable": "Unreachable",
}


def _pen(gc: wx.GraphicsContext, token: str, width: float) -> None:
    pen = wx.GraphicsPenInfo(theme.colour(token)).Width(width).Cap(wx.CAP_ROUND).Join(wx.JOIN_ROUND)
    gc.SetPen(gc.CreatePen(pen))
    gc.SetBrush(wx.TRANSPARENT_BRUSH)


def stroke_width(k: float, units: float = SHEET_STROKE) -> float:
    """The sheet's stroke scaled with the mark, never thinner than the minimum stroke."""
    return max(units * k, MIN_STROKE * theme.scale())


def node(gc: wx.GraphicsContext, kind: str, x: float, cy: float, token: str = "TextDim") -> float:
    """Draw a node glyph whose larger dimension is the node size, centred in a square box at x; returns the box width."""
    size = theme.px(NODE_SIZE)
    left, top, right, bottom = NODE_EXTENTS[kind]
    k = size / max(right - left, bottom - top)
    ox = x + size / 2 - (left + right) / 2 * k
    oy = cy - (top + bottom) / 2 * k

    def P(px_: float, py: float) -> tuple[float, float]:
        return ox + px_ * k, oy + py * k

    _pen(gc, token, stroke_width(k))
    path = gc.CreatePath()
    if kind == "device":
        x0, y0 = P(5, 13)
        path.AddRoundedRectangle(x0, y0, 38 * k, 22 * k, 3 * k)
        for cx in (14, 24, 34):
            c = P(cx, 24)
            path.AddCircle(c[0], c[1], 3.5 * k)
    elif kind == "folder":
        pts = [(6, 14), (18, 14), (22, 18), (42, 18), (42, 40), (6, 40)]
        path.MoveToPoint(*P(*pts[0]))
        for p in pts[1:]:
            path.AddLineToPoint(*P(*p))
        path.CloseSubpath()
    elif kind == "channel":
        path.MoveToPoint(*P(24, 20))
        path.AddLineToPoint(*P(24, 42))
        c = P(24, 20)
        path.MoveToPoint(*P(16, 20))
        path.AddArc(c[0], c[1], 8 * k, math.pi, 2 * math.pi, True)
        path.MoveToPoint(*P(10, 20))
        path.AddArc(c[0], c[1], 14 * k, math.pi, 2 * math.pi, True)
    elif kind == "functionBlock":
        x0, y0 = P(13, 13)
        path.AddRoundedRectangle(x0, y0, 22 * k, 22 * k, 2 * k)
        path.MoveToPoint(*P(3, 24))
        path.AddLineToPoint(*P(13, 24))
        path.MoveToPoint(*P(35, 24))
        path.AddLineToPoint(*P(45, 24))
        path.MoveToPoint(*P(40, 20))
        path.AddLineToPoint(*P(45, 24))
        path.AddLineToPoint(*P(40, 28))
    elif kind == "inputPort":
        x0, y0 = P(14, 20)
        path.AddRoundedRectangle(x0, y0, 20 * k, 16 * k, 2 * k)
        for a, b in (((19, 12), (19, 20)), ((29, 12), (29, 20)), ((24, 36), (24, 44))):
            path.MoveToPoint(*P(*a))
            path.AddLineToPoint(*P(*b))
    elif kind == "signal":
        path.MoveToPoint(*P(6, 24))
        for c1, c2, end in (((9, 12), (13, 12), (15, 24)), ((17, 36), (21, 36), (24, 24)),
                            ((27, 12), (31, 12), (33, 24)), ((35, 36), (39, 36), (42, 24))):
            path.AddCurveToPoint(*P(*c1), *P(*c2), *P(*end))
    gc.StrokePath(path)
    if kind == "channel":
        gc.SetPen(wx.TRANSPARENT_PEN)
        gc.SetBrush(wx.Brush(theme.colour(token)))
        c = P(24, 20)
        gc.DrawEllipse(c[0] - 2.5 * k, c[1] - 2.5 * k, 5 * k, 5 * k)
    return size


def state(gc: wx.GraphicsContext, which: str, x: float, cy: float) -> float:
    """Device state glyph whose larger dimension is the state size, left edge x; returns its width."""
    size = theme.px(STATE_SIZE)
    r = size / 2
    cx = x + r
    if which == "Connected":
        k = size / 25.0
        _pen(gc, "DotGreen", stroke_width(k, 4.0))
        path = gc.CreatePath()
        path.MoveToPoint(cx + (12 - 24.5) * k, cy + (25 - 25) * k)
        path.AddLineToPoint(cx + (21 - 24.5) * k, cy + (34 - 25) * k)
        path.AddLineToPoint(cx + (37 - 24.5) * k, cy + (16 - 25) * k)
        gc.StrokePath(path)
    elif which == "Reconnecting":
        w = stroke_width(size / 14.0)
        _pen(gc, "DotOrange", w)
        gc.DrawEllipse(cx - r + w / 2, cy - r + w / 2, size - w, size - w)
    else:
        token = "DotRed" if which == "Unreachable" else "DotGrey"
        gc.SetPen(wx.TRANSPARENT_PEN)
        gc.SetBrush(wx.Brush(theme.colour(token)))
        gc.DrawEllipse(cx - r, cy - r, size, size)
    return size


def dot(gc: wx.GraphicsContext, token: str, x: float, cy: float) -> float:
    size = theme.px(DOT_SIZE)
    gc.SetPen(wx.TRANSPARENT_PEN)
    gc.SetBrush(wx.Brush(theme.colour(token)))
    gc.DrawEllipse(x, cy - size / 2, size, size)
    return size


def triangle(gc: wx.GraphicsContext, expanded: bool, x: float, cy: float, token: str = "Accent") -> float:
    size = theme.px(TRIANGLE_SIZE)
    gc.SetPen(wx.TRANSPARENT_PEN)
    gc.SetBrush(wx.Brush(theme.colour(token)))
    path = gc.CreatePath()
    if expanded:
        h = size * 0.75
        path.MoveToPoint(x, cy - h / 2)
        path.AddLineToPoint(x + size, cy - h / 2)
        path.AddLineToPoint(x + size / 2, cy + h / 2)
    else:
        w = size * 0.75
        path.MoveToPoint(x + (size - w) / 2, cy - size / 2)
        path.AddLineToPoint(x + (size + w) / 2, cy)
        path.AddLineToPoint(x + (size - w) / 2, cy + size / 2)
    path.CloseSubpath()
    gc.FillPath(path)
    return size


def cross(gc: wx.GraphicsContext, cx: float, cy: float, token: str) -> None:
    s = theme.px(4)
    _pen(gc, token, 2 * theme.scale())
    gc.StrokeLine(cx - s, cy - s, cx + s, cy + s)
    gc.StrokeLine(cx - s, cy + s, cx + s, cy - s)


def check(gc: wx.GraphicsContext, x: float, y: float, size: float, token: str) -> None:
    _pen(gc, token, max(1.5, size / 7))
    path = gc.CreatePath()
    path.MoveToPoint(x + size * 0.22, y + size * 0.52)
    path.AddLineToPoint(x + size * 0.42, y + size * 0.72)
    path.AddLineToPoint(x + size * 0.78, y + size * 0.3)
    gc.StrokePath(path)


def arrow_down(gc: wx.GraphicsContext, cx: float, cy: float, token: str) -> None:
    w = theme.px(8)
    h = theme.px(5)
    gc.SetPen(wx.TRANSPARENT_PEN)
    gc.SetBrush(wx.Brush(theme.colour(token)))
    path = gc.CreatePath()
    path.MoveToPoint(cx - w / 2, cy - h / 2)
    path.AddLineToPoint(cx + w / 2, cy - h / 2)
    path.AddLineToPoint(cx, cy + h / 2)
    path.CloseSubpath()
    gc.FillPath(path)
