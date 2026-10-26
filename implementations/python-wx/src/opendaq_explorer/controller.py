"""Services and the event-loop turn: drains results and events, runs the refresh, issues commands.

Each turn starts by draining worker results and event flags. A refresh, a
property re-read and any other read of the object graph run only while the
worker's instance lock is free; otherwise they wait for the completion,
which wakes the interface thread again.
"""

from __future__ import annotations

import threading
import time
from pathlib import Path
from typing import Any, Callable

import opendaq as daq
import wx

from . import property_model as pm
from . import sdk
from .fmt import plain_number
from .info import info_tabs
from .session import RECONNECTING, UNREACHABLE, Session, create_instance
from .settings import SEP, Settings
from .streaming import Reaper, ReaderPool, Spec
from .tree_model import (CHANNEL, DEVICE, FOLDER, FUNCTION_BLOCK, SIGNAL, ExpansionStore, Identity, Node, Walker,
                         all_value_signals, index, match)
from .worker import Command, Flags, Result, Worker

PREVIEW_LIMIT = 8
HISTORY_CHOICES = [0.1, 0.2, 0.5, 1, 2, 5, 10, 20]
LINES_CHOICES = [128, 256, 512, 1024, 2048, 4096, 8192]
TICK_MS = 16
IGNORED_INSTANCE_EVENTS = {"PropertyValueChanged", "PropertyObjectUpdateEnd", "TypeAdded", "TypeRemoved"}
PROPERTY_EVENTS = {"PropertyValueChanged", "PropertyObjectUpdateEnd"}


def config_default(node: Node) -> bool:
    return node.kind in (DEVICE, FOLDER)


def live_default(node: Node) -> bool:
    return node.kind in (DEVICE, CHANNEL, FUNCTION_BLOCK)


def clamp_history(v: float) -> float:
    return min(20.0, max(0.1, v))


def snap_lines(v: float) -> int:
    v = min(32768.0, max(64.0, v))
    p = 64
    best = 64
    while p <= 32768:
        if abs(p - v) < abs(best - v):
            best = p
        p *= 2
    return best


class EventSink:
    """Core-event handlers: classify by name, set a flag, wake the interface thread, return."""

    def __init__(self, flags: Flags, wake: Callable[[], None]) -> None:
        self.flags = flags
        self.wake = wake

    def instance_event(self, _sender: Any, args: Any) -> None:
        try:
            name = args.event_name
        except RuntimeError:
            name = ""
        if name in IGNORED_INSTANCE_EVENTS:
            return
        self.flags.set_refresh()
        self.wake()

    def component_event(self, _sender: Any, args: Any) -> None:
        try:
            name = args.event_name
        except RuntimeError:
            name = "PropertyValueChanged"
        if name in PROPERTY_EVENTS:
            self.flags.set_properties()
            self.wake()


