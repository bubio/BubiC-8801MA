cmake_minimum_required(VERSION 3.20)

project(BubiC-8801MA VERSION 1.4.1 LANGUAGES CXX)

# macOS の CFBundleVersion。リリースごとに 1 つ上げる
set(BUBIC_BUILD_NUMBER 14)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS deployment target" FORCE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build universal binary" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# MSVC Runtime Static Linking (Avoids "VCRUNTIME140.dll not found")
# Must be set BEFORE add_executable()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # Force UTF-8 for source and execution charset; required on Japanese
    # locale Windows where MSVC otherwise treats BOM-less sources as CP932.
    add_compile_options(/utf-8)
endif()

# Configure sources
set(COMMON_SOURCES
    src/common.cpp
    src/config.cpp
    src/debugger.cpp
    src/emu.cpp
    src/fifo.cpp
    src/fileio.cpp
)

set(VM_SOURCES
    src/vm/ay_3_891x.cpp
    src/vm/disk.cpp
    src/vm/event.cpp
    src/vm/fmgen/fmgen.cpp
    src/vm/fmgen/fmtimer.cpp
    src/vm/fmgen/opm.cpp
    src/vm/fmgen/opna.cpp
    src/vm/fmgen/psg.cpp
    src/vm/i8251.cpp
    src/vm/i8253.cpp
    src/vm/i8255.cpp
    src/vm/noise.cpp
    src/vm/pc80s31k.cpp
    src/vm/pc8801/diskio.cpp
    src/vm/pc8801/pc88.cpp
    src/vm/pc8801/pc8801.cpp
    src/vm/pcm1bit.cpp
    src/vm/pcm8bit.cpp
    src/vm/pioflow_log.cpp
    src/vm/prnfile.cpp
    src/vm/scsi_cdrom.cpp
    src/vm/scsi_dev.cpp
    src/vm/scsi_host.cpp
    src/vm/upd1990a.cpp
    src/vm/upd765a.cpp
    src/vm/ym2151.cpp
    src/vm/ym2203.cpp
    src/vm/z80.cpp
)

set(SDL_SOURCES
    src/sdl3/cli.cpp
    src/sdl3/main.cpp
    src/sdl3/osd.cpp
    src/sdl3/recorder.cpp
    src/sdl3/wav_writer.cpp
)

# =====================================
# SDL3 Configuration (Platform Policy)
# Linux / macOS : build from source
# Windows       : use official binary
# =====================================

set(BUBIC_SDL3_VERSION "3.4.22")

if(WIN32)
    # Windows: use prebuilt SDL3 (DLL)
    find_package(SDL3 REQUIRED CONFIG)
    message(STATUS "Using prebuilt SDL3 on Windows.")
else()
    # Linux / macOS: build SDL3 from source (static)
    include(FetchContent)

    FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        release-${BUBIC_SDL3_VERSION}
        GIT_SHALLOW    TRUE
    )

    # Static link (self-contained build)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON  CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_SAMPLES OFF CACHE BOOL "" FORCE)

    FetchContent_MakeAvailable(SDL3)

    if(NOT TARGET SDL3::SDL3)
        add_library(SDL3::SDL3 ALIAS SDL3-static)
    endif()

    message(STATUS "SDL3 fetched and built statically (Linux/macOS).")
endif()

# Dear ImGui
include(FetchContent)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.93.1
    # GIT_TAG        v1.91.8-docking # Use a stable tag
)
FetchContent_MakeAvailable(imgui)

# Add ImGui sources
set(IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)

# Icon
set(ICON_ICO  ${CMAKE_CURRENT_SOURCE_DIR}/assets/AppIcon.ico)

