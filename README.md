# openDAQ Explorer

A specification for a cross-platform desktop application that finds openDAQ devices, configures them, and charts their signals live.

The application has three tabs. **Devices** discovers devices on the network, connects to them, and keeps them connected across a lost link. **Configuration** shows a connected device's component tree and edits its properties, with a live preview of any signal beside them. **Live View** charts a chosen signal as a time series, a spectrum, an array or a single value. The signal's descriptor decides which, so the user never has to pick.

This repository is mainly the specification, which is meant to be complete enough to build the application from without asking a question. The two implementations in [`implementations/`](implementations/) were built from it that way, each by an agent that saw only the specification and its stack's guide, and they are kept as reference builds. Where an implementation and the specification differ, the specification is right.

## Building from this

Read [`docs/`](docs/README.md) in the order its README gives. The UX pages come first, but the architecture pages decide most of what matters, so finish the reading before writing any code.

Then read the guide for your stack in [`guides/`](guides/). A guide covers only what the specification deliberately leaves to the stack, and never restates behaviour. Where a guide and the specification disagree, the specification wins.

If you are an agent, [`AGENTS.md`](AGENTS.md) has the operating rules: how to look up SDK identifiers, what may be committed, and what to do when the documents fall short.

## Downloads

Each [release](https://github.com/Dewesoft/opendaq-explorer/releases) carries C++ binaries for Windows x64, Linux x64, Linux ARM64 and macOS ARM64, with the openDAQ SDK inside: unpack and run `opendaq-explorer` (on macOS, `opendaq-explorer.app`). They are unsigned, so Windows asks for confirmation on first launch, and macOS blocks the first launch until it is allowed under System Settings → Privacy & Security → Open Anyway. The Python implementation runs from source; see its README.

## What is here

| | |
|---|---|
| [`docs/`](docs/README.md) | The specification: overview, glossary, the UX pages, the architecture pages, the validation walkthrough and the build rules |
| [`docs/figures/`](docs/figures/) | Wireframes and the glyph sheet. The pages treat these as the reference wherever they say "visibly", "small" or "does not overlap" |
| [`guides/`](guides/) | Per-stack notes, currently for C++ with Dear ImGui and for Python with wxPython |
| [`profiles/`](profiles/) | Named subsets of the requirements, for a build that has to be smaller than the whole application. The only one so far is [`demo`](profiles/demo.md), which keeps all three tabs with plain property types and the time chart only |
| [`assets/`](assets/) | The font and application icon that a built application ships, with their licences |
| [`implementations/`](implementations/) | Reference builds: [C++ with Dear ImGui](implementations/cpp-imgui/) and [Python with wxPython](implementations/python-wx/), each with a README covering prerequisites, build commands and its deviations |

Every requirement carries an identifier of the form `REQ-<AREA>-<nn>` and states only the rule. The prose around it explains why the rule exists and is not itself a requirement.

## How this is tested

The walkthrough in [`docs/05-validation.md`](docs/05-validation.md) comes in three tiers: static checks that read the tree and need no build, headless checks that run the application from a seeded settings file, and interactive checks at the window.

Its last step is a coverage check. It extracts the requirement identifiers from the specification and from the walkthrough and diffs the two lists, so a requirement cannot be added without being validated, and a validation step cannot cite a requirement that does not exist.

The specification has been handed to an agent with no access to any existing implementation, once for each stack. Both builds produced a working application, and the latest pair is what [`implementations/`](implementations/) holds. Whatever those builds could not settle from the documents alone became the corrections in this repository's history, which is why the exercise is worth repeating whenever the specification changes. A repeat run copies `docs/`, `guides/`, `profiles/`, `assets/` and `AGENTS.md` into an empty directory with no history, so the agent cannot see the existing implementations.

## Licence

This repository is under the [Apache License 2.0](LICENSE), the same licence as openDAQ itself. [`NOTICE`](NOTICE) carries the attributions that licence requires.

Roboto Medium, in [`assets/fonts/`](assets/fonts/), is third-party work redistributed here under that same licence, with its own copyright notice and licence text beside it. The application icon in [`assets/icon/`](assets/icon/) keeps the SVG files as its masters; the raster sizes and the multi-size `.ico` are generated from them and regenerated together.

Beyond that font, this repository vendors nothing. Building the application means obtaining the openDAQ SDK and the chosen stack's dependencies under their own terms, which nothing here grants any right to.
