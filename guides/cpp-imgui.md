# Implementation guide: C++ with Dear ImGui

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
| Dear ImGui, docking branch | MIT | Core UI and chart drawing, with its bundled GLFW and OpenGL 3 backends |
| GLFW | zlib | Windowing and input |
| nativefiledialog-extended | zlib | The platform's own file dialogs |
| stb_image | Public domain or MIT | Decoding the shipped icon PNGs; neither ImGui nor the windowing library carries a decoder |

There is no application-shell library. Window creation, the frame loop, DPI, fonts, settings and idle throttling are a few hundred lines that the specification describes anyway.

## Build and run

- Configure, build, run from the build directory. No script is required and none is mandated.
- On Windows the SDK's runtime and its `modules` directory are copied beside the executable after the build, matching the built configuration. On Linux and macOS the shared libraries are reached through an rpath and only the modules directory is copied. Either way the executable starts as-is.
- The SDK's Windows installer ships release binaries only. Every configuration of the application then links the release C runtime, through `CMAKE_MSVC_RUNTIME_LIBRARY`, because a Debug build on the debug runtime passes objects across the SDK boundary that the release runtime cannot free. The README records this.
- The GUI subsystem is used for release builds on Windows so no console appears.
- Warnings are on for the application's own code and off for fetched sources.

## SDK pitfalls

- Typed list and dictionary wrappers such as `ListPtr<IArgumentInfo>` do not query the interface of their elements; iterating one whose element is of another type calls through the wrong vtable and corrupts memory. Iterate as `ListPtr<IBaseObject>` and `asPtrOrNull<T>()` every element. A DewesoftX device puts structs into a callable's argument list, so the case occurs on real hardware.
- `StreamReader<double, int64_t>` does not refuse a signal it cannot read. On a Binary sample type it copies raw samples at their own stride into the value buffer, and `readWithDomain` on a signal without a domain signal writes past the buffers as well. Check for a domain signal and a numeric scalar sample type before creating any reader. DewesoftX event-log and variable signals trigger both. AddressSanitizer reports them, and without it the crash surfaces later in unrelated threads.
- A property with selection values is only index-valued when its value type is Int. Devices also publish String and Float properties with selection values; those store the chosen entry itself, and writing an index to them fails with an error that names the parent object, not the property.
- Callable properties are commonly marked read-only. That protects the callable object, not the invocation; do not disable the button for it.
- Some devices deliver callable argument descriptions as structs with `Name` and `Type` fields instead of `IArgumentInfo` objects; decode both.
- Iterate SDK lists with `const auto&`; the proxy iterators do not bind to a non-const reference.
- `toString()` returns an `IString`; wrap it in `StringPtr` before `toStdString()`.
- `StreamReaderPtr::readWithDomain` takes four arguments, not the five of the raw interface: the status is returned rather than written to an out-parameter.
- A stream reader reports nothing available until its first descriptor event has been consumed, and the connection puts that event at the head of the queue the moment the reader is created. `getAvailableCount` counts only as far as the next event, so a loop that reads only when that count is non-zero never reads at all: the event is never consumed, the count never moves off zero, and the chart sits on its placeholder with no error raised anywhere. Call `readWithDomain` unconditionally with a short timeout and treat an Event status as an ordinary outcome rather than a failure.
- Pin Dear ImGui to a tag of the docking branch, such as `v1.91.8-docking`, rather than tracking that branch's head. The 1.92 line reworked the font atlas API, so font code written against one line does not build against the other.
- A full-width invisible button used as a row hit region must be preceded by `SetNextItemAllowOverlap()`, or the controls drawn over it never receive the hover.
- Dear ImGui writes an `imgui.ini` into the working directory unless `io.IniFilename` is set to null. Left on, it breaks the rule that the application writes nothing but its settings file.
- Dear ImGui closes a popup on Escape only when keyboard navigation is enabled, and enabling it also binds the arrow keys and Space, which the shell's keyboard rule excludes. Leave navigation off and close each popup and dialog on Escape explicitly.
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

- The loop polls events while any chart wants continuous rendering and otherwise waits for events with no timeout at all. Nothing wakes it on a schedule: the worker, the readers and the core-event handler each post an empty event when they have produced something, which is what the shell's idle rule demands and what its measurement checks.
- One frame per wake is not enough. Dear ImGui spreads queued input over successive frames and settles hover, tooltips and popups a frame or two after the input that caused them, so a single frame leaves a click half-applied until the next event. Render a short bounded run of frames after every wake, a few hundred milliseconds' worth, then wait again. The run is started by an event and ends by itself, so nothing runs on a schedule.
- On Windows, moving or resizing the window runs a modal loop inside the windowing library. A refresh callback that renders a frame keeps the window painted during it. That callback must not run while a frame is already in progress; a native file dialog is therefore opened after the frame ends, from the loop, not from inside a button handler.

## Native dialogs

