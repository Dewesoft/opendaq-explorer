# Implementation guide — C++ with Dear ImGui

This guide covers only what the specification leaves to the stack. Behaviour, layout and architecture are in [`../docs/`](../docs/README.md) and are not repeated here. Where this guide and the specification disagree, the specification wins.

## Toolchain

- A conforming C++20 compiler: MSVC, GCC or Clang. No vendor, version, generator or IDE is mandated beyond that.
- CMake 3.24 or newer, any generator.
- openDAQ C++ SDK 3.40.1 or newer, installed separately and located with `find_package(openDAQ CONFIG)`. The location is supplied through `CMAKE_PREFIX_PATH` or the `openDAQ_DIR` environment variable, never written into the tree. The SDK's config file uses same-patch-version matching, so the minimum is checked by comparing the found version in CMake rather than by passing a version to `find_package`.
- On Linux only, the development packages the windowing backend needs: X11 or Wayland headers and OpenGL. Windows and macOS need nothing beyond the toolchain.
- The SDK must be built for the same compiler and runtime as the application. A mismatch configures cleanly and fails at link or load time, so it is the first thing to rule out.

## Dependencies

All fetched by CMake at pinned tags during configuration, each with a cache variable that points it at a local checkout instead, for offline builds.

| Dependency | Licence | Role |
|---|---|---|
| Dear ImGui, docking branch | MIT | Core UI, with its bundled GLFW and OpenGL 3 backends |
| ImPlot | MIT | Chart canvas for time and spectrum modes |
| GLFW | zlib | Windowing and input |
| nativefiledialog-extended | zlib | The platform's own file dialogs |

There is no application-shell library. Window creation, the frame loop, DPI, fonts, settings and idle throttling are a few hundred lines that the specification describes anyway.

## Build and run

- Configure, build, run from the build directory. No script is required and none is mandated.
- On Windows the SDK's runtime and its `modules` directory are copied beside the executable after the build, matching the built configuration. On Linux and macOS the shared libraries are reached through an rpath and only the modules directory is copied. Either way the executable starts as-is.
- The GUI subsystem is used for release builds on Windows so no console appears.
- Warnings are on for the application's own code and off for fetched sources.

## SDK pitfalls

- Typed list and dictionary wrappers such as `ListPtr<IArgumentInfo>` do not query the interface of their elements; iterating one whose element is of another type calls through the wrong vtable and corrupts memory. Iterate as `ListPtr<IBaseObject>` and `asPtrOrNull<T>()` every element. A DewesoftX device puts structs into a callable's argument list, which is how this was found.
- `StreamReader<double, int64_t>` does not refuse a signal it cannot read. On a Binary sample type it copies raw samples at their own stride into the value buffer, and `readWithDomain` on a signal without a domain signal writes past the buffers as well. Check for a domain signal and a numeric scalar sample type before creating any reader. Both found with AddressSanitizer on DewesoftX event-log and variable signals; the crash surfaced later in unrelated threads.
- A property with selection values is only index-valued when its value type is Int. Devices also publish String and Float properties with selection values; those store the chosen entry itself, and writing an index to them fails with an error that names the parent object, not the property.
- Callable properties are commonly marked read-only. That protects the callable object, not the invocation; do not disable the button for it.
- Some devices deliver callable argument descriptions as structs with `Name` and `Type` fields instead of `IArgumentInfo` objects; decode both.
- Iterate SDK lists with `const auto&`; the proxy iterators do not bind to a non-const reference.
- `toString()` returns an `IString`; wrap it in `StringPtr` before `toStdString()`.
- `ObjectPtr` overloads `operator&`, so `&somePtr` yields the raw interface address, not a pointer to the smart pointer. Any out-parameter API written the obvious way fails to compile with a confusing message.
- `StreamReaderPtr::readWithDomain` takes four arguments, not the five of the raw interface: the status is returned rather than written to an out-parameter.
- ImPlot `v1.0` is an incompatible rewrite of the API; pin `v0.17`. That pin also fixes Dear ImGui: ImPlot 0.17 does not build against the 1.92 font-atlas API, so pin ImGui to the 1.91 line rather than tracking the docking branch.
- A full-width invisible button used as a row hit region must be preceded by `SetNextItemAllowOverlap()`, or the controls drawn over it never receive the hover.
- Any list whose labels come from device data can repeat, since two devices may name their channels identically; wrap each entry in `PushID` with its index or global id, never rely on the label as the ID.

