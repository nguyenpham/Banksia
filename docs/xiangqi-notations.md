# Xiangqi notations

Xiangqi has never settled on one way of writing itself down. The same horse is
`n` to one program and `h` to another; the same square is rank 0 to one and
rank 1 to the next. An engine that speaks one dialect and a manager that speaks
another do not fail loudly — they play a different game from the one you
intended, or reject a move that was legal.

Banksia reads all of them, detects both an engine's rank numbering and the
letters it will accept when it builds the engine catalogue, and lets you say
exactly which one it should write.

## The two piece-letter sets

| piece | UCCI / standard | Betza / wiki |
|---|---|---|
| King (general) | `k` | `k` |
| Advisor | `a` | `a` |
| Elephant | **`b`** (bishop) | **`e`** (elephant) |
| Rook (chariot) | `r` | `r` |
| Cannon | `c` | `c` |
| Horse | **`n`** (knight) | **`h`** (horse) |
| Pawn (soldier) | `p` | `p` |
| Covered piece (jieqi) | `x` | `x` |

Uppercase is Red (White internally), lowercase is Black, as in chess FEN.

The first set borrows chess's letters, so an elephant is a bishop and a horse
is a knight; it is what UCCI engines use and what most tooling written for
xiangqi FEN expects. The second writes the piece's own name. Both are in wide
use and neither is wrong.

The two sets live in `src/base/comm.cpp` as `xqPieceTypeNames`:

```
".kabrcnpx"   // standard: b = elephant, n = horse
".kaerchpx"   // set 2:    e = elephant, h = horse
```

## Rank numbering

A xiangqi board has ten ranks, so the last one needs two digits whichever way
you count. Both conventions exist:

- **from 0** — ranks `0` to `9`, which is UCCI's, and Banksia's default
- **from 1** — ranks `1` to `10`

Files are `a` to `i` from Red's left in both.

The switch is `MoveFormat::rankFrom1` (`src/base/comm.h`), applied in
`xqPosToCoordinateString()`:

```cpp
int row = 9 - pos / 9, col = pos % 9;
if (mf.rankFrom1) row++;
```

## Reading: everything, without being told

**Input needs no configuration.** `xqCharactorToPieceType()` folds the second
set onto the first before looking anything up:

```cpp
if (ch == 'e')      ch = 'b';   // elephant
else if (ch == 'h') ch = 'n';   // horse
```

So a FEN, an EPD opening or a move written either way is understood, whatever
the current setting says. These two describe the same start position and
Banksia accepts both:

```
rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1
rheakaehr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RHEAKAEHR w - - 0 1
```

Letters that are not pieces — the digits and `/` of a FEN — return `EMPTY`
rather than a bogus piece type, so a malformed field is rejected instead of
being silently misread.

This is tolerance rather than sniffing: for the piece letters Banksia does not
guess a dialect and then switch to it. It accepts both on the way in, and what
it *writes* is whatever you have configured.

Rank numbering is the exception, and it is detected -- see below.

## Writing: your choice, per engine

What Banksia sends to an engine and puts in a PGN comes from that engine's
`MoveFormat`, which has the two settings above. Defaults:

| | charSet | rankFrom1 |
|---|---|---|
| UCCI engines | standard (`n`, `b`) | from 0 |
| everything else | standard (`n`, `b`) | from 0 |

### The protocol is detected first

`-u -d DIR` does not need to be told whether an engine speaks UCCI. It tries
them in order and keeps the first that answers:

```
ucci  ->  uci  ->  wb
```

A xiangqi engine is asked `ucci` first, because UCCI is the family's own
protocol and its answer is unambiguous. An engine that stays silent is
restarted and asked `uci`, and one that ignores that too is driven as
WinBoard. Whatever answers is written into the catalogue as `protocol`, and
`OK, an engine detected: NAME, ucci` on the console says which it was.

Falling back costs a restart per step, so a UCI xiangqi engine takes a few
seconds longer to identify than a UCCI one. Put `proto=` on the command line,
or `"protocol"` in the catalogue, to skip the search when you already know.

