# 02 Glossary

The rest of the specification uses these terms exactly as defined here. They describe how this application uses openDAQ; for what a concept is called in a particular SDK, see the tooling note in [AGENTS.md](../AGENTS.md).

## Concepts

**Instance.** The application's one openDAQ root object. It owns the module manager, the discovery mechanism, the context, and the root device under which every connected device appears. The application creates exactly one and keeps it for its lifetime.

**Context.** The instance's shared services: logger, scheduler, type manager, and the instance-wide core event. The application uses it only to subscribe to that event.

**Module.** A plugin library the SDK loads at start-up. Modules provide device drivers, client protocols, servers and function block types. The reference device module, the reference function block module and the client modules are what the application relies on.

**Discovery.** Asking the instance for the devices currently reachable. Returns a list of device infos. It can take several seconds and is never run on the interface thread.

**Device info.** What discovery reports about a device before connecting: name, model, serial number, connection string, and the server capabilities it advertises.

**Connection string.** The address the application hands to the instance to connect a device, for example `daq://…`, `daq.opcua://…`, `daq.ns://…`, `daq.nd://…`, or `daqref://device0` for the reference device. It is the device's identity in this application: the key of every map, the value persisted, the string reused on reconnect. Never derived, rewritten or ranked. `daq://` addresses a device by the identifier discovery reports for it, not by host, so it cannot be pointed at a machine; a device served on a known host is reached through that protocol's own scheme, such as `daq.nd://` for native streaming.

**Server capability.** One protocol endpoint a device advertises, with a protocol type of Configuration, Streaming, or both. A device none of whose capabilities include Configuration cannot be configured; the application shows it view-only.

**Device.** A connected component that owns channels, function blocks, sub-devices, signals, an operation mode and a lock state. A **sub-device** is a device nested in another device. A **pseudo-device** is what a native-streaming-only connection yields: signals with no channels, and no configuration.

**Channel.** A function block that represents a physical input or output. It has properties, input ports and output signals like any function block, but is shown as a channel, never as an instance host.

**Function block.** A processing unit with properties, input ports and output signals. A function block that can add child function blocks, or already has some, is an **instance host**; each child is an **instance**. A function block with none of that is a **leaf**.

**Function block type.** A template a device or host offers for adding a function block, identified by a type id with a human-readable name.

**Input port.** A slot on a function block that a signal can be connected to. A port may declare that it requires a signal.

**Signal.** A stream of samples produced by a channel, function block or device. A **value signal** carries measurement data. A **domain signal** carries the time base for a value signal; it is identified by a data descriptor that has a tick resolution. The application never plots a domain signal.

**Data descriptor.** Describes a signal's samples: sample type, unit, value range, rule, dimensions, and for domain signals the tick resolution and origin. A descriptor with one dimension describes a signal whose every sample is a vector, such as a spectrum produced by a function block. **Tick resolution** converts domain ticks to seconds and is the clock period, not the sample period. **Value range** is the full scale the FFT's 0 dBFS refers to.

**Component.** The base of device, channel, function block, input port, signal and folder. Every component has a name, a local id, a **global id** unique within the instance, an active flag, a visible flag, tags, a description, and a status container.

**Global id.** The component's path from the root, unique within the instance. The application's identity for anything that is not a device. It can be empty on some remote signals; the bare name is the fallback in that case only.

**Folder.** A component that groups others, such as the inputs-and-outputs folder holding a device's channels or the signals folder under a function block.

**Status container.** A component's named statuses, each an enumeration value with an optional message. The status named "ComponentStatus" is the primary one when present. Values are compared by name: "Ok", "Warning", "Error".

**Connection status container.** A device's connection statuses: one named "ConfigurationStatus" and one per streaming connection. Each is "Connected", "Reconnecting", "Unrecoverable" or "Removed". "Reconnecting" means the SDK is already retrying by itself.

**Property object.** Anything with properties: devices, channels, function blocks, and nested property objects inside them. Exposes visible properties, all properties, and value get and set.

**Property.** A named, typed value with metadata: value type, read-only, visible, unit, min and max, default, suggested values, selection values, referenced property, coercer, validator, description, and for callables a callable info. **Value types** are bool, int, float, string, list, dict, ratio, complex number, struct, enumeration, object (a nested property object), procedure (callable, no return) and function (callable with return).

**Selection property.** A property that offers a fixed list of choices as its selection values. An integer property stores the index of the chosen entry, a dictionary-backed one stores the key, and a string or float property stores the chosen entry itself; the displayed text is always the entry.

**Callable info.** The declared arguments and return type of a procedure or function property. A callable with no declared arguments is invoked with nothing; with one argument it receives the value; with several it receives a list.

**Core event.** A notification the SDK raises when something in the object graph changes. Each carries an event id, a name, the sending component and parameters. The instance-wide core event on the context delivers every component's events; each component also exposes its own. Handlers run on an SDK thread.

**Operation mode.** A device-level mode such as Idle, Operation or Safe operation, chosen from the modes the device advertises.

**Lock.** A device attribute that, when set, rejects configuration writes.

**Configuration file.** The device tree's configuration serialised by the SDK as text, restorable through the same API.

**Stream reader.** An SDK object that reads a signal's samples together with their domain values from a given position forward. The application creates one per signal it displays, on the thread that reads it.

**Reference devices.** The simulated devices the SDK ships for development without hardware. The reference device module provides two, `daqref://device0` and `daqref://device1`, each with channels driven by sine and other generators, an operation mode, statuses and function block types. They have identical channel names, which is what makes them useful for checking that the application tells components apart by global id and not by name. The simulator module provides a third device that discovery reports under a `daq.simulator://` connection string carrying a host-specific id, so it is connected from the discovered row rather than typed. Together they exercise the whole specification.
