#!/usr/bin/env bash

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

#
# Behavioural tests: run a real tournament and check what actually happened.
#
# `banksia -self-test` checks the command line and the configuration parsing.
# It cannot catch the defects that matter most here, because those are about
# what reaches the engine and whether games are played -- a config can be
# parsed perfectly and still produce a tournament in which nothing moves.
#
#   ./tests/run-tests.sh                                 # needs BANKSIA_ENGINE
#   BANKSIA_ENGINE=/path/to/engine ./tests/run-tests.sh
#   BANKSIA_BIN=build/bin/banksia ./tests/run-tests.sh
#
# A second engine is optional; with only one, it plays itself.

set -u

BIN="${BANKSIA_BIN:-build/bin/banksia}"
ENGINE="${BANKSIA_ENGINE:-}"
ENGINE2="${BANKSIA_ENGINE2:-$ENGINE}"

pass=0; fail=0; skip=0
ok()   { echo "  ok   $1"; pass=$((pass+1)); }
bad()  { echo "  FAIL $1"; [ -n "${2:-}" ] && echo "         $2"; fail=$((fail+1)); }
skipt(){ echo "  skip $1"; skip=$((skip+1)); }

[ -x "$BIN" ] || BIN="$BIN.exe"
if [ ! -x "$BIN" ]; then
    echo "no banksia binary at '${BANKSIA_BIN:-build/bin/banksia}' -- build first, or set BANKSIA_BIN"
    exit 1
fi
# absolute, because every run below executes from a scratch directory
BIN=$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

