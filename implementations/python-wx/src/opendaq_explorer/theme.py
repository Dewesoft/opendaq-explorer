"""Theme tokens, the shipped font and the display scale.

Every colour the application draws comes from TOKENS by name; widgets look
tokens up at paint time so a theme switch is a repaint and nothing else.
"""

from __future__ import annotations

import importlib.resources
import math
from contextlib import ExitStack
from typing import Callable

import wx

TOKENS: dict[str, tuple[str, str]] = {
    "Background": ("#1A1A1A", "#F4F4F4"),
    "Panel": ("#242424", "#FFFFFF"),
    "Field": ("#2A2A2A", "#EAEAEA"),
    "Accent": ("#F97316", "#F97316"),
    "Text": ("#EEEEEE", "#1A1A1A"),
    "TextDim": ("#CCCCCC", "#4A4A4A"),
    "TextDisabled": ("#888888", "#9A9A9A"),
    "ReadOnlyText": ("#666666", "#8C8C8C"),
    "ButtonText": ("#C0C0C0", "#333333"),
    "Grid": ("#333333", "#E2E2E2"),
    "Separator": ("#3A3A3A", "#D2D2D2"),
    "OkText": ("#6EE78B", "#1E8E4A"),
    "OkBody": ("#183520", "#DFF5E6"),
    "WarnText": ("#F5D94E", "#8A6D00"),
    "WarnBody": ("#383012", "#FFF3C4"),
    "ErrText": ("#F87171", "#C43C3C"),
    "ErrBody": ("#3A1B1B", "#FBE3E3"),
    "DotGreen": ("#4CC38A", "#2FA46F"),
    "DotOrange": ("#F97316", "#F97316"),
    "DotRed": ("#E04F4F", "#D94343"),
    "DotGrey": ("#6A6A6A", "#9A9A9A"),
}

BASE_TEXT = 14
ROW_PAD = 4
SPLITTER = 4
MIN_PANE = 120

_mode = "dark"
_scale = 1.0
_listeners: list[Callable[[], None]] = []
_fonts: dict[tuple[int, bool], wx.Font] = {}
_font_stack = ExitStack()
FACE = "Roboto Medium"


def mode() -> str:
    return _mode


def set_mode(value: str) -> None:
    global _mode
    _mode = "light" if value == "light" else "dark"
    for fn in list(_listeners):
        fn()


def on_change(fn: Callable[[], None]) -> None:
    _listeners.append(fn)


def colour(token: str, alpha: int = 255) -> wx.Colour:
    dark, light = TOKENS[token]
    c = wx.Colour(dark if _mode == "dark" else light)
    if alpha != 255:
        c = wx.Colour(c.Red(), c.Green(), c.Blue(), alpha)
    return c


def scale() -> float:
    return _scale


def set_scale(value: float) -> None:
    global _scale
    if value > 0 and value != _scale:
        _scale = value
        _fonts.clear()


def px(value: float) -> int:
    """Convert a size at the 96 DPI reference to device pixels."""
    return int(round(value * _scale))


def register_font() -> None:
    """Register the shipped Roboto Medium from the package's own file."""
    ref = importlib.resources.files("opendaq_explorer") / "assets" / "fonts" / "Roboto-Medium.ttf"
    path = _font_stack.enter_context(importlib.resources.as_file(ref))
    wx.Font.AddPrivateFont(str(path))


def font(size: float = BASE_TEXT, bold: bool = False) -> wx.Font:
    """Roboto Medium at an em size given in points at the reference scale."""
    key = (px(size), bold)
    f = _fonts.get(key)
    if f is None:
        info = wx.FontInfo(wx.Size(0, key[0])).FaceName(FACE)
        if bold:
            info = info.Bold()
        f = wx.Font(info)
        _fonts[key] = f
    return f


class Measurer:
    """Measures text exactly as the painted controls draw it, rounded up to whole pixels."""

    def __init__(self, win: wx.Window, size: float, bold: bool) -> None:
        self.gc = wx.GraphicsContext.Create(win)
        self.gc.SetFont(font(size, bold), colour("Text"))

    def GetTextExtent(self, text: str) -> tuple[int, int]:
        w, h = self.gc.GetTextExtent(text)
        return int(math.ceil(w)), int(math.ceil(h))


def measurer(win: wx.Window, size: float = BASE_TEXT, bold: bool = False) -> Measurer:
    return Measurer(win, size, bold)


def text_height(win: wx.Window, size: float = BASE_TEXT) -> int:
    return measurer(win, size).GetTextExtent("Ag")[1]


def row_height(win: wx.Window) -> int:
    return text_height(win) + px(ROW_PAD)


def icon_bundle() -> wx.IconBundle:
    bundle = wx.IconBundle()
    folder = importlib.resources.files("opendaq_explorer") / "assets" / "icon"
    for size in (16, 24, 32, 48, 64, 128, 256):
        with importlib.resources.as_file(folder / f"icon-{size}.png") as p:
            img = wx.Image(str(p), wx.BITMAP_TYPE_PNG)
            if img.IsOk():
                bundle.AddIcon(wx.Icon(wx.Bitmap(img)))
    return bundle
