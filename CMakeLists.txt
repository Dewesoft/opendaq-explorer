cmake_minimum_required(VERSION 3.16)
project(AIOpenDAQ_Demo VERSION 1.0 LANGUAGES CXX)

# openDAQ at C:\opendaq-3.41 ships ONLY a Release build (links the release CRT).
# Force the release CRT (/MD) for EVERY configuration so a Debug-configured build
# of this app can't link the debug CRT (/MDd). Mixing the two CRTs gives each DLL
# its own heap; passing/freeing objects across the openDAQ boundary then corrupts
# memory and crashes at startup (VCRUNTIME140D access violation). With this,
# Debug only changes this app's own optimization/debug-info — the CRT stays
# openDAQ-compatible. Requires CMP0091 (NEW since CMake 3.15; honored here).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# --- Qt6 (radioconda or system) ---
# Set Qt6_DIR if not found automatically, e.g.:
#   cmake -DQt6_DIR=C:/Users/Spectra/radioconda/Library/lib/cmake/Qt6 ...
find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

# --- openDAQ C++ SDK ---
# Set opendaq_DIR to the folder containing opendaqConfig.cmake, e.g.:
#   cmake -Dopendaq_DIR=C:/opendaq/lib/cmake/opendaq ...
find_package(opendaq REQUIRED)

# ── Generate app.ico (DAQ waveform icon) at configure time ───────────────────
execute_process(
    COMMAND "C:/Users/Spectra/radioconda/python.exe"
            "${CMAKE_SOURCE_DIR}/generate_icon.py"
    RESULT_VARIABLE _ico_res
    OUTPUT_VARIABLE _ico_out
    ERROR_VARIABLE  _ico_err
)
if(NOT _ico_res EQUAL 0)
    message(WARNING "app.ico generation failed: ${_ico_err}")
else()
    message(STATUS "${_ico_out}")
endif()

set(SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/DevicesTab.cpp
    src/ConfigurationTab.cpp
    src/LiveViewTab.cpp
    src/SignalPlotWidget.cpp
    src/FftPlotWidget.cpp
    src/LivePlotsWidget.cpp
    src/ReaderThread.cpp
    src/Theme.cpp
    src/ScanWorker.cpp
    src/ReconnectWorker.cpp
)

# Embed the icon into the exe via a Windows resource file
if(WIN32)
    list(APPEND SOURCES "${CMAKE_SOURCE_DIR}/app.rc")
endif()

set(HEADERS
    src/MainWindow.h
    src/DevicesTab.h
    src/ConfigurationTab.h
    src/LiveViewTab.h
    src/SignalPlotWidget.h
    src/FftPlotWidget.h
    src/LivePlotsWidget.h
    src/ReaderThread.h
    src/Theme.h
    src/Log.h
    src/ArrowComboBox.h
    src/StartupTrace.h
    src/ScanWorker.h
    src/ReconnectWorker.h
)

add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})

set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME "OpenDAQExplorer"
    # Build as a GUI app (/SUBSYSTEM:WINDOWS) so no console window opens at start.
    WIN32_EXECUTABLE TRUE
)

target_include_directories(${PROJECT_NAME} PRIVATE src)

# Prevent Qt's 'signals' and 'slots' keyword macros from conflicting with openDAQ
# parameter names (openDAQ uses IList** signals as a parameter in several methods)
target_compile_definitions(${PROJECT_NAME} PRIVATE QT_NO_SIGNALS_SLOTS_KEYWORDS)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        Qt6::Core
        Qt6::Widgets
        daq::opendaq
)

# We build with /SUBSYSTEM:WINDOWS (WIN32_EXECUTABLE) so no console window opens.
# That subsystem's default entry point is WinMainCRTStartup (expects WinMain),
# but we keep a standard int main(). Point the linker at mainCRTStartup so our
# main() is used as the entry — no WinMain / Qt6::EntryPoint needed.
if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE "/ENTRY:mainCRTStartup")
endif()

# Install
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
)
