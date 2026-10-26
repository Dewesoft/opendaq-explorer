"""The property snapshot, parsing of edited text and construction of written values."""

from __future__ import annotations

import math
from dataclasses import dataclass, field
from typing import Any

import opendaq as daq

from . import fmt, sdk

SCALAR_ITEMS = {"ctBool", "ctInt", "ctFloat", "ctString"}


@dataclass
class Argument:
    name: str
    core: str
    item_core: str


@dataclass
class CallableSpec:
    returns: bool
    args: list[Argument]
    invalid: str = ""


@dataclass
class Row:
    path: str
    name: str
    kind: str
    core: str
    owner: Any
    value: Any = None
    text: str = ""
    read_only: bool = False
    visible: bool = True
    unit: str = ""
    min: float | None = None
    max: float | None = None
    default_text: str = ""
    suggested: list[Any] = field(default_factory=list)
    selection: list[tuple[Any, str]] | None = None
    selection_dict: bool = False
    referenced: str = ""
    coercer: str = ""
    validator: str = ""
    description: str = ""
    callable: CallableSpec | None = None
    children: list["Row"] = field(default_factory=list)
    struct_name: str = ""
    item_core: str = ""
    enum_type: str = ""
    enum_names: list[str] = field(default_factory=list)
    count: int = 0
    raw: Any = None
    parent: "Row | None" = None

    @property
    def type_text(self) -> str:
        names = {
            "bool": "Bool", "int": "Int", "float": "Float", "string": "String", "selection": "Selection",
            "enum": "Enumeration", "ratio": "Ratio", "complex": "Complex number", "list": "List",
            "listview": "List", "dict": "Dict", "struct": "Struct", "object": "Object",
        }
        if self.kind == "callable":
            return "Function" if self.callable and self.callable.returns else "Procedure"
        return names.get(self.kind, self.core.removeprefix("ct"))

    def selection_text(self) -> str:
        if self.selection is None:
            return self.text
        for key, text in self.selection:
            if key == self.value or (isinstance(key, float) and isinstance(self.value, (int, float)) and key == self.value):
                return text
        return sdk.fmt_scalar(self.value)


def _core(value: Any) -> str:
    return getattr(value, "name", str(value))


def format_value(kind: str, value: Any, unit: str = "") -> str:
    if value is None:
        return ""
    if kind == "bool":
        return "true" if value else "false"
    if kind == "float":
        return fmt.sig(float(value))
    if kind == "int":
        return str(int(value))
    if kind == "ratio":
        return f"{value[0]}/{value[1]}"
    if kind == "complex":
        return sdk.complex_text(value[0], value[1])
    if kind == "list":
        return ", ".join(sdk.plain_text(v) for v in value)
    return sdk.plain_text(value) if not isinstance(value, str) else value


def _plain_list(raw: Any) -> list[Any]:
    lst = sdk.cast(daq.IList, raw)
    if lst is not None:
        return [sdk.to_plain(v) for v in lst]
    if isinstance(raw, (list, tuple)):
        return [sdk.to_plain(v) for v in raw]
    return []


def _callable_spec(prop: Any, core: str) -> CallableSpec:
    info = sdk.cast(daq.ICallableInfo, prop.callable_info)
    returns = core == "ctFunc"
    if info is None:
        return CallableSpec(returns, [])
    args: list[Argument] = []
    raw = info.arguments
    if raw is not None:
        for element in raw:
            a = sdk.cast(daq.IArgumentInfo, element)
            if a is None:
                return CallableSpec(returns, [], invalid="The declared arguments include something that is not an argument description.")
            args.append(Argument(a.name, _core(a.type), _core(a.item_type)))
    return CallableSpec(returns, args)


def snapshot(obj: Any) -> list[Row]:
    """Rows for the visible properties, falling back to all properties that are not hidden."""
    po = sdk.cast(daq.IPropertyObject, obj)
    if po is None:
        return []
    return _rows(po, "", None)


def _rows(po: Any, prefix: str, parent: Row | None) -> list[Row]:
    props = list(po.visible_properties or [])
    if not props:
        props = [p for p in (po.all_properties or []) if bool(p.visible)]
    out = []
    for p in props:
        row = _row(po, p, prefix, parent)
        if row is not None:
            out.append(row)
    return out


