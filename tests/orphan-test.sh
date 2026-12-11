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

# Does a dead tournament manager leave its engines running?
#
#   orphan-test.sh [path-to-manager] [extra args...]
#
# Uses tests/stubborn-engine.py, which ignores stdin while it "thinks". That
# distinction is the whole point: Stockfish reads stdin on a separate thread and
# exits by itself when the pipe closes, so testing with a well-behaved engine
# only proves the ENGINE is polite. A manager must not depend on which kind it
# got.
#
# The manager is SIGKILLed, which no in-process cleanup can catch. Passing
# therefore requires an OS-level guarantee: a job object on Windows,
# PR_SET_PDEATHSIG on Linux, or a reaper process on macOS.
#
# A third case, NAME, stops the manager with `pkill -f <its path>` (SIGTERM): on macOS the
# reapers are forks of the manager and have its name, so they must survive it. The manager is
# run from a copy with a name of its own so the pkill touches nothing else.
set -eu

MGR_BIN="${1:-build/bin/banksia}"
[ -x "$MGR_BIN" ] || { echo "no manager at '$MGR_BIN'" >&2; exit 2; }
MGR_BIN=$(cd "$(dirname "$MGR_BIN")" && pwd)/$(basename "$MGR_BIN")
shift 2>/dev/null || true

HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'pkill -9 -f "$HERE/stubborn-engine.py" 2>/dev/null || true; rm -rf "$WORK"' EXIT

for n in 1 2; do
    printf '#!/bin/sh\nexec python3 "%s"\n' "$HERE/stubborn-engine.py" > "$WORK/stub$n"
    chmod +x "$WORK/stub$n"
done

fail=0
for sig in TERM KILL NAME; do
    RUN_BIN="$MGR_BIN"
    if [ "$sig" = NAME ]; then
        RUN_BIN="$WORK/orphan-test-manager-$$"
        cp "$MGR_BIN" "$RUN_BIN"
    fi
    ( trap - INT TERM HUP
      exec "$RUN_BIN" -engine "cmd=$WORK/stub1" name=A "dir=$WORK" \
                      -engine "cmd=$WORK/stub2" name=B "dir=$WORK" \
                      -each st=300 -games 2 -concurrency 1 -no \
        </dev/null >"$WORK/run.log" 2>&1 ) &
    mgr=$!

    sleep 10
    before=$(pgrep -f "$HERE/stubborn-engine.py" | wc -l | tr -d ' ')
    if [ "$sig" = NAME ]; then
        pkill -f "$RUN_BIN" 2>/dev/null || true
    else
        kill "-$sig" "$mgr" 2>/dev/null || true
    fi
    sleep 10
    after=$(pgrep -f "$HERE/stubborn-engine.py" | wc -l | tr -d ' ')

    if [ "$before" -lt 1 ]; then
        echo "  SIG$sig  INCONCLUSIVE: no engines were running to begin with"
        sed 's/^/       /' "$WORK/run.log" | head -3
        fail=1
    elif [ "$after" -eq 0 ]; then
        echo "  SIG$sig  ok   ($before engines, 0 left behind)"
    else
        echo "  SIG$sig  FAIL ($before engines, $after ORPHANED)"
        ps -o pid=,ppid=,etime= -p $(pgrep -f "$HERE/stubborn-engine.py" | tr '\n' ' ') 2>/dev/null | sed 's/^/       /'
        fail=1
    fi

    pkill -9 -f "$HERE/stubborn-engine.py" 2>/dev/null || true
    kill -9 "$mgr" 2>/dev/null || true
    sleep 1
done

[ "$fail" = 0 ] && echo "  no orphans" || echo "  ORPHANS LEFT BEHIND"
exit "$fail"
