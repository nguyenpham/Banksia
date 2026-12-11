# Jieqi FEN and notation

Jieqi is xiangqi played with the pieces face down: every man except the two
generals starts *covered*, and its identity is fixed only when it first moves.
Writing a position down therefore needs two things ordinary xiangqi FEN does
not — a letter for "covered", and somewhere to record what has been captured.

This page states the notation Banksia reads and writes, and how it lines up
with the reference description at
<https://chessprogramming.org/Jeiqi#jeiqi-notation>. Where the two differ, the
difference is named rather than glossed over.

Spelling: **jieqi**, from the pinyin of 揭棋 (jiē qí), as everywhere in the field (Pikafish's `jieqi` branch, Mistboard,
JieqiBox). The Chess Programming Wiki's page, and so the link above, is spelled "Jeiqi"; Banksia does not
accept that spelling.

For the piece letters and rank numbering that xiangqi and jieqi share, see
[xiangqi notations](xiangqi-notations.md).

---

## The FEN

Six space-separated fields, as in chess:

```
xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/XXXXKXXXX w - - 0 1
└──────────────────── placement ────────────────────┘ │ │ │ │ └ fullmove
                                                      │ │ │ └── halfmove clock
                                                      │ │ └──── en passant, always -
                                                      │ └────── castling, always -
                                                      └──────── side to move
```

| field | jieqi |
|---|---|
| 1 placement | ten ranks, Black's back rank first, files a-i; digits are runs of empty points; `/` between ranks. Captured material may follow in brackets — see below |
| 2 side to move | `w` or `b` |
| 3 castling | always `-`; there is no castling |
| 4 en passant | always `-`; there is no en passant |
| 5 halfmove clock | moves since the last capture |
| 6 fullmove number | as in chess |

That start position is the string Banksia stores, character for character.

### Piece letters

Uppercase is Red (White internally), lowercase is Black.

| piece | letter |
|---|---|
| General (king) | `k` |
| Advisor | `a` |
| Elephant | `e` *or* `b` |
| Chariot (rook) | `r` |
| Cannon | `c` |
| Horse | `h` *or* `n` |
| Pawn (soldier) | `p` |
| **Covered piece** | **`x`** |

Two letters differ between the two conventions in circulation, and Banksia
reads both without being told. Which it *writes* is the engine's `charSet`, or
`charset=` on the command line — see
[xiangqi notations](xiangqi-notations.md).

!!! note "Banksia's default is `n`/`b`, the reference page's is `h`/`e`"
    Both are correct and both are read. But a position printed by Banksia with
    default settings uses the UCCI letters, so it will not match the reference
    page's examples letter for letter until you ask for the other set:

    ```bash
    banksia-xq -engine cmd=./engine name=A charset=2 ...
    ```

    Only revealed pieces are affected. The start position is all `x` and `X`,
    so it reads identically either way.

### Captured pieces

Once a piece is captured its identity is public, so jieqi FEN records it. The
list goes in square brackets **immediately after the placement field, with no
space**:

```
xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/XXXXKXXXX[C2H1P2a2r1c1h2p1] w - - 0 1
```

`[C2H1P2a2r1c1h2p1]` reads: Red has lost 2 cannons, 1 horse and 2 pawns; Black
has lost 2 advisors, 1 chariot, 1 cannon, 2 horses and 1 pawn. Each letter is
followed by a count.

- Uppercase (Red) first, then lowercase (Black).
- Within each side the order is **advisor, elephant, chariot, cannon, horse,
  pawn** — `A E R C H P`.
- A piece type nobody has lost is left out entirely.
- **Covered pieces are never listed.** A covered man that is captured was never
  revealed, so there is nothing to record.
- The brackets are omitted altogether when nothing has been captured.

---

## Moves

### Long algebraic — what engines are sent

An ordinary move is the two squares, as in xiangqi: `e4g2`.

**A move that reveals a covered piece adds the revealed type**, lower case,
whichever side played it:

```
b9c7c     a covered man on b9 moves to c7 and turns out to be a Cannon
h2h7r     a covered man on h2 moves to h7 and turns out to be a Chariot
```

This is the form Banksia sends to a UCI or UCCI engine and reads back from one.
Reading is case-insensitive, so `b9c7C` is accepted as well, but what Banksia
writes is lower case.

### Who decides what a covered man turns out to be

**Banksia does.** A covered man's identity was fixed by the shuffle at the start
and is only discovered when it moves, so it is not the mover's choice — and an
engine does not get one. Banksia draws from that side's bag, each type weighted
by how many of it are left, and the suffix on the move is how it *reports* the
draw. An engine that sends a suffix has it ignored.

