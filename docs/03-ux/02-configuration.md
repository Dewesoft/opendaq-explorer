# 03 UX: Configuration tab

Requirement areas: `REQ-CFG` (layout and toolbar), `REQ-TREE-UX` (device tree), `REQ-PROP-UX` (property editor), `REQ-PREV` (instances and previews)

The Configuration tab shows every connected device as a tree, the properties of whatever is selected, and a live preview of the selected component's signals. A toolbar above the three columns acts on the selection. Everything shown is read from the device and re-read whenever the device reports a change, so what the user sees is always what the device holds.

## Layout

![Configuration tab wireframe](../figures/wire-configuration.svg)

**REQ-CFG-01** The tab is a toolbar over three columns separated by two splitters. The default column ratio is 1:2:2 and the positions persist. The first column is titled "Device tree"; the titles of the other two are given with the property editor and the previews below.

**REQ-CFG-02** The toolbar has three groups, separated by vertical Separator lines, wrapping to a second row when the window is too narrow for one. The first two act on the device that owns the selected node, or on the node itself when a device is selected: first the operation mode combo and the Lock toggle; then the actions that change or persist the device tree, Add function block, Remove function block, Load and Save. The third acts on the selected component: the Active toggle, Info and Status. The first group is what stays usable on a locked device, which is why it stands apart from the rest.

## Toolbar

**REQ-CFG-03** With nothing selected every toolbar control is disabled. With a view-only device selected every control that writes is disabled while Info and Status stay enabled. With a locked device selected every control that writes is disabled except the operation mode combo and the Lock toggle, so the user can unlock it. Save is not a control that writes: it reads the device's configuration and writes a file, so it stays enabled on view-only and locked devices. Load writes to the device and is disabled on both.

**REQ-CFG-04** The operation mode combo lists the modes the device advertises under the SDK's own names and shows the current one. Choosing a mode writes it on the worker with the combo in its busy state. The combo is hidden when the device advertises no modes. Choosing a mode changes nothing else; in particular it does not lock or unlock the device.

**REQ-CFG-05** The Lock toggle reads "Lock" when the device is unlocked and "Unlock", drawn in the Warn pair, when it is locked. It writes the lock state on the worker. The property editor header and the tree reflect the lock as described below.

**REQ-CFG-06** "Add function block…" opens a modal listing the available function block types by their human-readable names, with a description tooltip on each. Accept adds the chosen type on the worker. The target is the selected node when it is an instance host in the sense the instances page gives, which excludes a channel however the SDK classifies it, and otherwise the device that owns the selected node. The button is disabled only when neither offers any type.

**REQ-CFG-07** "Remove function block" is enabled only when the selected node is a function block that is not a channel. It asks for confirmation naming the block, then removes it from its parent on the worker. The selection moves to the parent.

**REQ-CFG-08** "Load…" opens the platform's file-open dialog filtered to `.json`, the SDK rendering a device's configuration as JSON text and defining no file format of its own, reads the file, and applies it to the device on the worker under the blocking busy dialog. "Save…" opens the file-save dialog and writes the device's configuration text. A failure of either opens the error dialog. The platform's file dialog is modal to the window and may pause the window's drawing while it is open; once it closes, the application is responsive on the next frame, with the busy dialog already showing.

**REQ-CFG-09** The Active toggle reads "Active" in the Ok pair when the component is active and "Inactive" in the normal button style otherwise. Clicking writes the new state on the worker. The tree dot and the previews follow on the next refresh.

**REQ-CFG-10** "Info…" opens the Info dialog for the selected component: a modal titled with the component's name, with one tab per aspect the component has, read when it opens and re-read on every refresh while it stays open. The tabs, in this order and only when they have content: Attributes, for every component, holding its name, local id, global id, active and visible flags, description and tags; Statuses, every status with its value in its severity tone and its message; Device info, every field the device reports, standard and vendor-specific; Connections, the server capabilities the device advertises and its connection statuses; Domain, the device's domain description; Descriptor, a signal's data descriptor and that of its domain signal. Every table follows the shell's rules for dialogs: values wrap rather than clip, and every key and value is copyable on its own.

