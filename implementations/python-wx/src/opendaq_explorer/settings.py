"""The settings store: a wx.FileConfig file in the per-user configuration folder.

All entries are held in memory as strings keyed by "group/entry", so keys the
application does not know survive a write untouched. Lists are stored one
entry per element with an index suffix so the file can be seeded by hand.
"""

from __future__ import annotations

import os
import sys
from pathlib import Path
from typing import Callable, Iterable

import wx

FILE_NAME = "settings.ini"
SEP = "\x1f"


def settings_dir() -> Path:
    if sys.platform == "win32":
        base = os.environ.get("APPDATA") or str(Path.home() / "AppData" / "Roaming")
    elif sys.platform == "darwin":
        base = str(Path.home() / "Library" / "Application Support")
    else:
        base = os.environ.get("XDG_CONFIG_HOME") or str(Path.home() / ".config")
    return Path(base) / "openDAQ" / "Explorer"


class Settings:
    def __init__(self, folder: Path | None = None) -> None:
        self.folder = folder or settings_dir()
        self.path = self.folder / FILE_NAME
        self.values: dict[str, str] = {}
        self.load_error: str | None = None
        self.prune: Callable[[str, list[str]], list[str]] | None = None

    def load(self) -> None:
        if not self.path.exists():
            return
        try:
            self.path.read_bytes().decode("utf-8")
        except (OSError, UnicodeDecodeError) as exc:
            self._set_aside(exc)
            return
        cfg = wx.FileConfig(localFilename=str(self.path), style=wx.CONFIG_USE_LOCAL_FILE)
        cfg.SetExpandEnvVars(False)
        self._read_group(cfg, "")

    def _set_aside(self, exc: Exception) -> None:
        aside = self.path.with_name(self.path.name + ".corrupt")
        message = f"The settings file could not be read and was moved aside.\n\n{self.path}\n\n{exc}"
        try:
            os.replace(self.path, aside)
            message += f"\n\nThe unreadable copy is kept as {aside}."
        except OSError as move_exc:
            message += f"\n\nMoving it aside failed: {move_exc}"
        self.load_error = message

    def _read_group(self, cfg: wx.FileConfig, path: str) -> None:
        cfg.SetPath("/" + path)
        more, name, idx = cfg.GetFirstEntry()
        while more:
            self.values[f"{path}/{name}" if path else name] = cfg.Read(name)
            more, name, idx = cfg.GetNextEntry(idx)
        groups = []
        more, name, idx = cfg.GetFirstGroup()
        while more:
            groups.append(name)
            more, name, idx = cfg.GetNextGroup(idx)
        for g in groups:
            self._read_group(cfg, f"{path}/{g}" if path else g)
            cfg.SetPath("/" + path)

    def save(self) -> None:
        """Write atomically: a temporary file is filled and renamed into place."""
        values = dict(self.values)
        if self.prune is not None:
            for key in ("tree/config/expanded", "tree/config/collapsed", "tree/live/expanded", "tree/live/collapsed"):
                kept = self.prune(key, self._list_from(values, key))
                self._put_list(values, key, kept)
        self.folder.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_name(self.path.name + ".tmp")
        if tmp.exists():
            tmp.unlink()
        cfg = wx.FileConfig(localFilename=str(tmp), style=wx.CONFIG_USE_LOCAL_FILE)
        cfg.SetExpandEnvVars(False)
        for key in sorted(values):
            cfg.Write("/" + key, values[key])
        cfg.Flush()
        del cfg
        os.replace(tmp, self.path)
        self.values = values

    def get_str(self, key: str, default: str = "") -> str:
        return self.values.get(key, default)

    def get_int(self, key: str, default: int) -> int:
        try:
            return int(self.values[key])
        except (KeyError, ValueError):
            return default

    def get_float(self, key: str, default: float) -> float:
        try:
            v = float(self.values[key])
        except (KeyError, ValueError):
            return default
        return v if v == v else default

    def get_bool(self, key: str, default: bool) -> bool:
        v = self.values.get(key, "").strip().lower()
        if v in ("1", "true"):
            return True
        if v in ("0", "false"):
            return False
        return default

    def set(self, key: str, value: object) -> None:
        if isinstance(value, bool):
            value = "1" if value else "0"
        self.values[key] = str(value)

    def get_list(self, key: str) -> list[str]:
        return self._list_from(self.values, key)

    def set_list(self, key: str, items: Iterable[str]) -> None:
        self._put_list(self.values, key, list(items))

    def get_floats(self, key: str, count: int | None = None) -> list[float] | None:
        """A list of fractions, or None when absent, malformed or of the wrong length."""
        raw = self.get_list(key)
        if not raw:
            return None
        try:
            vals = [float(x) for x in raw]
        except ValueError:
            return None
        if count is not None and len(vals) != count:
            return None
        if any(not (0.0 < v < 1.0) for v in vals):
            return None
        return vals

    @staticmethod
    def _list_from(values: dict[str, str], key: str) -> list[str]:
        out = []
        i = 0
        while f"{key}_{i}" in values:
            out.append(values[f"{key}_{i}"])
            i += 1
        return out

    @staticmethod
    def _put_list(values: dict[str, str], key: str, items: list[str]) -> None:
        i = 0
        while f"{key}_{i}" in values:
            del values[f"{key}_{i}"]
            i += 1
        for i, item in enumerate(items):
            values[f"{key}_{i}"] = item
