"""Themed controls: buttons, labels, fields, drop-downs, check boxes and scrolling."""

from __future__ import annotations

from typing import Any, Callable

import wx

from .. import theme
from . import glyphs
from .paint import Painted, draw_text, ellipsize, measure, rounded, set_font
from .popup import MenuItem, popup_at_pointer, popup_below, tips


def field_height(win: wx.Window) -> int:
    return theme.text_height(win) + theme.px(8)


class Box(wx.Panel):
    """A plain container painted with a theme token."""

    def __init__(self, parent: wx.Window, token: str = "Panel", style: int = 0) -> None:
        super().__init__(parent, style=wx.BORDER_NONE | style)
        self.token = token
        self.SetBackgroundColour(theme.colour(token))



def apply_theme(win: wx.Window) -> None:
    """Re-apply token colours to native containers and fields, then repaint everything."""
    token = getattr(win, "token", None)
    if token:
        win.SetBackgroundColour(theme.colour(token))
    if hasattr(win, "apply_theme"):
        win.apply_theme()
    for child in win.GetChildren():
        apply_theme(child)
    win.Refresh()


class Label(Painted):
    def __init__(self, parent: wx.Window, text: str = "", token: str = "Text", size: float = theme.BASE_TEXT,
                 bold: bool = False, bg: str = "Panel", ellipsis: bool = False, align: str = "left") -> None:
        super().__init__(parent)
        self.text = text
        self.token = token
        self.font_size = size
        self.bold = bold
        self.background = bg
        self.ellipsis = ellipsis
        self.align = align
        self.tip = ""
        self._fit()
        self.Bind(wx.EVT_MOTION, lambda e: tips.hover(self, self.tip))
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: tips.hide())

    def _fit(self) -> None:
        dc = theme.measurer(self, self.font_size, self.bold)
        w, h = dc.GetTextExtent(self.text or "Ag")
        self.SetMinSize((theme.px(20) if self.ellipsis else (w if self.text else 0), h))
        self.InvalidateBestSize()

    def set(self, text: str, token: str | None = None) -> None:
        changed = text != self.text
        self.text = text
        if token:
            self.token = token
        if changed:
            self._fit()
            if self.GetParent() is not None:
                self.GetParent().Layout()
        self.Refresh()

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        set_font(gc, self.token, self.font_size, self.bold)
        text = ellipsize(gc, self.text, w) if self.ellipsis else self.text
        tw, th = measure(gc, text)
        x = 0 if self.align == "left" else (w - tw) / 2 if self.align == "center" else w - tw
        gc.DrawText(text, x, (h - th) / 2)


class VSeparator(Painted):
    def __init__(self, parent: wx.Window, bg: str = "Panel") -> None:
        super().__init__(parent)
        self.background = bg
        self.SetMinSize((theme.px(9), field_height(parent)))

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        gc.SetPen(wx.Pen(theme.colour("Separator"), max(1, theme.px(1))))
        x = w // 2
        gc.StrokeLine(x, theme.px(2), x, h - theme.px(2))


PAIRS = {"Ok": ("OkText", "OkBody"), "Warn": ("WarnText", "WarnBody"), "Err": ("ErrText", "ErrBody")}