# macOS: compile AppIcon.icon (Icon Composer document) with actool.
# Produces Assets.car (used on macOS 26+ for Liquid Glass) and AppIcon.icns
# (fallback for older macOS). Requires Xcode 26+ on the build machine.
if(APPLE)
    set(ICON_DOC      ${CMAKE_CURRENT_SOURCE_DIR}/assets/AppIcon.icon)
    set(ICON_OUT_DIR  ${CMAKE_CURRENT_BINARY_DIR}/AppIconCompiled)
    set(ICON_CAR      ${ICON_OUT_DIR}/Assets.car)
    set(ICON_ICNS     ${ICON_OUT_DIR}/AppIcon.icns)

    file(GLOB_RECURSE ICON_DOC_SOURCES CONFIGURE_DEPENDS "${ICON_DOC}/*")

    # actool can only compile .icon documents on Xcode 26+. Otherwise fall back
    # to building AppIcon.icns from the PNG with sips/iconutil (no Assets.car).
    execute_process(COMMAND xcodebuild -version
                    OUTPUT_VARIABLE XCODE_VERSION_OUT
                    ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
    set(XCODE_MAJOR 0)
    if(XCODE_VERSION_OUT MATCHES "Xcode ([0-9]+)")
        set(XCODE_MAJOR ${CMAKE_MATCH_1})
    endif()

    if(XCODE_MAJOR GREATER_EQUAL 26)
        add_custom_command(
            OUTPUT  ${ICON_CAR} ${ICON_ICNS}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${ICON_OUT_DIR}
            COMMAND xcrun actool --compile ${ICON_OUT_DIR}
                                 --platform macosx
                                 --minimum-deployment-target ${CMAKE_OSX_DEPLOYMENT_TARGET}
                                 --app-icon AppIcon
                                 --output-partial-info-plist ${ICON_OUT_DIR}/AppIcon-partial.plist
                                 --output-format human-readable-text
                                 ${ICON_DOC}
            DEPENDS ${ICON_DOC_SOURCES}
            COMMENT "Compiling AppIcon.icon with actool"
            VERBATIM
        )
    else()
        message(STATUS "Xcode ${XCODE_MAJOR} < 26: building AppIcon.icns with iconutil (no Assets.car)")
        set(ICON_PNG    ${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_1024.png)
        set(ICONSET_DIR ${ICON_OUT_DIR}/AppIcon.iconset)
        set(ICON_CAR "")
        set(ICONSET_CMDS)
        foreach(sz 16 32 128 256 512)
            math(EXPR sz2 "${sz} * 2")
            list(APPEND ICONSET_CMDS
                COMMAND sips -z ${sz} ${sz} ${ICON_PNG} --out ${ICONSET_DIR}/icon_${sz}x${sz}.png
                COMMAND sips -z ${sz2} ${sz2} ${ICON_PNG} --out ${ICONSET_DIR}/icon_${sz}x${sz}@2x.png)
        endforeach()
        add_custom_command(
            OUTPUT  ${ICON_ICNS}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${ICONSET_DIR}
            ${ICONSET_CMDS}
            COMMAND iconutil -c icns ${ICONSET_DIR} -o ${ICON_ICNS}
            DEPENDS ${ICON_PNG}
            COMMENT "Generating AppIcon.icns with iconutil"
            VERBATIM
        )
    endif()
endif()

# Windows resource file (embeds .ico)
if(WIN32)
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/app.rc.in
        ${CMAKE_CURRENT_BINARY_DIR}/app.rc
        @ONLY
    )
    set(WIN_RC ${CMAKE_CURRENT_BINARY_DIR}/app.rc)
endif()

# Executable
add_executable(BubiC-8801MA
    src/stdafx.cpp # Add stdafx.cpp to the sources
    ${COMMON_SOURCES}
    ${VM_SOURCES}
    ${SDL_SOURCES}
    ${IMGUI_SOURCES}
    $<$<BOOL:${APPLE}>:${ICON_ICNS}>
    $<$<BOOL:${APPLE}>:${ICON_CAR}>
    $<$<BOOL:${WIN32}>:${WIN_RC}>
)

# Use Precompiled Headers to fix include order issues and speed up build
target_precompile_headers(BubiC-8801MA PRIVATE src/stdafx.h)

# Include directories
target_include_directories(BubiC-8801MA PRIVATE
    src
    src/vm
    src/sdl3
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)

# Link SDL3
target_link_libraries(BubiC-8801MA PRIVATE SDL3::SDL3)

if(WIN32 AND MSVC)
    # Build as a GUI app on Windows while keeping int main(...) entry point.
    target_link_options(BubiC-8801MA PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
endif()

# Bundle Dependencies
if(WIN32)
    # SDL3 runtime DLL path for packaging (preferred from workflow input).
    set(SDL3_RUNTIME_DLL "" CACHE FILEPATH "Path to SDL3 runtime DLL for packaging")
    if(SDL3_RUNTIME_DLL AND EXISTS "${SDL3_RUNTIME_DLL}")
        install(FILES "${SDL3_RUNTIME_DLL}" DESTINATION .) # DLLもインストールルートの直下に配置
    else()
        # Fallback: resolve DLL from imported SDL3 target.
        get_target_property(SDL3_LOCATION SDL3::SDL3 IMPORTED_LOCATION_RELEASE)
        if(NOT SDL3_LOCATION)
            get_target_property(SDL3_LOCATION SDL3::SDL3 IMPORTED_LOCATION)
        endif()
        if(SDL3_LOCATION)
            install(FILES ${SDL3_LOCATION} DESTINATION .) # DLLもインストールルートの直下に配置
        endif()
    endif()
elseif(APPLE)
    # バンドル内の Frameworks を検索パスに追加
    set_target_properties(BubiC-8801MA PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/assets/Info.plist
    )
endif()

if(APPLE)
    target_link_libraries(BubiC-8801MA PRIVATE "-framework CoreFoundation")
endif()

# Installation Rules
include(GNUInstallDirs)
install(TARGETS BubiC-8801MA
    # macOS は .app バンドルとしてルートに配置
    BUNDLE DESTINATION "$<$<BOOL:${APPLE}>:.>"
    # Windows は exe をインストールルートの直下に配置
    # Linux は標準の bin ディレクトリに配置
    RUNTIME DESTINATION "$<$<AND:$<BOOL:${WIN32}>,$<NOT:$<BOOL:${APPLE}>>>:.>$<$<NOT:$<BOOL:${WIN32}>>:$<IF:$<BOOL:${APPLE}>,.,${CMAKE_INSTALL_BINDIR}>>"
)

if(UNIX AND NOT APPLE)
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/linux/bubic-8801ma.desktop.in
        ${CMAKE_CURRENT_BINARY_DIR}/bubic-8801ma.desktop
        COPYONLY
    )

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/bubic-8801ma.desktop
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
    )

    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_1024.png
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/1024x1024/apps
        RENAME bubic-8801ma.png
    )

    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_1024.png
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/pixmaps
        RENAME bubic-8801ma.png
    )
