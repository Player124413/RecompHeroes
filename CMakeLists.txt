cmake_minimum_required(VERSION 3.25)
project(SonicHeroesRecomp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(ANDROID)
    # All static inputs (gxruntime, aurora, SDL3, sh_ppc, sh_runtime) are linked
    # into libmain.so — arm64 requires -fPIC everywhere.
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# Directory holding the C++ that HeroesRecomp generated from the user's own main.dol.
set(SH_PPC_DIR "" CACHE PATH "HeroesRecomp output directory (ppc/)")

# ---- Native platform layer: GX renderer (WebGPU -> D3D12/Vulkan), input, audio ----
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
if(ANDROID)
    # nod has no prebuilt for Android (only win/linux/mac); the in-app disc importer
    # is Phase 4. The runtime smoke and the game itself do not need DVD on-device:
    # game/ is exported on the PC and pushed with adb. Turn the nod provider off here.
    set(AURORA_ENABLE_DVD OFF CACHE BOOL "" FORCE)
else()
    set(AURORA_ENABLE_DVD ON CACHE BOOL "" FORCE)   # pulls in nod (disc image reader)
endif()
set(AURORA_DAWN_PROVIDER package CACHE STRING "" FORCE)
set(AURORA_NOD_PROVIDER package CACHE STRING "" FORCE)
set(AURORA_NOD_LINKAGE static CACHE STRING "" FORCE)
set(AURORA_SDL3_PROVIDER vendor CACHE STRING "" FORCE)
set(FETCHCONTENT_SOURCE_DIR_SDL "${CMAKE_CURRENT_SOURCE_DIR}/lib/SDL" CACHE PATH "" FORCE)
# Renderer libs: same ISA as the game code (the exe already requires AVX2) and
# CodeView line info so the sampling profiler can attribute lines.
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/arch:AVX2> $<$<COMPILE_LANGUAGE:C,CXX>:/Z7>)
else()
    # Linux/Android (Clang/GCC): AVX2 + FMA like /arch:AVX2 (x86_64 only), line tables only.
    set(SH_HAS_AVX2 TRUE)
    if(ANDROID AND NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "x86_64")
        set(SH_HAS_AVX2 FALSE)
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set(SH_LINE_INFO -gline-tables-only)
    else()
        set(SH_LINE_INFO -g1)
    endif()
    if(SH_HAS_AVX2)
        add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-mavx2> $<$<COMPILE_LANGUAGE:C,CXX>:-mfma>)
    endif()
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:${SH_LINE_INFO}>")
endif()
add_subdirectory(lib/GXRuntime EXCLUDE_FROM_ALL)