class Button(Painted):
    """A themed push button. Its size is fixed by its widest label so busy and state changes never resize it."""

    def __init__(self, parent: wx.Window, label: str, on_click: Callable[[], None] | None = None,
                 bg: str = "Panel", labels: list[str] | None = None, width: int | None = None,
                 full_width: bool = False) -> None:
        super().__init__(parent)
        self.label = label
        self.on_click = on_click
        self.background = bg
        self.enabled = True
        self.busy = False
        self.read_only = False
        self.pair: str | None = None
        self.hover = False
        self.pressed = False
        self.tip = ""
        self.full_width = full_width
        self._labels = labels or [label]
        self._fixed_width = width
        self._fit()
        self.Bind(wx.EVT_ENTER_WINDOW, self._enter)
        self.Bind(wx.EVT_LEAVE_WINDOW, self._leave)
        self.Bind(wx.EVT_MOTION, lambda e: tips.hover(self, self.tip))
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_LEFT_UP, self._up)
        self.Bind(wx.EVT_LEFT_DCLICK, self._down)

    def _fit(self) -> None:
        dc = theme.measurer(self)
        widest = max(dc.GetTextExtent(t)[0] for t in self._labels + [self.label])
        w = self._fixed_width or widest + theme.px(20)
        self.SetMinSize((theme.px(40) if self.full_width else w, field_height(self)))
        self.InvalidateBestSize()

    def set_label(self, label: str) -> None:
        if label != self.label:
            self.label = label
            if label not in self._labels:
                self._labels.append(label)
                self._fit()
                if self.GetParent():
                    self.GetParent().Layout()
            self.Refresh()

    def set_state(self, enabled: bool | None = None, busy: bool | None = None, pair: str | None | bool = False,
                  read_only: bool | None = None) -> None:
        if enabled is not None:
            self.enabled = enabled
        if busy is not None:
            self.busy = busy
        if pair is not False:
            self.pair = pair  # type: ignore[assignment]
        if read_only is not None:
            self.read_only = read_only
        self.Refresh()

    @property
    def active(self) -> bool:
        return self.enabled and not self.busy and not self.read_only and self.IsEnabled()

    def _enter(self, _evt: wx.MouseEvent) -> None:
        self.hover = True
        self.Refresh()

    def _leave(self, _evt: wx.MouseEvent) -> None:
        self.hover = self.pressed = False
        tips.hide()
        self.Refresh()

    def _down(self, _evt: wx.MouseEvent) -> None:
        if self.active:
            self.pressed = True
            self.Refresh()

    def _up(self, evt: wx.MouseEvent) -> None:
        was = self.pressed
        self.pressed = False
        self.Refresh()
        if was and self.active and self.GetClientRect().Contains(evt.GetPosition()) and self.on_click:
            tips.hide()
            self.on_click()

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        r = theme.px(3)
        text_token = "ButtonText"
        if self.read_only:
            rounded(gc, 0, 0, w, h, r, "Field", None)
            text_token = "ReadOnlyText"
        elif self.pair and self.enabled:
            fg, body = PAIRS[self.pair]
            rounded(gc, 0, 0, w, h, r, body, fg)
            text_token = fg
        else:
            stroke = "Accent" if (self.hover and self.active) else "Separator"
            rounded(gc, 0, 0, w, h, r, "Field", stroke)
            if not self.enabled:
                text_token = "TextDisabled"
        if self.pressed and self.active:
            rounded(gc, 0, 0, w, h, r, "Accent", None, 40)
        label = "…" if self.busy else self.label
        set_font(gc, text_token)
        label = ellipsize(gc, label, w - theme.px(8))
        tw, th = measure(gc, label)
        gc.DrawText(label, (w - tw) / 2, (h - th) / 2)


class CheckBox(Painted):
    """A painted check box whose read-only state keeps its mark in ReadOnlyText and ignores clicks."""

    def __init__(self, parent: wx.Window, value: bool, on_change: Callable[[bool], None] | None = None,
                 bg: str = "Panel") -> None:
        super().__init__(parent)
        self.value = value
        self.on_change = on_change
        self.background = bg
        self.enabled = True
        self.read_only = False
        self.busy = False
        self.hover = False
        self.tip = ""
        s = field_height(parent)
        self.SetMinSize((s, s))
        self.Bind(wx.EVT_LEFT_UP, self._click)
        self.Bind(wx.EVT_ENTER_WINDOW, lambda e: self._hover(True))
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: self._hover(False))
        self.Bind(wx.EVT_MOTION, lambda e: tips.hover(self, self.tip))

    def _hover(self, on: bool) -> None:
        self.hover = on
        if not on:
            tips.hide()
        self.Refresh()

    def _click(self, _evt: wx.MouseEvent) -> None:
        if self.enabled and not self.read_only and not self.busy and self.on_change and self.IsEnabled():
            self.on_change(not self.value)

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        box = theme.px(14)
        x = 0
        y = (h - box) / 2
        if self.read_only:
            rounded(gc, x, y, box, box, theme.px(2), "Field", None)
            mark = "ReadOnlyText"
        else:
            stroke = "Accent" if self.hover and self.enabled and not self.busy else "Separator"
            rounded(gc, x, y, box, box, theme.px(2), "Field", stroke)
            mark = "Accent" if self.enabled else "TextDisabled"
        if self.busy:
            draw_text(gc, "…", x + box + theme.px(4), (h - measure(gc, "…")[1]) / 2, "TextDim")
        if self.value:
            glyphs.check(gc, x, y, box, mark)