So the right thing for an engine to send is the bare move, `b9c7`. Pikafish's
`jieqi` branch does exactly that, and reads the outcome from the position it is
sent next. A suffix is accepted for compatibility, and on the way back *in* —
replaying a PGN, or resuming an interrupted tournament — it is honoured rather
than redrawn, which is what makes a jieqi game replayable at all.

The draw comes from the tournament's shared generator, the one
`openings.base.seed` already seeds, so reveals reproduce along with openings and
pairings — **at `-c 1`**. With more than one game running at once the games
interleave their draws in thread order, so a run is not yet bit-reproducible.

### SAN — what goes in the PGN

PGN movetext uses SAN, and a reveal is written with `=` and the revealed type
in **upper** case, following the chess convention for promotion:

```
Cc7=C
```

This differs from the relative/WXF spelling on the reference page, which writes
the reveal as a lower-case suffix (`r9.1=c`). Both record the same fact; PGN is
SAN's territory and SAN promotes with `=Q`, so Banksia stays consistent with the
file format it is writing. The information is not lost, which is what matters
for replaying a game.

### Relative (WXF) notation

Banksia writes the relative form for display — piece, file, direction, target —
using `+` advance, `-` retreat and `=` traverse. **It does not mark a reveal
there.** A reveal is written as an ordinary move of the piece that was
underneath, so the relative form alone does not say the move turned a covered
man face up.

If you need the reveal recorded, use the long algebraic form or the PGN, both
of which carry it. This is the one place Banksia does not follow the reference
page, which specifies `r9.1=c`.

---

### Engines and what they expect

What Banksia sends a UCI engine in jieqi is the **start FEN** (`... w - - 0 1`, no identity pool),
then `moves`, each move written `b2b9` or, when a covered man moves, `b9c7c` with the revealed type
in **lower case for both sides**. Engines differ in what they take:

| Engine | Pool | Reveal letter | Status |
|---|---|---|---|
| Pikafish, `jieqi` branch | fills in the default pool | either case | plays |
| `pikafish-jieqi-mist` (Mistboard's PikaJieQi, `jieqi_old`), as released | **needs** `R2A2C2P5N2B2r2a2c2p5n2b2` — with `-` the pool is empty | **case is the side** (`b2b9b` read as a Black reveal for a Red move) | lost 2 of 2 test games by crash / illegal move |
| `abjchess-0.2c` (AB-JChess 0.2c, <https://github.com/lxsgx23/AB-JChess>), as released | **needs** the pool written out — with `-` it throws "not enough rest-piece identities" and keeps the old position | **case is the side** ("wrong color for moved-dark identity suffix") | lost 4 of 4 test games by illegal move (it answered from a stale position) |

An engine that needs the pool, or the case, can be given a FEN with the pool written out; the
default is `R2A2C2P5N2B2r2a2c2p5n2b2` (Red then Black, in the order R A C P N B). Mistboard's server also
sends the identity of a captured covered man as a sixth character (`b2b9bn`); Banksia does not, so such
an engine keeps the captured man in its opponent's pool. No engine tried so far speaks UCCI in jieqi.

## Conformance, measured

Checked against the reference page by round-tripping real positions through
`XqBoard`, not by reading the source.

| | |
|---|---|
| start position round-trips byte for byte | ✅ |
| six fields, castling and en passant always `-` | ✅ |
| covered pieces are `x` and `X` | ✅ |
| both letter sets read; `charset=2` writes `E`/`H` exactly | ✅ |
| captured bracket, no space, canonical `A E R C H P` order | ✅ |
| long algebraic reveal is `b9c7c` | ✅ |
| `b9c7c` parses back to the same move | ✅ |
| the reveal is drawn from the bag, not chosen by the engine | ✅ |
| a revelation outside the bag is refused | ✅ |
| the same seed reproduces the same reveals, at `-c 1` | ✅ |
| …at `-c 2` or more | ❌ one generator, shared across concurrent games |
| relative/WXF reveal `r9.1=c` | ❌ not written |

The bag rows are what `banksia-xq --self-test` checks, in
`src/xq/jieqitest.cpp`: 30 000 reveals from the start position land within 0.01
of the bag's weights (5/15 pawn, 2/15 each of the rest), a third chariot is
refused both when two are standing and when one was revealed then captured, and
a fixed seed reproduces a fixed sequence.

---

## Reading a jieqi FEN by hand

```
xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/XXXXKXXXX w - - 0 1
│                                                   │
└ Black's back rank: four covered, the general, four covered
                                                    └ Red's back rank, the same
```

Rank by rank from Black's side: the back rank, an empty rank, the two cannons
(covered), the five pawns (covered), two empty ranks, then Red's five pawns,
cannons and back rank. Only the two generals are ever face up at the start —
`k` and `K` — because a general has no identity to hide.