# ---- borealis PC layer (Nookery-style launcher/settings, adapted to Heroes) ----
# Non-UI modules (config/data/disc/cli/log/update/file_select/crash) build
# against the vendored Aurora fork. The RmlUi launcher UI (SH_BOREALIS_UI)
# additionally needs the upstream aurora pad/input APIs and is gated off until
# the fork is upgraded; see docs/nookery_port.md.
option(SH_BOREALIS "Build the borealis PC layer (config.json, data folder, disc verification)" OFF)
option(SH_BOREALIS_UI "Build the RmlUi launcher/settings UI (needs new aurora)" OFF)
if(SH_BOREALIS)
    set(BOREALIS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_UI OFF CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_DISC ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_UPDATE ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_FILE_SELECT ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_CRASH ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_CONFIG ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_DATA ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_IO ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_CLI ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_HTTP ON CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_NET OFF CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_WEBSOCKET OFF CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_DISCORD OFF CACHE BOOL "" FORCE)
    set(BOREALIS_ENABLE_SENTRY OFF CACHE BOOL "" FORCE)
    add_subdirectory(extern/borealis EXCLUDE_FROM_ALL)

    add_library(heroes_pc STATIC
        pc/src/heroes_disc.cpp
        pc/src/heroes_settings.cpp
        pc/src/heroes_data.cpp
        pc/src/heroes_cli.cpp)
    target_include_directories(heroes_pc PUBLIC pc/include)
    # Repo root so UI sources can include "lib/GXRuntime/graphics/aurora/lib/window.hpp"
    # (same internal header Nookery uses as "extern/aurora/lib/window.hpp").
    # runtime/src for runtime.h (the g_settings bridge).
    target_include_directories(heroes_pc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} runtime/src)
    target_link_libraries(heroes_pc PUBLIC
        borealis::config borealis::data borealis::disc borealis::cli
        borealis::log borealis::update borealis::file_select borealis::crash
        borealis::io borealis::http
        aurora::core aurora::dvd)
    if(SH_BOREALIS_UI)
        # RmlUi launcher/settings UI. Requires the upstream aurora (pad/input/
        # binding APIs) that the vendored fork does not provide yet.
        target_sources(heroes_pc PRIVATE
            pc/src/ui/localization.cpp
            pc/src/ui/theme.cpp
            pc/src/ui/ui.cpp
            pc/src/ui/prelaunch.cpp
            pc/src/ui/settings.cpp
            pc/src/ui/menu_bar.cpp
            pc/src/ui/scrolling_background.cpp
            pc/src/ui/bool_button.cpp
            pc/src/ui/number_button.cpp
            pc/src/ui/adjust_arrows.cpp)
        target_link_libraries(heroes_pc PUBLIC borealis::ui)
        target_compile_definitions(heroes_pc PUBLIC HEROES_HAS_BOREALIS_UI=1)
    endif()

    # disc_hash: print the XXH3-128 of a disc image, to fill the expectedHash placeholders in
    # pc/src/heroes_disc.cpp (AcceptedDiscs). Only builds when nod is available.
    if(TARGET nod::nod OR TARGET aurora::dvd)
        if(TARGET nod::nod)
            set(_disc_hash_nod nod::nod)
        else()
            set(_disc_hash_nod aurora::dvd)
        endif()
        if(TARGET xxhash)
            set(_disc_hash_xxhash xxhash)
        elseif(TARGET xxHash::xxhash)
            set(_disc_hash_xxhash xxHash::xxhash)
        endif()
        if(_disc_hash_xxhash)
            add_executable(disc_hash tools/disc_hash.cpp)
            target_link_libraries(disc_hash PRIVATE ${_disc_hash_nod} ${_disc_hash_xxhash})
        endif()
    endif()
endif()

# ---- Disc export (user's own disc image -> game/) ----
# nod/aurora::dvd do not exist on Android (no prebuilt; in-app importer is Phase 4).
# The export happens on the host (tools/shexport), never on the device for now.
if(NOT ANDROID)
    add_library(sh_disc STATIC common/disc_export.cpp)
    target_include_directories(sh_disc PUBLIC common)
    target_link_libraries(sh_disc PUBLIC aurora::dvd)

    add_executable(shexport tools/shexport.cpp)
    target_link_libraries(shexport PRIVATE sh_disc)
endif()

# ---- HeroesRecomp: static recompiler, Gekko PowerPC -> C++ ----
# Host tool: generates ppc/ on the developer's machine; never built for Android.
if(NOT ANDROID)
    add_executable(heroesrecomp
        recomp/main.cpp
        recomp/dol.cpp
        recomp/analysis.cpp
        recomp/emitter.cpp)
    target_include_directories(heroesrecomp PRIVATE recomp runtime/include)
endif()

# ---- Runtime sources (shared by the game and the Android smoke library) ----
set(SH_RUNTIME_SOURCES
    runtime/src/main.cpp
    runtime/src/memory.cpp
    runtime/src/machine.cpp
    runtime/src/threads.cpp
    runtime/src/devices.cpp
    runtime/src/dvd.cpp
    runtime/src/dsp.cpp
    runtime/src/hle.cpp
    runtime/src/settings.cpp
    runtime/src/perf.cpp
    runtime/src/hd_font.cpp
    runtime/src/button_icons.cpp
    runtime/src/pad_led.cpp
    runtime/src/skip_intro.cpp
    runtime/src/updater.cpp
    runtime/src/pc_previews.cpp
    runtime/src/hd_text.cpp
    runtime/src/debug_watch.cpp
    runtime/src/options_hex.cpp
    runtime/src/pause_options.cpp
    runtime/src/mods.cpp
    runtime/src/custom_assets.cpp
    runtime/src/pak.cpp
    runtime/src/menu_assets.cpp
    runtime/src/menu_title_font.cpp
    runtime/src/profiler.cpp)