endif()

# CPack Configuration
set(CPACK_PACKAGE_NAME "BubiC-8801MA")
set(CPACK_PACKAGE_VENDOR "bubio")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "BubiC-8801MA - PC-8801MA Emulator")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_CONTACT "bubio")

if(WIN32)
    set(CPACK_GENERATOR "ZIP")
elseif(APPLE)
    set(CPACK_GENERATOR "DragNDrop")
elseif(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR "DEB;RPM;TGZ")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "bubio")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6, libstdc++6, libasound2, libx11-6")
endif()

include(CPack)

# Platform specific settings
if(APPLE)
    set_source_files_properties(${ICON_ICNS} ${ICON_CAR} PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources
        GENERATED TRUE
    )
    set_target_properties(BubiC-8801MA PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "BubiC-8801MA"
        MACOSX_BUNDLE_DISPLAY_NAME "BubiC-8801MA"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.bubio.BubiC-8801MA"
        MACOSX_BUNDLE_COPYRIGHT "Copyright (C) 2026 Bubio"
        MACOSX_BUNDLE_BUNDLE_VERSION "${BUBIC_BUILD_NUMBER}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "AppIcon.icns"
    )
endif()

# Definition for SDL3
target_compile_definitions(BubiC-8801MA PRIVATE
    USE_SDL3
    _PC8801MA
    APP_VERSION_STRING="${PROJECT_VERSION}"
)

if(WIN32)
    target_compile_definitions(BubiC-8801MA PRIVATE
        DISABLE_ZLIB
        WIN32_LEAN_AND_MEAN
    )
endif()

# =====================================
# Tests (ctest)
# Windows では未検証のため既定で無効
# =====================================
if(WIN32)
    option(BUBIC_BUILD_TESTS "Build unit tests" OFF)
else()
    option(BUBIC_BUILD_TESTS "Build unit tests" ON)
endif()

if(BUBIC_BUILD_TESTS)
    enable_testing()

    # DISK を EMU なしで動かすため _ANY2D88 でビルドする
    add_executable(disk_reopen_test
        tests/disk_reopen_test.cpp
        src/vm/disk.cpp
        src/common.cpp
        src/fileio.cpp
    )
    target_include_directories(disk_reopen_test PRIVATE src src/vm)
    target_compile_definitions(disk_reopen_test PRIVATE _ANY2D88
        APP_VERSION_STRING="${PROJECT_VERSION}")
    add_test(NAME disk_reopen_test COMMAND disk_reopen_test
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

    # Shift_JIS のディスク名の UTF-8 変換
    add_executable(sjis_test
        tests/sjis_test.cpp
        src/common.cpp
        src/fileio.cpp
    )
    target_include_directories(sjis_test PRIVATE src src/vm)
    target_compile_definitions(sjis_test PRIVATE _ANY2D88
        APP_VERSION_STRING="${PROJECT_VERSION}")
    add_test(NAME sjis_test COMMAND sjis_test
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

    # 録音・録画: WAV ヘッダと音声基準の同期の式
    add_executable(recorder_test
        tests/recorder_test.cpp
        src/sdl3/wav_writer.cpp
    )
    target_include_directories(recorder_test PRIVATE src/sdl3)
    add_test(NAME recorder_test COMMAND recorder_test
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

    # コマンドライン解析（QUASI88 形式）
    add_executable(cli_test
        tests/cli_test.cpp
        src/sdl3/cli.cpp
    )
    target_include_directories(cli_test PRIVATE src/sdl3)
    add_test(NAME cli_test COMMAND cli_test
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
