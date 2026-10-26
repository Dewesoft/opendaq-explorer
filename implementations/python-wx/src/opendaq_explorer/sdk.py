"""Guarded access to the openDAQ binding and conversion of its values to plain data.

Every element taken from an SDK collection and every object taken from a
property value goes through `cast` before an interface is used; an element
that does not provide the interface is treated as absent.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any

import opendaq as daq

from . import fmt

NUMERIC_SAMPLE_TYPES = {
    "Float32", "Float64", "Int8", "UInt8", "Int16", "UInt16", "Int32", "UInt32", "Int64", "UInt64",
}


def cast(iface: Any, obj: Any) -> Any:
    if obj is None or not isinstance(obj, daq.IBaseObject):
        return None
    if isinstance(obj, iface):
        return obj
    if iface.can_cast_from(obj):
        return iface.cast_from(obj)
    return None


def items(collection: Any, iface: Any) -> list:
    """The elements of an SDK list that provide `iface`."""
    if collection is None:
        return []
    out = []
    for element in collection:
        c = cast(iface, element)
        if c is not None:
            out.append(c)
    return out


def enum_name(value: Any) -> str:
    if isinstance(value, str):
        return value
    e = cast(daq.IEnumeration, value)
    if e is not None:
        return str(e.name)
    return str(value)


def statuses(component: Any) -> list[tuple[str, str, str]]:
    """Every status of a component as (name, value name, message)."""
    container = component.status_container
    out = []
    raw = container.statuses
    if raw is None:
        return out
    for name, value in raw.items():
        try:
            message = container.get_status_message(name)
        except RuntimeError as exc:
            message = f"(message unavailable: {exc})"
        out.append((str(name), enum_name(value), message or ""))
    return out


def connection_statuses(device: Any) -> list[tuple[str, str, str]]:
    container = device.connection_status_container
    out = []
    raw = container.statuses
    if raw is None:
        return out
    for name, value in raw.items():
        try:
            message = container.get_status_message(name)
        except RuntimeError as exc:
            message = f"(message unavailable: {exc})"
        out.append((str(name), enum_name(value), message or ""))
    return out


def number(value: Any) -> float | None:
    """A Python number from an INumber, a Python scalar or None."""
    if value is None:
        return None
    if isinstance(value, bool):
        return float(value)
    if isinstance(value, (int, float)):
        return float(value)
    n = cast(daq.INumber, value)
    if n is not None:
        return float(n.float_value)
    try:
        return float(value)
    except (TypeError, ValueError):
        return None


def unit_symbol(unit: Any) -> str:
    u = cast(daq.IUnit, unit)
    if u is None:
        return ""
    return u.symbol or ""


def ratio(value: Any) -> tuple[int, int] | None:
    r = cast(daq.IRatio, value)
    if r is None:
        return None
    return int(r.numerator), int(r.denominator)


def struct_fields(value: Any) -> list[tuple[str, Any]] | None:
    s = cast(daq.IStruct, value)
    if s is None:
        return None
    return list(zip([str(n) for n in s.field_names], list(s.field_values)))


def to_plain(value: Any) -> Any:
    """Convert an SDK value into plain Python: scalars, lists, (name, value) lists and text."""
    if value is None or isinstance(value, (bool, int, float, str)):
        return value
    if isinstance(value, (list, tuple)):
        return [to_plain(v) for v in value]
    if isinstance(value, dict):
        return [(str(k), to_plain(v)) for k, v in value.items()]
    if not isinstance(value, daq.IBaseObject):
        return str(value)
    fields = struct_fields(value)
    if fields is not None:
        return [(n, to_plain(v)) for n, v in fields]
    lst = cast(daq.IList, value)
    if lst is not None:
        return [to_plain(v) for v in lst]
    dct = cast(daq.IDict, value)
    if dct is not None:
        return [(fmt_scalar(k), to_plain(v)) for k, v in dct.items()]
    r = ratio(value)
    if r is not None:
        return f"{r[0]}/{r[1]}"
    c = cast(daq.IComplexNumber, value)
    if c is not None:
        return complex_text(float(c.real), float(c.imaginary))
    rng = cast(daq.IRange, value)
    if rng is not None:
        return range_text(number(rng.low_value), number(rng.high_value))
    e = cast(daq.IEnumeration, value)
    if e is not None:
        return str(e.name)
    po = cast(daq.IPropertyObject, value)
    if po is not None:
        out = []
        for p in po.visible_properties:
            try:
                out.append((p.name, to_plain(po.get_property_value(p.name))))
            except RuntimeError as exc:
                out.append((p.name, f"<{exc}>"))
        return out
    return str(value)


def complex_text(re: float, im: float) -> str:
    sign = "+" if im >= 0 else "-"
    return f"{fmt.sig(re)} {sign} {fmt.sig(abs(im))} i"


def range_text(lo: float | None, hi: float | None) -> str:
    return f"{fmt.sig(lo or 0.0)} … {fmt.sig(hi or 0.0)}"


def fmt_scalar(value: Any) -> str:
    """One-line text for any value, used by metadata menus, info tables and labels."""
    if value is None:
        return ""
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, float):
        return fmt.sig(value)
    if isinstance(value, (int, str)):
        return str(value)
    plain = to_plain(value)
    return plain_text(plain)


def plain_text(plain: Any) -> str:
    if plain is None:
        return ""
    if isinstance(plain, bool):
        return "true" if plain else "false"
    if isinstance(plain, float):
        return fmt.sig(plain)
    if isinstance(plain, list):
        if plain and all(isinstance(x, tuple) and len(x) == 2 for x in plain):
            return "{" + ", ".join(f"{k}: {plain_text(v)}" for k, v in plain) + "}"
        return "[" + ", ".join(plain_text(x) for x in plain) + "]"
    return str(plain)


@dataclass
class DimensionInfo:
    name: str
    unit: str
    labels: list[float]


@dataclass
class DescInfo:
    """What the streaming layer and charts need from a signal's descriptor, as plain data."""

    sample_type: str
    dimensions: int
    has_domain: bool
    unit: str
    value_range: tuple[float, float] | None
    dimension: DimensionInfo | None = None
    tick: tuple[int, int] | None = None
    origin: float = 0.0
    domain_unit: str = ""

    @property
    def signature(self) -> tuple[str, int, bool]:
        return (self.sample_type, self.dimensions, self.has_domain)

    @property
    def time_series(self) -> bool:
        return self.has_domain and self.dimensions == 0 and self.sample_type in NUMERIC_SAMPLE_TYPES

    @property
    def array(self) -> bool:
        return self.dimensions == 1 and self.sample_type in NUMERIC_SAMPLE_TYPES

    @property
    def full_scale(self) -> float | None:
        if self.value_range is None:
            return None
        fs = max(abs(self.value_range[0]), abs(self.value_range[1]))
        return fs if fs > 0 else None


