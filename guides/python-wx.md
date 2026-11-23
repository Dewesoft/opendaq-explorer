# Implementation guide: Python with wxPython

This guide covers only what the specification leaves to the stack. Behaviour, layout and architecture are in [`../docs/`](../docs/README.md) and are not repeated here. Where this guide and the specification disagree, the specification wins.

## Toolchain

- Python within the range the `opendaq` package publishes wheels for. The project is managed with `uv`: `uv init`, `uv add`, `uv run`. Configuration lives in `pyproject.toml`.
- The openDAQ SDK is the `opendaq` package from PyPI, pinned to a minimum version. It carries the SDK runtime and its modules inside the package, so no separate installation is needed and nothing is copied at build time.
- wxPython, pinned to an exact version as the build page requires of everything but the SDK. 4.3 is the minimum that works.
- numpy, which `opendaq` depends on and whose arrays its readers return, is a direct dependency as well. Plotting is done with a custom widget so that the chart component's rules are met exactly; a plotting library would fight them.
- Roboto Medium ships as package data. The repository carries the font and its licence in [`../assets/fonts/`](../assets/fonts/); copy both into the package, beside each other, so they land in the wheel and travel with the application. Do not fetch a font and do not use one installed on the machine.

## Dependencies and licences

| Dependency | Licence | Note |
|---|---|---|
| `opendaq` | Apache 2.0 | The SDK and its modules |
| `wxPython` | wxWindows Library Licence | LGPL with an explicit exception permitting distribution of binaries under your own terms, with no obligation to ship object files or application source. That exception is what satisfies the build page's redistribution rule; plain LGPL would not. |
| `numpy` | BSD 3-Clause | Reader samples, the FFT and the decimation index search |
| Roboto Medium | Apache 2.0 | Embedded in the application, not taken from the system |

## Running

- `uv run opendaq-explorer` starts the application from a clean checkout after `uv sync`. Nothing else is required.
- Modules are found where the session page says: at `OPENDAQ_MODULES_PATH` when it is set, passed to the instance as its module path, and otherwise wherever the package looks by default, which is its own modules directory. Pass no module path in the default case.
- `uv run` starts the application through a launcher that carries uv's icon, not the application's, and a wheel installs the same kind of launcher. The executable icon the shell requires cannot be met this way; an implementation that is not packaged into its own executable records that as a deviation.
- On Linux a display is required; on a headless machine use `xvfb-run`.

## openDAQ Python binding pitfalls

- Members of SDK collections come back as base objects, not as their interface: function block types, dimensions, server capabilities and device infos all need `IFunctionBlockType.cast_from(...)`, `IDeviceInfo.cast_from(...)` and the like before their attributes exist. An `AttributeError` that suggests a capitalised name is a missing cast, not a typo.
- `instance.available_devices` is a list, not a dictionary; iterate it and cast each element. `available_function_block_types` is a mapping whose values still need casting.
- A callable property's value is not callable. Cast it to `IFunction` (returns a value) or `IProcedure` (returns nothing) and call it with positional arguments.
- `can_cast_from` raises `TypeError` rather than returning `False` when handed a plain Python scalar, and the binding already converts many values to native Python types. Guard every cast helper with an `isinstance` check first, or struct-field formatting, selection-entry text and the value tree will all throw on ordinary numbers.
- `IStructType.field_types` raises; infer field types from the current field values. A `Range`-typed property rejects a generic struct: build it with `daq.Range(low, high)`. `daq.Struct(...)` needs SDK string, dictionary and type-manager objects, not Python ones.
- `IProperty.min_value` and `max_value` return `INumber`, not a Python number, so every comparison and clamp raises `TypeError` until they are converted.
- Folder items and `get_signals(...)` with a search filter return `IComponent`; cast each to the interface you need.
- A status value is an `IEnumeration`. Its `value` is the integer and its `name` the text; compare statuses by `name`, as the glossary does.
- Create the stream reader with `skip_events` off, or the descriptor event never surfaces as a read status and a descriptor change goes unnoticed.
- `available_operation_modes` returns plain integers; convert them to the operation mode enumeration before comparing or setting.
- A connected device's `info.connection_string` is not the string it was connected with; real devices report a different one. Match devices by `global_id` or by object, never by that string, or every refresh judges the device removed and re-adds it, which fails with a duplicate local id.
- Naming a `threading.Event` `_stop` on a `Thread` subclass breaks `join()`.
- A stream reader reports nothing available until its first descriptor event has been consumed, and that event sits at the head of the queue from the moment the reader is created. The available count reaches only as far as the next event, so polling it and reading only when it is non-zero never reads at all: nothing consumes the event, the count stays at zero and the chart waits for ever with no exception raised. Read unconditionally with a timeout and treat the event status as an ordinary outcome.
- `IDataPacket.last_value` raises for struct samples, and `packet.data` is a raw byte buffer: reshaping it gives bytes where floats are meant. Decode with `get_last_value(type_manager)`, which returns an `IList` for a one-dimensional signal.
- Keep samples as numpy arrays from the SDK reader to the paint handler: the reader queues the arrays it read, the window is two arrays grown by concatenation and evicted by `searchsorted` and slicing, and the column reduction is `np.minimum.reduceat` and `np.maximum.reduceat` over the column boundaries. Converting samples to Python floats anywhere on that path, or reducing columns in a Python loop, costs more than everything else at a high rate and a long history.