## Immediate mode mapping

- "Rebuild", "reload" and "refresh" in the specification mean replacing cached model data. There are no widget objects to destroy, so a refresh can never destroy a control the user is interacting with. Popup openness, focus and keyboard state belong to the library and survive a refresh by themselves.
- A panel that needs to change the model it is drawing from sets a flag and lets the next frame apply it. Nothing rebuilds a model in the middle of drawing it.
- Tree rows and property rows use their path key as the widget id, never the label, so two siblings with the same name stay distinct and a renamed label does not lose state.
- Edit-in-progress is a scratch buffer per row path plus the id of the row being edited; the field bound to the buffer is drawn only for that row.

## Threading mapping

- Standard threads throughout. The worker is a thread with a mutex-guarded FIFO of commands; results go into a mutex-guarded queue of result records, not closures capturing views, drained at the start of each frame.
- Readers are standard threads with an atomic stop flag. Retiring one hands its `shared_ptr` and its signal reference to a single reaper thread, which does the `join` under the deadline and detaches on timeout; the frame loop only sets the flag. The reaper's timeout messages are collected under a mutex and drained once per frame for the error dialog.
- The frame loop runs a refresh only while the worker reports no command in flight; a refresh requested during a command waits for the completion, which requests one itself.
- Anything that produces a result for the interface thread also posts an empty event to the windowing library so an idle frame loop wakes immediately.

## Frame pacing

- The loop polls events while any chart wants continuous rendering and otherwise waits for events with a timeout no longer than the shell's latency bound.
- On Windows, moving or resizing the window runs a modal loop inside the windowing library. A refresh callback that renders a frame keeps the window painted during it. That callback must not run while a frame is already in progress; a native file dialog is therefore opened after the frame ends, from the loop, not from inside a button handler.

## Native dialogs

- File dialogs block the calling thread. They are invoked from the frame loop between frames, with the busy dialog already requested so the next frame shows it.

## Plotting

- Every plot is created with the flags that disable title, legend, menus, box select, mouse-position text and crosshairs, and with axes that disable menus, highlighting and user input. Limits are set every frame with the always condition.
- The cursor line, marker, readout and peak label are drawn into the plot's draw list. That draw list is not clipped to the plot area by itself: wrap such drawing in `PushPlotClipRect` and `PopPlotClipRect`, or a marker whose value lies outside the fixed axis range lands on the axis labels.
- With `ImPlotFlags_NoInputs` set, ImPlot skips its input update and `IsPlotHovered()` is always false. Decide hover yourself from the mouse position against `GetPlotPos()` and `GetPlotSize()`, combined with the window being hovered; `GetPlotMousePos()` still converts correctly.
- Plot colours come from the theme tokens through the plot style stack, pushed and popped around each plot.

## Icon

- The window icon is set with `glfwSetWindowIcon` from the shipped PNGs, decoded at start-up. Turn them into byte arrays at configure time the same way the font is, so nothing is read from disk at run time.
- The executable's own icon is a Windows resource: compile a `.rc` naming `assets/icon/icon.ico` into the target for MSVC. That icon is what Explorer and the task bar show before the application runs, so it cannot come from the PNGs.

## Glyphs, scale and fonts

- Glyphs are drawn into the window draw list from the shapes on the glyph sheet, scaled to the row height.
- The DPI factor is read from the primary monitor at start-up and from the window's monitor on a content-scale change; the style is re-applied with it.
- Roboto Medium is already in the pinned ImGui source tree under `misc/fonts`, so no extra dependency is needed. CMake reads the TTF at configure time and writes it as a byte array into a generated header; the application adds it with `AddFontFromMemoryTTF` at the base size times the DPI factor, with the atlas told not to own the data, and re-adds it when the DPI changes. Do not use `AddFontDefault`: ImGui's built-in ProggyClean is a 13-pixel bitmap design and blurs at any other size, which reads as a fuzzy, pixelated interface.

## Settings

- A flat text file of key and value lines under the platform's per-user configuration directory in `openDAQ/Explorer`. Written to a temporary file and renamed. Lists are stored as one entry per line with a key suffix.
