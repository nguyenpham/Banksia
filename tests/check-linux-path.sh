#!/bin/sh

# This file is part of Banksia, a chess and xiangqi tournament manager.
#
# Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)
#
# Banksia is free software: you can redistribute it and/or modify it under the
# terms of the GNU General Public License as published by the Free Software
# Foundation, either version 3 of the License, or (at your option) any later
# version.
#
# Banksia is distributed in the hope that it will be useful, but WITHOUT ANY
# WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
# A PARTICULAR PURPOSE. See the GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along with
# this program. If not, see <https://www.gnu.org/licenses/>.

# Syntax-check the Linux half of process_unix.cpp from a non-Linux host.
#
# The parent-death guarantee has two implementations and no developer here can
# build both: PR_SET_PDEATHSIG on Linux, a kqueue reaper on macOS/BSD. Whichever
# one you are not on is dead code that compiles for nobody until CI runs, which
# is how it rots. This forces the other branch through the compiler.
#
# It checks that the code compiles, not that it works -- prctl semantics still
# need a real Linux run.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../src/3rdparty/process/process_unix.cpp
SHIM=$(mktemp -d)
trap 'rm -rf "$SHIM"' EXIT

# Just enough of <sys/prctl.h> for the one call we make.
mkdir -p "$SHIM/sys"
cat > "$SHIM/sys/prctl.h" <<'HDR'
#ifndef SHIM_SYS_PRCTL_H
#define SHIM_SYS_PRCTL_H
#define PR_SET_PDEATHSIG 1
#ifdef __cplusplus
extern "C"
#endif
int prctl(int, ...);
#endif
HDR

CXX=${CXX:-c++}
if $CXX -std=c++20 -fsyntax-only -DTINY_PROCESS_PDEATH_PRCTL \
        -I"$SHIM" -I"$(dirname "$SRC")" "$SRC" 2>&1; then
    echo "  linux path (PR_SET_PDEATHSIG)  compiles"
else
    echo "  linux path (PR_SET_PDEATHSIG)  FAILED" >&2
    exit 1
fi

if $CXX -std=c++20 -fsyntax-only -I"$(dirname "$SRC")" "$SRC" 2>&1; then
    echo "  host path                      compiles"
else
    echo "  host path                      FAILED" >&2
    exit 1
fi
