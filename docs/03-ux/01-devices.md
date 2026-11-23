# 03 UX: Devices tab

Requirement area: `REQ-DEV`

The Devices tab is where the user finds devices and connects to them. Everything else in the application depends on the set of connected devices this tab manages. The tab shows one list: every device the application knows about, whether persisted from a previous session, found by discovery, or typed in by the user, each with its connection state and one button that changes it.

## Layout

![Devices tab wireframe](../figures/wire-devices.svg)

**REQ-DEV-01** The tab is a toolbar over a list. The toolbar holds, left to right, a Rescan button, an "Add device…" button, and a right-aligned summary reading "N devices, M connected". The list fills the rest of the tab and scrolls.

**REQ-DEV-02** Each row shows, left to right: the state glyph, the device name in Text, an optional state text in TextDim, the connection string in TextDim, and a right-aligned button reading Connect or Disconnect. The name and connection string are separate elements so identity and address read as two things. Long names and strings are ellipsised so the button is always fully visible.

**REQ-DEV-03** The state glyph is Connected, Disconnected, Reconnecting or Unreachable from the glyph sheet. Hovering it shows a tooltip with the state name and, for Unreachable, the last error message and that clicking it retries now. A row whose operation is in flight has no glyph of its own: while Connecting it shows the Disconnected glyph and while Disconnecting the Connected one, and its tooltip and state text name the operation.

**REQ-DEV-04** The state text is empty for Connected and Disconnected, "Connecting…" or "Disconnecting…" while an operation is in flight, "Reconnecting…" while the SDK is restoring a lost connection, "Unreachable, retrying in N s" while the application waits to retry, and "view only" appended in TextDim for a connected device that cannot be configured.

## Ordering and identity

**REQ-DEV-05** Rows are keyed by connection string. Two rows never share one. A device that is both persisted and discovered is one row.

**REQ-DEV-06** Rows appear in this order: devices from the persisted list in their persisted order, then every other device sorted by name. A row keeps its position while its state changes, so nothing jumps under the pointer. A device the user connects joins the end of the persisted section at that moment, leaving the sorted one: that is the only move a row ever makes, and it follows the user's own action rather than happening under the pointer. A device the user disconnects leaves the persisted list but keeps its row where it is for the rest of the session; the next launch sorts it with the others.

## Start-up

**REQ-DEV-07** Devices from the persisted list appear the moment the tab is first drawn, before any network activity, each in the Connecting state. The user sees immediately which devices the application remembers.

**REQ-DEV-08** The start-up reconnect makes one connection attempt per persisted device, in list order, one at a time, on the worker. A success moves the row to Connected. A failure moves it to Unreachable with the retry schedule described under connection loss. Start-up failures never open the error dialog; the row and its tooltip carry the reason.

**REQ-DEV-09** Discovery runs once the start-up reconnect has finished. Its results are merged into the list: a connection string already present keeps its row and state, a new one is added as Disconnected. A device that a later discovery no longer reports keeps its row if it is persisted or connected and is removed otherwise.

**REQ-DEV-10** While a discovery or the start-up reconnect is in flight and the list is empty, the list area shows the centred text "Scanning for devices…" in TextDisabled. When the list is not empty, no overlay is shown; the Rescan button shows its busy state instead and the rows stay usable.

## Connecting

**REQ-DEV-11** Connecting calls the SDK once with the connection string exactly as the row holds it. The application never enumerates a device's capabilities before connecting, never derives, rewrites or ranks endpoints, and never tries a second string after a failure. openDAQ resolves connection strings; the application passes them through.

**REQ-DEV-12** The Connect and Disconnect button and the state glyph both trigger the operation for that row. An Unreachable row is the one exception, because it needs both a way to retry at once and a way to stop: its button reads Disconnect and stops the retries, while its glyph retries. Clicking the name or the connection string selects the row without changing its state.

**REQ-DEV-13** While a connect or disconnect is in flight the row is in the Connecting or Disconnecting state: the button shows the busy indicator, is disabled, and the glyph hit region is inert. A second click is not possible until the operation resolves.

**REQ-DEV-14** A manual connect that fails returns the row to Disconnected and opens the error dialog titled "Connect failed: <name>" with the connection string on the first line and the SDK's complete error text below it.

**REQ-DEV-15** A device is view-only when its connection string begins with `daq.ns://`, or when, once connected, it advertises server capabilities none of which has the Configuration protocol type. A device that advertises no capabilities at all is treated as configurable: absence of information is not evidence of a missing protocol. The result is recorded on the row and consulted by the Configuration tab.

