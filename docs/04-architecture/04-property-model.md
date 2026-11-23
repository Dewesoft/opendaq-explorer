# 04 Architecture: Property model

Requirement area: `REQ-PROPM`

The property editor draws from a snapshot of the selected component's properties, not from the component. The snapshot is rebuilt when the component reports a change or after the user writes. A rebuild does not touch the field the user is typing in. This page defines the snapshot, the edit state, how each value type is read and written, and how callables are invoked. The visible behaviour is in the [Configuration page](../03-ux/02-configuration.md).

## Snapshot

**REQ-PROPM-01** The snapshot is an ordered list of rows, one per visible property, built in one pass. A row holds: the property path, meaning the names from the component down joined by a separator; the name; the value type; the current value, both typed and formatted for display; read-only; unit; min and max; default; suggested values; selection values; the referenced property name; coercer and validator as text; description; the callable info for procedures and functions; and, for object and struct properties, the nested rows.

**REQ-PROPM-02** The visible properties are read first. When the list is empty all properties are read instead, and every property that reports itself not visible is dropped, at every level. The fallback exists for components with an empty visible set; it never exposes hidden properties.

**REQ-PROPM-03** The snapshot is rebuilt by the refresh, by the property flag from the selected component's own core event, and, being part of the refresh, after every completed command. Rebuilding replaces the row list but leaves the edit state and the per-row messages untouched.

## Edit state

**REQ-PROPM-04** At most one field is in edit at a time. The edit state is the row path plus the text the user has typed. A row in edit shows that text; every other row shows the snapshot value. A snapshot rebuild does not change the edit state. The edit state is discarded on commit, on Escape, or when its row is no longer in the snapshot.

**REQ-PROPM-05** A commit parses the text according to the row's value type. A value that does not parse is refused with an inline message and the field keeps the text. A value outside min or max is clamped and the message says so. A value equal to the snapshot value is not written, and neither is a field left with the text it was given when editing began: the displayed text may be rounded, and writing it back would change the device's value without the user having typed anything.

## Writes

**REQ-PROPM-06** A write is a command on the worker carrying the component, the property path and the typed value. The row shows busy until the result arrives. On success the refresh that follows shows the value the device holds, which may differ from what was sent if the device coerced it. On failure the row stores the SDK's message; the message is shown until the row is next edited or the device reports a value for it other than the one it held when the write completed. A clamp note is kept and cleared the same way.

## Value types

**REQ-PROPM-07** Each value type is read and written as follows.

| Value type | Read as | Parsed from the field as | Written as |
|---|---|---|---|
| Bool | Bool | Checkbox state | Bool |
| Int | 64-bit integer | Decimal integer, optional sign | 64-bit integer |
| Float | Double | Decimal, exponent allowed | Double |
| String | Text | Text | Text |
| Selection | The value as the property's own type, displayed as the matching selection entry | Entry choice | What the property's type expects: the index for an integer property, the entry itself for a string or float property, the key for a dictionary-backed selection |
| Enumeration | The enumeration value's name | Choice among the enumeration type's values | The enumeration value |
| Ratio | Numerator and denominator | Two integers, denominator non-zero | Ratio |
| Complex number | Real and imaginary parts | Two decimals | Complex |
| List of scalars | Element list | Comma-separated elements, each parsed as the element type | List |
| Other list, Dict | Element count for the summary; elements for the inspect table | Not editable | Not written |
| Struct | Field list with types | Each field as its own type | The whole struct with the edited field replaced |
| Object | Nested snapshot rows | Per nested row | Per nested property |
| Procedure, Function | Callable info | Argument fields per the callable info | Invocation |

## Callables

**REQ-PROPM-08** A callable's declared arguments come from its callable info. With no declared arguments it is invoked with nothing. With one, the parsed value is passed directly. With several, a list of the parsed values in declared order is passed. Each argument is parsed by its declared type using the rules in the table above, and a failure to parse any argument prevents the call and marks the offending field. When the argument list holds anything that is not an argument description, the callable is shown disabled with the reason in its tooltip and is never invoked.

**REQ-PROPM-09** The invocation runs on the worker with the button busy. Its result record carries success, the returned value as an object when there is one, or the error text, and the interface thread hands it to the dialog that started the call. Invocation does not rebuild the snapshot by itself; the component's events do if the call changed something.

## Subscription

**REQ-PROPM-10** When the selection changes to a different component, the editor unsubscribes from the previous component's core event and subscribes to the new one. The handler sets the property flag and returns. If subscribing fails the header shows "live updates unavailable" for that component and the snapshot still follows the refresh.

## Read-only determination

**REQ-PROPM-11** A row renders read-only when the property reports read-only, or the owning device is view-only, or the owning device is locked. The reason is available as a tooltip on the field.
