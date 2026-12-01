# Harness: compile the borealis PC layer + heroes_pc and run an end-to-end smoke test
# without a GPU (Dawn) or nod. The aurora layer is a header-only stub backed by the
# vendored fork's headers, exactly what heroes_pc compiles against; nod's FFI is replaced
# by a functional stub (tools/harness/nod_stub.c) that serves a raw GameCube ISO.
#
# The full SonicHeroes target cannot link without Dawn (downloaded by the aurora build)
# and nod (needs Rust, or the prebuilt package), so this harness is the only sandbox-
# friendly end-to-end check. See docs/nookery_port.md.
#
# Usage:
#   cmake -S tools/harness -B build-harness -G Ninja -DCMAKE_PREFIX_PATH=<sdl3-prefix>
#   cmake --build build-harness
#   build-harness/harness_check
#
# CMAKE_PREFIX_PATH must point at an SDL3 >= 3.x installation (the aurora fork links SDL).
# Optional cache var:
#   NOD_INCLUDE            - path to nod's nod-ffi/include; defaults to the vendored
#                            nod.h in this directory (MIT/Apache-2.0, nod v2.0.0-alpha.10)
#   FETCHCONTENT_SOURCE_DIR_{FMT,NLOHMANN_JSON,CXXOPTS,XXHASH}
#                          - pre-seeded FetchContent sources (offline machines); unset = download
cmake_minimum_required(VERSION 3.25)
project(heroes_harness LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

get_filename_component(HEROES_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(NOD_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH "path to nod-ffi/include (must contain nod.h)")

# Pre-seeded FetchContent sources, only if the caller provides them.
foreach(dep FMT NLOHMANN_JSON CXXOPTS XXHASH)
    set(_var "FETCHCONTENT_SOURCE_DIR_${dep}")
    if(DEFINED ${_var} AND NOT EXISTS "${${_var}}")
        message(WARNING "tools/harness: ${_var}='${${_var}}' does not exist; ignoring (FetchContent will download)")
        unset(${_var} CACHE)
    endif()
endforeach()

# Stub aurora targets using the fork's headers (and nod's FFI header for dvd).
add_library(aurora_core INTERFACE)
add_library(aurora::core ALIAS aurora_core)
target_include_directories(aurora_core INTERFACE ${HEROES_ROOT}/lib/GXRuntime/graphics/aurora/include)

add_library(aurora_dvd INTERFACE)
add_library(aurora::dvd ALIAS aurora_dvd)
target_include_directories(aurora_dvd INTERFACE ${HEROES_ROOT}/lib/GXRuntime/graphics/aurora/include ${NOD_INCLUDE})

find_package(SDL3 CONFIG REQUIRED)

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

add_subdirectory(${HEROES_ROOT}/extern/borealis ${CMAKE_BINARY_DIR}/borealis EXCLUDE_FROM_ALL)

# Same sources/flags as the real CMakeLists SH_BOREALIS block.
add_library(heroes_pc STATIC
    ${HEROES_ROOT}/pc/src/heroes_disc.cpp
    ${HEROES_ROOT}/pc/src/heroes_settings.cpp
    ${HEROES_ROOT}/pc/src/heroes_data.cpp
    ${HEROES_ROOT}/pc/src/heroes_cli.cpp)
target_include_directories(heroes_pc PUBLIC ${HEROES_ROOT}/pc/include)
target_include_directories(heroes_pc PRIVATE ${HEROES_ROOT} ${HEROES_ROOT}/runtime/src ${HEROES_ROOT}/runtime/include)
target_link_libraries(heroes_pc PUBLIC
    borealis::config borealis::data borealis::disc borealis::cli
    borealis::log borealis::update borealis::file_select borealis::crash
    borealis::io borealis::http
    aurora::core aurora::dvd)

# Stub aurora symbols the game normally provides + a nod FFI stub (raw GCN ISOs only).
add_library(nod_stub STATIC ${CMAKE_CURRENT_SOURCE_DIR}/nod_stub.c)
target_include_directories(nod_stub PUBLIC ${NOD_INCLUDE})

add_executable(harness_check harness.cpp)
target_include_directories(harness_check PRIVATE ${HEROES_ROOT}/runtime/src ${HEROES_ROOT}/runtime/include)
target_link_libraries(harness_check PRIVATE
    -Wl,--whole-archive heroes_pc borealis::config borealis::data borealis::disc borealis::cli
    borealis::log borealis::update borealis::file_select borealis::crash
    borealis::io borealis::http -Wl,--no-whole-archive
    aurora::core aurora::dvd nod_stub)