- A modal popup's contents are not drawn on the frame it opens, and the busy dialog may be needed for only one frame. Draw its dim, box and text on the foreground draw list, and keep the modal popup only to block input.
- File dialogs block the calling thread. They are invoked from the frame loop between frames, with the busy dialog already requested so the next frame shows it. Drawing pauses while the dialog is open, which the Configuration page allows; the readers keep filling their buffers, so the charts catch up on the first frame after it closes.

## Plotting

- Charts are drawn with Dear ImGui's own draw lists, not a plotting library. The chart component's rules (no interaction, axis limits supplied every frame, round tick values, fixed end labels, the cursor snapping to the decimated series) are a few hundred lines to draw directly, and a plotting library's own interaction, legends and tick choice would each have to be disabled or overridden.
- Reserve the chart's rectangle with an invisible item so layout and hover work as for any widget, then draw background, grid, frame, axis labels, trace, cursor, readout and peak label into the window draw list with the plot area as the coordinate frame.
- Wrap everything drawn over the plot area in `PushClipRect` and `PopClipRect` for that area, or a marker whose value lies outside the fixed axis range lands on the axis labels.
- Decide hover from the mouse position against the plot rectangle, combined with `IsItemHovered()` on the reserved item, so a popup or dialog over the chart suppresses the cursor.
- Every colour comes from the theme tokens at draw time, so a theme switch needs nothing but the next frame.

## Icon

- The window icon is set with `glfwSetWindowIcon`, which takes raw pixels, from the shipped PNGs decoded at start-up with the image decoder in the dependency table. Turn them into byte arrays at configure time the same way the font is, so nothing is read from disk at run time.
- The executable's own icon is a Windows resource: compile a `.rc` naming `assets/icon/icon.ico` into the target for MSVC. That icon is what Explorer and the task bar show before the application runs, so it cannot come from the PNGs.

## Glyphs, scale and fonts

- Glyphs are drawn into the window draw list from the shapes on the glyph sheet, at the sizes and minimum stroke width the shell gives, times the DPI factor, and centred vertically in the row.
- Only Roboto Medium ships, so there is no bold face; text the wireframes draw heavier, such as panel titles, uses the same face.
- Dear ImGui's rasterizer size is the font's ascent-to-descent height, not the em size the shell's base text size names. Convert with the face's own `hhea` metrics, `(ascent - descent) / unitsPerEm`, which for the shipped Roboto Medium is 2400/2048, and pass the larger number; skip the conversion and every glyph comes out about fifteen per cent small. A negative size asks stb_truetype for an em size directly, but `AddFont` asserts that the size is positive, so that is not a way out. Derive the factor rather than writing a number that looks close, or the two stacks drift apart again.
- The DPI factor is read from the primary monitor at start-up and from the window's monitor on a content-scale change; the style is re-applied with it.
- Roboto Medium is the repository's [`../assets/fonts/Roboto-Medium.ttf`](../assets/fonts/). Copy it and its licence into the implementation's own `assets/fonts`, and the icon files into `assets/icon`, so the implementation's tree builds on its own. CMake reads the TTF at configure time and writes it as a byte array into a generated header; the application adds it with `AddFontFromMemoryTTF` at the base size times the DPI factor, with the atlas told not to own the data, and re-adds it when the DPI changes. Do not use `AddFontDefault`: ImGui's built-in ProggyClean is a 13-pixel bitmap design and blurs at any other size, which reads as a fuzzy, pixelated interface.

## Settings

- A flat text file of key and value lines under the platform's per-user configuration directory in `openDAQ/Explorer`. Written to a temporary file and renamed. Lists are stored as one entry per line with a key suffix.

## Validation

- The shipped application carries no test hook, so the interactive tier runs in a harness built outside the implementation's tree: a second executable compiling the same sources, with the windowing, graphics and file-dialog calls it needs to control redirected through a force-included header. Nothing in the harness is committed with the implementation.
- Dear ImGui takes all of its input from the `ImGuiIO` structure, and the windowing backend does nothing but fill it. The walkthrough's interactive steps are therefore driven by adding mouse position, mouse button and key events to that structure and running frames, with no input from the operating system and without moving the machine's pointer. Hit testing, hover, the active item, dragging and keyboard navigation are the library's own code and behave exactly as they do under a real mouse; only the backend's translation of platform callbacks is skipped. The backend re-reads the real pointer while preparing a frame, but does so only when the window is focused, so an injected position survives precisely when the window is hidden or in the background, which is how this tier runs. Drive it against a focused window and the two fight.
- Captures are read back from the framebuffer once the frame is rendered, never from the screen, so the window needs neither focus nor visibility. Create it with the visibility hint off and the whole tier runs unattended; rendering into an offscreen framebuffer object removes any dependence on the window being composited at all.
- The pointer shape the interface asks for is readable with `ImGui::GetMouseCursor()`, so a row or splitter that leaves the wrong cursor set is caught like any other wrong value rather than by eye. It is reset at the start of every frame and filled as widgets are submitted, so it is read after the frame's contents and before the next frame begins.