class TextField(wx.Panel):
    """A single-line field: a borderless native text control inside a painted Field frame.

    Read-only and disabled fields paint their text instead, so they take no caret,
    no hover and no click.
    """

    def __init__(self, parent: wx.Window, value: str = "", suffix: str = "", width: int | None = None,
                 on_commit: Callable[[str], None] | None = None, on_edit: Callable[[str], None] | None = None,
                 on_escape: Callable[[], None] | None = None, choices: Callable[[], list[str]] | None = None,
                 bg: str = "Panel") -> None:
        super().__init__(parent, style=wx.BORDER_NONE)
        self.token = bg
        self.SetBackgroundColour(theme.colour(bg))
        self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
        self.on_commit = on_commit
        self.on_edit = on_edit
        self.on_escape = on_escape
        self.choices = choices
        self.suffix = suffix
        self.read_only = False
        self.enabled = True
        self.busy = False
        self.hover = False
        self.tip = ""
        self.editing = False
        self.message_token = ""
        self._value = value
        self.ctrl = wx.TextCtrl(self, value=value, style=wx.BORDER_NONE | wx.TE_PROCESS_ENTER)
        self.ctrl.SetFont(theme.font())
        self.apply_theme()
        h = field_height(self)
        self.SetMinSize((width or theme.px(80), h))
        self.Bind(wx.EVT_PAINT, self._paint)
        self.Bind(wx.EVT_SIZE, self._layout)
        self.Bind(wx.EVT_LEFT_UP, self._click)
        self.Bind(wx.EVT_MOTION, lambda e: tips.hover(self, self.tip))
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: tips.hide())
        self.ctrl.Bind(wx.EVT_TEXT, self._text)
        self.ctrl.Bind(wx.EVT_TEXT_ENTER, self._enter)
        self.ctrl.Bind(wx.EVT_KILL_FOCUS, self._kill_focus)
        self.ctrl.Bind(wx.EVT_SET_FOCUS, self._focus)
        self.ctrl.Bind(wx.EVT_CHAR_HOOK, self._char_hook)
        self.ctrl.Bind(wx.EVT_MOTION, lambda e: (tips.hover(self, self.tip), e.Skip()))
        self.ctrl.Bind(wx.EVT_CONTEXT_MENU, self._edit_menu)


    def apply_theme(self) -> None:
        self.ctrl.SetBackgroundColour(theme.colour("Field"))
        self.ctrl.SetForegroundColour(theme.colour("Text"))
        self.ctrl.Refresh()

    def _arrow_w(self) -> int:
        return theme.px(20) if self.choices else 0

    def _suffix_w(self) -> int:
        if not self.suffix:
            return 0
        dc = theme.measurer(self)
        return dc.GetTextExtent(self.suffix)[0] + theme.px(6)

    def _layout(self, _evt: wx.SizeEvent | None = None) -> None:
        w, h = self.GetClientSize()
        pad = theme.px(6)
        th = self.ctrl.GetBestSize().height
        right = self._arrow_w() + self._suffix_w() + pad
        self.ctrl.SetSize(pad, max(0, (h - th) // 2), max(10, w - pad - right), th)
        self.Refresh()

    def _paint(self, _evt: wx.PaintEvent) -> None:
        dc = wx.AutoBufferedPaintDC(self)
        dc.SetBackground(wx.Brush(theme.colour(self.token)))
        dc.Clear()
        gc = wx.GraphicsContext.Create(dc)
        set_font(gc, "TextDim")
        w, h = self.GetClientSize()
        focused = wx.Window.FindFocus() is self.ctrl
        if self.read_only:
            rounded(gc, 0, 0, w, h, theme.px(3), "Field", None)
        else:
            stroke = "Accent" if (focused or (self.hover and self.enabled)) else "Separator"
            rounded(gc, 0, 0, w, h, theme.px(3), "Field", stroke)
        pad = theme.px(6)
        right = w - self._arrow_w() - pad
        if self.ctrl.IsShown():
            if self.suffix:
                tw, th = measure(gc, self.suffix)
                draw_text(gc, self.suffix, right - tw, (h - th) / 2, "TextDim")
        else:
            token = "ReadOnlyText" if self.read_only else "TextDisabled"
            text = "…" if self.busy else self._value
            set_font(gc, token)
            sw = self._suffix_w()
            text = ellipsize(gc, text, right - pad - sw)
            th = measure(gc, text)[1]
            gc.DrawText(text, pad, (h - th) / 2)
            if self.suffix:
                tw, _ = measure(gc, self.suffix)
                draw_text(gc, self.suffix, right - tw, (h - th) / 2, token if self.read_only else "TextDisabled")
        if self.choices:
            token = "TextDim" if (self.enabled and not self.read_only) else ("ReadOnlyText" if self.read_only else "TextDisabled")
            glyphs.arrow_down(gc, w - self._arrow_w() / 2 - theme.px(2), h / 2, token)

    def set_value(self, value: str) -> None:
        """Show a value from the model unless the user is editing this field."""
        if self.editing:
            return
        self._value = value
        if self.ctrl.GetValue() != value:
            self.ctrl.ChangeValue(value)
        self.Refresh()

    def value(self) -> str:
        return self.ctrl.GetValue() if self.ctrl.IsShown() else self._value

    def set_state(self, read_only: bool | None = None, enabled: bool | None = None, busy: bool | None = None) -> None:
        if read_only is not None:
            self.read_only = read_only
        if enabled is not None:
            self.enabled = enabled
        if busy is not None:
            self.busy = busy
        editable = self.enabled and not self.read_only and not self.busy
        if editable != self.ctrl.IsShown():
            if not editable:
                self.editing = False
            self.ctrl.Show(editable)
            self._layout()
        self.Refresh()

    def _edit_menu(self, _evt: wx.ContextMenuEvent) -> None:
        """The platform's edit menu cannot take the theme, so the same actions are offered themed."""
        c = self.ctrl
        popup_at_pointer(self, [
            MenuItem("Cut", c.Cut, enabled=c.CanCut()),
            MenuItem("Copy", c.Copy, enabled=c.CanCopy()),
            MenuItem("Paste", c.Paste, enabled=c.CanPaste()),
            MenuItem("Select all", c.SelectAll),
        ])

    def _focus(self, evt: wx.FocusEvent) -> None:
        self.Refresh()
        evt.Skip()

    def _text(self, _evt: wx.CommandEvent) -> None:
        self.editing = True
        if self.on_edit:
            self.on_edit(self.ctrl.GetValue())

    def _enter(self, _evt: wx.CommandEvent) -> None:
        self._commit()

    def _kill_focus(self, evt: wx.FocusEvent) -> None:
        self.Refresh()
        if self.editing:
            wx.CallAfter(self._commit_if_alive)
        evt.Skip()

    def _commit_if_alive(self) -> None:
        if self and self.editing:
            self._commit()

    def _commit(self) -> None:
        text = self.ctrl.GetValue()
        self.editing = False
        if self.on_commit:
            self.on_commit(text)

    def cancel_edit(self) -> None:
        self.editing = False
        self.ctrl.ChangeValue(self._value)

    def _char_hook(self, evt: wx.KeyEvent) -> None:
        if evt.GetKeyCode() == wx.WXK_ESCAPE and self.editing:
            self.cancel_edit()
            if self.on_escape:
                self.on_escape()
            return
        evt.Skip()

    def _click(self, evt: wx.MouseEvent) -> None:
        w = self.GetClientSize().width
        if self.choices and evt.GetX() >= w - self._arrow_w() - theme.px(4) and self.enabled and not self.read_only and not self.busy:
            items = [MenuItem(c, (lambda c=c: self._choose(c))) for c in self.choices()]
            if items:
                popup_below(self, items)

    def _choose(self, text: str) -> None:
        self.ctrl.ChangeValue(text)
        self.editing = False
        if self.on_commit:
            self.on_commit(text)


class Dropdown(Painted):
    """A combo whose list is a themed popup. Items are (key, text, tooltip)."""

    def __init__(self, parent: wx.Window, on_select: Callable[[Any], None] | None = None, bg: str = "Panel",
                 width: int | None = None) -> None:
        super().__init__(parent)
        self.background = bg
        self.on_select = on_select
        self.items: list[tuple[Any, str, str]] = []
        self.text = ""
        self.enabled = True
        self.read_only = False
        self.busy = False
        self.hover = False
        self.tip = ""
        self.SetMinSize((width or theme.px(120), field_height(parent)))
        self.Bind(wx.EVT_LEFT_UP, self._click)
        self.Bind(wx.EVT_ENTER_WINDOW, lambda e: self._hover(True))
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: self._hover(False))
        self.Bind(wx.EVT_MOTION, lambda e: tips.hover(self, self.tip))

    def _hover(self, on: bool) -> None:
        self.hover = on
        if not on:
            tips.hide()
        self.Refresh()

    def set(self, items: list[tuple[Any, str, str]], text: str) -> None:
        if items != self.items or text != self.text:
            self.items = items
            self.text = text
            self.Refresh()

    def set_state(self, enabled: bool | None = None, read_only: bool | None = None, busy: bool | None = None) -> None:
        if enabled is not None:
            self.enabled = enabled
        if read_only is not None:
            self.read_only = read_only
        if busy is not None:
            self.busy = busy
        self.Refresh()

    @property
    def active(self) -> bool:
        return self.enabled and not self.read_only and not self.busy and self.IsEnabled()

    def _click(self, _evt: wx.MouseEvent) -> None:
        if not self.active or not self.items:
            return
        menu = [MenuItem(text, (lambda k=key: self._pick(k)), tip=tip, checked=(text == self.text))
                for key, text, tip in self.items]
        popup_below(self, menu)

    def _pick(self, key: Any) -> None:
        if self.on_select:
            self.on_select(key)

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        if self.read_only:
            rounded(gc, 0, 0, w, h, theme.px(3), "Field", None)
            token = "ReadOnlyText"
        else:
            stroke = "Accent" if self.hover and self.active else "Separator"
            rounded(gc, 0, 0, w, h, theme.px(3), "Field", stroke)
            token = "Text" if self.enabled else "TextDisabled"
        pad = theme.px(6)
        aw = theme.px(18)
        set_font(gc, token)
        text = ellipsize(gc, "…" if self.busy else self.text, w - 2 * pad - aw)
        th = measure(gc, text)[1]
        gc.DrawText(text, pad, (h - th) / 2)
        arrow = "TextDim" if self.active else token
        glyphs.arrow_down(gc, w - aw / 2 - theme.px(2), h / 2, arrow)


class ScrollBar(Painted):
    def __init__(self, parent: wx.Window, on_scroll: Callable[[int], None], bg: str = "Panel") -> None:
        super().__init__(parent)
        self.background = bg
        self.on_scroll = on_scroll
        self.total = 0
        self.page = 0
        self.pos = 0
        self.hover = False
        self._drag: tuple[int, int] | None = None
        self.SetMinSize((theme.px(10), -1))
        self.Bind(wx.EVT_LEFT_DOWN, self._down)
        self.Bind(wx.EVT_LEFT_UP, self._up)
        self.Bind(wx.EVT_MOTION, self._motion)
        self.Bind(wx.EVT_ENTER_WINDOW, lambda e: self._set_hover(True))
        self.Bind(wx.EVT_LEAVE_WINDOW, lambda e: self._set_hover(False))
        self.Bind(wx.EVT_MOUSE_CAPTURE_LOST, lambda e: setattr(self, "_drag", None))

    def _set_hover(self, on: bool) -> None:
        self.hover = on
        self.Refresh()

    def set_range(self, total: int, page: int, pos: int) -> None:
        self.total, self.page, self.pos = total, page, pos
        self.Refresh()

    def _thumb(self) -> tuple[float, float]:
        h = self.GetClientSize().height
        if self.total <= self.page or self.total <= 0:
            return 0, h
        th = max(theme.px(20), h * self.page / self.total)
        ty = (h - th) * self.pos / max(1, self.total - self.page)
        return ty, th

    def _down(self, evt: wx.MouseEvent) -> None:
        ty, th = self._thumb()
        y = evt.GetY()
        if ty <= y <= ty + th:
            self._drag = (y, self.pos)
            self.CaptureMouse()
        else:
            delta = self.page if y > ty else -self.page
            self.on_scroll(self.pos + delta)

    def _up(self, _evt: wx.MouseEvent) -> None:
        if self._drag is not None:
            self._drag = None
            if self.HasCapture():
                self.ReleaseMouse()

    def _motion(self, evt: wx.MouseEvent) -> None:
        if self._drag is None:
            return
        h = self.GetClientSize().height
        _, th = self._thumb()
        span = max(1, h - th)
        y0, p0 = self._drag
        self.on_scroll(int(p0 + (evt.GetY() - y0) * (self.total - self.page) / span))

    def draw(self, gc: wx.GraphicsContext, w: int, h: int) -> None:
        if self.total <= self.page:
            return
        ty, th = self._thumb()
        token = "TextDisabled" if (self.hover or self._drag) else "Separator"
        gc.SetPen(wx.TRANSPARENT_PEN)
        gc.SetBrush(wx.Brush(theme.colour(token)))
        bw = theme.px(6)
        gc.DrawRoundedRectangle((w - bw) / 2, ty + 1, bw, th - 2, bw / 2)


class ScrollArea(wx.Panel):
    """Scrolls one content panel vertically with a themed scroll bar."""

    def __init__(self, parent: wx.Window, token: str = "Panel") -> None:
        super().__init__(parent, style=wx.BORDER_NONE)
        self.token = token
        self.SetBackgroundColour(theme.colour(token))
        self.viewport = Box(self, token)
        self.bar = ScrollBar(self, self.scroll_to, token)
        self.content: wx.Window | None = None
        self.offset = 0
        self.Bind(wx.EVT_SIZE, lambda e: self.relayout())


    def set_content(self, content: wx.Window) -> None:
        """Install a new content panel (created with `viewport` as parent) in one step."""
        old = self.content
        self.content = content
        if old is not None and old is not content:
            old.Destroy()
        self.bind_wheel(content)
        self.relayout()

    def bind_wheel(self, win: wx.Window) -> None:
        win.Bind(wx.EVT_MOUSEWHEEL, self._wheel)
        for child in win.GetChildren():
            self.bind_wheel(child)

    def _wheel(self, evt: wx.MouseEvent) -> None:
        lines = -evt.GetWheelRotation() / max(1, evt.GetWheelDelta()) * evt.GetLinesPerAction()
        self.scroll_to(int(self.offset + lines * theme.px(20)))

    def relayout(self) -> None:
        w, h = self.GetClientSize()
        if self.content is None:
            self.viewport.SetSize(0, 0, w, h)
            self.bar.Hide()
            return
        bar_w = theme.px(10)
        need = False
        content_h = 0
        cw = w
        for _ in range(2):
            cw = w - bar_w if need else w
            content_h = self._content_height(cw)
            if (content_h > h) == need:
                break
            need = content_h > h
        self.viewport.SetSize(0, 0, cw, h)
        self.bar.Show(need)
        if need:
            self.bar.SetSize(cw, 0, bar_w, h)
        self.offset = max(0, min(self.offset, content_h - h)) if need else 0
        self.content.SetSize(0, -self.offset, cw, max(content_h, h))
        self.content.Layout()
        self.bar.set_range(content_h, h, self.offset)

    def _content_height(self, width: int) -> int:
        content = self.content
        assert content is not None
        sizer = content.GetSizer()
        if sizer is None:
            return content.GetBestSize().height
        content.SetSize(width, max(content.GetSize().height, 1))
        content.Layout()
        return sizer.CalcMin().height

    def scroll_to(self, pos: int) -> None:
        if self.content is None:
            return
        h = self.GetClientSize().height
        content_h = self.content.GetSize().height
        pos = max(0, min(pos, content_h - h))
        if pos != self.offset:
            self.offset = pos
            self.content.Move(0, -pos)
            self.bar.set_range(content_h, h, pos)
