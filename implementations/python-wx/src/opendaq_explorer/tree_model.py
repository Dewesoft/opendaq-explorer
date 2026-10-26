"""The node model both trees draw from, its walker, path keys, expansion and the selection identity."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Callable, Iterator

import opendaq as daq

from . import sdk
from .session import CONNECTED, RECONNECTING, Entry

SEP = "\x1f"
ORD = "\x1e"

DEVICE = "device"
FOLDER = "folder"
CHANNEL = "channel"
FUNCTION_BLOCK = "functionBlock"
INPUT_PORT = "inputPort"
SIGNAL = "signal"


@dataclass(eq=False)
class Node:
    kind: str
    name: str
    gid: str
    conn: str
    ref: Any
    key: str = ""
    children: list["Node"] = field(default_factory=list)
    parent: "Node | None" = None
    owner: "Node | None" = None
    device: "Node | None" = None
    dot: str = "DotGrey"
    dot_tip: str = ""
    active: bool = True
    visible: bool = True
    statuses: list[tuple[str, str, str]] = field(default_factory=list)
    state: str = CONNECTED
    view_only: bool = False
    locked: bool = False
    modes: list[str] = field(default_factory=list)
    mode: str = ""
    is_channel: bool = False
    types: list[sdk.TypeInfo] = field(default_factory=list)
    instances: list["Node"] = field(default_factory=list)
    requires_signal: bool = False
    connected_gid: str = ""
    connected_name: str = ""
    desc: sdk.DescInfo | None = None
    descriptor_ref: Any = None

    @property
    def identity_key(self) -> str:
        return self.gid or self.name

    @property
    def is_host(self) -> bool:
        """Only a function block that is not a channel can host instances."""
        return self.kind == FUNCTION_BLOCK and not self.is_channel and (bool(self.types) or bool(self.instances))

    @property
    def dimmed(self) -> bool:
        return self.device is not None and self.device.state != CONNECTED

    def walk(self) -> Iterator["Node"]:
        yield self
        for c in self.children:
            yield from c.walk()

    def value_signals(self) -> list["Node"]:
        """Output signals collected recursively in tree order, without duplicates."""
        out: list[Node] = []
        seen: set[int] = set()
        for n in self.walk():
            if n.kind == SIGNAL and id(n.ref) not in seen:
                seen.add(id(n.ref))
                out.append(n)
        return out


def segment(kind: str, name: str) -> str:
    return f"{kind}:{name}"


def assign_keys(parent_key: str, children: list[Node]) -> None:
    counts: dict[str, int] = {}
    for c in children:
        seg = segment(c.kind, c.name)
        n = counts.get(seg, 0) + 1
        counts[seg] = n
        if n > 1:
            seg = f"{seg}{ORD}{n}"
        c.key = f"{parent_key}{SEP}{seg}"


def _dot(node: Node) -> None:
    errors = [s for s in node.statuses if s[1] == "Error"]
    warnings = [s for s in node.statuses if s[1] == "Warning"]
    pick = errors[0] if errors else (warnings[0] if warnings else None)
    if pick is not None:
        node.dot = "DotRed" if errors else "DotOrange"
        node.dot_tip = f"{pick[0]}: {pick[1]}" + (f" — {pick[2]}" if pick[2] else "")
    elif node.active:
        node.dot, node.dot_tip = "DotGreen", "Active"
    else:
        node.dot, node.dot_tip = "DotGrey", "Inactive"


class Walker:
    """Builds the full node model from the object graph, guarding every read."""

    def __init__(self, previous: dict[str, Node]) -> None:
        self.previous = previous
        self.errors: list[str] = []
        self._fallbacks: list[tuple[Node, Callable[[Node], None]]] = []
        self._state = CONNECTED

    def build(self, entries: list[Entry]) -> list[Node]:
        """Walk every connected device; a device whose graph cannot be read keeps its previous subtree."""
        roots = []
        for entry in entries:
            self._state = entry.state
            try:
                dev = sdk.cast(daq.IDevice, entry.device)
                if dev is None:
                    continue
                node = self._device(dev, entry.conn, None, entry.state, entry.view_only, entry.name)
            except RuntimeError as exc:
                previous = self.previous.get(entry.conn)
                if entry.state != RECONNECTING:
                    self.errors.append(f"{entry.conn}: {exc}")
                if previous is not None:
                    previous.state = entry.state
                    for n in previous.walk():
                        if n.kind == DEVICE:
                            n.state = entry.state
                    roots.append(previous)
                continue
            node.key = entry.conn
            self._keys(node)
            roots.append(node)
        for node, fallback in self._fallbacks:
            prev = self.previous.get(node.key)
            if prev is not None:
                fallback(prev)
        return roots

    def _keys(self, node: Node) -> None:
        assign_keys(node.key, node.children)
        for c in node.children:
            self._keys(c)
        if node.instances:
            assign_keys(node.key + SEP + "instances", node.instances)
            for inst in node.instances:
                self._keys(inst)

    def _guard(self, node: Node, what: str, fn: Callable[[], None], fallback: Callable[[Node], None]) -> None:
        try:
            fn()
        except RuntimeError as exc:
            self._fallbacks.append((node, fallback))
            if self._state == RECONNECTING:
                return
            node.dot = "DotRed"
            node.dot_tip = f"Could not read {what}: {exc}"

    def _common(self, node: Node, comp: Any) -> None:
        def read() -> None:
            node.active = bool(comp.active)
            node.visible = bool(comp.visible)
            node.statuses = sdk.statuses(comp)
            _dot(node)

        def keep(prev: Node) -> None:
            node.active, node.visible, node.statuses = prev.active, prev.visible, prev.statuses

        self._guard(node, "status", read, keep)

    def _device(self, dev: Any, conn: str, parent: Node | None, state: str, view_only: bool, name: str | None = None) -> Node:
        node = Node(DEVICE, name or dev.name, dev.global_id, conn, dev, parent=parent, state=state, view_only=view_only)
        node.device = node
        node.owner = node
        self._common(node, dev)

        def read_device() -> None:
            node.locked = bool(dev.locked)
            node.modes = [daq.OperationModeType(int(m)).name for m in (dev.available_operation_modes or [])]
            node.mode = dev.operation_mode.name if node.modes else ""
            node.types = sdk.fb_types(dev)

        def keep(prev: Node) -> None:
            node.locked, node.modes, node.mode, node.types = prev.locked, prev.modes, prev.mode, prev.types

        self._guard(node, "device state", read_device, keep)
        if parent is not None:
            node.key = parent.key + SEP + segment(DEVICE, node.name)
        channels = sdk.items(dev.channels, daq.IChannel)
        if channels:
            folder = self._folder("Channels", node)
            folder.children = [self._fb(ch, folder, node, channel=True) for ch in channels]
            node.children.append(folder)
        fbs = sdk.items(dev.function_blocks, daq.IFunctionBlock)
        if fbs:
            folder = self._folder("Function blocks", node)
            folder.children = [self._fb(fb, folder, node) for fb in fbs]
            node.children.append(folder)
        for sub in sdk.items(dev.devices, daq.IDevice):
            child = self._device(sub, conn, node, state, view_only)
            child.device = child
            child.state = state
            child.view_only = view_only
            node.children.append(child)
        if not channels:
            sigs = self._signals(dev, None, node)
            if sigs:
                folder = self._folder("Signals", node)
                for s in sigs:
                    s.parent = folder
                folder.children = sigs
                node.children.append(folder)
        return node

    def _folder(self, label: str, device: Node) -> Node:
        """The application's own grouping node; its identity is derived from the device's global id."""
        n = Node(FOLDER, label, f"{device.gid}#{label}", device.conn, None, parent=device, owner=device, device=device)
        n.dot = ""
        return n

    def _fb(self, fb: Any, parent: Node, device: Node, channel: bool = False, owner: Node | None = None) -> Node:
        node = Node(CHANNEL if channel else FUNCTION_BLOCK, fb.name, fb.global_id, device.conn, fb,
                    parent=parent, device=device, is_channel=channel)
        node.owner = owner or (parent.owner if parent.kind == FOLDER else parent)
        self._common(node, fb)

        def read_types() -> None:
            node.types = [] if channel else sdk.fb_types(fb)

        self._guard(node, "function block types", read_types, lambda prev: setattr(node, "types", prev.types))
        if channel:
            for hosted in sdk.items(fb.function_blocks, daq.IFunctionBlock):
                node.children.append(self._fb(hosted, node, device, owner=node))
            node.children.extend(self._ports(fb, node))
            node.children.extend(self._signals(fb, node, device))
            return node
        node.children.extend(self._ports(fb, node))
        node.children.extend(self._signals(fb, node, device))
        for inst in sdk.items(fb.function_blocks, daq.IFunctionBlock):
            inst_node = self._fb(inst, node, device, owner=node)
            node.instances.append(inst_node)
            for s in inst_node.value_signals():
                lifted = self._signal_node(s.ref, node, device)
                if lifted is not None:
                    node.children.append(lifted)
        return node

    def _ports(self, fb: Any, parent: Node) -> list[Node]:
        out = []
        for ip in sdk.items(fb.input_ports, daq.IInputPort):
            n = Node(INPUT_PORT, ip.name, ip.global_id, parent.conn, ip, parent=parent, owner=parent, device=parent.device)
            self._common(n, ip)

            def read_port(n: Node = n, ip: Any = ip) -> None:
                n.requires_signal = bool(ip.requires_signal)
                sig = sdk.cast(daq.ISignal, ip.signal)
                n.connected_gid = sig.global_id if sig is not None else ""
                n.connected_name = sig.name if sig is not None else ""

            def keep(prev: Node, n: Node = n) -> None:
                n.requires_signal, n.connected_gid, n.connected_name = prev.requires_signal, prev.connected_gid, prev.connected_name

            self._guard(n, "input port", read_port, keep)
            out.append(n)
        return out

    def _signals(self, comp: Any, parent: Node | None, device: Node) -> list[Node]:
        out = []
        for s in sdk.items(comp.signals, daq.ISignal):
            n = self._signal_node(s, parent or device, device)
            if n is not None:
                out.append(n)
        return out

    def _signal_node(self, sig: Any, parent: Node, device: Node) -> Node | None:
        try:
            desc_ref = sig.descriptor
            if sdk.is_domain_descriptor(desc_ref):
                return None
        except RuntimeError:
            desc_ref = None
        n = Node(SIGNAL, sig.name, sig.global_id, device.conn, sig, parent=parent,
                 owner=parent if parent.kind != FOLDER else device, device=device)
        self._common(n, sig)

        def read_desc() -> None:
            n.desc = sdk.describe(sig)
            n.descriptor_ref = desc_ref

        self._guard(n, "descriptor", read_desc, lambda prev: setattr(n, "desc", prev.desc))
        return n


def index(roots: list[Node]) -> dict[str, Node]:
    out: dict[str, Node] = {}
    for r in roots:
        for n in r.walk():
            out[n.key] = n
            for inst in n.instances:
                for m in inst.walk():
                    out[m.key] = m
    return out


def all_value_signals(roots: list[Node]) -> list[Node]:
    out: list[Node] = []
    seen: set[str] = set()
    for r in roots:
        for n in r.walk():
            if n.kind == SIGNAL:
                k = n.gid or str(id(n.ref))
                if k not in seen:
                    seen.add(k)
                    out.append(n)
    return out


def owner_label(sig: Node) -> str:
    owner = sig.owner
    while owner is not None and owner.kind == FOLDER:
        owner = owner.parent
    return owner.name if owner is not None else ""


def signal_labels(signals: list[Node]) -> list[str]:
    """'<owner> / <signal>' labels, prefixed with the device name where they would repeat."""
    base = [f"{owner_label(s)} / {s.name}" for s in signals]
    counts: dict[str, int] = {}
    for b in base:
        counts[b] = counts.get(b, 0) + 1
    out = []
    for s, b in zip(signals, base):
        if counts[b] > 1 and s.device is not None:
            b = f"{s.device.name} / {b}"
        out.append(b)
    counts2: dict[str, int] = {}
    final = []
    for b in out:
        n = counts2.get(b, 0) + 1
        counts2[b] = n
        final.append(b if n == 1 else f"{b} ({n})")
    return final


@dataclass
class Identity:
    gid: str = ""
    name: str = ""
    conn: str = ""
    version: int = 0

    @property
    def empty(self) -> bool:
        return not self.gid and not self.name

    def set(self, gid: str, name: str, conn: str) -> None:
        self.gid, self.name, self.conn = gid, name, conn
        self.version += 1

    def clear(self) -> None:
        if not self.empty:
            self.set("", "", "")


def match(identity: Identity, nodes: list[Node]) -> tuple[Node | None, bool]:
    """The node an identity names, and whether the match is the provisional name fallback."""
    if identity.empty:
        return None, False
    if identity.gid:
        for n in nodes:
            if n.gid and n.gid == identity.gid:
                return n, False
    if identity.name:
        for n in nodes:
            if n.name == identity.name and n.kind != FOLDER and (not identity.conn or n.conn == identity.conn):
                return n, True
    return None, False


class ExpansionStore:
    def __init__(self, default: Callable[[Node], bool]) -> None:
        self.state: dict[str, bool] = {}
        self.default = default

    def expanded(self, node: Node) -> bool:
        v = self.state.get(node.key)
        return self.default(node) if v is None else v

    def set(self, node: Node, expanded: bool) -> None:
        self.state[node.key] = expanded

    def load(self, expanded: list[str], collapsed: list[str]) -> None:
        for k in expanded:
            self.state[k] = True
        for k in collapsed:
            self.state[k] = False

    def lists(self) -> tuple[list[str], list[str]]:
        return ([k for k, v in self.state.items() if v], [k for k, v in self.state.items() if not v])

    def prune(self, keep_roots: set[str]) -> None:
        for k in list(self.state):
            if k.split(SEP, 1)[0] not in keep_roots:
                del self.state[k]
