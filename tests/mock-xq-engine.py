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

"""A minimal xiangqi engine, for testing Banksia's notation detection.

Real xiangqi engines are not something a test machine can be assumed to have,
and the thing under test -- "does `-u -d DIR` work out how this engine numbers
its ranks?" -- cannot be checked by reading the code. So this plays the part.

It answers the UCCI or UCI handshake, accepts `position ... moves`, and replies
to `d` with a FEN, which is what the probe reads. What it accepts as a legal
move is controlled from the command line, so a run can assert that Banksia
worked out the right answer:

    --rank1       ranks are numbered 1-10 (default: 0-9)
    --letters he  write the horse as 'h' and the elephant as 'e' (default n/b)
    --accept he   only PARSE 'h'/'e'; reject a FEN spelled n/b (default: both)
    --proto ucci|uci
    --no-display  refuse `d`, forcing the probe onto its search fallback

The board is not modelled. Only the one thing the probe asks about is: whether
the move it just sent names a square this engine believes in.
"""

import argparse
import sys

START_NB = "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR"
START_HE = "rheakaehr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RHEAKAEHR"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--rank1", action="store_true")
    ap.add_argument("--letters", choices=("nb", "he"), default="nb")
    ap.add_argument("--accept", choices=("nb", "he", "both"), default="both")
    ap.add_argument("--proto", choices=("ucci", "uci"), default="ucci")
    ap.add_argument("--no-display", action="store_true")
    ap.add_argument("--name", default="MockXq 1.0")
    args = ap.parse_args()

    # Banksia's probe plays a cannon move from the third rank up one: c3c4 when
    # ranks start at 0, c4c5 when they start at 1. Whichever this engine does
    # not use names a rank it has no square for, so it rejects the move and
    # stays with Red to play -- and that difference is the whole signal.
    accepted = "c4c5" if args.rank1 else "c3c4"
    start = START_HE if args.letters == "he" else START_NB
    side_to_move = "w"

    # The charset probe's mate-in-one, and the board the engine is holding.
    # An engine that cannot parse the letters it was sent keeps the position it
    # already had -- which is what a real one does, and is the whole reason the
    # probe exists.
    MATE_NB = "1C1R1ab2/4k4/2n1bc2n/p1p1p1p2/5r2p/3R5/2P1P3P/N2cB4/9/3AK1B2"
    MATE_HE = "1C1R1ae2/4k4/2h1ec2h/p1p1p1p2/5r2p/3R5/2P1P3P/H2cE4/9/3AK1E2"
    board = start
    on_mate = False

    def can_parse(fen):
        """Does this engine's parser know the letters in `fen`?"""
        has_nb = any(ch in fen for ch in "nNbB")
        has_he = any(ch in fen for ch in "hHeE")
        if args.accept == "both":
            return True
        if args.accept == "nb":
            return not has_he
        return not has_nb

    for line in sys.stdin:
        cmd = line.strip()

        if cmd in ("ucci", "uci"):
            if cmd != args.proto:
                continue  # wrong protocol for this engine: say nothing
            print(f"id name {args.name}")
            print("id author Banksia tests")
            print("option name Hash type spin default 16 min 1 max 1024")
            print("option name Threads type spin default 1 min 1 max 64")
            print("ucciok" if args.proto == "ucci" else "uciok")

        elif cmd == "isready":
            print("readyok")

        elif cmd.startswith("position"):
            if " fen " in cmd:
                sent = cmd.split(" fen ", 1)[1].split()[0]
                if can_parse(sent):
                    board = MATE_HE if args.letters == "he" else MATE_NB
                    side_to_move, on_mate = "w", True
                # else: keep the board we had, silently, like a real engine
            else:
                board = MATE_HE if args.letters == "he" else MATE_NB if on_mate else board
                board = start
                on_mate = False
                side_to_move = "b" if accepted in cmd else "w"

        elif cmd == "d":
            if args.no_display:
                continue
            print(f"Fen: {board} {side_to_move} - - 0 1")

        elif cmd.startswith("go"):
            if on_mate:
                # The one mating move in the probe position.
                print("bestmove d4d8")
            else:
                # A move from Black's half means the move we were sent was taken.
                print(f"bestmove {'h8h5' if side_to_move == 'b' else 'b1c3'}")

        elif cmd == "quit":
            return 0

        sys.stdout.flush()

    return 0


if __name__ == "__main__":
    sys.exit(main())
