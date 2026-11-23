# openDAQ Explorer specification

openDAQ Explorer is a desktop application for discovering, configuring and monitoring openDAQ devices. This directory is its complete specification: what the application looks like, how it behaves, and how it is structured internally. The specification is independent of any programming language or UI toolkit. Stack-specific guides live in [`../guides/`](../guides/).

The specification has two readers. A person reads it to understand or review the application, and an AI assistant reads it to build the application in one sitting. Both get the same text.

## Reading order

Read the pages in numeric order. Each page assumes the ones before it.

| Page | What it settles |
|---|---|
| [01 Overview](01-overview.md) | Purpose, the three tabs, the principles every other page follows |
| [02 Glossary](02-glossary.md) | The openDAQ concepts as this application uses them |
| [03 UX: Shell](03-ux/00-shell.md) | Window, tabs, theme tokens, glyphs, DPI, what persists |
| [03 UX: Devices](03-ux/01-devices.md) | Discovery, connecting, the device list, connection loss |
| [03 UX: Configuration](03-ux/02-configuration.md) | Toolbar, device tree, property editor, instances and previews |
| [03 UX: Live View](03-ux/03-live-view.md) | Signal picker, time chart and spectrum |
| [03 UX: Charts](03-ux/04-charts.md) | The one chart component both tabs use: modes, cursor, readout, history and resolution controls |
| [04 Architecture: Layers](04-architecture/00-layers.md) | Model versus views, the threading contract |
| [04 Architecture: Session](04-architecture/01-session.md) | The openDAQ instance, device registry, connect and reconnect |
| [04 Architecture: Change tracking](04-architecture/02-change-tracking.md) | Core events and the single refresh rule |
| [04 Architecture: Tree model](04-architecture/03-tree-model.md) | Node model, identity, path keys, expansion, shared selection |
| [04 Architecture: Property model](04-architecture/04-property-model.md) | Snapshots, edit in progress, type mapping, callables |
| [04 Architecture: Streaming](04-architecture/05-streaming.md) | Readers, buffers, rate estimation, decimation, FFT |
| [04 Architecture: Persistence](04-architecture/06-persistence.md) | Every setting key and when it is written |
| [05 Validation](05-validation.md) | Hardware-free walkthrough against the reference devices, including visual checks |
| [06 Build and run](06-build-and-run.md) | What every implementation's build must satisfy, regardless of stack |

## Conventions

**Requirements are numbered.** A testable statement appears as a bold id followed by the statement, for example:

> **REQ-AREA-nn** A device is connected with exactly one call, using the connection string reported by discovery unchanged.

The id is `REQ-<AREA>-<nn>`. The area is the page that defines it and the ids on a page are contiguous. A requirement that is removed or merged is deleted and its page renumbered, and every reference to it in this repository is updated in the same change; there are no withdrawn stubs. Ids exist so that a validation step, a deviation note or a review can point at one sentence. The text never relies on them: a passage that depends on a rule stated elsewhere restates the rule in words, so every paragraph stands on its own when read in isolation.

**Requirements state intent.** A requirement says what must be true for the user and leaves how to the implementation. It names a number only when the user can see it: a default, a range, a list of choices, a latency bound. Where a requirement says "visibly", "small" or "does not overlap", the wireframe on that page is the reference. Constants an implementation chooses to meet a requirement go in its code or its guide and stay out of these pages.

**"Must" is binding, "should" is a strong default.** An implementation that deviates from a "should" documents why in its guide.

**Rationale is prose.** The paragraphs around a requirement explain why it exists. They are for the reader and are not requirements themselves. When the rationale describes a failure that motivated the rule, it is stated as a failure mode, not as history.

**Nothing here names a library, language or toolkit.** Where a behaviour depends on the stack, the page says what must be true and the guide says how to make it true. openDAQ's own vocabulary is a different matter and appears literally: the names of its core events, its connection-string schemes and its status values are the domain's words, not one stack's spelling of them, and an implementation matches them exactly. What never appears is the name a particular binding gives a type, a method or a header.

## Building the application from this specification

An assistant building an implementation reads this directory in order, then the guide for the chosen stack, then follows the operating rules in [`../AGENTS.md`](../AGENTS.md). The [validation page](05-validation.md) is the acceptance test: the build is finished when the walkthrough, including its visual checks, passes against the reference devices with no hardware attached.

SDK API details are deliberately absent from these pages. An assistant looks them up with the openDAQ tooling named in `AGENTS.md` when it is available, and otherwise in the SDK itself. The specification is complete without that tooling; it only makes the lookups faster.
