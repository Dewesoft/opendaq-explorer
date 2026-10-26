# 05 Validation

A walkthrough that exercises every requirement in this specification against the devices the SDK ships, with no hardware attached. It is the acceptance test for an implementation and the script for a demonstration. Each step names the requirements it checks; a step passes when what is described is what happens.

The steps come in three tiers. **Static** steps read the tree and need no build. **Headless** steps run the application from a seeded settings file and need no interaction, so a script or an assistant can run them. **Interactive** steps drive the running application and read the result from a capture of the window's own pixels, never of the screen. Input reaches the application through the same layer its own input arrives on, never by calling a handler directly: a pointer never moved over a plot, or a field never focused, leaves the paths the user exercises untested. Whether that layer can be driven without taking over the machine's pointer is a property of the stack, and each guide says which it is. Run the tiers in order: a static failure is cheaper to find than the same fault at the window.

Every requirement id defined in this specification is checked by at least one step below. That is a machine-checkable property, and checking it is the last step.

## The test devices

- **Reference device 0**, `daqref://device0`. Appears as `RefDev0`, with channels `RefCh0` and `RefCh1` carrying value signals `AI0` and `AI1`. Channel properties include Waveform (a selection), Frequency, DC, Amplitude, NoiseAmplitude, the read-only bool `TestReadOnly` and the struct `CustomRange`, and the channel also carries the properties `ResetCounter` and `GetAndSetCounter`, which report themselves not visible. The device has an operation mode, the device properties `EnableCANChannel` and `EnableProtectedChannel`, the visible nested object property `Protected` holding the callables `Sum` and `SumList`, and function block types including Statistics, which hosts a Trigger child type and is therefore an instance host.
- **Reference device 1**, `daqref://device1`. The same module and the same channel names, so selection identity can be tested against duplicate names.
- **The simulator device**, reported by discovery under a `daq.simulator://` connection string with a host-specific id. Used to check that discovery, merging and connecting from a discovered row work; it is never typed. Its channels carry the dictionary property `AvailableSRDividers`, the only dictionary-valued property among the test devices.
- **The helper server**: a short throwaway program written for the walkthrough and never shipped with the application. It creates its own openDAQ instance, adds `daqref://device0` to it, and serves that instance with the native protocol server on a free port, since the default port may already be taken on a shared machine. The application reaches it with `daq.nd://127.0.0.1:<port>`, and it appears as a device with `RefDev0` beneath it as a sub-device. It is also **the other client**: wherever a step has another client change, add or remove something, the helper does so on its own instance, and those steps run against the helper's device rather than a directly connected `daqref://device0`, whose changes nobody else can see. The application has no server function, so a second instance of it cannot play this part.

Two signal kinds that no channel produces by default are reached through the reference modules:

- Setting `EnableCANChannel` on `RefDev0` adds the channel `refcanch` with the signal `CAN`, whose sample type is **Struct**. It is the only non-numeric signal among the test devices and the only way to reach value mode.
- The **FFT** and **Classifier** function block types produce a signal whose descriptor has one dimension, which is the only way to reach array mode.

Callables are reached through `RefDev0`'s `Protected` object property, which is visible and holds two of them beside a visible string property `Owner`, so the group shows three rows: `Sum`, declaring two integer arguments, and `SumList`, declaring one argument that is itself a list. Both return an integer. Every callable the test devices declare with no arguments reports itself not visible, so the no-argument invocation path is the one part of the callable rules that cannot be reached at the window; V-S2 checks it by inspection.

Between them the test devices expose properties of type bool, int, float, string, struct, object, procedure and function, and integer selection properties with both list-backed and dictionary-backed selection values. They expose **no** list, ratio, complex number, enumeration or binary property, and no string-backed or float-backed selection property. Their only dictionary-valued property, the simulator's `AvailableSRDividers`, reports itself not visible, so the read-only "N items" summary and the Inspect dialog cannot be reached at the window either. Connected directly they expose no sub-device, and none of them advertises a server capability; the helper's device carries one level of sub-device, which exercises the sub-device walk at the window. The rules covering those shapes are checked by inspection in V-S2; everything else is checked at the window.

## Preconditions

- A build produced by the stack guide, with no environment variables set and no files edited.
- An empty settings store: remove the `openDAQ/Explorer` folder from the per-user configuration directory.
- The reference device module, the simulator module and the reference function block module present in the modules directory beside the executable.

---

# Tier 1 — Static

No build and no run. Reading the tree, mostly with a search tool.

## V-S1 Repository, build and dependencies

