#!/bin/bash
# Builds tbcheck (the Felicity xiangqi prober of this tree against a sample file scored by Felicity EGTB's
# own tbsample-xq) from the objects of a banksia-xq build. Run from an MSYS2 MINGW64 shell (or bash on
# Linux/macOS with the build's object suffix), after `cmake --build build`. See docs/fegtb.md.
#
#   bash tests/fegtb-check/build.sh [build dir] [out dir]
#   tbsample-xq FOLDER 20 > sample.txt        # Felicity EGTB's test tools
#   <out>/tbcheck FOLDER sample.txt [all]     # "positions N, children M, invalid 0, mismatches 0", exit 0
set -e
cd "$(dirname "$0")/../.."
B=${1:-build}
OUT=${2:-$B/fegtb-check}
mkdir -p "$OUT"
DEFS="-D_XIANGQI_ -D_FELICITY_XQ_ -D_BANKSIA_XQ_ -D_JIEQI_ -D_XQ_TESTRULES_ -DNOCRYPT -DNOUNCRYPT -D_7ZIP_ST -DBANKSIA_SLIM_RECORD"
OBJS=$(find "$B/CMakeFiles/banksia-xq.dir" -name "*.o" -o -name "*.obj" | grep -v -E "/main\.cpp\.o(bj)?$")
for f in globals tbcheck; do
    g++ -std=c++20 -O2 $DEFS -Isrc -Isrc/console -c tests/fegtb-check/$f.cpp -o "$OUT/$f.o"
done
LIBS="-pthread"
case "$(uname -s)" in MINGW*|MSYS*) LIBS="-static -pthread -lws2_32 -lpsapi" ;; esac
g++ -o "$OUT/tbcheck" "$OUT/tbcheck.o" "$OUT/globals.o" $OBJS $LIBS
echo "built $OUT/tbcheck"