if(WIN32)
    list(APPEND SH_RUNTIME_SOURCES runtime/src/platform_win.cpp runtime/src/installer.cpp runtime/src/update_window.cpp runtime/res/app.rc)
elseif(ANDROID)
    # The in-app disc importer (installer_posix) and update window are not ported yet;
    # platform_android.cpp provides stubs for their entry points (RunInstaller, UpdateWindow,
    # EnsureLinuxShortcuts). Everything else is shared with Linux.
    list(APPEND SH_RUNTIME_SOURCES runtime/src/platform_android.cpp)
    find_package(Threads REQUIRED)
else()
    list(APPEND SH_RUNTIME_SOURCES runtime/src/platform_posix.cpp runtime/src/installer_posix.cpp
         runtime/src/update_window_posix.cpp runtime/src/ui_posix.cpp)
    find_package(Threads REQUIRED)
endif()

# ---- The game ----
if(SH_PPC_DIR AND EXISTS "${SH_PPC_DIR}/ppc_config.h")
    file(GLOB SH_PPC_SOURCES CONFIGURE_DEPENDS "${SH_PPC_DIR}/ppc_recomp.*.cpp")
    add_library(sh_ppc STATIC ${SH_PPC_SOURCES} "${SH_PPC_DIR}/ppc_func_mapping.cpp")
    target_include_directories(sh_ppc PUBLIC "${SH_PPC_DIR}" runtime/include)
    if(MSVC)
        # FMA for the fmadd family; strict IEEE (no fast-math) to match Gekko results.
        # Recompiled code: line tables only (function names + lines for the profiler / crash logs).
        # Full /Z7 type info made a ~400 MB PDB and slowed every link.
        target_compile_options(sh_ppc PRIVATE /bigobj /w /arch:AVX2 -gline-tables-only)
    else()
        target_compile_options(sh_ppc PRIVATE -w)
    endif()

