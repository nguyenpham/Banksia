# ============================================================================
#  Banksia - a chess and xiangqi tournament manager for the terminal
#
#  Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)
#
#  This program is free software: you can redistribute it and/or modify it
#  under the terms of the GNU General Public License as published by the Free
#  Software Foundation, either version 3 of the License, or (at your option)
#  any later version. See LICENSE.
#
#  ---------------------------------------------------------------------------
#
#  Two executables are produced from the SAME core, compiled twice:
#
#      banksia      chess, chess960, no-castling, unveiled   (_CHESS_)
#      banksia-xq   xiangqi, and jieqi when enabled           (_XIANGQI_)
#
#  They are two binaries rather than one because src/base/types.h
#  selects the board geometry and the piece enum with the preprocessor, so a
#  translation unit can only ever serve one family. See docs/architecture.md.
#
#  Nothing but a C++20 compiler is needed. No Qt, no network, no code
#  generation, no submodules - a headless test box is where this is most
#  useful, so it has to build there.
# ============================================================================

cmake_minimum_required(VERSION 3.16)

project(Banksia
    VERSION 4.0.0
    DESCRIPTION "Chess and xiangqi tournament manager for engines"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)

option(BANKSIA_BUILD_CHESS  "Build the chess binary (banksia)"          ON)
option(BANKSIA_BUILD_XQ     "Build the xiangqi binary (banksia-xq)"     ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release")
    message(STATUS "Banksia: no build type given, using Release")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")

# ----------------------------------------------------------------------------
#  Sources
#
#  Globbed by directory because the alternative -- 180 paths listed by hand --
#  is not more informative and is easy to get wrong. CONFIGURE_DEPENDS makes
#  CMake re-glob when a file is added, so the usual objection does not apply.
# ----------------------------------------------------------------------------

file(GLOB BANKSIA_SHARED CONFIGURE_DEPENDS
    "${SRC}/base/*.cpp"
    "${SRC}/cli/*.cpp"
    "${SRC}/elo/*.cpp"
    "${SRC}/game/*.cpp"
    "${SRC}/mng/*.cpp"
    "${SRC}/book/*.cpp"
    "${SRC}/player/*.cpp"
    "${SRC}/3rdparty/json/*.cpp"
    "${SRC}/3rdparty/process/process.cpp"
    "${SRC}/console/*.cpp"
)

# Family-specific files that happen to live in shared directories.
list(REMOVE_ITEM BANKSIA_SHARED
    "${SRC}/player/ucciengine.cpp"  # UCCI is xiangqi-only
)

# One process backend, chosen by platform rather than compiled and #ifdef'd out.
if(WIN32)
    list(APPEND BANKSIA_SHARED "${SRC}/3rdparty/process/process_win.cpp")
else()
    list(APPEND BANKSIA_SHARED "${SRC}/3rdparty/process/process_unix.cpp")
endif()

file(GLOB BANKSIA_CHESS CONFIGURE_DEPENDS
    "${SRC}/chess/*.cpp"
    "${SRC}/3rdparty/fathom/*.cpp"   # Syzygy probing, chess only
)

file(GLOB BANKSIA_XQ CONFIGURE_DEPENDS
    "${SRC}/xq/*.cpp"
    "${SRC}/fegtb/*.cpp"             # xiangqi endgame tablebases
    "${SRC}/3rdparty/lzma/*.c"       # the only user is fegtb, above
)
list(APPEND BANKSIA_XQ
    "${SRC}/player/ucciengine.cpp"
)

# ----------------------------------------------------------------------------
#  One function, used twice. The two binaries differ only in their sources and
#  their variant macros; everything else must stay identical, and the surest
#  way to keep it identical is to write it once.
# ----------------------------------------------------------------------------
function(banksia_add_target target family app_name)
    if(family STREQUAL "chess")
        add_executable(${target} ${BANKSIA_SHARED} ${BANKSIA_CHESS})
        # _BANKSIA_ means "chess family" in the core, not "this product".
        target_compile_definitions(${target} PRIVATE _CHESS_ _BANKSIA_)
    else()
        add_executable(${target} ${BANKSIA_SHARED} ${BANKSIA_XQ})
        # Jieqi is a xiangqi variant and ships with it; there is no build in
        # which the xiangqi binary should not be able to play it.
        # _XQ_TESTRULES_ turns on the Asia-rule (chase/perpetual-check) self-test,
        # run by --self-test.
        target_compile_definitions(${target} PRIVATE _XIANGQI_ _FELICITY_XQ_ _BANKSIA_XQ_ _JIEQI_ _XQ_TESTRULES_)
    endif()

    target_compile_definitions(${target} PRIVATE
        APP_NAME="${app_name}"
        APP_VERSION="${PROJECT_VERSION}"
        NOCRYPT NOUNCRYPT _7ZIP_ST
        # MatchRecord keeps its rarely used strings out of line
        BANKSIA_SLIM_RECORD
    )

    # "base/comm.h" resolves from src/, and console/ includes its own headers
    # unqualified.
    target_include_directories(${target} PRIVATE
        "${SRC}"
        "${SRC}/console"
    )

    find_package(Threads REQUIRED)
    target_link_libraries(${target} PRIVATE Threads::Threads)
    if(UNIX AND NOT APPLE)
        target_link_libraries(${target} PRIVATE dl)
    endif()
    if(WIN32)
        target_link_libraries(${target} PRIVATE user32 shell32) # shell32: CommandLineToArgvW (main.cpp)
        # Wide Windows API, as Banksia GUI builds (Qt defines UNICODE): the core keeps paths in
        # UTF-8, and Engine::kickStart converts them to UTF-16 for the process library only under
        # UNICODE, so an engine in a folder whose name is not ASCII ("Động cơ cờ") can start.
        target_compile_definitions(${target} PRIVATE UNICODE _UNICODE)
    endif()

    # /W3 rather than /W4 on purpose. /W4 adds the shadowing diagnostics
    # (C4458, C4459, C4456), which fire about 660 times in the existing code --
    # a member and a parameter sharing a name, mostly. They are worth cleaning
    # up, but as their own change: a build that prints a thousand warnings
    # hides the one that matters, which is the opposite of what a warning is
    # for. -Wall -Wextra elsewhere is roughly comparable.
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()

    install(TARGETS ${target} RUNTIME DESTINATION bin)
endfunction()

if(BANKSIA_BUILD_CHESS)
    banksia_add_target(banksia chess "banksia")
endif()

if(BANKSIA_BUILD_XQ)
    banksia_add_target(banksia-xq xiangqi "banksia-xq")
endif()

# The bundled third-party code carries its own licences and its warnings are not
# ours to fix; they would drown the ones that are.
file(GLOB BANKSIA_3RDPARTY CONFIGURE_DEPENDS
    "${SRC}/3rdparty/*/*.c"
    "${SRC}/3rdparty/*/*.cpp")
if(MSVC)
    set_source_files_properties(${BANKSIA_3RDPARTY} PROPERTIES COMPILE_OPTIONS "/W0")
else()
    set_source_files_properties(${BANKSIA_3RDPARTY} PROPERTIES COMPILE_OPTIONS "-w")
endif()

message(STATUS "Banksia ${PROJECT_VERSION}: chess=${BANKSIA_BUILD_CHESS} xiangqi=${BANKSIA_BUILD_XQ}")