def _row(po: Any, p: Any, prefix: str, parent: Row | None) -> Row | None:
    name = p.name
    core = _core(p.value_type)
    path = f"{prefix}.{name}" if prefix else name
    row = Row(path, name, "string", core, po, parent=parent)
    row.read_only = bool(p.read_only)
    row.visible = bool(p.visible)
    row.unit = sdk.unit_symbol(p.unit)
    row.min = sdk.number(p.min_value)
    row.max = sdk.number(p.max_value)
    row.description = p.description or ""
    ref = p.referenced_property
    row.referenced = getattr(ref, "name", "") if ref is not None else ""
    row.coercer = str(p.coercer) if p.coercer is not None else ""
    row.validator = str(p.validator) if p.validator is not None else ""
    row.default_text = sdk.fmt_scalar(p.default_value)
    if core in ("ctProc", "ctFunc"):
        row.kind = "callable"
        row.callable = _callable_spec(p, core)
        return row
    raw = po.get_property_value(name)
    row.raw = raw
    sel = p.selection_values
    if sel is not None and core in ("ctInt", "ctFloat", "ctString"):
        row.kind = "selection"
        dct = sdk.cast(daq.IDict, sel)
        if dct is not None:
            row.selection_dict = True
            row.selection = [(sdk.to_plain(k), sdk.fmt_scalar(v)) for k, v in dct.items()]
        else:
            entries = _plain_list(sel)
            if core == "ctInt":
                row.selection = [(i, sdk.plain_text(e)) for i, e in enumerate(entries)]
            else:
                row.selection = [(e, sdk.plain_text(e)) for e in entries]
        row.value = sdk.to_plain(raw)
        row.text = row.selection_text()
        return row
    if p.suggested_values is not None:
        row.suggested = _plain_list(p.suggested_values)
    if core == "ctBool":
        row.kind, row.value = "bool", bool(raw)
    elif core == "ctInt":
        row.kind = "int"
        n = sdk.number(raw)
        row.value = int(n) if n is not None else 0
    elif core == "ctFloat":
        row.kind = "float"
        n = sdk.number(raw)
        row.value = n if n is not None else 0.0
    elif core == "ctString":
        row.kind, row.value = "string", "" if raw is None else str(raw)
    elif core == "ctRatio":
        row.kind, row.value = "ratio", sdk.ratio(raw) or (0, 1)
    elif core == "ctComplexNumber":
        c = sdk.cast(daq.IComplexNumber, raw)
        row.kind = "complex"
        row.value = (float(c.real), float(c.imaginary)) if c is not None else (0.0, 0.0)
    elif core == "ctList":
        row.item_core = _core(p.item_type)
        items = _plain_list(raw)
        row.count = len(items)
        row.value = items
        scalar = row.item_core in SCALAR_ITEMS or (
            row.item_core == "ctUndefined" and all(isinstance(v, (bool, int, float, str)) for v in items)
        )
        row.kind = "list" if scalar else "listview"
        if row.kind == "list" and row.item_core == "ctUndefined" and items:
            row.item_core = {bool: "ctBool", int: "ctInt", float: "ctFloat", str: "ctString"}[type(items[0])]
    elif core == "ctDict":
        row.kind = "dict"
        dct = sdk.cast(daq.IDict, raw)
        row.count = len(list(dct.keys())) if dct is not None else 0
        row.value = sdk.to_plain(raw)
    elif core == "ctEnumeration":
        row.kind = "enum"
        e = sdk.cast(daq.IEnumeration, raw)
        if e is not None:
            row.value = str(e.name)
            et = e.enumeration_type
            row.enum_type = et.name
            row.enum_names = [str(x) for x in et.enumerator_names]
    elif core == "ctStruct":
        row.kind = "struct"
        s = sdk.cast(daq.IStruct, raw)
        if s is not None:
            row.struct_name = s.struct_type.name
            for fname, fval in sdk.struct_fields(raw) or []:
                row.children.append(_struct_field(row, fname, fval))
        row.value = [(c.name, c.value) for c in row.children]
    elif core == "ctObject":
        row.kind = "object"
        child = sdk.cast(daq.IPropertyObject, raw)
        if child is not None:
            row.children = _rows(child, path, row)
    else:
        row.kind = "readonly"
        row.value = sdk.to_plain(raw)
        row.read_only = True
    row.text = format_value(row.kind, row.value, row.unit)
    return row


def _struct_field(parent: Row, name: str, value: Any) -> Row:
    row = Row(f"{parent.path}.{name}", name, "string", "ctString", parent.owner, parent=parent)
    row.read_only = parent.read_only
    if isinstance(value, bool):
        row.kind, row.core = "bool", "ctBool"
    elif isinstance(value, int):
        row.kind, row.core = "int", "ctInt"
    elif isinstance(value, float):
        row.kind, row.core = "float", "ctFloat"
    elif isinstance(value, str):
        row.kind, row.core = "string", "ctString"
    else:
        row.kind, row.core = "readonly", "ctUndefined"
        row.read_only = True
        value = sdk.to_plain(value)
    row.value = value
    row.text = format_value(row.kind, value)
    return row