With the tree checked out on a second platform, configure, build and run without editing any file or setting any variable. Where the stack locates an installed SDK, point the build at none: configuration fails with a message naming the SDK, the minimum version, and how to supply the location. Point one fetched dependency at a local copy through its variable: nothing is downloaded for it. Where a dependency ships per-configuration builds, build the other configuration and confirm the matching one is deployed and that a mismatch fails at build time rather than at start-up.

Search the tree for absolute paths, home directories, drive letters and machine names: none, in source, build presets, editor configuration and helper scripts alike. Confirm no loggers, tracers, profiling hooks, dead code or commented-out code. Confirm every dependency is pinned to an exact version in one place, that platform-specific code appears only in the shell entry point and the settings facility, and that the module search order is the one the session page gives. The README states the prerequisites with minimum versions, the exact commands per platform, every dependency's licence, and every deviation with its reason.

Checks REQ-BUILD-01, REQ-BUILD-02, REQ-BUILD-03, REQ-BUILD-04, REQ-BUILD-05, REQ-BUILD-06, REQ-BUILD-07, REQ-BUILD-08, REQ-BUILD-09, REQ-BUILD-10, REQ-BUILD-11.

## V-S2 Layering, threading and the contracts with no runtime signature

These rules decide whether the application survives a chatty device, and none of them can be observed from outside a running window. Read the code against them.

**Layering.** Views draw only from models and their own transient state, and make no SDK call while drawing; a view that lacks something marks the model dirty and draws the cached value. Models are plain data holding SDK references that only a refresh reads through. Services own the instance, the worker, the readers and the settings. Views notify each other only through the shared selection identity, the device registry and the dirty flags, never by calling one another. The tree is drawn from the node model with no SDK call, and every row's needs are in the node's cached display state. The node record and the one walker that builds it per refresh match the model page. The device registry is keyed by connection string, holds the listed fields, and carries a version that increments on every add, remove, state change and device-reference change. A tab compares the identity version against the last one it handled and acts once per change, and a tab applying an externally changed identity does not republish it.

**Threads.** Every SDK mutation is a command on the one serialised worker queue. Readers are one thread per shown signal that make no SDK call other than reading, with a bounded buffer that drops the oldest when full and is drained under the lock once per frame. A stopped reader is handed to the reaper, which joins it with its bound and only then releases the signal reference; the interface thread never joins a reader; a thread is never forcibly terminated. The refresh reconciles the readers before it releases the old model's references and installs the new one. Memory per reader is bounded by the buffer cap plus the window and nothing in streaming grows with time.

**Events.** The application subscribes exactly once at start-up to the instance-wide core event. A handler reads only the event name and parameters, sets a flag, wakes the interface thread and returns; it never reads the graph, never blocks and never captures a view. Property value events set the property flag only from the selected component's own event and are ignored at the instance level. `TypeAdded` and `TypeRemoved` set no flag. At most one refresh runs per frame, at its start. A refresh requested while a command is in flight waits for the completion.

**Value shapes no test device produces.** Read these rows of the value-type tables in the code, since nothing at the window reaches them: a list of scalars as a text field of separated values, parsed per element with a message when one does not parse; a list or dictionary as the read-only "N items" summary with an Inspect button, never written; a ratio as two integer fields with a non-zero denominator; a complex number as two float fields; an enumeration as a combo of its type's values. Confirm the value tree renders a list as one row per element labelled with its index, a dictionary or struct as one row per entry, and a nested container as an expandable node open one level deep, the only arm reachable at the window being the scalar one a callable returns. Confirm the last-value formats for complex, range, binary and text samples, the struct arm being the only one the test devices reach. Confirm the tree walks sub-devices recursively and that the Live View tree projects them, the helper's device reaching only the first level.

**Rules the test devices cannot reach.** The reference module allows one nested function block, so an instance host never has more than one section: read in the code that sections are separated by splitters whose positions persist per host and come back when the host is selected again, and that an instance-section entry is dropped when its host is shown with a different section count. Nothing the SDK ships makes a device vanish from the instance without a disconnect: read that such a device's entry becomes Unreachable and starts the retry schedule, with presence decided by the device object's identity and never by the connection string its info reports. No test device has an output that gains a domain signal after having none: read that the pool replaces a feed's reader with one of the other kind when the descriptor moves it across, emptying the feed, so the chart switches modes without the signal being reselected.

