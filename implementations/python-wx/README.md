# openDAQ Explorer in Python with wxPython

An implementation of [openDAQ Explorer](../../docs/README.md) in Python with wxPython, built from the specification in [`../../docs/`](../../docs/README.md) and the stack guide [`../../guides/python-wx.md`](../../guides/python-wx.md).

## Prerequisites

| Tool | Minimum | Notes |
|---|---|---|
| [uv](https://docs.astral.sh/uv/) | 0.10.4 | Manages the interpreter, the virtual environment and the dependencies. The build backend (`uv_build`) is pinned to the 0.10 series. |
| Python | 3.12 | Supported range 3.12 to 3.14, the versions the `opendaq` package publishes wheels for. uv downloads a matching interpreter when none is installed. |
| openDAQ SDK | 3.40.3 | The `opendaq` package from PyPI, declared with this minimum version. It carries the SDK runtime and its modules; nothing else is installed. |

Platforms in scope are the pairs the `opendaq` 3.40.3 package publishes wheels for:

| Platform | x86-64 | ARM64 |
|---|---|---|
| Windows | In scope | Out of scope: `opendaq` publishes no `win_arm64` wheel |
| macOS | In scope | In scope |
| Linux (manylinux 2.28) | In scope | In scope |

On Windows and macOS every dependency installs from a binary wheel. wxPython publishes no Linux wheels on PyPI, so on Linux `uv sync` builds it from source. That needs a C++ compiler, `make`, `pkg-config` and the development packages for GTK 3, WebKit2GTK, GStreamer, libnotify, libSDL2, libjpeg, libpng, libtiff, libSM and freeglut/Mesa (on Debian and Ubuntu: `build-essential pkg-config libgtk-3-dev libwebkit2gtk-4.1-dev libgstreamer-plugins-base1.0-dev libnotify-dev libsdl2-dev libjpeg-dev libpng-dev libtiff-dev libsm-dev freeglut3-dev`). The build takes tens of minutes. On a machine without a display run the application under `xvfb-run`.

## Build and run

The commands are the same on every platform, from this directory:

```sh
uv sync
uv run opendaq-explorer
```

`uv sync` creates `.venv` and installs the locked dependencies; `uv run opendaq-explorer` starts the application. No environment variable and no copying is needed. The window and task bar use the shipped icon set; the executable is uv's launcher and carries uv's icon (see deviations). For an offline install, uv's own offline mode (`uv sync --offline`) uses its cache; there is nothing per dependency to configure.

### Modules

Modules are searched at the directory named by `OPENDAQ_MODULES_PATH` when it is set; otherwise the SDK's default is used, which for the `opendaq` package is its own folder and the `modules` folder beneath it.

### Settings

The settings store is a `wx.FileConfig` text file named `settings.ini` in a folder `openDAQ/Explorer` under the per-user configuration directory:

| Platform | Path |
|---|---|
| Windows | `%APPDATA%\openDAQ\Explorer\settings.ini` |
| macOS | `~/Library/Application Support/openDAQ/Explorer/settings.ini` |
| Linux | `$XDG_CONFIG_HOME/openDAQ/Explorer/settings.ini`, or `~/.config/openDAQ/Explorer/settings.ini` when the variable is unset |

The application resolves the directory from those variables itself and does not ask the platform for it, so setting `APPDATA` (or `XDG_CONFIG_HOME`) for one process relocates its store. Keys are the ones in the [persistence page](../../docs/04-architecture/06-persistence.md): `window/x` is entry `x` in group `[window]`. A list is stored one element per entry with an index suffix, `connected_0`, `connected_1` and so on. Path keys use the unit separator (U+001F) between segments and the record separator (U+001E) before a collision ordinal. Instance-section entries read `<host global id>=<fraction>,<fraction>,…`. Window position and size are stored in points, converted with the scale factor of the display the window is on. Writes go to a temporary file in the same folder that is then renamed over the store.

## Dependencies and licences

Every version is pinned in `uv.lock`; `pyproject.toml` declares the SDK's minimum and the exact versions of the rest.

| Dependency | Version | Licence |
|---|---|---|
| `opendaq` | 3.40.3 | Apache 2.0 |
| `wxPython` | 4.3.2 | wxWindows Library Licence (LGPL with an exception permitting distribution of binaries under the distributor's own terms) |
| `numpy` | 2.5.4 | BSD 3-Clause |
| Roboto Medium | shipped in `src/opendaq_explorer/assets/fonts/` | Apache 2.0, licence text beside the font in `LICENSE-Roboto.txt` |

The font, its licence and the application icon are package data, so they travel inside the wheel with the application.

## Layout

| Module | Layer |
|---|---|
| `app.py` | Entry point and the platform setup it needs (DPI awareness, task-bar identity) |
| `settings.py` | Settings store and the per-platform location |
| `session.py`, `worker.py`, `streaming.py`, `controller.py`, `info.py` | Services: instance and device registry, the mutation worker, readers and reaper, the event-loop turn and refresh |
| `tree_model.py`, `property_model.py`, `sdk.py`, `fmt.py` | Models and plain-data conversion of SDK values |
| `theme.py`, `ui/` | Theme tokens, shipped font, scale, and every view |

## Deviations

Each records an underspecified point and the reading chosen.

- **The Channels, Function blocks and Signals grouping nodes carry an identity of `<device global id>#<label>`.** They are not SDK components and have no global id, but they must be selectable, re-selectable after a refresh and persistable like every other node.
- **The Status button has a fixed width and ellipsises a long message.** Its full text is one click away on the Info dialog's Statuses tab, as the ellipsis rule allows; a button sized to the message would push the toolbar onto further rows.
- **The error dialog's text area is a painted, wrapping text view.** A native multi-line edit cannot take the theme's colours; the Copy button copies the whole text and a right-click copies it too, but the text cannot be partly selected.
- **The Device info tab leaves out the object-valued info properties** (server capabilities, configuration connection info, active client connections); the Connections tab shows the capabilities and statuses they hold.
- **A core event whose name cannot be read is treated as a refresh trigger,** so it is acted on and never dropped.
- **The executable does not carry the application icon.** The application is started through uv's launcher, whose icon is uv's, and nothing in a uv-managed project can change it. The window and the task bar show the shipped icon.