def is_domain_descriptor(desc: Any) -> bool:
    d = cast(daq.IDataDescriptor, desc)
    return d is not None and d.tick_resolution is not None


def describe(signal: Any) -> DescInfo | None:
    """Plain summary of a signal's descriptor and its domain signal's, or None without a descriptor."""
    desc = cast(daq.IDataDescriptor, signal.descriptor)
    if desc is None:
        return None
    dims = items(desc.dimensions, daq.IDimension)
    vr = cast(daq.IRange, desc.value_range)
    value_range = None
    if vr is not None:
        lo, hi = number(vr.low_value), number(vr.high_value)
        if lo is not None and hi is not None:
            value_range = (lo, hi)
    dim_info = None
    if len(dims) == 1:
        d = dims[0]
        labels = []
        for x in d.labels or []:
            n = number(x)
            labels.append(n if n is not None else float(len(labels)))
        dim_info = DimensionInfo(d.name or "", unit_symbol(d.unit), labels)
    domain = cast(daq.ISignal, signal.domain_signal)
    tick = None
    origin = 0.0
    domain_unit = ""
    if domain is not None:
        dd = cast(daq.IDataDescriptor, domain.descriptor)
        if dd is not None:
            tick = ratio(dd.tick_resolution)
            origin = fmt.parse_iso8601(dd.origin or "")
            domain_unit = unit_symbol(dd.unit)
    return DescInfo(
        sample_type=desc.sample_type.name,
        dimensions=len(dims),
        has_domain=domain is not None,
        unit=unit_symbol(desc.unit),
        value_range=value_range,
        dimension=dim_info,
        tick=tick,
        origin=origin,
        domain_unit=domain_unit,
    )