**Failures.** Every element taken from an SDK collection and every object taken from a property value is queried for the interface before it is used. No guarded failure is discarded without reporting: there is no catch-all that swallows. The sole exception is a reader join that times out during shutdown, which is abandoned silently because the error surfaces are already gone; confirm the code takes that path only there. Confirm the discovery failure path routes to the error dialog and leaves the list unchanged.

**Callables.** The declared-argument paths are exercised at the window in V-05. Two rules cannot be reached with the shipped devices, so read them in the code instead: that a callable with no declared arguments is invoked with nothing and on click, without a dialog opening first, every no-argument callable the test devices declare being marked not visible; and that an argument list holding anything that is not an argument description leaves the callable disabled with the reason in its tooltip and never invoked.

Checks REQ-ARCH-01, REQ-ARCH-02, REQ-ARCH-03, REQ-ARCH-04, REQ-ARCH-07, REQ-ARCH-08, REQ-ARCH-10, REQ-ARCH-11, REQ-ARCH-13, REQ-ARCH-14, REQ-CHART-17, REQ-DEV-15, REQ-DEV-22, REQ-EVT-03, REQ-EVT-04, REQ-EVT-05, REQ-EVT-07, REQ-EVT-08, REQ-EVT-09, REQ-EVT-10, REQ-PROP-UX-04, REQ-PROP-UX-08, REQ-PROP-UX-09, REQ-PERSIST-06, REQ-PREV-02, REQ-PROPM-07, REQ-PROPM-08, REQ-PROPM-09, REQ-SESS-02, REQ-SESS-03, REQ-SESS-09, REQ-STRM-01, REQ-STRM-05, REQ-STRM-02, REQ-STRM-03, REQ-STRM-12, REQ-STRM-16, REQ-TREE-01, REQ-TREE-02, REQ-TREE-03, REQ-TREE-10, REQ-TREE-11, REQ-TREE-UX-01, REQ-LIVE-02.

## V-S3 Theme and asset discipline

Search the tree for colour literals: every colour drawn is a token from the theme table referenced by name, and no other colour literal exists in either theme. Confirm Roboto Medium ships with the application, that it is registered from the shipped copy rather than looked up among the system's installed fonts, and that no asset is read at run time from anywhere but what the application ships. Confirm the README names the font's licence.

Checks REQ-SHELL-06, REQ-SHELL-11.

---

# Tier 2 — Headless

Seeded settings, launch, capture, close. No interaction.

## V-H1 Start-up, shutdown and idle

Write a settings file holding only the persisted device list with `daqref://device0`. Launch the application, wait five seconds, and confirm from a capture of the window that the Devices tab shows the device Connected, which proves the worker runs, that results reach the interface thread, and that the module search order found the reference module. Over a further ten seconds with no chart drawing samples, confirm the application runs no timer of its own, keeps no thread of its own awake and polls nothing. A thread blocked on a queue or an event is not awake; the worker and the reaper are required to exist and are expected to be sitting there. Measure the process twice: with no device connected its processor time is not measurably above zero, and with the reference device connected whatever remains is the SDK's own acquisition threads, which the shell's idle rule excludes and the application cannot remove. Then close the window and confirm the process has exited within the join bound.

This is the minimum proof that the application works at all, and it must pass before any other step is attempted.

Checks REQ-SESS-01, REQ-SESS-04, REQ-ARCH-05, REQ-ARCH-09, REQ-ARCH-12, REQ-SHELL-19.

## V-H2 The settings store

After V-H1, inspect the settings store without launching again. It is in a per-user configuration directory under `openDAQ/Explorer`, at the exact path the implementation's README states for this platform. Splitter positions are fractions, not pixel counts. Tree state stores expanded and collapsed path keys; property group state stores collapsed groups only. Path keys use a separator that cannot occur in a name or a connection string, and a device's root segment is its connection string.

Confirm the application wrote nothing else anywhere: no log, trace or profile file, and no file outside the settings store and files the user explicitly saved.

Seed a key with a value that does not parse, an unknown key, and then a file that cannot be read at all. In order: the bad value yields the default, the unknown key is ignored and preserved across the next write, and the unreadable file is renamed aside with a `.corrupt` suffix with defaults loaded and one report through the error dialog. Confirm the write is atomic, by inspection of the write path if the stack's facility does not guarantee it.

Seed expansion, group and instance-section entries for a device that is neither connected nor in the persisted list, launch, and confirm on the next write that the expansion entries are gone while the group and instance-section entries survive, those two being keyed by a global id that names no device the application can resolve.

