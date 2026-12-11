#!/usr/bin/env python3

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

"""
A UCI engine that ignores stdin while it is "thinking".

Real engines vary: Stockfish reads stdin on a separate thread and notices EOF
immediately, so it exits by itself when the manager dies. Others only look at
stdin between searches. A tournament manager must not depend on which kind it
got -- if the manager dies, its engines must die too.

This stub is the unhelpful kind, so the manager's own guarantee can be tested
rather than the engine's politeness.
"""
import sys
import time

def main() -> int:
    for line in sys.stdin:
        cmd = line.strip()
        if cmd == "uci":
            print("id name StubbornEngine 1.0")
            print("id author Banksia tests")
            print("option name Hash type spin default 16 min 1 max 1024")
            print("uciok")
        elif cmd == "isready":
            print("readyok")
        elif cmd.startswith("go"):
            # Think for a long time, reading nothing. A closed stdin will not
            # be noticed until this returns.
            time.sleep(600)
            print("bestmove 0000")
        elif cmd == "quit":
            return 0
        sys.stdout.flush()
    return 0

if __name__ == "__main__":
    sys.exit(main())
