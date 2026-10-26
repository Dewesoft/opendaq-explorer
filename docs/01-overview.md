# 01 Overview

## Purpose

openDAQ Explorer connects to openDAQ devices on the network, shows what they expose, lets the user change their configuration, and displays their signals live. It is the application a test engineer opens to check that a device is there, is set up correctly, and is producing sensible data.

It also exists to demonstrate two things. First, that openDAQ is simple enough that a complete tool for it fits in a small application. Second, that a sufficiently precise specification lets an AI assistant produce that application, in any of several stacks, in one sitting. The specification is therefore written so that nothing about the application is left to interpretation, while still saying nothing about how it is implemented.

## The application in one paragraph

A single window with three tabs. **Devices** finds devices and connects to them. **Configuration** shows the connected devices as a tree, edits the properties of whatever is selected, and previews its signals. **Live View** picks one signal and shows it as a rolling time chart with a spectrum underneath. Connections, selection and layout survive a restart. Everything the user sees is derived from the device itself, so a change made by another client, or by the device, appears without any action from the user.

## Who uses it

- **A test or commissioning engineer** who needs to confirm a device is reachable, configured and streaming. They want the fewest clicks between launch and a live trace.
- **An openDAQ developer** who wants to see every property, status and signal a device exposes, including the ones that change when another client acts.
- **A reader of this specification** who is evaluating openDAQ, or evaluating how well an assistant can build from a specification.

## Principles

Every later page follows these. When a page seems to leave something open, the principle decides it.

1. **The device is the source of truth.** The application caches what it read, never what it wrote. After any change, by the user or by anyone else, the display is re-read from the device.
2. **The interface never freezes.** Anything that can wait on a device or the network runs off the interface thread and reports back. Every control that started such work shows that it is busy and refuses a second start until the first finishes.
3. **Identity is the connection string for devices and the global id for components.** Names are for display. Two channels called "AI 1" on two devices are different things.
4. **One connection attempt, with the string as given.** The application does not guess protocols, rank endpoints or retry variants. openDAQ resolves connection strings; the application passes them through.
5. **Changes coalesce.** A burst of device events becomes one refresh. A refresh never restarts a signal reader whose signal is still shown.
6. **Failures are shown, copyable and specific.** No silent failure, no one-line message box for a multi-line error, no snapping a field back without saying why.
7. **Layout, selection and connections persist.** The application reopens where the user left it.
8. **One theme, one glyph set, one chart component.** Defined once, used everywhere. No colour or icon depends on the host system.
9. **Works without hardware.** Everything the specification describes is exercisable against the two reference devices and the simulator device the SDK ships, with a small helper server standing in for a second machine. The few rules those devices cannot reach are checked by reading the code, and the validation page names each one.
10. **Nothing shown is hidden or trapped.** A dialog wraps long text rather than clipping it, every displayed key and value can be copied on its own, and a tooltip is never the only way to see a value. Ellipsis is for fixed-space labels whose full value is one click away.
11. **Behaviour follows the signal's kind, never its rate.** Whether a signal is charted, shown as a value or as an array is decided by its descriptor; whether samples show as dots is decided by their spacing on screen; and both are re-evaluated as the signal changes, without the user reselecting anything.

## What this specification does not cover

Recording to disk, multi-signal overlay plotting, scripting, user accounts and permissions, and any device-specific behaviour. If a device exposes a feature through properties, function blocks or signals, the application shows it generically; it knows nothing about particular devices.