**REQ-DEV-16** Disconnecting removes the device from the instance on the worker. The row returns to Disconnected and stays in the list. Before the removal runs, every reader of that device's signals has been stopped by the refresh that the disconnect triggers.

## Persistence

**REQ-DEV-17** The persisted device list holds the connection strings of the devices the user has connected, in the order they were first connected. It is rewritten only when the user explicitly connects or disconnects a device: a connect that succeeds adds the string, a disconnect removes it, so disconnecting is how the user makes the application forget a device. A failed start-up reconnect, a failed retry, or a lost connection never removes a device from it.

## Adding a device

**REQ-DEV-18** "Add device…" opens a modal with one text field labelled "Connection string", a Connect button and a Cancel button. Connect is disabled while the field is empty. The string is used unchanged, with any scheme the SDK supports. A device added this way gets a row like any discovered device and is persisted, reconnected and retried under the same rules.

**REQ-DEV-19** If the typed connection string matches an existing row, the dialog does not add a second row; it connects the existing one.

## Rescan

**REQ-DEV-20** Rescan re-runs discovery and merges as at start-up. It is never destructive: connected devices stay connected and keep streaming, and rows only change state through their own operations.

**REQ-DEV-21** Rescan is disabled while a discovery or the start-up reconnect is in flight. A discovery already follows the reconnect, so pressing it then would do nothing.

**REQ-DEV-22** A discovery that fails outright opens the error dialog titled "Device scan failed" and leaves the list as it was.

## Connection loss

openDAQ tracks the connection state of every connected device and retries a lost connection by itself. The application reports that state and acts only when the SDK has given up.

```mermaid
stateDiagram-v2
    [*] --> Disconnected: discovered or added
    [*] --> Connecting: persisted, at launch
    Disconnected --> Connecting: Connect
    Connecting --> Connected: success
    Connecting --> Disconnected: manual attempt fails, error dialog
    Connecting --> Unreachable: automatic attempt fails
    Connected --> Reconnecting: SDK reports Reconnecting
    Reconnecting --> Connected: SDK reports Connected
    Reconnecting --> Unreachable: SDK reports Unrecoverable
    Unreachable --> Connecting: retry timer elapses, or glyph clicked
    Connected --> Disconnected: Disconnect
    Reconnecting --> Disconnected: Disconnect
    Unreachable --> Disconnected: Disconnect
```

**REQ-DEV-23** A connected device whose connection status container reports any status as "Reconnecting" is shown in the Reconnecting state. The application takes no action: the SDK is already retrying. The button still reads Disconnect and works.

**REQ-DEV-24** When the container reports "Connected" again, the row returns to Connected. Readers of the device's signals are not restarted; data resumes on its own.

**REQ-DEV-25** A device whose configuration status becomes "Unrecoverable", or whose automatic connection attempt fails, is shown as Unreachable and scheduled for a retry. Retries back off on the schedule defined in the session page, and each is a full connect attempt. The row counts down to the next attempt. Retrying stops on success or when the user clicks Disconnect, which returns the row to Disconnected.

**REQ-DEV-26** An Unreachable row's button reads Disconnect, so a device can always be stopped from retrying; a row is never left retrying with no way out. Clicking that row's state glyph retries immediately and resets the backoff to its first interval. That click is an automatic attempt and not a manual one: should it fail, the row stays Unreachable on a fresh schedule and no error dialog opens. The countdown itself is display only.

**REQ-DEV-27** A streaming status of "Removed" is not a device-level loss and does not change the row state. It concerns a single streaming source, and the signals it carried show their own placeholder in the charts.

## Selection

**REQ-DEV-28** Clicking a row selects it, highlighted with a translucent Accent band. For a connected device the selection is published as the shared selection identity, so the Configuration and Live View tabs select the same device. For a device that is not connected there is no component to identify and nothing is published.

**REQ-DEV-29** When the selected device is disconnected, or becomes Unreachable, the published selection is cleared.

## States

| Situation | What the user sees |
|---|---|
| First launch, no persisted devices, scan running | Overlay "Scanning for devices…" |
| Scan finished, nothing found | Centred text "No devices found. Use Rescan, or Add device… to enter a connection string." |
| Persisted devices, none reachable | Their rows in Unreachable with countdowns, no overlay, discovery results merged below |
| Scan failed | Error dialog, list unchanged |
| Device disconnects itself | Row moves to Reconnecting, then Connected or Unreachable, without user action |
| Two rows would have the same name | Both shown; the connection strings tell them apart, the names are not touched |