### Rank numbering is detected when the catalogue is built

`banksia-xq -u -d DIR` starts each engine and asks it what it is, and that
includes which way it numbers ranks. The probe plays a move that is legal under
one numbering and not the other, and reads the answer:

```
  notation: ranks 0-9, pieces n/b (replied to c3c4)
  notation: ranks 1-10, pieces h/e (accepted c4c5)
```

It tries the engine's `d` (display) command first and falls back to a depth-1
search. An engine that answers neither keeps whatever default it had, and says
so: `no answer; kept the default`. The result is written into `engines.json`, so
the detection happens once, when the catalogue is built, and every tournament
afterwards uses the recorded value.

**Two different things are reported about the letters.** The `notation:` line
shows what the engine *printed* in its own FEN. A second line, `pieces:`, shows
what it will *accept* -- a separate measurement, described below. Only the
second is written to `charSet`.

**During a tournament nothing is probed.** The configured value is used exactly
as it stands, which is what makes a run reproducible. So if an engine is
misconfigured, fix it in `engines.json` or on the command line -- rerunning the
tournament will not correct it by itself.

**Which engines get probed.** The probe speaks `position ... moves` and `d`, so
it runs for the two move-based protocols, UCI and UCCI. A **WinBoard engine is
not probed** -- it is driven with `setboard` and `usermove` instead, and the
probe has no equivalent for those. For a WinBoard xiangqi engine, set
`rankfrom1=` yourself; it is the one case where Banksia cannot work it out.

Measured against mock engines covering each combination
(`tests/mock-xq-engine.py`):

| engine | detected |
|---|---|
| UCCI, ranks 0-9 | `ranks 0-9 (accepted c3c4)` |
| UCCI, ranks 1-10 | `ranks 1-10 (accepted c4c5)` |
| UCI, ranks 0-9 | protocol `uci`, `ranks 0-9` |
| UCI, ranks 1-10 | protocol `uci`, `ranks 1-10` |
| UCCI, no `d` command | `ranks 1-10 (replied to c4c5)`, via the search fallback |
| WinBoard | not probed; keeps the configured value |

### Setting it on the command line

`banksia-xq` takes `rankfrom1` as an engine parameter, on `-engine` for one
engine or on `-each` for all of them:

```bash
banksia-xq -engine cmd=./engine-a name=A proto=wb rankfrom1=true \
           -engine cmd=./engine-b name=B proto=wb \
           -each tc=10+0.1
```

`rankfrom1=false` is the default, meaning ranks 0-9. A value on `-engine`
overrides one on `-each`, as with every other engine parameter.

The letter set has a parameter too, `charset`:

| value | meaning |
|---|---|
| `auto` | the default: Banksia's own set, which is set 1 |
| `1` | write `n` and `b`, the UCCI letters |
| `2` | write `h` and `e` |

```bash
banksia-xq -engine cmd=./engine name=A proto=wb charset=2 rankfrom1=true \
           -engine cmd=./other  name=B \
           -each tc=10+0.1
```

`charset` only affects what Banksia **writes**, because it reads both sets
whatever the setting says -- so `auto` is not a detection step that might get it
wrong, it simply does not pin the engine to one set. There is more on why it is
not detected in *Why the letters are not detected* below.

The chess binary offers neither: the chess family has one letter set and one
rank numbering, so `banksia -each rankfrom1=true` is rejected as an unknown
parameter rather than accepted and ignored.

### Setting it in JSON

Both live in an engine's `app` block in `engines.json`:

```json
{
    "app" : {
        "name" : "my-xiangqi-engine",
        "protocol" : "wb",
        "command" : "engines/myengine",
        "charSet" : 1,
        "rankFrom1" : true
    }
}
```

- **`charSet`** — `0` for the UCCI/standard letters, `1` for the Betza/wiki
  letters (`e`, `h`).
- **`rankFrom1`** — `false` for ranks 0-9, `true` for ranks 1-10.

Both are written back when Banksia saves an engine, so `-u -d DIR` produces a
catalogue with the fields present and you can edit them there.

