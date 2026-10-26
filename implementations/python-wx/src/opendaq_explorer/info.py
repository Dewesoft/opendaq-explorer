"""Reads the Info dialog's tables for a component. Runs only inside a guarded read."""

from __future__ import annotations

from typing import Any

import opendaq as daq

from . import sdk
from .session import Session
from .tree_model import DEVICE, SIGNAL, Node
from .ui.dialogs import TableRow

SEVERITY = {"Ok": "OkText", "Warning": "WarnText", "Error": "ErrText"}


def _bool(v: Any) -> str:
    return "true" if bool(v) else "false"


def info_tabs(node: Node, session: Session) -> list[tuple[str, list[TableRow]]]:
    comp = sdk.cast(daq.IComponent, node.ref)
    if comp is None:
        return []
    tabs: list[tuple[str, list[TableRow]]] = []
    tags = sdk.cast(daq.ITags, comp.tags)
    tabs.append(("Attributes", [
        TableRow("Name", comp.name),
        TableRow("Local id", comp.local_id),
        TableRow("Global id", comp.global_id),
        TableRow("Active", _bool(comp.active)),
        TableRow("Visible", _bool(comp.visible)),
        TableRow("Description", comp.description or ""),
        TableRow("Tags", ", ".join(str(t) for t in (tags.list if tags is not None else []))),
    ]))
    stats = sdk.statuses(comp)
    if stats:
        rows = []
        for name, value, message in stats:
            rows.append(TableRow(name, value + (f" — {message}" if message else ""), SEVERITY.get(value, "Text")))
        tabs.append(("Statuses", rows))
    if node.kind == DEVICE:
        dev = sdk.cast(daq.IDevice, comp)
        info = sdk.cast(daq.IDeviceInfo, dev.info) if dev is not None else None
        if info is not None:
            rows = []
            for p in info.all_properties or []:
                if p.value_type.name in ("ctObject", "ctList", "ctDict") and p.name in (
                        "serverCapabilities", "configurationConnectionInfo", "activeClientConnections"):
                    continue
                try:
                    rows.append(TableRow(p.name, sdk.fmt_scalar(info.get_property_value(p.name))))
                except RuntimeError as exc:
                    rows.append(TableRow(p.name, str(exc), "ErrText"))
            if rows:
                tabs.append(("Device info", rows))
            conn_rows = []
            for cap in sdk.capabilities(info):
                conn_rows.append(TableRow(f"Capability {cap.protocol_name}", f"{cap.protocol_type}  {cap.connection_string}"))
                for k, v in cap.rows:
                    conn_rows.append(TableRow(f"  {k}", v))
            for name, value, message in sdk.connection_statuses(dev):
                conn_rows.append(TableRow(name, value + (f" — {message}" if message else "")))
            if conn_rows:
                tabs.append(("Connections", conn_rows))
            dom = sdk.cast(daq.IDeviceDomain, dev.domain)
            if dom is not None:
                r = sdk.ratio(dom.tick_resolution)
                rows = [TableRow("Origin", dom.origin or ""),
                        TableRow("Tick resolution", f"{r[0]}/{r[1]}" if r else ""),
                        TableRow("Unit", sdk.unit_symbol(dom.unit))]
                if any(row.value for row in rows):
                    tabs.append(("Domain", rows))
    if node.kind == SIGNAL:
        sig = sdk.cast(daq.ISignal, comp)
        rows = [TableRow(k, v) for k, v in sdk.descriptor_rows(sig.descriptor)] if sig is not None else []
        domain = sdk.cast(daq.ISignal, sig.domain_signal) if sig is not None else None
        if domain is not None:
            rows.append(TableRow("Domain signal", domain.name))
            rows += [TableRow(f"Domain {k}", v) for k, v in sdk.descriptor_rows(domain.descriptor)]
        if rows:
            tabs.append(("Descriptor", rows))
    return tabs