class Controller:
    def __init__(self, settings: Settings) -> None:
        self.settings = settings
        self.flags = Flags()
        self._wake_pending = threading.Event()
        self._closing = False
        self.worker = Worker(self.wake)
        self.error_sink: Callable[[str, str], None] = lambda t, m: None
        self.session = Session(self.worker, settings, self.report_error)
        self.identity = Identity()
        self.roots: list[Node] = []
        self.nodes: dict[str, Node] = {}
        self.config_order: list[Node] = []
        self.config_store = ExpansionStore(config_default)
        self.live_store = ExpansionStore(live_default)
        self.config_selected: Node | None = None
        self.config_seen = 0
        self.live_selected: Node | None = None
        self.live_identity: tuple[str, str, str] | None = None
        self.live_seen = 0
        self.live_pending = False
        self.live_gone = False
        self.devices_selected = ""
        self.devices_selected_gid = ""
        self.props: list[pm.Row] = []
        self.props_for: str | None = None
        self.props_error = ""
        self.live_updates_ok = True
        self.busy: set[str] = set()
        self.instance_error = ""
        self._auto_for: int = -1
        self._subscribed: tuple[Any, Any] | None = None
        self._seen_version = -1
        self._needs_refresh = False
        self._needs_props = False
        self._pending_reads: list[Callable[[], None]] = []
        self._walk_errors: set[str] = set()
        self.sink = EventSink(self.flags, self.wake)
        self.reaper = Reaper(lambda msg: wx.CallAfter(self.report_error, "Reader did not stop", msg))
        self.pool = ReaderPool(self.reaper, self._type_manager)
        self.views: list[Any] = []
        self.info: Any = None
        self.preview_history = clamp_history(settings.get_float("preview/history", 0.5))
        self.live_history = clamp_history(settings.get_float("live/history", 1.0))
        self.lines = snap_lines(settings.get_float("spectrum/lines", 1024))
        lo = settings.get_float("spectrum/levelMin", -100.0)
        hi = settings.get_float("spectrum/levelMax", 0.0)
        self.level_range = (lo, hi) if lo < hi else (-100.0, 0.0)
        self.collapsed_groups = set(settings.get_list("properties/collapsedGroups"))
        self.config_store.load(settings.get_list("tree/config/expanded"), settings.get_list("tree/config/collapsed"))
        self.live_store.load(settings.get_list("tree/live/expanded"), settings.get_list("tree/live/collapsed"))
        gid = settings.get_str("selection/globalId")
        name = settings.get_str("selection/name")
        if gid or name:
            self.identity.set(gid, name, "")
        self.settings.prune = self._prune
        self.ticker: wx.Timer | None = None
        self.retry_timer: wx.Timer | None = None
        self.countdown_timer: wx.Timer | None = None

    def create_instance(self) -> None:
        """The one instance, created before any view exists, with the instance-wide event subscribed once."""
        self.session.instance = create_instance()
        self.session.instance.context.on_core_event + daq.EventHandler(self.sink.instance_event)

    def start(self) -> None:
        self.ticker = wx.Timer()
        self.ticker.Bind(wx.EVT_TIMER, self._tick)
        self.retry_timer = wx.Timer()
        self.retry_timer.Bind(wx.EVT_TIMER, self._retry_due)
        self.countdown_timer = wx.Timer()
        self.countdown_timer.Bind(wx.EVT_TIMER, lambda e: self._update_views(light=True))
        self.worker.start()
        self.session.start()
        self.wake()

    def _type_manager(self) -> Any:
        return self.session.instance.context.type_manager

    def report_error(self, title: str, message: str) -> None:
        self.error_sink(title, message)

    def wake(self) -> None:
        """Thread-safe: schedule one turn on the interface thread."""
        if self._closing or self._wake_pending.is_set():
            return
        self._wake_pending.set()
        try:
            wx.CallAfter(self._turn)
        except (RuntimeError, AssertionError):
            self._wake_pending.clear()

    def _turn(self) -> None:
        self._wake_pending.clear()
        if self._closing:
            return
        for result in self.worker.take_results():
            self._needs_refresh = True
            if result.command.on_done is not None:
                result.command.on_done(result)
        refresh, props = self.flags.take()
        self._needs_refresh |= refresh
        self._needs_props |= props
        if self.session.version != self._seen_version:
            self._needs_refresh = True
        if self._needs_refresh or self._needs_props or self._pending_reads:
            if self.worker.instance_lock.acquire(blocking=False):
                try:
                    if self._needs_refresh:
                        self._refresh()
                    elif self._needs_props:
                        self._load_properties()
                    reads, self._pending_reads = self._pending_reads, []
                    for read in reads:
                        read()
                finally:
                    self.worker.instance_lock.release()
                self.session.flush_removals()
        self._update_views()
        self._schedule_timers()

    def ui_read(self, fn: Callable[[], None]) -> None:
        """Run a read of the object graph now if no command is executing, else after it completes."""
        if self.worker.instance_lock.acquire(blocking=False):
            try:
                fn()
            finally:
                self.worker.instance_lock.release()
        else:
            self._pending_reads.append(fn)

    def _refresh(self) -> None:
        self._needs_refresh = False
        self._needs_props = False
        self.session.derive_states()
        self._seen_version = self.session.version
        walker = Walker(self.nodes)
        roots = walker.build(self.session.connected_entries())
        fresh = [e for e in walker.errors if e not in self._walk_errors]
        self._walk_errors = set(walker.errors)
        for message in fresh:
            self.report_error("Reading a device failed", message)
        old_roots = self.roots
        self._install(roots)
        self._clear_identity_for_lost_device()
        self._resolve_selection()
        self._load_properties()
        self._reconcile()
        del old_roots
        self._refresh_info()

    def _install(self, roots: list[Node]) -> None:
        self.roots = roots
        self.nodes = index(roots)
        self.config_order = [n for r in roots for n in r.walk()]

    def _clear_identity_for_lost_device(self) -> None:
        """A device selected on the Devices tab that stops being connected clears the published selection."""
        if not self.devices_selected_gid:
            return
        entry = self.session.entries.get(self.devices_selected)
        if entry is None or not entry.has_device:
            if self.identity.gid == self.devices_selected_gid:
                self.identity.clear()
                self._persist_identity()
            self.devices_selected_gid = ""

    def live_children(self, node: Node) -> list[Node]:
        """The Live View projection: no folders, no ports, only active visible value signals."""
        out: list[Node] = []
        for c in node.children:
            if c.kind == FOLDER:
                out.extend(self.live_children(c))
            elif c.kind == SIGNAL:
                if c.active and c.visible:
                    out.append(c)
            elif c.kind in (CHANNEL, FUNCTION_BLOCK):
                if self._has_live_signal(c):
                    out.append(c)
            elif c.kind == DEVICE:
                out.append(c)
        return out

    def _has_live_signal(self, node: Node) -> bool:
        return any(n.kind == SIGNAL and n.active and n.visible for n in node.walk())

    def live_order(self) -> list[Node]:
        out: list[Node] = []

        def visit(n: Node) -> None:
            out.append(n)
            for c in self.live_children(n):
                visit(c)

        for r in self.roots:
            visit(r)
        return out

    def _first_live_signal(self, node: Node) -> Node | None:
        for c in self.live_children(node):
            if c.kind == SIGNAL:
                return c
            found = self._first_live_signal(c) if c.kind in (CHANNEL, FUNCTION_BLOCK) else None
            if found is not None:
                return found
        return None

    def _resolve_selection(self) -> None:
        self.config_selected, _ = match(self.identity, self.config_order)
        self.config_seen = self.identity.version
        live_nodes = self.live_order()
        if self.identity.version != self.live_seen or self.live_pending:
            self.live_seen = self.identity.version
            target, provisional = match(self.identity, live_nodes)
            if target is None:
                self.live_pending = not self.identity.empty
            else:
                pick = target if target.kind == SIGNAL else (
                    self._first_live_signal(target) if target.kind in (CHANNEL, FUNCTION_BLOCK) else None)
                if pick is not None:
                    self.live_identity = (pick.gid, pick.name, pick.conn)
                    self.live_gone = False
                self.live_pending = provisional
        if self.live_identity is None:
            self.live_selected = None
            return
        gid, name, conn = self.live_identity
        found, _ = match(Identity(gid, name, conn), [n for n in live_nodes if n.kind == SIGNAL])
        if found is not None:
            self.live_selected = found
            return
        still_there = any(n.kind == SIGNAL and ((gid and n.gid == gid) or (not gid and n.name == name))
                          for n in self.config_order)
        self.live_identity = None
        self.live_selected = None
        self.live_gone = not still_there

    def _persist_identity(self) -> None:
        self.settings.set("selection/globalId", self.identity.gid)
        self.settings.set("selection/name", self.identity.name)
        self.settings.save()

    def publish(self, node: Node | None, origin: str) -> None:
        """A tab's own selection: write the shared identity and apply it everywhere."""
        if node is None:
            self.identity.clear()
        else:
            self.identity.set(node.gid, node.name, node.conn)
        if origin == "live":
            self.live_seen = self.identity.version
            self.live_pending = False
        self._persist_identity()
        self._selection_changed()

    def select_live(self, node: Node) -> None:
        sig = node if node.kind == SIGNAL else self._first_live_signal(node) if node.kind in (CHANNEL, FUNCTION_BLOCK) else None
        if sig is None:
            return
        self.live_identity = (sig.gid, sig.name, sig.conn)
        self.live_selected = sig
        self.live_gone = False
        self.publish(sig, "live")

    def select_device_row(self, conn: str) -> None:
        self.devices_selected = conn
        entry = self.session.entries.get(conn)
        if entry is not None and entry.has_device:
            node = next((r for r in self.roots if r.conn == conn), None)
            if node is not None:
                self.devices_selected_gid = node.gid
                self.publish(node, "devices")
                return
        self._update_views(light=True)

    def _selection_changed(self) -> None:
        """Selection is not a refresh: it changes what is shown from the model already held."""
        self._resolve_selection()
        self.props = []
        self.props_for = None
        self._needs_props = True
        self._reconcile()
        self._maybe_auto_instance()
        self._update_views()
        self.wake()

    def _load_properties(self) -> None:
        self._needs_props = False
        node = self.config_selected
        if node is None or node.kind in (FOLDER, SIGNAL) or node.ref is None:
            self.props = []
            self.props_for = node.key if node else None
            self._subscribe(None)
            return
        if self.props_for != node.key:
            self._subscribe(node.ref)
        try:
            self.props = pm.snapshot(node.ref)
            self.props_error = ""
        except RuntimeError as exc:
            self.props_error = str(exc)
        self.props_for = node.key

    def _subscribe(self, component: Any) -> None:
        if self._subscribed is not None:
            comp, handler = self._subscribed
            self._subscribed = None
            try:
                comp.on_component_core_event - handler
            except RuntimeError as exc:
                if any(n.ref is comp for n in self.nodes.values()):
                    self.report_error("Unsubscribing from component events failed", str(exc))
        self.live_updates_ok = True
        if component is None:
            return
        handler = daq.EventHandler(self.sink.component_event)
        try:
            component.on_component_core_event + handler
            self._subscribed = (component, handler)
        except RuntimeError:
            self.live_updates_ok = False

    def preview_signals(self) -> tuple[list[tuple[Node, list[Node], int]], bool]:
        """Per panel: the panel's component, its first signals and the total; and whether it is a host."""
        node = self.config_selected
        if node is None or node.kind == FOLDER:
            return [], False
        if node.is_host:
            panels = []
            for inst in node.instances:
                sigs = inst.value_signals()
                panels.append((inst, sigs[:PREVIEW_LIMIT], len(sigs)))
            return panels, True
        sigs = [node] if node.kind == SIGNAL else node.value_signals()
        return [(node, sigs[:PREVIEW_LIMIT], len(sigs))], False

    def _reconcile(self) -> None:
        wanted: dict[tuple[str, str], Spec] = {}
        panels, _ = self.preview_signals()
        for _, sigs, _ in panels:
            for s in sigs:
                key = ("preview", s.gid or str(id(s.ref)))
                wanted[key] = Spec(s.ref, s.gid, s.name, s.desc, self.preview_history, None, s.conn)
        s = self.live_selected
        if s is not None:
            wanted[("live", s.gid or str(id(s.ref)))] = Spec(s.ref, s.gid, s.name, s.desc, self.live_history, self.lines, s.conn)
        self.pool.reconcile(wanted)
        states = {e.conn: e.state for e in self.session.entries.values()}
        for feed in self.pool.feeds.values():
            feed.reconnecting = states.get(feed.spec.device_conn) == RECONNECTING
        self._schedule_timers()

    def _tick(self, _evt: wx.TimerEvent) -> None:
        self.pool.drain()
        for v in self.views:
            v.draw_charts()
        if not self.pool.running() and self.ticker is not None:
            self.ticker.Stop()

    def _schedule_timers(self) -> None:
        if self.ticker is not None:
            if self.pool.running() and not self.ticker.IsRunning():
                self.ticker.Start(TICK_MS)
            elif not self.pool.running() and self.ticker.IsRunning():
                self.ticker.Stop()
        if self.retry_timer is not None:
            due = self.session.next_retry_due()
            self.retry_timer.Stop()
            if due is not None:
                self.retry_timer.StartOnce(max(1, int((due - time.monotonic()) * 1000)))
        if self.countdown_timer is not None:
            unreachable = any(e.state == UNREACHABLE for e in self.session.entries.values())
            if unreachable and not self.countdown_timer.IsRunning():
                self.countdown_timer.Start(1000)
            elif not unreachable and self.countdown_timer.IsRunning():
                self.countdown_timer.Stop()

    def _retry_due(self, _evt: wx.TimerEvent) -> None:
        self.session.run_due_retries()
        self.wake()

    def _update_views(self, light: bool = False) -> None:
        for v in self.views:
            v.update(light)

    def _prune(self, key: str, items: list[str]) -> list[str]:
        keep = set(self.session.persisted) | {e.conn for e in self.session.entries.values() if e.has_device}
        return [k for k in items if k.split(SEP, 1)[0] in keep]

    def save_tree_state(self) -> None:
        for name, store in (("config", self.config_store), ("live", self.live_store)):
            expanded, collapsed = store.lists()
            self.settings.set_list(f"tree/{name}/expanded", expanded)
            self.settings.set_list(f"tree/{name}/collapsed", collapsed)
        self.settings.save()

    def owning_device(self, node: Node | None) -> Node | None:
        while node is not None and node.kind != DEVICE:
            node = node.parent
        return node

    def _submit(self, busy_key: str, title: str, fn: Callable[[], Any],
                done: Callable[[Result], None] | None = None, error_title: str | None = None) -> None:
        self.busy.add(busy_key)

        def finish(result: Result) -> None:
            self.busy.discard(busy_key)
            if done is not None:
                done(result)
            elif not result.ok:
                self.report_error(error_title or f"{title} failed", result.error)

        self.worker.submit(Command(title, fn, finish))
        self._update_views(light=True)

    def is_busy(self, key: str) -> bool:
        return key in self.busy

    def set_mode(self, device: Node, mode: str) -> None:
        ref = device.ref
        self._submit(f"mode:{device.key}", "Change operation mode",
                     lambda: setattr(ref, "operation_mode", daq.OperationModeType.__members__[mode]))

    def toggle_lock(self, device: Node) -> None:
        ref = device.ref
        locked = device.locked
        self._submit(f"lock:{device.key}", "Unlock device" if locked else "Lock device",
                     (lambda: ref.unlock()) if locked else (lambda: ref.lock()))

    def toggle_active(self, node: Node) -> None:
        ref = node.ref
        value = not node.active
        self._submit(f"active:{node.key}", "Change active state", lambda: setattr(ref, "active", value))

    def add_function_block(self, target: Node, type_id: str, type_name: str) -> None:
        ref = target.ref
        self._submit("addfb", f"Add function block {type_name}", lambda: ref.add_function_block(type_id))

    def remove_function_block(self, node: Node) -> None:
        owner = node.owner
        ref = node.ref
        if owner is None:
            return
        owner_ref = owner.ref
        parent = owner

        def done(result: Result) -> None:
            if result.ok:
                if parent is not None:
                    self.publish(parent, "config")
            else:
                self.report_error(f"Remove function block failed: {node.name}", result.error)

        self._submit("removefb", f"Remove {node.name}", lambda: owner_ref.remove_function_block(ref), done)

    def save_configuration(self, device: Node, path: str, busy: Any) -> None:
        ref = device.ref

        def run() -> None:
            text = ref.save_configuration()
            Path(path).write_text(text, encoding="utf-8")

        def done(result: Result) -> None:
            busy.finish()
            if not result.ok:
                self.report_error("Save configuration failed", f"{path}\n{result.error}")

        self._submit("config-file", "Save configuration", run, done)

    def load_configuration(self, device: Node, path: str, busy: Any) -> None:
        ref = device.ref

        def run() -> None:
            text = Path(path).read_text(encoding="utf-8")
            ref.load_configuration(text)

        def done(result: Result) -> None:
            busy.finish()
            if not result.ok:
                self.report_error("Load configuration failed", f"{path}\n{result.error}")

        self._submit("config-file", "Load configuration", run, done)

    def write_property(self, row: pm.Row, value: Any, done: Callable[[Result], None]) -> None:
        owner = row.owner
        name = row.name
        key = f"prop:{self.props_for}:{row.path}"
        if row.parent is not None and row.parent.kind == "struct":
            parent = row.parent
            obj = pm.struct_with(parent, row.name, value, self._type_manager())
            owner, name = parent.owner, parent.name
            payload = obj
        else:
            payload = pm.sdk_value(row, value, self._type_manager()) if row.kind in ("ratio", "complex", "enum", "int", "float") else value

        def run() -> None:
            owner.set_property_value(name, payload)

        def finish(result: Result) -> None:
            self.busy.discard(key)
            done(result)

        self.busy.add(key)
        self.worker.submit(Command(f"Write {row.path}", run, finish))

    def invoke(self, row: pm.Row, args: list[Any], done: Callable[[Result], None]) -> None:
        owner = row.owner
        name = row.name
        spec = row.callable
        key = f"call:{self.props_for}:{row.path}"
        returns = bool(spec and spec.returns)

        def run() -> Any:
            raw = owner.get_property_value(name)
            fn = sdk.cast(daq.IFunction, raw) if returns else sdk.cast(daq.IProcedure, raw)
            if fn is None:
                fn = sdk.cast(daq.IFunction, raw) or sdk.cast(daq.IProcedure, raw)
            if fn is None:
                raise RuntimeError(f"The value of {name} is not callable.")
            if not args:
                out = fn()
            elif len(args) == 1:
                out = fn(args[0])
            else:
                out = fn(*args)
            return sdk.to_plain(out)

        def finish(result: Result) -> None:
            self.busy.discard(key)
            done(result)

        self.busy.add(key)
        self.worker.submit(Command(f"Call {row.path}", run, finish))
        self._update_views(light=True)

    def connect_port(self, port: Node, signal: Node | None) -> None:
        ip = port.ref
        sig = signal.ref if signal is not None else None
        self._submit(f"port:{port.key}", "Connect input port",
                     (lambda: ip.connect(sig)) if sig is not None else (lambda: ip.disconnect()),
                     error_title=f"Connect input port failed: {port.name}")

    def add_instance(self, host: Node, type_id: str, type_name: str) -> None:
        ref = host.ref
        self._submit(f"addinst:{host.key}", f"Add instance {type_name}", lambda: ref.add_function_block(type_id),
                     error_title=f"Add instance failed: {host.name}")

    def remove_instance(self, inst: Node) -> None:
        host = inst.owner
        if host is None:
            return
        href = host.ref
        ref = inst.ref
        self._submit(f"rminst:{inst.key}", f"Remove {inst.name}", lambda: href.remove_function_block(ref),
                     error_title=f"Remove instance failed: {inst.name}")

    def _maybe_auto_instance(self) -> None:
        node = self.config_selected
        self.instance_error = "" if self._auto_for != self.identity.version else self.instance_error
        if node is None or not node.is_host or node.instances or not node.types:
            return
        if self._auto_for == self.identity.version:
            return
        device = self.owning_device(node)
        if device is None or device.view_only or device.locked:
            return
        self._auto_for = self.identity.version
        type_id = node.types[0].id
        host = node.ref
        first_signal = next((s.ref for s in device.value_signals()), None)

        def run() -> None:
            fb = sdk.cast(daq.IFunctionBlock, host.add_function_block(type_id))
            ports = sdk.items(fb.input_ports, daq.IInputPort) if fb is not None else []
            if ports and first_signal is not None:
                ports[0].connect(first_signal)

        def done(result: Result) -> None:
            if not result.ok:
                self.instance_error = f"Could not create an instance: {result.error}"

        self._submit(f"addinst:{node.key}", "Create instance", run, done)

    def set_preview_history(self, v: float) -> float:
        self.preview_history = clamp_history(v)
        self.settings.set("preview/history", plain_number(self.preview_history))
        self.settings.save()
        self._reconcile()
        return self.preview_history

    def set_live_history(self, v: float) -> float:
        self.live_history = clamp_history(v)
        self.settings.set("live/history", plain_number(self.live_history))
        self.settings.save()
        self._reconcile()
        return self.live_history

    def set_lines(self, v: float) -> int:
        self.lines = snap_lines(v)
        self.settings.set("spectrum/lines", self.lines)
        self.settings.save()
        self._reconcile()
        return self.lines

    def set_level_range(self, lo: float, hi: float) -> None:
        self.level_range = (lo, hi)
        self.settings.set("spectrum/levelMin", plain_number(lo))
        self.settings.set("spectrum/levelMax", plain_number(hi))
        self.settings.save()

    def set_group_collapsed(self, path_key: str, collapsed: bool) -> None:
        if collapsed:
            self.collapsed_groups.add(path_key)
        else:
            self.collapsed_groups.discard(path_key)
        self.settings.set_list("properties/collapsedGroups", sorted(self.collapsed_groups))
        self.settings.save()

    def all_signals(self) -> list[Node]:
        return all_value_signals(self.roots)

    def read_info(self, node: Node) -> list | None:
        """The Info tables for a component now, or None when a command is executing and they follow later."""
        holder: dict[str, Any] = {}

        def read() -> None:
            holder["tabs"] = info_tabs(node, self.session)

        self.ui_read(read)
        return holder.get("tabs")

    def track_info(self, dialog: Any, node: Node | None) -> None:
        """Register the open Info dialog so every refresh re-reads it and closes it when its subject goes."""
        self.info = (dialog, node) if node is not None else None
        if node is not None:
            self._pending_reads.append(self._refresh_info)

    def _refresh_info(self) -> None:
        if self.info is None:
            return
        dlg, node = self.info
        current = self.nodes.get(node.key)
        if current is None or (node.gid and current.gid != node.gid):
            self.info = None
            dlg.close()
            return
        self.info = (dlg, current)
        try:
            dlg.update_tabs(info_tabs(current, self.session))
        except RuntimeError as exc:
            self.report_error("Info refresh failed", str(exc))

    def shutdown(self) -> bool:
        """Stop readers, stop the worker, release models, release the instance; False if the worker hung."""
        self._closing = True
        for t in (self.ticker, self.retry_timer, self.countdown_timer):
            if t is not None:
                t.Stop()
        self.save_tree_state()
        self.pool.stop_all()
        self.reaper.stop(2.5)
        clean = self.worker.stop(5.0)
        self._subscribed = None
        self.roots = []
        self.nodes = {}
        self.config_order = []
        self.config_selected = None
        self.live_selected = None
        self.props = []
        for e in self.session.entries.values():
            e.device = None
        if clean:
            self.session.instance = None
        return clean
