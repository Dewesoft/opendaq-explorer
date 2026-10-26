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
    set(ICONSET ${CMAKE_CURRENT_BINARY_DIR}/opendaq-explorer.iconset)
    set(ICNS ${CMAKE_CURRENT_BINARY_DIR}/opendaq-explorer.icns)
    set(ICON_COMMANDS)
    set(ICON_SOURCES)
    foreach(pair 16:16x16 32:16x16@2x 32:32x32 64:32x32@2x 128:128x128 256:128x128@2x 256:256x256)
        string(REPLACE ":" ";" pair ${pair})
        list(GET pair 0 size)
        list(GET pair 1 name)
        set(png ${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/icon-${size}.png)
        list(APPEND ICON_COMMANDS COMMAND ${CMAKE_COMMAND} -E copy ${png} ${ICONSET}/icon_${name}.png)
        list(APPEND ICON_SOURCES ${png})
    endforeach()
    list(REMOVE_DUPLICATES ICON_SOURCES)
    add_custom_command(OUTPUT ${ICNS}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${ICONSET}
        ${ICON_COMMANDS}
        COMMAND iconutil -c icns ${ICONSET} -o ${ICNS}
        DEPENDS ${ICON_SOURCES}
        VERBATIM)
    target_sources(opendaq-explorer PRIVATE ${ICNS})
    set_source_files_properties(${ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(opendaq-explorer PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "openDAQ Explorer"
        MACOSX_BUNDLE_GUI_IDENTIFIER com.dewesoft.opendaq-explorer
        MACOSX_BUNDLE_ICON_FILE opendaq-explorer.icns
        BUILD_RPATH "${openDAQ_DIR}/../../../lib"
        INSTALL_RPATH "@executable_path")
    set(BUILD_LICENSE_DIR $<TARGET_BUNDLE_CONTENT_DIR:opendaq-explorer>/Resources/licenses)
elseif(UNIX)
    set_target_properties(opendaq-explorer PROPERTIES
        BUILD_RPATH "$<TARGET_FILE_DIR:daq::opendaq>"
        INSTALL_RPATH "$ORIGIN")
endif()
if(NOT APPLE)
    set(BUILD_LICENSE_DIR $<TARGET_FILE_DIR:opendaq-explorer>/licenses)
endif()

set(LICENSES
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/LICENSE-openDAQ.txt|openDAQ.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE-Roboto.txt|Roboto.txt"
    "${imgui_SOURCE_DIR}/LICENSE.txt|DearImGui.txt"
    "${glfw_SOURCE_DIR}/LICENSE.md|GLFW.txt"
    "${nfd_SOURCE_DIR}/LICENSE|nativefiledialog-extended.txt")
set(LICENSE_COMMANDS)
foreach(entry IN LISTS LICENSES)
    string(REPLACE "|" ";" entry ${entry})
    list(GET entry 0 source)
    list(GET entry 1 name)
    list(APPEND LICENSE_COMMANDS COMMAND ${CMAKE_COMMAND} -E copy_if_different ${source} ${BUILD_LICENSE_DIR}/${name})
    install(FILES ${source} DESTINATION licenses RENAME ${name})
endforeach()
add_custom_command(TARGET opendaq-explorer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${BUILD_LICENSE_DIR}
    ${LICENSE_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${OPENDAQ_MODULES_DIR} $<TARGET_FILE_DIR:opendaq-explorer>/modules
    VERBATIM)
if(WIN32)
    add_custom_command(TARGET opendaq-explorer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:opendaq-explorer> $<TARGET_FILE_DIR:opendaq-explorer>
        COMMAND_EXPAND_LISTS)
endif()

install(TARGETS opendaq-explorer BUNDLE DESTINATION . RUNTIME DESTINATION .)
install(FILES packaging/LICENSE packaging/NOTICE DESTINATION .)
if(APPLE)
    set(INSTALL_BIN_DIR opendaq-explorer.app/Contents/MacOS)
else()
    set(INSTALL_BIN_DIR .)
    # The bundle already carries the modules the build copied into it.
    install(DIRECTORY ${OPENDAQ_MODULES_DIR}/ DESTINATION modules)
endif()
install(IMPORTED_RUNTIME_ARTIFACTS daq::opendaq daq::daqcoreobjects daq::daqcoretypes
    RUNTIME DESTINATION ${INSTALL_BIN_DIR} LIBRARY DESTINATION ${INSTALL_BIN_DIR})
if(WIN32)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    include(InstallRequiredSystemLibraries)
endif()
if(APPLE)
    # The install rpath rewrite breaks the ad-hoc signature.
    install(CODE "execute_process(COMMAND codesign --force --deep --sign - \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/opendaq-explorer.app\" COMMAND_ERROR_IS_FATAL ANY)")
endif()

if(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR TGZ)
else()
    set(CPACK_GENERATOR ZIP)
endif()
set(CPACK_PACKAGE_NAME opendaq-explorer)
include(CPack)