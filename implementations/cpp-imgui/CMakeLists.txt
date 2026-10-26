cmake_minimum_required(VERSION 3.24)
project(OpenDaqExplorer LANGUAGES C CXX)

set(OPENDAQ_MIN_VERSION 3.40.1)

set(IMGUI_TAG v1.91.8-docking)
set(GLFW_TAG 3.4)
set(NFD_TAG v1.2.1)
set(STB_COMMIT 003501f6d7a8668ce8b6d875e34dd97ad0d5d5b5)
set(STB_IMAGE_SHA256 594c2fe35d49488b4382dbfaec8f98366defca819d916ac95becf3e75f4200b3)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The SDK ships release binaries only; every configuration links the same runtime they were built with.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)

find_package(openDAQ CONFIG QUIET)
if(NOT openDAQ_FOUND)
    message(FATAL_ERROR
        "openDAQ SDK not found. openDAQ Explorer needs the openDAQ C++ SDK ${OPENDAQ_MIN_VERSION} or newer. "
        "Point the build at an installation with -DCMAKE_PREFIX_PATH=<sdk root> or the openDAQ_DIR environment variable.")
endif()
if(openDAQ_VERSION VERSION_LESS OPENDAQ_MIN_VERSION)
    message(FATAL_ERROR
        "openDAQ SDK ${openDAQ_VERSION} found at ${openDAQ_DIR}, but ${OPENDAQ_MIN_VERSION} or newer is required. "
        "Point the build at a newer installation with -DCMAKE_PREFIX_PATH=<sdk root> or the openDAQ_DIR environment variable.")
endif()

include(FetchContent)
# Each dependency can be pointed at a local checkout with FETCHCONTENT_SOURCE_DIR_<NAME>, e.g.
# -DFETCHCONTENT_SOURCE_DIR_IMGUI=<path>; nothing is downloaded for it then.
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG ${IMGUI_TAG} GIT_SHALLOW TRUE)
FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG ${GLFW_TAG} GIT_SHALLOW TRUE)
FetchContent_Declare(nfd GIT_REPOSITORY https://github.com/btzy/nativefiledialog-extended.git GIT_TAG ${NFD_TAG} GIT_SHALLOW TRUE)
FetchContent_Declare(stb
    URL https://raw.githubusercontent.com/nothings/stb/${STB_COMMIT}/stb_image.h
    URL_HASH SHA256=${STB_IMAGE_SHA256}
    DOWNLOAD_NO_EXTRACT TRUE)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(NFD_INSTALL OFF CACHE BOOL "" FORCE)
set(NFD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(imgui glfw nfd stb)

find_package(OpenGL REQUIRED)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_DEFAULT_FONT IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

include(cmake/EmbedFiles.cmake)
set(EMBED_DIR ${CMAKE_CURRENT_BINARY_DIR}/embedded)
embed_files(${EMBED_DIR}/embedded_assets.h
    font_roboto_medium assets/fonts/Roboto-Medium.ttf
    icon_16 assets/icon/icon-16.png
    icon_24 assets/icon/icon-24.png
    icon_32 assets/icon/icon-32.png
    icon_48 assets/icon/icon-48.png
    icon_64 assets/icon/icon-64.png
    icon_128 assets/icon/icon-128.png
    icon_256 assets/icon/icon-256.png)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
add_executable(opendaq-explorer ${APP_SOURCES} ${EMBED_DIR}/embedded_assets.h)
if(WIN32)
    target_sources(opendaq-explorer PRIVATE res/app.rc)
    set_target_properties(opendaq-explorer PROPERTIES WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)
    target_compile_definitions(opendaq-explorer PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()
target_include_directories(opendaq-explorer PRIVATE src ${EMBED_DIR} ${stb_SOURCE_DIR})
target_link_libraries(opendaq-explorer PRIVATE daq::opendaq imgui nfd)
target_precompile_headers(opendaq-explorer PRIVATE <opendaq/opendaq.h>)
if(MSVC)
    target_compile_options(opendaq-explorer PRIVATE /W4 /utf-8 /wd4100 /wd4458)
    target_link_options(opendaq-explorer PRIVATE /ENTRY:mainCRTStartup)
else()
    target_compile_options(opendaq-explorer PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
if(APPLE)
    set_target_properties(opendaq-explorer PROPERTIES BUILD_RPATH "${openDAQ_DIR}/../../../lib")
elseif(UNIX)
    set_target_properties(opendaq-explorer PROPERTIES BUILD_RPATH "$<TARGET_FILE_DIR:daq::opendaq>")
endif()

set(NOTICE_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE-Roboto.txt
    ${imgui_SOURCE_DIR}/LICENSE.txt
    ${glfw_SOURCE_DIR}/LICENSE.md
    ${nfd_SOURCE_DIR}/LICENSE)
add_custom_command(TARGET opendaq-explorer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:opendaq-explorer>/licenses
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE-Roboto.txt $<TARGET_FILE_DIR:opendaq-explorer>/licenses/Roboto.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${imgui_SOURCE_DIR}/LICENSE.txt $<TARGET_FILE_DIR:opendaq-explorer>/licenses/DearImGui.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${glfw_SOURCE_DIR}/LICENSE.md $<TARGET_FILE_DIR:opendaq-explorer>/licenses/GLFW.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${nfd_SOURCE_DIR}/LICENSE $<TARGET_FILE_DIR:opendaq-explorer>/licenses/nativefiledialog-extended.txt
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${OPENDAQ_MODULES_DIR} $<TARGET_FILE_DIR:opendaq-explorer>/modules
    VERBATIM)
if(WIN32)
    add_custom_command(TARGET opendaq-explorer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:opendaq-explorer> $<TARGET_FILE_DIR:opendaq-explorer>
        COMMAND_EXPAND_LISTS)
endif()