**REQ-CFG-11** The Status button reads "Status: <message>", where the message is the primary status's message, or its value when it has no message. The primary status is the one named "ComponentStatus" when present, otherwise the first. The button is drawn in the pair matching the value: Ok, Warning or Error, and in the normal style for any other value. Clicking opens the Info dialog on its Statuses tab. A component that reports no statuses shows the button disabled, reading "Status".

## Device tree

**REQ-TREE-UX-01** The tree shows every connected device as a root, in the order of the Devices tab. Under each device:

```
Device
├─ Channels                        (folder)
│  └─ Channel
│     ├─ Function block            (hosted by the channel)
│     │  ├─ Input port
│     │  └─ Signal                 (output)
│     ├─ Input port                (the channel's own, when it has any)
│     └─ Signal                    (output)
├─ Function blocks                 (folder)
│  └─ Function block
│     ├─ Input port
│     ├─ Signal                    (output)
│     └─ Signal                    (output of a child instance)
├─ Sub-device                      (recursive, no folder)
└─ Signals                         (folder, only when the device has no channels)
   └─ Signal
```

The Channels, Function blocks and Signals folders are the application's own grouping nodes, drawn with those fixed labels; the SDK's own folder components are not shown as nodes and their names are never displayed. A folder is omitted when it would be empty. Output signals are listed under the channel or function block that produces them; domain signals are never listed. A function block's child instances are not tree nodes, they belong to the instances column, but their output signals are listed under the host so the host's data is visible in both trees. Selecting a signal previews that one signal.

**REQ-TREE-UX-02** Each row shows, left to right: the disclosure triangle for nodes with children, a status dot for channels, function blocks, input ports and signals, the node glyph, and the name. Device names are drawn in Accent. A device that is not in the Connected state shows its state glyph after its name, and its subtree is drawn in TextDisabled.

**REQ-TREE-UX-03** The status dot is DotRed when any status of the component has the value Error, DotOrange when any has Warning, otherwise DotGreen when the component is active and DotGrey when it is not. Its tooltip names the status and message that set the colour, as the status's name, a colon and its message, or its value when it has no message. When no status set the colour the tooltip reads "Active" or "Inactive".

**REQ-TREE-UX-04** Clicking a row selects it. Selection is highlighted with a translucent Accent band across the full row width regardless of indentation, so the Accent-coloured device names and disclosure triangles stay visible on it. Clicking the triangle toggles expansion without changing the selection. Double-clicking a row toggles its expansion.

**REQ-TREE-UX-05** Expansion state persists per node path across restarts. Nodes with no stored state start expanded for devices and folders and collapsed for everything else.

**REQ-TREE-UX-06** After every refresh the previously selected node is re-selected by the shared selection identity. If nothing matches, the selection is cleared and the other columns show their empty states. Re-selecting never changes expansion: a selected node inside a collapsed ancestor stays hidden until the user expands it.

**REQ-TREE-UX-07** Selecting a node loads its properties in the editor, rebuilds the instances column for it, and publishes the shared selection identity. Selecting a folder or a signal loads no form: the editor shows "Folders have no properties" or "Signals have no properties". A signal's data is shown in the preview.

## Property editor

**REQ-PROP-UX-01** The header reads "Properties" for a normal component, "Properties (view only)" when the owning device is view-only, and "Properties (locked)" when the owning device is locked. In the last two cases every field is rendered read-only.

**REQ-PROP-UX-02** The body is a scrolling two-column form: a label column of fixed width and a field column that stretches. Rows are the component's visible properties in the device's order. When the visible set is empty the editor falls back to all properties, still omitting any that report themselves not visible, at every level of nesting.

**REQ-PROP-UX-03** Object-valued properties render as a collapsible group with a full-width header in Accent and a disclosure triangle. Their rows are nested one indent level. Group expansion persists per property path across restarts.

