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

"""A UCI engine that plays a few moves and then dies mid-search.

For measuring how quickly the manager notices an engine that has gone away.
It follows a fixed opening line so its moves are legal from the start position;
after DIE_AFTER bestmoves it exits without answering.

    banksia -engine cmd=python "args=/abs/path/tests/stub-engine.py" name=stub             -engine cmd=<real engine> name=real -each tc=5+0.05 -games 1

Give the script an ABSOLUTE path: the working folder is set to the folder
holding the command, which for python is python's own directory.
"""
import sys

DIE_AFTER = 3

# a legal line for whichever side we are asked to move
WHITE_MOVES = ["e2e4", "g1f3", "f1c4", "d2d3", "b1c3"]
BLACK_MOVES = ["e7e5", "b8c6", "g8f6", "d7d6", "f8e7"]


def main():
    sent = 0
    while True:
        line = sys.stdin.readline()
        if not line:
            return
        line = line.strip()

        if line == "uci":
            sys.stdout.write("id name StubEngine\n")
            sys.stdout.write("id author test\n")
            sys.stdout.write("uciok\n")
            sys.stdout.flush()
        elif line == "isready":
            sys.stdout.write("readyok\n")
            sys.stdout.flush()
        elif line.startswith("go"):
            if sent >= DIE_AFTER:
                # die without answering, mid-search
                sys.stderr.write("stub: exiting\n")
                sys.stderr.flush()
                return
            # an even ply count means it is White to move
            moves = WHITE_MOVES if POSITION_PLIES % 2 == 0 else BLACK_MOVES
            idx = min(POSITION_PLIES // 2, len(moves) - 1)
            sys.stdout.write("bestmove %s\n" % moves[idx])
            sys.stdout.flush()
            sent += 1
        elif line.startswith("position"):
            globals()["POSITION_PLIES"] = count_plies(line)
        elif line == "quit":
            return


def count_plies(line):
    if " moves " in line:
        return len(line.split(" moves ", 1)[1].split())
    return 0


POSITION_PLIES = 0

if __name__ == "__main__":
    main()