endif()
if(SH_PPC_DIR AND EXISTS "${SH_PPC_DIR}/ppc_config.h" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/main.cpp")
    function(sh_game_exe name)
        # On Android there is exactly one game target, named `main`, built as a shared
        # library (libmain.so) that SDLActivity loads. `targets 'main'` in Gradle's
        # externalNativeBuild refers to this target name.
        set(_t ${name})
        if(ANDROID)
            set(_t main)
            add_library(main SHARED ${SH_RUNTIME_SOURCES} ${ARGN})
        elseif(WIN32)
            add_executable(${name} WIN32 ${SH_RUNTIME_SOURCES} ${ARGN})
        else()
            add_executable(${name} ${SH_RUNTIME_SOURCES} ${ARGN})
        endif()
        target_include_directories(${_t} PRIVATE runtime/include runtime/src)
        # Release version (updater.cpp compares it with the latest GitHub release): bump per release.
        target_compile_definitions(${_t} PRIVATE SH_VERSION="0.9.0")
        if(ANDROID)
            # sh_disc (nod) has no Android build — disc export happens on the host.
            target_link_libraries(${_t} PRIVATE sh_ppc GXRuntime::runtime GXRuntime::aurora zstd::libzstd)
        else()
            target_link_libraries(${_t} PRIVATE sh_ppc sh_disc GXRuntime::runtime GXRuntime::aurora zstd::libzstd)
        endif()
        if(SH_BOREALIS)
            target_link_libraries(${_t} PRIVATE heroes_pc)
            target_compile_definitions(${_t} PRIVATE HEROES_HAS_BOREALIS=1)
            # RmlUi resources (pc/res) next to the executable, like Nookery.
            add_custom_command(TARGET ${_t} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                        "${CMAKE_CURRENT_SOURCE_DIR}/pc/res" "$<TARGET_FILE_DIR:${_t}>/res")
        endif()
        if(WIN32)
            target_link_libraries(${_t} PRIVATE winmm comctl32 comdlg32 gdiplus bcrypt dwmapi dbghelp shell32)
        elseif(ANDROID)
            # Android 15+ (16 KB page size) devices: align segments accordingly.
            target_link_options(${_t} PRIVATE "-Wl,--max-page-size=16384")
        else()
            target_link_libraries(${_t} PRIVATE Threads::Threads ${CMAKE_DL_LIBS} imgui)  # imgui: launcher / update window draw lists
            if(NOT ANDROID)
                # Finds its data (game/, mods/, ...) next to the executable; no install step.
                set_target_properties(${_t} PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
            endif()
        endif()
        if(MSVC)
            target_compile_options(${_t} PRIVATE /arch:AVX2 /Z7)
            target_link_options(${_t} PRIVATE /STACK:16777216 /DEBUG)
        endif()
        if(WIN32)
            # WebGPU runtime (Dawn) and the D3D12 shader compiler ship next to the executable.
            file(GLOB SH_DAWN_DLLS "${CMAKE_BINARY_DIR}/_deps/dawn_prebuilt-src/bin/*.dll")
            foreach(dll ${SH_DAWN_DLLS})
                add_custom_command(TARGET ${_t} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dll}" "$<TARGET_FILE_DIR:${_t}>")
            endforeach()
        endif()
    endfunction()
    sh_game_exe(SonicHeroes)
    # debugHeroes.exe: the same game plus the testing tools (stage / team picker, dialogue and victory
    # triggers). A separate target, so SonicHeroes.exe never contains them; never packaged.
    # Linux: no picker (--team/--stage or SH_DBG_TEAM / SH_DBG_STAGE), F-keys from SDL.
    option(SH_DEBUG_TOOLS "Also build debugHeroes (testing tools)" ON)
    if(SH_DEBUG_TOOLS AND ANDROID)
        set(SH_DEBUG_TOOLS OFF)
    endif()
    if(SH_DEBUG_TOOLS)
        sh_game_exe(debugHeroes runtime/src/debug_tools.cpp)
        target_compile_definitions(debugHeroes PRIVATE SH_DEBUG_TOOLS=1)
    endif()
    # Previews of the startup windows, never packaged: debugLauncher.exe opens the install launcher
    # (even with game/ exported) and exits after it; debugUpdate.exe shows the update modal for a
    # made-up newer version and only reports the choice (no download, no ini change).
    # Windows only, small: the window code plus stubs (debug_ui.cpp), not the game.
    if(WIN32)
        foreach(ui debugLauncher debugUpdate)
            if(ui STREQUAL "debugUpdate")
                add_executable(${ui} WIN32 runtime/src/debug_ui.cpp runtime/src/pak.cpp runtime/src/update_window.cpp runtime/res/app.rc)
                target_compile_definitions(${ui} PRIVATE SH_DEBUG_UPDATE=1 SH_VERSION="0.9.0")
            else()
                add_executable(${ui} WIN32 runtime/src/debug_ui.cpp runtime/src/pak.cpp runtime/src/installer.cpp runtime/res/app.rc)
                target_compile_definitions(${ui} PRIVATE SH_DEBUG_LAUNCHER=1)
            endif()
            target_include_directories(${ui} PRIVATE runtime/include runtime/src)
            target_link_libraries(${ui} PRIVATE sh_disc zstd::libzstd gdiplus dwmapi shell32 comdlg32 bcrypt)
        endforeach()
    endif()
endif()

# ---- Android: compile-check the whole runtime layer under the NDK -------------
# The game target only links when SH_PPC_DIR holds a real ppc/ tree, but the
# runtime must always stay compilable on Android. Built (not linked) on every
# Android configure; see .github/workflows/build-apk.yml (aurora-android-smoke).
if(ANDROID)
    # tools/ci_fixtures/ppc holds compile-only placeholder headers (PPC_CONFIG_*,
    # ppc_symbols.h, ppc_recomp_shared.h) so the runtime compiles before HeroesRecomp
    # has produced a real ppc/ tree.
    add_library(sh_runtime STATIC ${SH_RUNTIME_SOURCES})
    target_include_directories(sh_runtime PRIVATE runtime/include runtime/src ${CMAKE_CURRENT_SOURCE_DIR}/tools/ci_fixtures/ppc)
    target_compile_definitions(sh_runtime PRIVATE SH_VERSION=\"0.9.0\")
    target_link_libraries(sh_runtime PUBLIC Threads::Threads ${CMAKE_DL_LIBS}
        GXRuntime::runtime GXRuntime::aurora zstd::libzstd)
endif()
