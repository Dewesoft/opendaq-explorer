"""The single mutation worker: one serialised queue of commands.

The worker holds `instance_lock` while a command runs. The interface thread
takes the same lock without blocking before any read of the object graph, so
a display read never overlaps a mutation; when it cannot take it, the read
waits for the completion, which wakes the interface thread again.
"""

from __future__ import annotations

import queue
import threading
import traceback
from dataclasses import dataclass, field
from typing import Any, Callable


@dataclass
class Command:
    title: str
    fn: Callable[[], Any]
    on_done: Callable[["Result"], None] | None = None


@dataclass
class Result:
    command: Command
    ok: bool
    value: Any = None
    error: str = ""


def error_text(exc: BaseException) -> str:
    text = str(exc).strip()
    if not text:
        text = "".join(traceback.format_exception_only(type(exc), exc)).strip()
    return text


@dataclass
class _Stop:
    pass


_STOP = _Stop()


class Worker:
    def __init__(self, wake: Callable[[], None]) -> None:
        self._wake = wake
        self._queue: queue.Queue[Command | _Stop] = queue.Queue()
        self._results: list[Result] = []
        self._results_lock = threading.Lock()
        self._stopping = threading.Event()
        self.instance_lock = threading.Lock()
        self._thread = threading.Thread(target=self._run, name="mutation-worker", daemon=True)
        self._pending = 0
        self._pending_lock = threading.Lock()

    def start(self) -> None:
        self._thread.start()

    def submit(self, command: Command) -> None:
        if self._stopping.is_set():
            return
        with self._pending_lock:
            self._pending += 1
        self._queue.put(command)

    @property
    def idle(self) -> bool:
        with self._pending_lock:
            return self._pending == 0

    def take_results(self) -> list[Result]:
        with self._results_lock:
            out, self._results = self._results, []
        return out

    def _run(self) -> None:
        while True:
            item = self._queue.get()
            if isinstance(item, _Stop):
                return
            if self._stopping.is_set():
                continue
            with self.instance_lock:
                try:
                    result = Result(item, True, item.fn())
                except Exception as exc:
                    result = Result(item, False, error=error_text(exc))
            with self._pending_lock:
                self._pending -= 1
            with self._results_lock:
                self._results.append(result)
            self._wake()

    def stop(self, timeout: float = 5.0) -> bool:
        """Finish the command in progress, discard the rest and join with a bound."""
        self._stopping.set()
        try:
            while True:
                self._queue.get_nowait()
        except queue.Empty:
            pass
        self._queue.put(_STOP)
        if self._thread.is_alive():
            self._thread.join(timeout)
        return not self._thread.is_alive()


@dataclass
class Flags:
    """Atomic flags set by SDK event handlers and drained by the interface thread."""

    _lock: threading.Lock = field(default_factory=threading.Lock)
    refresh: bool = False
    properties: bool = False

    def set_refresh(self) -> None:
        with self._lock:
            self.refresh = True

    def set_properties(self) -> None:
        with self._lock:
            self.properties = True

    def take(self) -> tuple[bool, bool]:
        with self._lock:
            r, p = self.refresh, self.properties
            self.refresh = self.properties = False
        return r, p
