"""Entry point: process setup for the platform, the wx application and the main window."""

from __future__ import annotations

import os
import sys
import traceback

import wx

from . import theme
from .controller import Controller
from .settings import Settings
from .ui.shell import MainFrame


def _platform_setup() -> None:
    """Per-monitor DPI awareness and an application identity so the task bar uses the window's icon."""
    if sys.platform != "win32":
        return
    import ctypes

    try:
        ctypes.windll.user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    except (AttributeError, OSError):
        ctypes.windll.shcore.SetProcessDpiAwareness(2)
    ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID("openDAQ.Explorer")


def main() -> None:
    _platform_setup()
    app = wx.App(False)
    app.SetAppName("openDAQ Explorer")
    theme.register_font()
    settings = Settings()
    settings.load()
    theme.set_mode(settings.get_str("shell/theme", "dark"))
    controller = Controller(settings)
    controller.create_instance()
    frame = MainFrame(controller)

    def excepthook(kind: type[BaseException], value: BaseException, tb: object) -> None:
        text = "".join(traceback.format_exception(kind, value, tb))
        controller.report_error("Unexpected error", text)

    sys.excepthook = excepthook
    controller.start()
    frame.Show()
    if settings.load_error:
        controller.report_error("Settings could not be read", settings.load_error)
    app.MainLoop()
    if controller.session.instance is not None:
        os._exit(0)