Checks REQ-PERSIST-01, REQ-PERSIST-02, REQ-PERSIST-03, REQ-PERSIST-04, REQ-PERSIST-06, REQ-PERSIST-07, REQ-ARCH-15, REQ-TREE-04, REQ-TREE-07.

---

# Tier 3 — Interactive

## V-01 First launch

Start the application with an empty settings store and capture the first frame it draws: the Devices tab shows the centred text "Scanning for devices…" and no glyph. Discovery of local devices can finish in well under a second, so a capture taken after a fixed delay will miss the overlay entirely; the check is on the first frame, not on a timer. The list then fills with the devices discovery found on this machine, which include the simulator and both reference devices and may include anything else answering on the network, so the summary count is not a fixed number to assert. Rescan and Add device are enabled. The theme is Dark. Checks REQ-SHELL-01, REQ-SHELL-02, REQ-SHELL-07, REQ-DEV-09, REQ-DEV-10, REQ-DEV-01.

## V-02 Connect, disconnect and rescan

Click Connect on the `daqref://device0` row. It moves through Connecting to Connected with the green check within a second, its name changes to `RefDev0`, and the summary count updates. No "view only" suffix is shown. Hovering the state glyph names the state. Connect `daqref://device1` the same way. Checks REQ-DEV-12, REQ-DEV-13, REQ-DEV-15, REQ-DEV-04, REQ-DEV-03, REQ-SESS-05.

Click Add device, type `daqref://device0`, click Connect. No second row appears: rows are keyed by connection string and the persisted and discovered entries are one row. Checks REQ-DEV-18, REQ-DEV-19, REQ-DEV-05.

Click Connect on the simulator row. It connects like the others. Checks REQ-DEV-11.

Note the row order: persisted devices in their persisted order, then the rest by name, and no row moves while its state changes. Click Rescan: it is disabled while the scan runs, connected devices stay connected and keep streaming, no row changes state, and the merge adds nothing twice. Checks REQ-DEV-06, REQ-DEV-20, REQ-DEV-21, REQ-SESS-07.

Disconnect `daqref://device1`. The row returns to Disconnected and stays in the list, the tree drops its subtree, and its readers were stopped before the device left the instance. Reconnect it. Checks REQ-DEV-16, REQ-SESS-06.

## V-03 Connection error

Click Add device, type `daq://192.0.2.1`, click Connect. After the SDK's timeout the row returns to Disconnected and the error dialog opens with the connection string on the first line and the SDK's message below it. Copy works. The failed attempt wrote nothing to the persisted list. Switch to another tab before dismissing a second such error: it is shown regardless of the active tab, and several errors queue and appear in order. Checks REQ-DEV-14, REQ-SHELL-20, REQ-SHELL-21, REQ-SESS-12.

## V-04 Configuration tree, selection and identity

Open the Configuration tab. The tree shows `RefDev0` and the second reference device in Accent, each with a Channels folder holding `RefCh0` and `RefCh1` with green dots, each channel expanding to its `AI` signal with its own dot, and no Function blocks folder because there are none yet. A status dot's tooltip names the status and message that set its colour. The toolbar is disabled until a node is selected. Checks REQ-TREE-UX-01, REQ-TREE-UX-02, REQ-TREE-UX-03, REQ-CFG-03, REQ-SHELL-13.

Click a row: the selection band spans the full row width regardless of indentation and the Accent device names and triangles stay visible on it. Click a disclosure triangle: expansion toggles without changing the selection. Double-click a row: expansion toggles. Select the Channels folder, then a signal: the editor reads "Folders have no properties" and "Signals have no properties" and loads no form. Checks REQ-TREE-UX-04, REQ-TREE-UX-07.

Select `RefCh0` under the second device. Switch to Live View and back: the same node is selected, not the identically named channel of `RefDev0`. Checks REQ-TREE-UX-06, REQ-TREE-08, REQ-TREE-09, REQ-LIVE-06.

Select a connected device row on the Devices tab: the Configuration and Live View tabs follow it. Disconnect it: the published selection is cleared. Checks REQ-DEV-28, REQ-DEV-29.

Select `RefDev0`. The mode combo shows the device's current mode under its SDK name. The Lock toggle reads "Lock". Status is disabled and reads "Status", because the reference device reports no statuses. Select `RefCh0`: Status reads "Status: Ok" in green. Click the Active toggle: it reads "Active" in the Ok pair, writes on the worker, and the tree dot and the previews follow on the next refresh. Toggle it back. Checks REQ-CFG-04, REQ-CFG-05, REQ-CFG-11, REQ-CFG-09.

## V-05 Property edits