## wxPython specifics

- **Tab strip.** `wx.Notebook` cannot host a control in its tab row, and the shell requires a theme combo at the right end of it. Draw the tab strip yourself as a custom panel and switch pages with `wx.Simplebook`, which is a book control with no controller of its own.
- **Fonts.** `wx.Font.AddPrivateFont(filename)` takes a path, not bytes, so the packaged TTF must be reachable as a real file. Obtain one with `importlib.resources.as_file()` and register it once at start-up, before any font object is created. Size fonts with `wx.FontInfo(wx.Size(0, px))`, whose pixel size is the em size the shell's base text size names, so the number needs no conversion from points, only the display's scale factor, since a pixel size is in device pixels; `wx.Font`'s point-size constructor takes typographic points and would come out a third too large. This is why the shell's font rule speaks of shipping the font rather than embedding bytes.
- **Scale.** `wx.Window.FromDIP` converts a value written at the reference scale to the current display, and `GetDPIScaleFactor` reports the factor. wx applies the factor itself, so nothing multiplies by it a second time; doing so scales twice. On Windows the Python interpreter does not declare itself DPI-aware, and wx does not do it for a script either: declare per-monitor awareness in the entry point before the `wx.App` is created. Without it the system draws the window at the reference scale and stretches it, the factor reads 1 on every display, and the text is soft on any display above 100 %.
- **Drawing.** Charts and glyphs paint into an `wx.AutoBufferedPaintDC` wrapped in a `wx.GraphicsContext`, which gives antialiased paths and alpha. Call `SetDoubleBuffered(True)` on custom panels.
- **Trees.** `wx.TreeCtrl` can set per-item text colour and font but cannot draw a full-row translucent selection band, a status dot and a node glyph the way the tree pages require. Use `wx.dataview.DataViewCtrl` with a `DataViewCustomRenderer`, or draw the tree yourself on a `wx.ScrolledWindow`. `wx.Colour` carries alpha, so the translucent Accent band is drawn directly.
- **Read-only fields.** `wx.CheckBox` has no read-only state, only disabled. Paint the bool field yourself so a read-only one keeps its box and check mark in ReadOnlyText and ignores clicks, which the shell requires to look different from disabled.
- **Splitters.** `wx.SplitterWindow` draws its sash with the platform's colours and cannot draw it in Separator or Accent, so draw splitters yourself as a custom panel between the panes: paint the 4-point bar from the tokens, capture the mouse while dragging, enforce the minimum pane size, and persist the position when the mouse is released.
- **Cursor inheritance.** A cursor set on a window is inherited by every child that has not set one of its own, and a container only receives motion events over the parts of it no child covers. Set a cursor on a splitter's sash and it propagates to both panes, and the motion event that would clear it never arrives, because leaving the sash fires a leave event instead. Clear the cursor on the leave event, or the resize pointer sticks across the whole window. A screenshot does not record the pointer shape, so this is checked by reading the cursor back with `GetCursor()` from the window that should have cleared it, never by eye.
- **Atomic settings writes.** `wx.FileOutputStream` does not exist in wxPython, so `wx.FileConfig.Save(stream)` cannot be used. Write the file yourself and rename it into place.
- **Sizers.** `wx.WrapSizer` stretches the last item on each line by default, which silently widens a toolbar's final button. `SetMinSize((w, -1))` collapses a custom window's height to nothing rather than leaving it free.
- **Tab order.** Every custom-drawn widget is a real window and joins the tab order by default. Make labels, separators, group headers and charts explicitly non-focusable, or Tab lands on text.
- **Icon.** Load the shipped PNGs into a `wx.IconBundle` and give it to the frame with `SetIcons`, so the window and the task switcher each take the size they want. The bundle is built from the package's own copies of the files in [`../assets/icon/`](../assets/icon/), never from a path outside the package.
- **Start-up events.** Showing the frame sends size and move events before the user has done anything. Start tracking window geometry only after the first idle event following `Show()`, or every launch rewrites the settings file, which the persistence page's write policy rules out.
- **Window placement.** `wx.Display.GetFromPoint` returns `wx.NOT_FOUND` for a saved position that lies on no connected display, which is exactly the check the shell's restore rule needs.