def descriptor_rows(desc: Any) -> list[tuple[str, str]]:
    """Key/value rows of a data descriptor for the Info dialog."""
    d = cast(daq.IDataDescriptor, desc)
    if d is None:
        return []
    rows: list[tuple[str, str]] = [
        ("Name", d.name or ""),
        ("Sample type", d.sample_type.name),
        ("Unit", unit_symbol(d.unit)),
    ]
    vr = cast(daq.IRange, d.value_range)
    if vr is not None:
        rows.append(("Value range", range_text(number(vr.low_value), number(vr.high_value))))
    rule = cast(daq.IDataRule, d.rule)
    if rule is not None:
        rows.append(("Rule", rule.type.name))
        params = rule.parameters
        if params is not None:
            for k, v in params.items():
                rows.append((f"Rule {k}", fmt_scalar(v)))
    r = ratio(d.tick_resolution)
    if r is not None:
        rows.append(("Tick resolution", f"{r[0]}/{r[1]}"))
    if d.origin:
        rows.append(("Origin", d.origin))
    for i, dim in enumerate(items(d.dimensions, daq.IDimension)):
        rows.append((f"Dimension {i}", f"{dim.name} [{unit_symbol(dim.unit)}], size {dim.size}"))
    for f in items(d.struct_fields, daq.IDataDescriptor):
        rows.append((f"Field {f.name}", f.sample_type.name))
    meta = d.metadata
    if meta is not None:
        for k, v in meta.items():
            rows.append((f"Metadata {k}", fmt_scalar(v)))
    return rows


@dataclass
class TypeInfo:
    id: str
    name: str
    description: str


def fb_types(owner: Any) -> list[TypeInfo]:
    """Available function block types sorted by human-readable name."""
    raw = owner.available_function_block_types
    out = []
    if raw is None:
        return out
    for key, value in raw.items():
        t = cast(daq.IFunctionBlockType, value)
        if t is None:
            continue
        out.append(TypeInfo(str(key), t.name or str(key), t.description or ""))
    out.sort(key=lambda t: (t.name.lower(), t.id))
    return out


@dataclass
class Capability:
    protocol_name: str
    protocol_type: str
    connection_string: str
    rows: list[tuple[str, str]] = field(default_factory=list)


def capabilities(info: Any) -> list[Capability]:
    i = cast(daq.IDeviceInfo, info)
    if i is None:
        return []
    out = []
    for c in items(i.server_capabilities, daq.IServerCapability):
        rows = []
        for p in c.visible_properties:
            try:
                rows.append((p.name, fmt_scalar(c.get_property_value(p.name))))
            except RuntimeError as exc:
                rows.append((p.name, str(exc)))
        out.append(Capability(c.protocol_name or "", c.protocol_type.name, c.connection_string or "", rows))
    return out


def configurable(caps: list[Capability]) -> bool:
    """No capabilities means configurable; otherwise one must carry the Configuration protocol."""
    if not caps:
        return True
    return any(c.protocol_type in ("Configuration", "ConfigurationAndStreaming") for c in caps)