Select `RefCh0` of `RefDev0`. The header reads "Properties". The rows are the component's visible properties in the device's order. Frequency shows a float field with unit. Set Frequency to 100 and press Enter: the field shows busy, then 100, re-read from the device. Set Amplitude to 1000: the field clamps to the maximum with an inline message saying so. Toggle a bool property and watch it commit. `TestReadOnly` renders read-only in ReadOnlyText on Field, visibly distinct from a disabled field, with the reason in its tooltip. `CustomRange` renders as a group with typed fields. Waveform renders as a combo of its selection entries and writes the index its integer type expects, its selection values being a list. Select a simulator channel: `SampleRate` is also an integer property with selection values, but backed by a dictionary, so the combo shows the entries and writes the chosen key rather than an index. These are the only two selection backings the test devices expose. Checks REQ-PROP-UX-01, REQ-PROP-UX-02, REQ-PROP-UX-04, REQ-PROP-UX-05, REQ-PROP-UX-06, REQ-PROP-UX-07, REQ-PROP-UX-11, REQ-PROPM-01, REQ-PROPM-02, REQ-PROPM-05, REQ-PROPM-06, REQ-PROPM-07, REQ-PROPM-11, REQ-SHELL-10, REQ-SHELL-16, REQ-SHELL-22.

The next two paragraphs need the other client, so run them against the helper's `RefDev0`, connected with its `daq.nd://` string. Right-click the Frequency row. The metadata menu lists type, value, default, min, max, unit and description as non-clickable items. While it stays open, have the other client change Frequency: the text under the pointer does not change. Checks REQ-PROP-UX-10, REQ-SHELL-26.

Start typing in Frequency without pressing Enter, then have the other client change Amplitude. Amplitude updates; the Frequency field keeps the typed text; the tree does not rebuild, because property value events are not acted on at the instance level. Press Escape: the edit is discarded. Checks REQ-PROP-UX-05, REQ-PROPM-03, REQ-PROPM-04, REQ-PROPM-10, REQ-EVT-06, REQ-EVT-07.

The channel's `ResetCounter` and `GetAndSetCounter` report themselves not visible and the visible set is not empty, so neither appears anywhere in the form. Checks REQ-PROP-UX-02, REQ-PROPM-02.

Select `RefDev0`. The `Protected` property renders as a collapsible group with a full-width header in Accent and a disclosure triangle, its rows nested one indent level. Collapse it; it stays collapsed across a restart. Checks REQ-PROP-UX-03, REQ-PROPM-07.

Inside the group, `Sum` and `SumList` render as full-width buttons labelled with the property name and a trailing ellipsis, because both declare arguments. A callable's own read-only flag does not disable it; only a view-only or locked device does. Click `Sum`: the dialog opens first, with one typed field per declared argument. Enter 3 and 4 and press Call: the outcome appears beneath the fields as a value tree holding 7, and Call can be pressed again with different values. Enter text in an integer field and press Call: the call does not happen and the offending field is marked. Click `SumList` and enter a comma-separated list: its single declared argument is itself a list and is passed as one list, not spread across arguments. Invoking neither reloads the form. Checks REQ-PROP-UX-08, REQ-PROP-UX-09, REQ-PROPM-08, REQ-PROPM-09.

Lock the device and confirm both buttons render read-only; unlock it.

Select a component with no properties: the editor reads "No properties".

## V-06 Preview

With `RefCh0` selected the third column reads "Preview" and shows, under a History control reading 0.5 s, one chart for `AI0` with a sine trace, the series name top-left in TextDim, and the cursor with readout when hovered. Change Frequency again: the trace changes shape without the chart blanking. Pick 5 s from the History dropdown: the time axis widens to five seconds and the trace keeps running without its reader restarting. Toggle ClientSideScaling on the channel: the signal's descriptor changes and the chart keeps updating, refilling under the new descriptor without being reselected. Checks REQ-PREV-01, REQ-PREV-07, REQ-PREV-09, REQ-CHART-03, REQ-CHART-05, REQ-CHART-11, REQ-STRM-06.

## V-07 Function blocks and instances

With `RefDev0` selected click Add function block, choose Statistics, accept. The tree gains a Function blocks folder with the new block and its Input port. Select it. The column reads "Instances & Previews" with "+ Add instance", and one Trigger instance has been created automatically with its input connected to `AI0`. Its section shows the port row and a chart. Checks REQ-CFG-06, REQ-TREE-UX-01, REQ-PREV-01, REQ-PREV-03, REQ-PREV-05.