**REQ-PROP-UX-04** Each value type renders as follows.

| Value type | Field | Written as |
|---|---|---|
| Bool | Checkbox | The new value |
| Int | Integer field without stepper arrows; a dropdown arrow when suggested or selection values exist | The integer, clamped to min and max with a message when clamped |
| Float | Float field in the readout's number format with the unit as suffix; dropdown as for Int | The value, clamped as for Int |
| String | Text field; dropdown when suggested values exist | The text |
| Selection | Combo of the selection entries | What the property's own type expects: the index for an integer property, the entry itself for a string or float property, the key for a dictionary-backed selection |
| Enumeration | Combo of the enumeration type's values | The chosen value |
| Ratio | Two integer fields separated by "/" | The ratio |
| Complex number | Two float fields separated by "+" and followed by "i" | The complex value |
| List of scalars | Text field of separated values | The parsed list, with a message if an element does not parse |
| Other list, Dict | Read-only summary "N items" with an "Inspect…" button opening the value tree | Not writable in the editor |
| Struct | Collapsible group of typed fields | The whole struct, on committing any field |
| Object | Collapsible group, recursive | Each nested property on its own |
| Procedure, Function | Full-width button labelled with the property name; see callables | Invocation |

**REQ-PROP-UX-05** Numeric and text fields commit on Enter and on losing focus, never per keystroke. While a field is being edited it shows the user's text; every other field shows the live value. A refresh never replaces the text of the field being edited.

**REQ-PROP-UX-06** A write runs on the worker with the row's field in its busy state. On success the field shows the value re-read from the device. On failure the field returns to the live value and the device's message appears in ErrText beneath the row until the field is next edited or the device reports a value for the property other than the one it held when the write completed. A value clamped to min or max before writing is not a failure: the clamped value is written and the note saying so appears beneath the row in WarnText, clearing under the same rule, so the clamped value arriving from the device does not clear it.

**REQ-PROP-UX-07** A property that is read-only, or whose device is view-only or locked, renders read-only: ReadOnlyText on Field, no hover, no edit. Read-only differs visibly from disabled.

**REQ-PROP-UX-08** Every invocation ends in the callable dialog. A callable without arguments is invoked on click, on the worker, and the dialog opens to show the outcome. A callable with arguments has a trailing ellipsis and opens the dialog first, with one typed field per argument and a Call button; the outcome appears beneath the fields and Call may be pressed again. The outcome is "Succeeded" in the Ok tone for a procedure, the returned value as a value tree for a function, or the device's error text in ErrText. A callable is never invoked with fewer arguments than it declares. Invocation does not reload the form; the component's own events do if the call changed something. A callable's own read-only flag does not disable it; only a view-only or locked device does.

**REQ-PROP-UX-09** A value tree renders any value: a scalar or text as one line; a list as one row per element labelled with its index; a dictionary or struct as one row per entry reading "name: value"; a nested container as an expandable node, open one level deep by default. The same tree serves callable results and the Inspect dialog, and follows the shell's rules for dialogs: long values wrap and every name and value is copyable on its own.

**REQ-PROP-UX-10** Right-clicking anywhere on a row opens a context menu of the property's metadata as non-clickable items: name, type, value, default, read-only, visible, unit, min, max, suggested values, selection values, referenced property, coercer, validator, description. Values are read when the menu opens and held while it is open.

**REQ-PROP-UX-11** The editor re-reads its rows after every one of its own writes, on every property value change reported for the selected component, and on every refresh. A component with no properties shows "No properties".

## Instances and previews

The third column depends on what is selected. For an instance host it manages the host's child instances, each with its own preview. For anything else it previews the component's own signals.

