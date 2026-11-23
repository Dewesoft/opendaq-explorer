# openDAQ Explorer in C++ with Dear ImGui

An implementation of the openDAQ Explorer specification in [`../../docs/`](../../docs/README.md), built with C++20,
Dear ImGui, GLFW and OpenGL 3, following the stack guide in [`../../guides/cpp-imgui.md`](../../guides/cpp-imgui.md).

## Platforms

The openDAQ C++ SDK is published for Windows x64, Linux x64, Linux ARM64, macOS x64 and macOS ARM64, and those five pairs are in scope; every other dependency is built from source by CMake. Windows ARM64 is out of scope because no openDAQ C++ SDK is published for it. This build was compiled and validated on Windows x64 only.

## Prerequisites

| Tool | Minimum version | Notes |
|---|---|---|
| C++ compiler | C++20: MSVC 19.30 (Visual Studio 2022), GCC 11, Clang 14 | Must use the same compiler family and runtime the openDAQ SDK was built with |
| CMake | 3.24 | Any generator |
| openDAQ C++ SDK | 3.40.1 | Installed separately; not downloaded by the build |
| Git | any recent | Used by CMake to fetch the pinned dependencies on the first configure |
| Linux only | none stated | X11 or Wayland development headers and OpenGL development files, as GLFW requires |

The build checks the SDK version and fails configuration with a message naming the SDK, the minimum version and
how to point the build at an installation.

## Build and run

The SDK location is passed on the command line (or through the `openDAQ_DIR` environment variable); nothing in the
tree names it. The build copies the SDK runtime libraries (Windows) and the SDK's `modules` directory next to the
executable, so it starts from the build output with no environment variables set.

### Windows

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=<openDAQ install directory>
cmake --build build --config Release
build\Release\opendaq-explorer.exe
```

Any Visual Studio generator works (for example `"Visual Studio 18 2026"`). Release builds use the GUI subsystem; Debug
builds keep a console.

### Linux

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<openDAQ install directory>
cmake --build build -j
./build/opendaq-explorer
```

### macOS

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<openDAQ install directory>
cmake --build build -j
./build/opendaq-explorer
```

On Linux and macOS the SDK's shared libraries are found through the build rpath and only `modules` is copied. On
macOS the executable is an application bundle, `build/opendaq-explorer.app`.

### Packaging

Install into a directory, or let CPack write an archive (`.zip` on Windows and macOS, `.tar.gz` on Linux):

```
cmake --install build --config Release --prefix <directory>
cpack --config build/CPackConfig.cmake -C Release
```

The result is self-contained: the SDK's libraries sit beside the executable, its `modules` folder beneath it, on
Windows the Visual C++ runtime beside them, and `LICENSE`, `NOTICE` and `licenses` hold the notices of everything the
package ships. The SDK publishes no licence file of its own, so `packaging/LICENSE-openDAQ.txt` carries openDAQ's
licence as published in its repository.

### Modules

Modules are loaded from the directory named by `OPENDAQ_MODULES_PATH` when it is set, and otherwise from the SDK's
default location, which is the executable's own folder and the directories beneath it.

### Offline builds

Every fetched dependency can be pointed at a local copy, and nothing is then downloaded for it:

```
-DFETCHCONTENT_SOURCE_DIR_IMGUI=<path> -DFETCHCONTENT_SOURCE_DIR_GLFW=<path>
-DFETCHCONTENT_SOURCE_DIR_NFD=<path>   -DFETCHCONTENT_SOURCE_DIR_STB=<directory containing stb_image.h>
```

## Settings

A flat `key=value` text file, written to a temporary file and renamed into place:

| Platform | Path |
|---|---|
| Windows | `%APPDATA%\openDAQ\Explorer\settings.ini` |
| macOS | `~/Library/Application Support/openDAQ/Explorer/settings.ini` |
| Linux | `$XDG_CONFIG_HOME/openDAQ/Explorer/settings.ini`, or `~/.config/openDAQ/Explorer/settings.ini` |

Lists are stored one element per line as `key[index]=value`. Control characters, `\` and (in keys) `=` are escaped as
`\xHH` and `\\`, so path keys appear with their separators as `\x1F` (segments), `\x1E` (type and name) and `\x1D`
(ordinal). A file that is not UTF-8 text, contains a NUL byte, or has a line that is not a setting is renamed to
`settings.ini.corrupt` and the application starts with defaults.

## Dependencies

All versions are pinned at the top of [`CMakeLists.txt`](CMakeLists.txt).

| Dependency | Version | Licence | Role |
|---|---|---|---|
| openDAQ C++ SDK | 3.40.1 or newer (installed, not fetched) | Apache-2.0 | Device access |
| Dear ImGui | `v1.91.8-docking` | MIT | User interface, GLFW and OpenGL 3 backends, `imgui_stdlib` |
| GLFW | `3.4` | zlib | Window, input, DPI |
| nativefiledialog-extended | `v1.2.1` | zlib | The platform's file dialogs |
| stb_image | v2.30, commit `003501f6d7a8668ce8b6d875e34dd97ad0d5d5b5`, SHA-256 pinned | Public domain or MIT | Decoding the shipped icon PNGs |
| Roboto Medium font | as shipped in `assets/fonts` | Apache-2.0 | All text; embedded in the executable |

The build copies the licence texts of the fetched dependencies and of the font into a `licenses` folder next to the
executable, and the install adds openDAQ's licence, so they travel with a distributed binary. The application icon
(`assets/icon`) is the repository's own artwork; the PNGs are embedded for the window icon, `icon.ico` is the Windows
executable's resource, and the macOS bundle's icon is assembled from the PNGs at build time.

## Deviations

- **Failed display reads are reported once per distinct message.** A read that fails during a refresh of a connected device keeps the previous value and opens the error dialog "Reading from the device failed" the first time that message occurs, so a device whose property always fails to read does not reopen the dialog on every refresh.
- **A malformed setting is not rewritten until it is set again.** An unparseable value yields the default but stays in the file until the user changes that setting, like an unknown key.
- **The trees list what the SDK reports as visible.** Channels, function blocks and signals are read with the SDK's default (visible-only) listings, so a component the device hides is not shown in either tree.
- **All configurations use the release C runtime.** The SDK ships release binaries only, so Debug builds link `/MD` as well, which keeps the two runtimes from being mixed.
- **Status-dot tooltips list every status.** The status that set the colour comes first (or "Active"/"Inactive"), followed by all statuses with their messages.