Click "+ Add instance". The reference module allows one nested block, so the error dialog opens with its message and the single Trigger stays, without a "✕" because it is the last one. Checks REQ-PREV-02, REQ-PREV-04, REQ-SHELL-20.

In the first instance's port combo choose `RefCh1 / AI1`. The chart continues; the label reads the new source. Choose "— (not connected)": the Trigger's input port declares that it requires a signal, so its name turns to ErrText. Checks REQ-PREV-05, REQ-PREV-06.

Add a StructDecoder block and connect its input to `AI0`, whose samples are not structs. The block reports ComponentStatus Error with the message "Failed to configure output signals: Invalid sample type", alongside a second status named InputStatus. Its tree dot turns DotRed with a tooltip naming the status and message that set the colour, and the Status button reads "Status: Failed to configure output signals: Invalid sample type" drawn in the Err pair, the message coming from ComponentStatus because that is the primary status when present. Click it: the Info dialog opens on its Statuses tab with each value in its severity tone. This is the only way the test devices produce a non-Ok status. Checks REQ-SHELL-09, REQ-TREE-UX-03, REQ-CFG-11.

With the Statistics block and its auto-created Trigger instance still in place from the paragraphs above, add FFT, Classifier, Scaling and Power blocks. `RefDev0` then exposes, with that instance present, nine value signals; without the Statistics block and its instance it exposes six and the line below never appears. Select the device. The column shows the first eight in tree order under a line reading "Previewing 8 of N signals". Checks REQ-PREV-08.

Select the Statistics block and click Remove function block. A confirmation names it. After accepting, the selection moves to `RefDev0` and the folder disappears. Checks REQ-CFG-07, REQ-CFG-12.

## V-08 Remote structure change

Connect this application to the helper server with its `daq.nd://` string. A device reached over OPC UA is never told that another client added a function block: its function block list stays empty and no core event arrives, so the step cannot be run over that transport. Expand a node and select one. Have the helper add a Scaling function block to `RefDev0`. Within 100 ms the tree shows it without any action in the application, a preview chart that was open kept running with its reader, and no node's expansion state was reset by the rebuild. Checks REQ-EVT-01, REQ-EVT-02, REQ-SHELL-18, REQ-TREE-05, REQ-TREE-06, REQ-STRM-11.

## V-09 Operation mode and lock

Select `RefDev0`, click Lock. The toggle reads "Unlock" in the Warn pair, the editor header reads "Properties — locked", and every field is read-only, all of it applied on the refresh that followed the write. The mode combo still works. Click Unlock; everything re-enables. Checks REQ-CFG-05, REQ-CFG-03, REQ-CFG-14, REQ-PROP-UX-01.

## V-10 Save and load

Click Save…, choose a file, and confirm the busy dialog is shown while the save runs. With the reference device that may be a single frame, too short to judge by eye and short enough that a capture can land as the dialog closes, so confirm it from the window's own record of the dialog existing during the operation, and check its contents in a capture taken with the operation held open. Change Frequency on `RefCh0`, then Load… the saved file. Frequency returns to the saved value and the tree is intact. Checks REQ-CFG-08, REQ-SHELL-17, REQ-SESS-13.

## V-11 Live View

Open Live View. The tree shows both reference devices, their channels and their signals, with no folders, no input ports and no domain signals. A click selects; the triangle or a double click toggles expansion; clicking a channel selects the first value signal beneath it; clicking a device selects nothing. Select `AI0` of `RefDev0`. Checks REQ-LIVE-02, REQ-LIVE-03, REQ-LIVE-04.

The time chart fills with a sine. Its axis shows absolute time with two fixed end labels whose positions never move, ticks travelling right to left, and the newest sample at the right edge; the readout's time matches the wall clock, which is the domain origin and tick resolution applied correctly. The value axis follows the data with a margin and does not collapse on a flat signal. Drag inside the plot and right-click it: nothing pans, zooms, box-selects or opens a menu. Checks REQ-CHART-01, REQ-CHART-07, REQ-CHART-08, REQ-STRM-08, REQ-STRM-09.

Set History to 20 s. Once the window fills, the trace is drawn from a decimated series and the cursor snaps to the nearer of a column's minimum and maximum; no per-sample markers appear on this synchronous channel at any history length. Checks REQ-CHART-09, REQ-CHART-10, REQ-STRM-13.