**REQ-PREV-01** The column has a title bar and a body. For an instance host the title reads "Instances & Previews" and the bar holds a "+ Add instance" button. For everything else the title reads "Preview" and there is no button. Only a function block is ever an instance host. A channel is never treated as one, and neither is a device: a device also offers function block types and holds function blocks, but those are the device's own, managed by the toolbar, not instances of a host. While a component is selected the column carries the History control of the charts page beneath its title bar and above the body, one value for every chart in the column. A folder is not a component: with one selected the column is empty and carries no control.

**REQ-PREV-02** For an instance host the body is a vertical stack of one section per child instance, in the device's order, separated by splitters so the user can resize them. Their positions persist per instance host and are restored when that host is selected again. Each section has a title bar with the instance name and, when more than one instance exists, a remove button "✕" at its right end. The last remaining instance has no remove button.

**REQ-PREV-03** When an instance host with no instances is selected, one instance is created automatically so the host produces data immediately: the first available function block type by human-readable name, the SDK reporting the types unordered and the choice needing to be the same on every run, is added on the worker, and its first input port is connected to the first value signal of the device that owns the host, in tree order. This happens once per selection and not again after the user removes that instance, never on a view-only or locked device, and a failure is shown as a message at the top of the column rather than retried.

**REQ-PREV-04** "+ Add instance" adds a child of the sole available type directly, or opens the type picker when several exist, on the worker with the button busy. "✕" asks for confirmation naming the instance, then removes it on the worker.

**REQ-PREV-05** Each section, and the single panel for a non-host, is a preview panel. For a function block, including an instance, it starts with one row per input port: the port name, in ErrText when the port requires a signal and has none, and a combo. The combo lists "(not connected)" followed by every value signal of every connected device, labelled "<owner> / <signal>" with the owner the nearest channel, function block or device above the signal; a label that would still repeat is prefixed with the device name, so no two entries read alike. Hovering an entry shows the signal's global id. A port connected to a signal outside the list shows it as "(current)".

**REQ-PREV-06** Choosing a signal connects it to the port on the worker; choosing "(not connected)" disconnects. A failure opens the error dialog. The function block's new output signals appear below on the refresh the connection triggers.

**REQ-PREV-07** Below the port rows the panel shows one chart per output signal of the component, collected recursively through channels, function blocks and sub-devices, stacked vertically and sharing the height equally. When the selected component is itself a signal, the panel shows that one signal. Domain signals are never shown. Each chart is the chart component; a signal that cannot be charted as a time series shows its last value in value mode.

**REQ-PREV-08** At most 8 signals are previewed per panel. When a component exposes more, the first 8 in tree order are shown and a line at the top reads "Previewing 8 of N signals".

**REQ-PREV-09** Charts are never torn down by a refresh while their signal is still shown. Adding an instance, changing a property, or a remote change leaves the existing charts running.

## Behaviour under change

**REQ-CFG-12** When the selected component disappears, the toolbar returns to its nothing-selected state, the editor and the column show their empty states, and the tree selection is cleared. Nothing keeps showing data for a component that no longer exists.

**REQ-CFG-13** When the device owning the selection is Reconnecting, the toolbar and editor are disabled, the editor header gains "(reconnecting)", and the preview charts show "Connection lost, reconnecting…" while keeping their readers. When the device is Connected again everything re-enables without the user acting.

**REQ-CFG-14** When the selection's device becomes view-only or locked, or stops being either, the header, the fields and the toolbar update on the next refresh.

## States

| Situation | Tree | Editor | Column |
|---|---|---|---|
| No devices connected | "No devices connected. Connect one on the Devices tab." | Empty, header "Properties" | Empty, title "Preview" |
| Devices connected, nothing selected | Tree | "Select a component" | "Select a component to preview its signals" |
| Folder selected | Tree | Folder name, "Folders have no properties" | Empty |
| Signal selected | Tree | "Signals have no properties" | The signal's chart |
| Component with no signals selected | Tree | Form | "This component has no signals" |
| Selected device reconnecting | Subtree dimmed | Disabled, header "(reconnecting)" | Charts with the connection-lost placeholder |