## Retained mode mapping

- Models are plain Python objects filled by the refresh. Views are widgets that update in place; they are not recreated on a refresh.
- Both trees are projections of the node model. A refresh diffs the new node list against the rows by path key and inserts, removes or updates, so expansion, selection and scroll position survive.
- The property form updates each row's widget from the snapshot, skipping the widget that holds focus while an edit is in progress.
- Replace a form's contents by swapping the whole body panel in one call inside `Freeze()` and `Thaw()`, not by destroying widgets one at a time.
- The toolbar and both trees draw from the fields the refresh cached on each node, including operation modes, current mode, available block types and statuses. Reading any of those from the SDK while updating a view puts a network round trip on a click.

## Threading mapping

- The worker is a `threading.Thread` with a `queue.Queue` of command objects. Results are handed to the interface thread with `wx.CallAfter`, which runs the callable there; pass plain result records, never closures capturing a view.
- Readers are Python threads. Reading releases the interpreter lock inside the SDK call, so several readers and the interface thread progress together. Each reader has a stop event and is joined by one reaper thread within the bound in the streaming page.
- Core event handlers run on an SDK thread. They set a flag and `wx.CallAfter` a drain onto the interface thread. Nothing else happens in the handler.
- Timers are not used to poll; the queued call is the wake-up. The only timer is the repaint ticker.

## Plotting

- One custom panel class with a mode, painting background, grid, frame, decimated polyline, cursor line and marker, readout and peak marker. Mouse motion updates the snapped point and requests a repaint.
- Repaints are coalesced to one per drain of the sample buffers, driven by a single `wx.Timer` at roughly the display's refresh rate while any chart is live, and stopped when none is.
- An exception raised inside a paint handler is easy to lose. Install an application-wide exception hook at start-up so a paint failure surfaces as a message rather than a blank panel or a dead process.

## Settings

- `wx.FileConfig` with an explicit path. Do **not** get that path from `wx.StandardPaths.Get().GetUserConfigDir()`: it calls the Windows shell directly and ignores the `APPDATA` environment variable, so the store cannot be relocated and two builds on one machine share it. Resolve the directory the persistence page names yourself (`APPDATA` on Windows, `~/Library/Application Support`, `$XDG_CONFIG_HOME` or `~/.config`), then append the `openDAQ/Explorer` folder and the file name.
- `FileConfig` writes on `Flush()`. Coalesce writes per user action rather than flushing in every setter, and flush once on close. Where atomicity is not guaranteed, write to a temporary file and rename.
- Lists are stored as one entry per key with an index suffix, so the file stays readable and can be seeded by hand for the validation walkthrough.

## Validation

- Capture a window with `wx.ClientDC` blitted into a `wx.Bitmap` through a `wx.MemoryDC`, then `SaveFile(..., wx.BITMAP_TYPE_PNG)`. This reads the window's own pixels rather than the screen, so the window need not be focused or in front and another window covering it does not appear in the capture. It must however be shown and not minimized: a hidden window captures as black, and a minimized one reports no client size at all. It is how the wireframe comparison and the visual checks are produced.
- On Windows the virtual environment's `python.exe` is a redirector that starts the real interpreter as a child process, so the application's window belongs to the child. Find the window by its title or by the child's process id, not by the id of the process you launched.
- The walkthrough's interactive steps must be driven through real user-input events, not by calling handlers directly. A cursor that is never moved over a plot, or a field that is never focused, leaves the code paths the user exercises untested. wx leaves hit testing to the platform, so there is no faithful way to deliver a click to a control without the machine's own pointer: these steps take it over for as long as they run and the machine cannot be used meanwhile. Run them when it is free.