The spectrum shows "Collecting samples…" with progress, then a spectrum with the peak marker at the channel's Frequency and a level near -6 dBFS, the default Amplitude being half the channel's full scale; a frequency that falls between two bins reads up to about a decibel lower. The frequency axis runs from 0 to Nyquist and the level axis is fixed to the range set. Hover both charts: the cursor snaps and the readouts show time and value, frequency and level, with units, and nothing drawn leaves the plot area. Set the range to -60 and 0; a lower limit at or above the upper one is rejected with an inline message; Reset restores -100 and 0. Set Lines to 256: the spectrum recomputes with visibly coarser bins, the previous spectrum stays on screen until it does, and the peak stays at the channel's Frequency. Type 300 into Lines: the field shows 256. Both axes label round values, never the data's own ends, and the range fields read back exactly as typed. Checks REQ-LIVE-08, REQ-LIVE-09, REQ-LIVE-10, REQ-CHART-04, REQ-CHART-06, REQ-CHART-12, REQ-CHART-13, REQ-CHART-14, REQ-CHART-15, REQ-CHART-19, REQ-CHART-21, REQ-STRM-14, REQ-STRM-15.

Switch to the Configuration tab and back: the charts show current data immediately, because a hidden tab keeps its models and its readers running. Checks REQ-SHELL-05.

Go back to Configuration and select `RefCh1`. Return to Live View: `AI1` is selected. Checks REQ-LIVE-06, REQ-TREE-09.

## V-12 Theme

Switch the theme combo to Light. Every surface, chart, glyph and status colour changes at once to the light column; nothing keeps a dark colour. Switch back to Dark: the same in reverse. Checks REQ-SHELL-07, REQ-SHELL-08.

## V-13 Connection loss

Connect to the helper server with its `daq.nd://` string, then stop the helper. The transport matters: a device reached over OPC UA reports no connection statuses at all, its status container staying empty even after the server dies, so REQ-SESS-08 has nothing to derive from and this half of the step cannot be run that way. The device row moves to Reconnecting with the orange ring, its state derived from the device's connection status container; the Configuration toolbar and editor for it disable and the header gains "— reconnecting"; its charts keep their readers and draw the connection-lost band over their last content. A streaming status of "Removed" does not change the row state. While it is down, no error dialog opens for the reads the refresh cannot make. Restart the helper on the same port. The row returns to Connected and the charts resume without blanking. Checks REQ-DEV-23, REQ-DEV-24, REQ-DEV-27, REQ-CFG-13, REQ-LIVE-11, REQ-STRM-04, REQ-STRM-07, REQ-CHART-20, REQ-SESS-08.

The SDK keeps reconnecting for an unbounded time, so the Unreachable path is exercised differently: persist an unreachable address such as `daq://192.0.2.1` and restart. Its row becomes Unreachable with a countdown derived from the scheduled time, the intervals between attempts grow, and hovering its glyph shows the last error. Click its state glyph: the countdown resets and a retry happens at once. Click Disconnect: the countdown stops, the row returns to Disconnected and the address is removed from the persisted list, so the next launch does not try it again. Checks REQ-DEV-25, REQ-DEV-26, REQ-DEV-17, REQ-SESS-10, REQ-SESS-11.

## V-14 Restart

Resize the window, drag every splitter, collapse a tree node and a property group, set a spectrum range, a Live View history and a line count, pick the Light theme, select `AI1` of the second device, and close the application. A splitter refuses to drag a pane below its minimum, and every divider is one separator width wide and turns Accent on hover and while dragged. The window refuses to shrink below the minimum size. Start it again. The window geometry, tab, theme, splitters, expansion, group state, range, history, line count and selection are restored, the selection lands on the second device's signal and not on the identically named one, and both reference devices reconnect on their own. Checks REQ-SHELL-03, REQ-SHELL-04, REQ-SHELL-28, REQ-SHELL-29, REQ-TREE-UX-05, REQ-PROP-UX-03, REQ-LIVE-05, REQ-DEV-07, REQ-DEV-08, REQ-PERSIST-05.

## V-15 Shutdown under load

Add `daq://192.0.2.1` and, while it is Connecting, close the window. The application exits within the join bound. Start a rescan and close during it. Same result. Checks REQ-ARCH-06, REQ-ARCH-12.

## V-16 Array mode, value mode and the reader kinds

Select `RefDev0` and set `EnableCANChannel` to true. The tree gains the channel `refcanch` with the signal `CAN`, whose samples are structs. Select it. The preview shows value mode, not a chart: the series name in TextDim, the last value at one and a half times the base text size with one "field: value" line per struct field, and beneath it the time of that value. A line too wide for the panel is ellipsised. On Live View the same signal shows value mode in the upper slot. Checks REQ-CHART-16, REQ-CHART-17.

