"""The session: the one openDAQ instance and the registry of known devices.

It is the only place that connects, disconnects, discovers or retries. Every
SDK mutation goes to the worker; results come back on the interface thread.
"""

from __future__ import annotations

import os
import time
from dataclasses import dataclass, field
from typing import Any, Callable

import opendaq as daq

from . import sdk
from .settings import Settings
from .worker import Command, Result, Worker

DISCONNECTED = "Disconnected"
CONNECTING = "Connecting"
CONNECTED = "Connected"
RECONNECTING = "Reconnecting"
UNREACHABLE = "Unreachable"
DISCONNECTING = "Disconnecting"

RETRY_INTERVALS = (2, 4, 8, 16, 32)
RETRY_STEADY = 60


def create_instance() -> Any:
    """The instance, searching OPENDAQ_MODULES_PATH when set and the SDK's default otherwise."""
    modules = os.environ.get("OPENDAQ_MODULES_PATH")
    if modules:
        builder = daq.InstanceBuilder()
        builder.module_path = modules
        return builder.build()
    return daq.Instance()


@dataclass
class Entry:
    conn: str
    name: str
    state: str = DISCONNECTED
    persisted: bool = False
    discovered: bool = False
    view_only: bool = False
    device: Any = None
    device_gid: str = ""
    last_error: str = ""
    retry_due: float | None = None
    retry_index: int = 0
    capabilities: list[sdk.Capability] = field(default_factory=list)

    @property
    def has_device(self) -> bool:
        return self.device is not None and self.state in (CONNECTED, RECONNECTING)


@dataclass
class ConnectOutcome:
    device: Any
    name: str
    gid: str
    capabilities: list[sdk.Capability]
    removal_error: str = ""