class ParseError(ValueError):
    pass


def parse_int(text: str) -> int:
    t = text.strip()
    try:
        return int(t, 10)
    except ValueError:
        raise ParseError(f"“{text}” is not an integer") from None


def parse_float(text: str) -> float:
    t = text.strip()
    try:
        v = float(t)
    except ValueError:
        raise ParseError(f"“{text}” is not a number") from None
    if math.isnan(v):
        raise ParseError(f"“{text}” is not a number")
    return v


def parse_bool(text: str) -> bool:
    t = text.strip().lower()
    if t in ("true", "1", "yes"):
        return True
    if t in ("false", "0", "no"):
        return False
    raise ParseError(f"“{text}” is not true or false")


def parse_scalar(core: str, text: str) -> Any:
    if core == "ctInt":
        return parse_int(text)
    if core == "ctFloat":
        return parse_float(text)
    if core == "ctBool":
        return parse_bool(text)
    return text


def parse_list(item_core: str, text: str) -> list[Any]:
    if not text.strip():
        return []
    out = []
    for i, part in enumerate(text.split(",")):
        try:
            out.append(parse_scalar(item_core, part.strip()))
        except ParseError as exc:
            raise ParseError(f"Element {i + 1}: {exc}") from None
    return out


def parse_ratio(num: str, den: str) -> tuple[int, int]:
    n, d = parse_int(num), parse_int(den)
    if d == 0:
        raise ParseError("The denominator must not be zero")
    return n, d


def parse_complex(re: str, im: str) -> tuple[float, float]:
    return parse_float(re), parse_float(im)


def clamp(row: Row, value: float) -> tuple[float, str]:
    """Clamp to the row's min and max, returning the message that says so when clamped."""
    if row.min is not None and value < row.min:
        return row.min, f"Clamped to the minimum {fmt.sig(row.min)}"
    if row.max is not None and value > row.max:
        return row.max, f"Clamped to the maximum {fmt.sig(row.max)}"
    return value, ""


def sdk_value(row: Row, value: Any, type_manager: Any) -> Any:
    """The object the property's own type expects for a parsed field value."""
    if row.kind == "ratio":
        return daq.Ratio(value[0], value[1])
    if row.kind == "complex":
        return daq.ComplexNumber(value[0], value[1])
    if row.kind == "enum":
        return daq.Enumeration(daq.String(row.enum_type), daq.String(value), type_manager)
    if row.kind == "float":
        return float(value)
    if row.kind == "int":
        return int(value)
    return value


def struct_with(parent: Row, field_name: str, value: Any, type_manager: Any) -> Any:
    """The whole struct with one field replaced."""
    fields = [(c.name, value if c.name == field_name else c.value) for c in parent.children]
    if parent.struct_name == "Range" and len(fields) == 2:
        return daq.Range(fields[0][1], fields[1][1])
    d = daq.Dict()
    for name, v in fields:
        d[name] = v
    return daq.Struct(daq.String(parent.struct_name), d, type_manager)


def metadata(row: Row) -> list[tuple[str, str]]:
    def join(values: list[Any]) -> str:
        return ", ".join(sdk.plain_text(v) for v in values)

    value_text = row.selection_text() if row.kind == "selection" else row.text
    if row.kind == "callable":
        value_text = ""
    return [
        ("Name", row.name),
        ("Type", row.type_text),
        ("Value", value_text),
        ("Default", row.default_text),
        ("Read-only", "true" if row.read_only else "false"),
        ("Visible", "true" if row.visible else "false"),
        ("Unit", row.unit),
        ("Min", "" if row.min is None else fmt.sig(row.min)),
        ("Max", "" if row.max is None else fmt.sig(row.max)),
        ("Suggested values", join(row.suggested)),
        ("Selection values", ", ".join(t for _, t in row.selection) if row.selection else ""),
        ("Referenced property", row.referenced),
        ("Coercer", row.coercer),
        ("Validator", row.validator),
        ("Description", row.description),
    ]


def flatten(rows: list[Row]) -> dict[str, Row]:
    out: dict[str, Row] = {}
    for r in rows:
        out[r.path] = r
        out.update(flatten(r.children))
    return out