Add an FFT function block to `RefDev0` and connect its input to `AI0`. Its output signal's descriptor has one dimension, so it draws in array mode: the newest sample as a curve over the dimension, the dimension's labels on the x axis with its name and unit as the axis label, the value unit on the y axis, the x axis fixed to the dimension's range, the y axis scaling as in time mode, and the cursor snapping to the nearest point with the dimension's values in the readout. There is no peak marker. Checks REQ-CHART-18.

Select the FFT output on Live View, then remove the FFT block from the Configuration tab. The selection clears, the reader stops, and both charts read "Signal no longer available". Checks REQ-LIVE-07, REQ-LIVE-12.

Select `AI0` on Live View and change `GlobalSampleRate` on `RefDev0`. The rate estimate follows within a second: the time chart keeps its window and the spectrum's frequency axis rescales to the new Nyquist frequency on the next spectrum, with the readout units following. Checks REQ-LIVE-13, REQ-STRM-10.

## V-17 Dialogs, popups and the keyboard

Click Info… on a device, a signal and a channel in turn. The dialog is titled with the component's name and shows only the tabs that have content, in order: Attributes, Statuses, Device info, Connections, Domain, Descriptor. The test devices advertise no server capabilities, so the Connections tab is absent on all of them; the Descriptor tab appears only for a signal and shows its domain signal's descriptor beside its own. Statuses show each value in its severity tone with its message. Every table wraps rather than clips and every key and value is copyable on its own. While the dialog is open on a component of the helper's device, have the helper remove that component: the dialog closes itself without an error. Checks REQ-CFG-10, REQ-SHELL-24, REQ-SHELL-27.

While any dialog is open, confirm every control that opens another is disabled, so dialogs never stack. Press Escape: the topmost dialog closes. Open a context menu: it draws on Panel, highlights the hovered item in Accent, shows disabled items in TextDisabled, and closes on Escape or a click outside. In the property form, press Enter to commit a field and Tab and Shift+Tab to move between fields. Checks REQ-SHELL-23, REQ-SHELL-25, REQ-SHELL-30.

## V-18 Visual check against the wireframes

For each tab, seed the settings file so the application opens on that tab with `daqref://device0` persisted and, for Configuration and Live View, `RefCh0` or `AI0` selected. Launch, wait five seconds, and for Live View until the spectrum has collected its first full window, then capture the window and close. Compare each capture with the corresponding wireframe in the shell, Devices, Configuration and Live View pages: the same regions in the same places, the toolbar's three groups and their two separators as drawn, the state glyphs and status dots present, each glyph matching the glyph sheet and each meaning drawn with one glyph throughout, the device row's name and connection string as separate elements with the button fully visible and long text ellipsised, the chart with its series name, and text legible at the base size with rows of plain text at the text height plus its padding, and rows carrying a button tall enough that the button is not pinched.

Repeat once with the theme pinned to Light. Then capture the Configuration and Live View tabs once more with the pointer placed inside a chart, and confirm the cursor line, the marker and the readout with units appear on the time chart and on the spectrum. Move the window to a display with a different scale factor: every size, padding and stroke is re-applied at the new factor and nothing is a raw pixel count.

Confirm the application's icon appears on the window, in the task switcher and on the executable in the platform's file browser, that it is the shipped artwork rather than a default, and that it is legible against both a light and a dark system background at the smallest size the platform uses.

Any region that is missing, overlapping or unreadable is a failure even when the functional steps passed. Checks REQ-SHELL-12, REQ-SHELL-14, REQ-SHELL-15, REQ-SHELL-31, REQ-DEV-02, REQ-CFG-01, REQ-CFG-02, REQ-LIVE-01, REQ-CHART-02.

## V-19 Coverage check

Every requirement id defined in this specification is checked by at least one step above, and no step cites an id that does not exist. Confirm both, so that a requirement added later cannot silently go unchecked:

```sh
grep -ohE '^\*\*REQ-[A-Z-]+-[0-9]+' docs/03-ux/*.md docs/04-architecture/*.md docs/06-build-and-run.md \
  | tr -d '*' | sort -u > /tmp/defined
grep -ohE 'REQ-[A-Z-]+-[0-9]+' docs/05-validation.md | sort -u > /tmp/checked
comm -23 /tmp/defined /tmp/checked   # requirements no step checks — must be empty
comm -13 /tmp/defined /tmp/checked   # ids cited but not defined — must be empty
```