class Session:
    def __init__(self, worker: Worker, settings: Settings, report_error: Callable[[str, str], None]) -> None:
        self.worker = worker
        self.settings = settings
        self.report_error = report_error
        self.instance: Any = None
        self.entries: dict[str, Entry] = {}
        self._order: list[str] = []
        self._block = 0
        self.version = 0
        self.startup_in_flight = False
        self.discovery_in_flight = False
        self._removals: list[Entry] = []
        self.persisted: list[str] = []

    def bump(self) -> None:
        self.version += 1

    def ordered(self) -> list[Entry]:
        top = [self.entries[c] for c in self._order[: self._block] if c in self.entries]
        rest = [self.entries[c] for c in self._order[self._block :] if c in self.entries]
        rest.sort(key=lambda e: (e.name.lower(), e.conn))
        return top + rest

    def connected_entries(self) -> list[Entry]:
        return [e for e in self.ordered() if e.has_device]

    def entry_by_gid(self, gid: str) -> Entry | None:
        for e in self.entries.values():
            if e.has_device and e.device_gid and e.device_gid == gid:
                return e
        return None

    def _add_entry(self, entry: Entry, top: bool = False) -> None:
        self.entries[entry.conn] = entry
        if top:
            self._order.insert(self._block, entry.conn)
            self._block += 1
        else:
            self._order.append(entry.conn)
        self.bump()

    def _remove_entry(self, conn: str) -> None:
        if conn not in self.entries:
            return
        del self.entries[conn]
        idx = self._order.index(conn)
        self._order.pop(idx)
        if idx < self._block:
            self._block -= 1
        self.bump()

    def _promote(self, conn: str) -> None:
        idx = self._order.index(conn)
        if idx < self._block:
            return
        self._order.pop(idx)
        self._order.insert(self._block, conn)
        self._block += 1

    def _save_persisted(self) -> None:
        self.settings.set_list("devices/connected", self.persisted)
        self.settings.save()

    def start(self) -> None:
        """Create persisted entries in Connecting, reconnect them in order, then discover."""
        self.persisted = []
        for conn in self.settings.get_list("devices/connected"):
            if conn and conn not in self.persisted:
                self.persisted.append(conn)
        for conn in self.persisted:
            self._add_entry(Entry(conn, conn, CONNECTING, persisted=True), top=True)
        self.startup_in_flight = True
        for conn in self.persisted:
            self._submit_connect(self.entries[conn], manual=False)
        self.worker.submit(Command("Device scan", self._do_discover, self._on_startup_discovered))

    def connect(self, conn: str, manual: bool = True) -> None:
        entry = self.entries.get(conn)
        if entry is None:
            entry = Entry(conn, conn)
            self._add_entry(entry)
        if entry.state in (CONNECTING, DISCONNECTING, CONNECTED, RECONNECTING):
            return
        entry.state = CONNECTING
        entry.retry_due = None
        if manual:
            entry.retry_index = 0
        self.bump()
        self._submit_connect(entry, manual)

    def retry_now(self, conn: str) -> None:
        """Glyph click on an Unreachable row: an automatic attempt with the backoff reset."""
        entry = self.entries.get(conn)
        if entry is None or entry.state != UNREACHABLE:
            return
        entry.retry_index = 0
        entry.retry_due = None
        entry.state = CONNECTING
        self.bump()
        self._submit_connect(entry, manual=False)

    def _submit_connect(self, entry: Entry, manual: bool) -> None:
        conn = entry.conn
        stale = entry.device
        instance = self.instance

        stale_gid = entry.device_gid

        def run() -> ConnectOutcome:
            removal_error = ""
            if stale is not None and any(d.global_id == stale_gid for d in sdk.items(instance.devices, daq.IDevice)):
                try:
                    instance.remove_device(stale)
                except RuntimeError as exc:
                    removal_error = str(exc)
            try:
                device = instance.add_device(conn)
            except RuntimeError as exc:
                if removal_error:
                    raise RuntimeError(f"{exc}\nRemoving the previous device object failed: {removal_error}") from exc
                raise
            info = device.info
            caps = sdk.capabilities(info)
            name = (info.name if info is not None else "") or device.name or conn
            return ConnectOutcome(device, name, device.global_id, caps, removal_error)

        def done(result: Result) -> None:
            self._on_connected(conn, manual, result)

        self.worker.submit(Command(f"Connect {conn}", run, done))

    def _on_connected(self, conn: str, manual: bool, result: Result) -> None:
        entry = self.entries.get(conn)
        if entry is None:
            return
        if entry.state != CONNECTING:
            if result.ok:
                self._submit_removal_of(result.value.device)
            return
        if result.ok:
            out: ConnectOutcome = result.value
            entry.device = out.device
            entry.device_gid = out.gid
            entry.name = out.name
            entry.capabilities = out.capabilities
            entry.view_only = conn.startswith("daq.ns://") or not sdk.configurable(out.capabilities)
            entry.state = CONNECTED
            entry.retry_due = None
            entry.retry_index = 0
            entry.last_error = out.removal_error
            if manual:
                self._promote(conn)
                if conn not in self.persisted:
                    self.persisted.append(conn)
                    entry.persisted = True
                    self._save_persisted()
        else:
            entry.device = None
            entry.device_gid = ""
            entry.last_error = result.error
            if manual:
                entry.state = DISCONNECTED
                self.report_error(f"Connect failed: {entry.name}", f"{conn}\n{result.error}")
            else:
                self._schedule_retry(entry)
        self.bump()

    def _schedule_retry(self, entry: Entry) -> None:
        idx = entry.retry_index
        delay = RETRY_INTERVALS[idx] if idx < len(RETRY_INTERVALS) else RETRY_STEADY
        entry.retry_index = idx + 1
        entry.retry_due = time.monotonic() + delay
        entry.state = UNREACHABLE
        self.bump()

    def next_retry_due(self) -> float | None:
        dues = [e.retry_due for e in self.entries.values() if e.state == UNREACHABLE and e.retry_due is not None]
        return min(dues) if dues else None

    def run_due_retries(self) -> None:
        now = time.monotonic()
        for entry in list(self.entries.values()):
            if entry.state == UNREACHABLE and entry.retry_due is not None and entry.retry_due <= now:
                entry.retry_due = None
                entry.state = CONNECTING
                self.bump()
                self._submit_connect(entry, manual=False)

    def disconnect(self, conn: str) -> None:
        entry = self.entries.get(conn)
        if entry is None:
            return
        if conn in self.persisted:
            self.persisted.remove(conn)
            self._save_persisted()
        entry.persisted = False
        entry.retry_due = None
        entry.retry_index = 0
        if entry.device is None:
            entry.state = DISCONNECTED
            self.bump()
            return
        entry.state = DISCONNECTING
        self._removals.append(entry)
        self.bump()

    def flush_removals(self) -> None:
        """Called after the refresh that dropped the disconnecting devices from every model."""
        removals, self._removals = self._removals, []
        for entry in removals:
            self._submit_disconnect(entry)

    def _submit_disconnect(self, entry: Entry) -> None:
        device = entry.device
        instance = self.instance
        conn = entry.conn

        def run() -> None:
            instance.remove_device(device)

        def done(result: Result) -> None:
            e = self.entries.get(conn)
            if e is None:
                return
            e.device = None
            e.device_gid = ""
            if e.state == DISCONNECTING:
                e.state = DISCONNECTED
            self.bump()
            if not result.ok:
                self.report_error(f"Disconnect failed: {e.name}", f"{conn}\n{result.error}")

        self.worker.submit(Command(f"Disconnect {conn}", run, done))

    def _submit_removal_of(self, device: Any) -> None:
        instance = self.instance

        def run() -> None:
            instance.remove_device(device)

        def done(result: Result) -> None:
            if not result.ok:
                self.report_error("Disconnect failed", result.error)

        self.worker.submit(Command("Disconnect", run, done))

    def rescan(self) -> None:
        if self.startup_in_flight or self.discovery_in_flight:
            return
        self.discovery_in_flight = True
        self.bump()
        self.worker.submit(Command("Device scan", self._do_discover, self._on_discovered))

    def _do_discover(self) -> list[tuple[str, str]]:
        found = []
        for info in sdk.items(self.instance.available_devices, daq.IDeviceInfo):
            conn = info.connection_string
            if conn:
                found.append((conn, info.name or conn))
        return found

    def _on_startup_discovered(self, result: Result) -> None:
        self.startup_in_flight = False
        self._on_discovered(result)

    def _on_discovered(self, result: Result) -> None:
        self.discovery_in_flight = False
        self.bump()
        if not result.ok:
            self.report_error("Device scan failed", result.error)
            return
        reported = dict(result.value)
        for conn, entry in list(self.entries.items()):
            if conn in reported:
                entry.discovered = True
                if entry.device is None and entry.state != CONNECTING:
                    entry.name = reported[conn]
            else:
                entry.discovered = False
                if not entry.persisted and entry.device is None and entry.state in (DISCONNECTED,):
                    self._remove_entry(conn)
        for conn, name in reported.items():
            if conn not in self.entries:
                self._add_entry(Entry(conn, name, DISCONNECTED, discovered=True))

    def derive_states(self) -> None:
        """Re-derive connected entries from presence and the connection status container."""
        present: set[str] = set()
        try:
            for d in sdk.items(self.instance.devices, daq.IDevice):
                present.add(d.global_id)
        except RuntimeError:
            return
        for entry in list(self.entries.values()):
            if entry.state not in (CONNECTED, RECONNECTING) or entry.device is None:
                continue
            if entry.device_gid not in present:
                entry.last_error = "The device was removed from the instance."
                self._schedule_retry(entry)
                continue
            try:
                stats = sdk.connection_statuses(entry.device)
            except RuntimeError as exc:
                entry.last_error = str(exc)
                continue
            config = next((v for n, v, _ in stats if n == "ConfigurationStatus"), "")
            if config == "Unrecoverable":
                entry.last_error = next((m for n, _, m in stats if n == "ConfigurationStatus"), "") or "Connection unrecoverable"
                self._schedule_retry(entry)
                continue
            new_state = RECONNECTING if any(v == "Reconnecting" for _, v, _ in stats) else CONNECTED
            if new_state != entry.state:
                entry.state = new_state
                self.bump()

    def add_typed(self, conn: str) -> None:
        """Add device dialog: connect the existing row for this string, or a new one."""
        entry = self.entries.get(conn)
        if entry is not None and entry.state in (CONNECTED, RECONNECTING, CONNECTING, DISCONNECTING):
            return
        if entry is not None and entry.state == UNREACHABLE:
            self.retry_now(conn)
            return
        self.connect(conn, manual=True)
