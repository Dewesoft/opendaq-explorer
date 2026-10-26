# 04 Architecture — Session

Requirement area: `REQ-SESS`

The session owns the one openDAQ instance and the registry of devices the application knows about. It is the only place that connects, disconnects, discovers or retries, and the Devices tab is a view of it. The user-facing rules are in the [Devices page](../03-ux/01-devices.md); this page defines the data and the sequences behind them.

## Instance

**REQ-SESS-01** One instance is created at start-up before any view exists and lives until shutdown. Modules are searched at the directory named by the `OPENDAQ_MODULES_PATH` environment variable when it is set, and otherwise wherever the SDK looks by default, which already covers the executable's own folder and the directories beneath it. Naming that folder as an earlier entry of its own only loads every module a second time.

## Device registry

**REQ-SESS-02** The registry is a list of entries keyed by connection string. Each entry holds: the display name, from discovery or, once connected, from the device's info; the state, one of Disconnected, Connecting, Connected, Reconnecting, Unreachable, Disconnecting; whether it is in the persisted list; whether the last discovery reported it; the view-only flag; the device reference while connected; the last error message; and the retry schedule while Unreachable.

**REQ-SESS-03** The registry has a version that increments whenever an entry is added, removed, or changes state or device reference. The Devices tab redraws from the registry every frame; the other tabs treat a version change as a refresh trigger.

## Start-up sequence

```mermaid
sequenceDiagram
    participant UI as Interface thread
    participant W as Worker
    participant SDK
    UI->>UI: load persisted list, entries → Connecting
    UI->>W: reconnect each entry in order
    loop per persisted entry
        W->>SDK: connect(connection string)
        SDK-->>W: device or error
        W-->>UI: result → Connected, or Unreachable with schedule
    end
    UI->>W: discover
    W->>SDK: available devices
    SDK-->>W: device infos
    W-->>UI: merge into registry
```

**REQ-SESS-04** Persisted entries are created in the Connecting state before the worker starts. The worker connects them one at a time in list order, then runs discovery. Rescan is refused while this sequence is in flight.

## Connect

**REQ-SESS-05** A connect command calls the SDK once with the entry's connection string unchanged. On success the entry stores the device reference, updates its name from the device info, determines view-only from the `daq.ns://` prefix or from the absence of a Configuration protocol among the advertised capabilities, with no capabilities meaning configurable, and moves to Connected. On failure the entry stores the message and moves to Disconnected for a manual attempt or to Unreachable with a schedule for an automatic one.

**REQ-SESS-06** A disconnect command first moves the entry to Disconnecting and increments the registry version, so the refresh that follows drops the device from every model and reconciles the readers. Only then does the worker remove the device from the instance. The entry ends Disconnected, keeping its name and discovery flag.

## Discovery

**REQ-SESS-07** Discovery results merge into the registry: an existing entry keeps its state and gains the discovered flag and, when not connected, the discovered name; a new connection string becomes a Disconnected entry; an entry that was only discovered and is no longer reported is removed; persisted or connected entries are never removed by discovery.

## Connection status

**REQ-SESS-08** A connected entry's state is derived from the device's connection status container on every refresh: any status "Reconnecting" makes the entry Reconnecting; the configuration status "Unrecoverable" makes it Unreachable and starts the retry schedule; otherwise the entry is Connected. A streaming status of "Removed" changes nothing at the entry level. While an entry is Reconnecting, a read of its device's graph that fails during a refresh opens no error dialog: the entry's state already reports the loss, and the models keep that device's part as it was last read in full. Some reads still succeed from the SDK's local copy after the link drops, so keeping only the values that failed would mix old structure with new.

**REQ-SESS-09** A connected device that disappears from the instance without a disconnect command, for example because the server removed it, makes its entry Unreachable and starts the retry schedule. Presence is decided by the device object's identity, its global id or the reference itself, never by the connection string the device's info reports: a real device reports a different string than the one it was connected with.

## Retry

**REQ-SESS-10** An Unreachable entry retries after 2, 4, 8, 16 and 32 seconds, then every 60 seconds. A retry is a command on the worker that removes the failed device object if it is still in the instance and then makes one connect call with the connection string unchanged, exactly like a first connect. A removal that fails is recorded as the entry's last error and does not prevent the connect call. Success moves the entry to Connected and clears the schedule. Failure records the message and advances the schedule. A manual Connect runs a retry immediately and resets the schedule to its first interval. A Disconnect cancels the schedule.

**REQ-SESS-11** The countdown shown by the Devices tab is derived from the scheduled time each frame; the schedule holds a time, not a counter.

## Persistence

**REQ-SESS-12** The persisted list is rewritten only by an explicit connect or disconnect command: a connect that succeeds appends the connection string if absent, a disconnect removes it. A failed attempt writes nothing, so a mistyped string is not remembered. Nothing else writes the list.

## Configuration load and save

**REQ-SESS-13** Loading applies the file text to the target device on the worker, under the blocking busy dialog, and is followed by a refresh. Saving serialises the device's configuration on the worker and writes the file. Both report failure through the error dialog with the SDK's message.