games()  { grep -c '^\[Event' "$1" 2>/dev/null || echo 0; }
plies()  { grep -h '^.PlyCount' "$1" 2>/dev/null | tr -dc '0-9
' | awk '{n+=$1} END{print n+0}'; }
ecos()   { grep -h '^\[ECO' "$1" 2>/dev/null | sort -u | wc -l; }

echo "banksia behavioural tests  ($BIN)"

# ---------------------------------------------------------------- self-test
if "$BIN" -self-test >/dev/null 2>&1; then ok "--self-test"; else bad "--self-test"; fi

# The Asian-rules suite inside banksia-xq's -self-test: the AXF book (asiarule.pgn, 108 games) and the
# disputed real games (asiarule-disputed.pgn), both in the folder BANKSIA_XQ_RULES names. Skipped when it
# is not set or either file is missing.
XQBIN="${BANKSIA_XQ_BIN:-$(dirname "$BIN")/banksia-xq}"
XQRULES="${BANKSIA_XQ_RULES:-}"
if [ -x "$XQBIN" ] && [ -f "$XQRULES/asiarule.pgn" ] && [ -f "$XQRULES/asiarule-disputed.pgn" ]; then
    xqout=$( ( cd "$XQRULES" && "$XQBIN" -self-test ) 2>&1 )
    if echo "$xqout" | grep -q "asiarule.pgn: total 108, correct 108" \
        && echo "$xqout" | grep -Eq "asiarule-disputed.pgn: total ([0-9]+), correct \1  \(all\)"; then
        ok "Asian rules: AXF book + disputed games"
    else
        bad "Asian rules: AXF book + disputed games"; echo "$xqout" | grep -E "total|ruled|Event" | head -20
    fi
else
    skipt "Asian rules (no $XQBIN or no PGNs in $XQRULES)"
fi


if [ -z "$ENGINE" ]; then
    echo
    echo "  Set BANKSIA_ENGINE to a UCI engine to run the rest."
    echo "passed $pass, failed $fail, skipped $skip"
    [ "$fail" -eq 0 ] || exit 1
    exit 0
fi

play() {   # play <tag> <extra args...>  -> $WORK/<tag>.pgn, echoes the exit code
    local tag="$1"; shift
    ( cd "$WORK" && "$BIN" -engine "cmd=$ENGINE" name=A -engine "cmd=$ENGINE2" name=B \
        -each tc=2+0.05 -games 2 -rounds 1 -concurrency 2 -pgnout "$tag.pgn" "$@" \
        </dev/null >"$tag.log" 2>&1 )
    echo $?
}

# ------------------------------------------------------- a tournament plays
rc=$(play plain)
if [ "$rc" = 0 ] && [ "$(games "$WORK/plain.pgn")" -ge 2 ] && [ "$(plies "$WORK/plain.pgn")" -gt 0 ]; then
    ok "a tournament plays real games and exits 0"
else
    bad "a tournament plays real games and exits 0" "exit=$rc games=$(games "$WORK/plain.pgn") plies=$(plies "$WORK/plain.pgn")"
fi

# ------------------------------------------- initStrings reach the engine
# Regression for initStrings being passed as argv. An engine handed an unknown
# argument either goes silent or -- if it is Stockfish-derived -- prints a
# banner, applies the option and exits. So assert that games are PLAYED; an
# assertion on output would pass for one of those and fail for the other.
( cd "$WORK" && "$BIN"     -engine "cmd=$ENGINE" name=A "initstr=setoption name Threads value 1"     -engine "cmd=$ENGINE2" name=B     -each tc=2+0.05 -games 2 -rounds 1 -concurrency 2 -pgnout initstr.pgn     </dev/null >initstr.log 2>&1 )
rc=$?
if [ "$rc" = 0 ] && [ "$(plies "$WORK/initstr.pgn")" -gt 0 ]; then
    ok "a non-empty initStrings still plays"
else
    bad "a non-empty initStrings still plays" "exit=$rc plies=$(plies "$WORK/initstr.pgn") -- initStrings may be reaching argv again"
fi

# --------------------------------------------- nothing played is a failure
( cd "$WORK" && "$BIN" -engine "cmd=$WORK/no-such-engine" name=A -engine "cmd=$ENGINE2" name=B \
    -each tc=2+0.05 -games 2 -rounds 1 -concurrency 1 -pgnout nothing.pgn </dev/null >nothing.log 2>&1 )
rc=$?
if [ "$rc" != 0 ]; then
    ok "a run that plays no move exits non-zero"
else
    bad "a run that plays no move exits non-zero" "exit=0 -- a failed tournament is reporting success"
fi

# ------------------------------------------------- a bad book is rejected
head -c 2048 /dev/urandom > "$WORK/garbage.epd" 2>/dev/null
( cd "$WORK" && "$BIN" -engine "cmd=$ENGINE" name=A -engine "cmd=$ENGINE2" name=B     -each tc=2+0.05 -games 2 -rounds 1 -concurrency 2 -book "file=$WORK/garbage.epd"     -pgnout badbook.pgn </dev/null >badbook.log 2>&1 )
if grep -qi "no usable position" "$WORK/badbook.log"; then
    ok "an unreadable opening book is reported"
else
    bad "an unreadable opening book is reported" "no error printed -- positions may not be validated"
fi

# ------------------------------------------- a real book varies the openings
#
# The positions have to match the binary. Feeding chess FENs to banksia-xq used
# to be accepted by a too-lenient xiangqi FEN check -- 64 squares and two
# queens passed as "51 to 90 squares, at most two unknown pieces" -- and then
# crashed with SIGBUS on the first move. Now they are rejected, which is right
# but still leaves this test with no book, so pick the right ones.
if "$BIN" -h 2>&1 | head -1 | grep -qi xiangqi; then
    { echo 'rnbakabnr/9/1c5c1/p1p1p1p1p/9/2P6/P3P1P1P/1C5C1/9/RNBAKABNR b - - 0 1'
      echo 'rnbakabnr/9/1c5c1/p1p1p1p1p/9/6P2/P1P1P3P/1C5C1/9/RNBAKABNR b - - 0 1'
      echo 'rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C4C2/9/RNBAKABNR b - - 0 1'; } > "$WORK/ob.epd"
else
    { echo 'rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1'
      echo 'rnbqkbnr/pppppppp/8/8/3P4/8/PPP1PPPP/RNBQKBNR b KQkq - 0 1'
      echo 'rnbqkbnr/pppppppp/8/8/8/5N2/PPPPPPPP/RNBQKB1R b KQkq - 0 1'; } > "$WORK/ob.epd"
fi
( cd "$WORK" && "$BIN" -engine "cmd=$ENGINE" name=A -engine "cmd=$ENGINE2" name=B \
    -each tc=2+0.05 -games 2 -rounds 3 -concurrency 2 -book "file=$WORK/ob.epd" -pgnout book.pgn \
    </dev/null >book.log 2>&1 )
n=$(grep -h '^\[FEN' "$WORK/book.pgn" 2>/dev/null | sort -u | wc -l)
if [ "$n" -ge 2 ]; then
    ok "an opening book produces more than one opening"
else
    bad "an opening book produces more than one opening" "distinct openings=$n -- generation may be starved"
fi

# --------------------------------------------- housekeeping latency (the tick)
#
# A tournament of trivial games is almost pure tick latency: the game state
# machine advances one step per gated pass of GameMng::tickWork(), and a game
# goes through several. With the gate at 640ms, twelve games costing 0.7s of
# engine time each took 52s of wall clock; at 80ms the same run takes about 30s.
#
# The budget is calibrated on the machine this was written on, where the run
# takes 28-34s at the current tick rate and 53-56s at the old one. 45s sits
# between them with about 30% headroom. That is a real margin but not a large
# one, so a slower or loaded machine may need BANKSIA_TICK_BUDGET raised; the
# test is checking that housekeeping has not slowed down, not that this
# particular box is fast.
BUDGET=${BANKSIA_TICK_BUDGET:-45}
tickdir="$WORK/tick"
mkdir -p "$tickdir"
start=$(date +%s)
( cd "$tickdir" && "$BIN" -engine "cmd=$ENGINE" name=A -engine "cmd=$ENGINE2" name=B     -each st=0.01 -games 12 -rounds 1 -concurrency 1 -pgnout tick.pgn     </dev/null >tick.log 2>&1 )
elapsed=$(( $(date +%s) - start ))
played=$(games "$tickdir/tick.pgn")
if [ "$played" -lt 12 ]; then
    bad "12 trivial games finish promptly" "only $played of 12 games were played"
elif [ "$elapsed" -le "$BUDGET" ]; then
    ok "12 trivial games finish promptly (${elapsed}s, budget ${BUDGET}s)"
else
    bad "12 trivial games finish promptly"         "took ${elapsed}s against a ${BUDGET}s budget -- housekeeping may have slowed down"
fi

# ------------------------------- notation and charset detection (xiangqi only)
#
# What an engine PRINTS is not what it ACCEPTS. No real engine here refuses
# n/b, so the h/e branch of the charset probe has nothing to exercise it -- and
# an untested branch is exactly where a wrong charSet hides, because a wrong
# charSet is not an error anyone sees, it is a board that loads with the wrong
# pieces. mock-xq-engine.py is told what to accept and what to print, so the
# two can be made to disagree on purpose.
if "$BIN" -h 2>&1 | head -1 | grep -qi xiangqi && command -v python3 > /dev/null; then
    csfail=0
    for combo in "nb:nb:n/b" "he:nb:h/e" "nb:he:n/b" "he:he:h/e"; do
        acc=${combo%%:*}; rest=${combo#*:}; prints=${rest%%:*}; want=${rest##*:}
        csdir="$WORK/charset-$acc-$prints"
        mkdir -p "$csdir/bin"
        printf '#!/bin/sh\nexec python3 "%s" --proto uci --accept %s --letters %s\n' \
            "$(cd "$(dirname "$0")" && pwd)/mock-xq-engine.py" "$acc" "$prints" > "$csdir/bin/mock.sh"
        chmod +x "$csdir/bin/mock.sh"
        got=$( ( cd "$csdir" && "$BIN" -u -d "$csdir/bin" -c 1 -no </dev/null 2>&1 ) \
               | grep -oE 'pieces: accepts [a-z]/[a-z]' | awk '{print $3}' )
        [ "$got" = "$want" ] || { csfail=1; echo "         accept=$acc prints=$prints: want $want, got ${got:-none}"; }
    done
    if [ "$csfail" -eq 0 ]; then
        ok "charset detection follows what an engine accepts, not what it prints"
    else
        bad "charset detection follows what an engine accepts, not what it prints" \
            "at least one combination was read wrong"
    fi
fi

# A jieqi tournament actually plays jieqi: `-variant jieqi` has to reach the
# board, not only the tournament json and -dry-run.
#
# The PGN is the witness: the Variant tag, and reveal markers in the movetext.
if "$BIN" -h 2>&1 | head -1 | grep -qi xiangqi && [ -n "$ENGINE" ]; then
    jqdir="$WORK/jieqi"
    mkdir -p "$jqdir"
    ( cd "$jqdir" && "$BIN" -variant jieqi \
        -engine "cmd=$ENGINE" name=JA -engine "cmd=$ENGINE2" name=JB \
        -each tc=3+0.1 proto=uci -games 2 -rounds 1 -c 1 \
        -set logs.pgn.mode=true -yes </dev/null > jq.out 2>&1 )

    jqpgn=$(ls "$jqdir"/*.pgn 2>/dev/null | head -1)

    if [ -z "$jqpgn" ]; then
        bad "a jieqi tournament plays jieqi" "no pgn was written"
    elif ! grep -q 'Variant "jieqi"' "$jqpgn"; then
        bad "a jieqi tournament plays jieqi" \
            "pgn says $(grep -o 'Variant \"[a-z0-9]*\"' "$jqpgn" | head -1)"
    elif ! grep -qE '[A-Z]?x?[a-i][0-9]=[A-Z]' "$jqpgn"; then
        bad "a jieqi tournament plays jieqi" "no revelation in the movetext"
    elif grep -q 'Termination "illegal move"' "$jqpgn"; then
        bad "a jieqi tournament plays jieqi" "a game ended on an illegal move"
    else
        ok "a jieqi tournament plays jieqi"
    fi
fi

# Jieqi reveals are drawn per game from a seeded generator, so a run repeats.
#
# Reveal luck is far and away the largest source of variance in a jieqi match,
# so the two games of a colour-swapped pair must meet the same reveals.
#
# Both halves are checked here. Same seed twice at -c 4 must give the same
# games; and within a pair the two games must be move-for-move identical, which
# is what makes the pair comparable. The second is the stronger check -- with
# one engine playing itself it also means every pair scores exactly 1-1, so a
# self-match has no noise in it at all.
if "$BIN" -h 2>&1 | head -1 | grep -qi xiangqi && [ -n "$ENGINE" ]; then
    jqseed() {
        d="$1"
        mkdir -p "$d"
        ( cd "$d" && "$BIN" -variant jieqi \
            -engine "cmd=$ENGINE" name=A -engine "cmd=$ENGINE" name=B \
            -each depth=3 proto=uci -games 4 -rounds 1 -c 4 \
            -set openings.base.seed=424242 -set logs.pgn.mode=true -yes \
            </dev/null > run.out 2>&1 )
        # movetext only, comments and game order stripped
        grep -hE '^1\.' "$d"/*.pgn 2>/dev/null | sed 's/{[^}]*}//g' | sort
    }

    jqseed "$WORK/seed-a" > "$WORK/seed-a.txt"
    jqseed "$WORK/seed-b" > "$WORK/seed-b.txt"

    if [ ! -s "$WORK/seed-a.txt" ]; then
        bad "jieqi reveals repeat from a seed" "no games were played"
    elif ! cmp -s "$WORK/seed-a.txt" "$WORK/seed-b.txt"; then
        bad "jieqi reveals repeat from a seed" "the same seed gave different games at -c 4"
    else
        ok "jieqi reveals repeat from a seed"
    fi

    # Within a pair: two games, same reveals, colours swapped. One engine
    # playing itself therefore plays the identical game twice.
    pdir="$WORK/jqpair"
    mkdir -p "$pdir"
    ( cd "$pdir" && "$BIN" -variant jieqi \
        -engine "cmd=$ENGINE" name=A -engine "cmd=$ENGINE" name=B \
        -each depth=3 proto=uci -games 2 -rounds 1 -c 1 \
        -set openings.base.seed=7 -set logs.pgn.mode=true -yes \
        </dev/null > run.out 2>&1 )

    pmoves=$(grep -hE '^1\.' "$pdir"/*.pgn 2>/dev/null | sed 's/{[^}]*}//g' | sort -u | wc -l | tr -d ' ')
    pgames=$(grep -hcE '^1\.' "$pdir"/*.pgn 2>/dev/null | head -1)

    if [ "${pgames:-0}" -ne 2 ]; then
        bad "a colour-swapped jieqi pair meets the same reveals" "expected 2 games, got ${pgames:-0}"
    elif [ "$pmoves" -ne 1 ]; then
        bad "a colour-swapped jieqi pair meets the same reveals" \
            "the two games of the pair differ"
    else
        ok "a colour-swapped jieqi pair meets the same reveals"
    fi

    # A jieqi tournament uses its opening book: the books must be read after the tournament's
    # variant is applied, or they are filed as xiangqi and a jieqi game never looks at them (no
    # [FEN] from an EPD, no error). The two most played positions with Red to move of a jieqi
    # EPD book (docs/mrbk-format.md §10).
    edir="$WORK/jqepd"
    mkdir -p "$edir"
    cat > "$edir/jq.epd" <<'EPD'
xxxxkxxxx/9/1x1n3x1/x1x5x/5Ap2/4P4/X1X5X/1X5X1/9/XXXXKXXXX w - -
xxxxkxxxx/9/1x5x1/x1x3x1B/9/4P4/X1a5X/1X5X1/9/XXXXKXXXX w - -
EPD
    ( cd "$edir" && "$BIN" -variant jieqi \
        -engine "cmd=$ENGINE" name=A -engine "cmd=$ENGINE" name=B \
        -each depth=3 proto=uci -games 2 -rounds 1 -c 1 \
        -book file=jq.epd -set logs.pgn.mode=true -yes \
        </dev/null > run.out 2>&1 )

    if ! grep -q '^\[FEN "x' "$edir"/*.pgn 2>/dev/null; then
        bad "a jieqi tournament uses its opening book" "no game started from the book's positions"
    elif grep -q 'Termination "illegal move"' "$edir"/*.pgn; then
        bad "a jieqi tournament uses its opening book" "a game ended on an illegal move"
    else
        ok "a jieqi tournament uses its opening book"
    fi
fi

echo
echo "passed $pass, failed $fail, skipped $skip"
[ "$fail" -eq 0 ] || exit 1