!!! note "UCCI engines ignore both"
    A UCCI engine is pinned to the UCCI spelling — standard letters, ranks from
    0 — and `charSet` and `rankFrom1` are not read for it
    (`src/player/config.cpp`). UCCI defines its notation, so an engine that
    announces itself as UCCI and then expects something else is misdeclared.
    Set `"protocol": "wb"` for an engine that needs a different dialect.

    `rankfrom1=true` on a UCCI engine is reported rather than silently dropped:

    ```
    Warning: -engine U: rankfrom1 does not apply to a UCCI engine, which
    always numbers ranks 0-9; ignored
    ```

    `--strict` turns that warning into a failure, so a script cannot rely on a
    setting the engine will never see.

### How the letters are detected

What an engine **prints** is not evidence of what it **accepts**. One engine
tested prints `h/e` and parses both, so reading `charSet` off its output would be
inferring input tolerance from output preference. So the letters get a probe of
their own, which asks the only question that matters: hand the engine a FEN in
one dialect and see whether it took it.

The test position is a **mate in one** carrying advisors, horses and elephants
for both colours, so both disputed letters appear in both cases:

```
1C1R1ab2/4k4/2n1bc2n/p1p1p1p2/5r2p/3R5/2P1P3P/N2cB4/9/3AK1B2 w - - 0 1
```

The mate is unique, so the right answer -- `d4d8` -- is proof the position was
read correctly, and it is found at depth 1, so the whole thing costs
milliseconds. If the engine answered `d` during the rank probe, the probe reuses
it and compares the position echoed back; otherwise it asks for a short search
and checks the move. `n/b` is offered first, then the same position spelled
`h/e`. If neither is taken it says so and keeps the default, rather than
recording a guess.

```
  pieces: accepts n/b (echoed the position back)
  pieces: accepts n/b (solved the test mate)
```

**UCCI engines are not asked.** UCCI fixes the letters by specification --
horse `n`, elephant `b` -- so there is nothing to find out.

The reason this matters is that getting it wrong is silent. Pikafish handed an
`h/e` FEN does not complain: it plays a legal move from a position it was never
sent. That is the same shape as every other fault in this document.

## Traditional move notation

Banksia also writes moves in the traditional relative form, where a move says
what the piece does rather than where it lands. The three directions are:

| character | meaning |
|---|---|
| `+` | advance (forward) |
| `-` | retreat (backward) |
| `=` | traverse (sideways) |

Jieqi adds one more, `*`, for revealing a covered piece.

These are `MoveFormat`'s `xqTra_advance`, `xqTra_backward`, `xqTra_sideway` and
`xqTra_jieqi_promote`. They are fields rather than constants so a caller can
substitute the Chinese characters, but they are not read from JSON today — the
ASCII forms above are what a tournament writes.

## Jieqi

Jieqi is xiangqi with the pieces face down, and it adds `x` / `X` to the piece
letters for a piece whose identity is not yet known. Its start position is the
one with nothing revealed but the two kings:

```
xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/XXXXKXXXX w - - 0 1
```

Revealing is a move with a promotion, written in long algebraic by appending
the revealed type in lower case: `b9c7c` is a covered man moving b9-c7 and
turning out to be a Cannon. Jieqi FEN also records captured material in
brackets after the placement field. Both are set out in
[Jieqi FEN and notation](jieqi-notation.md).

## If a game looks wrong

Two symptoms point straight back to this page:

- **The engine rejects legal moves, or plays into its own pieces.** It is
  reading a rank number one off from what you sent. Try the other setting:
  `-engine ... rankfrom1=true`, or `"rankFrom1": true` in `engines.json`.
  Rebuilding the catalogue with `-u -d DIR` will detect it for you.
- **Pieces appear on the wrong squares from an opening book.** The book was
  written in the other letter set — although Banksia reads both, a book
  containing something that is a valid piece letter in *neither* set is a
  different problem.

Turn on the engine log to see exactly what was sent and received:

```bash
banksia -t tour.json -set logs.engine.mode=true
```
