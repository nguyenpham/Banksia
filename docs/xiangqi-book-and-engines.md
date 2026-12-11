# A xiangqi opening book and a field of real engines

Two jobs that turned out to be one. Testing `banksia-xq` needed a large `.mrbk`
opening book and a field of real xiangqi engines; running that field through
every tournament type is how the xiangqi side was checked. The through-line:
**a thing that reports success is not evidence that it did the work.**

---

## 1. The book

The file format itself -- what it keeps from chess Polyglot, what it had to
change for a 9x10 board, and the byte layout -- is specified in
[mrbk-format.md](mrbk-format.md). Banksia reads `.mrbk` and deliberately cannot
write one; the book here was built by a separate command-line writer:

```
mrbkmake <games.pgn> <out.mrbk> [--pgn MORE.pgn ...]
         [--maxply N] [--mingame N] [--verify] [-v]
```

### The one design decision that matters

It walks each game on a real `XqBoard` rather than reimplementing the move
rules. The keys it stores are therefore the ones the reader will compute — same
Zobrist table, same square numbering, same side-to-move handling.

This is not fastidiousness. A book whose keys are derived independently is a
book that **silently never matches**: it loads, it reports its size, it passes
every structural check, and no game ever gets an opening out of it. Reusing the
board makes that failure impossible rather than unlikely.

Weights follow the usual convention — 2 for a win, 1 for a draw, counted from
the side that played the move — so a move's weight is how well it did, not how
often it appeared. Items are sorted by key ascending (which is what the reader's
`binarySearch()` requires) and by weight descending within a key, so `probe()`
and the opening generator meet the best move first.

### Verification

`--verify` does two things, because either alone proves too little.

**Item-by-item, through the reader.** Reload the finished file and `search()`
for every key/move that was written, checking the weight survived. Comparing the
in-memory map against itself would prove nothing; what can actually break is
only reachable through the reader — the key ordering, the 16-bit move packing,
the weight field.

**Replay.** Walk 200 real games from the source and ask whether the reader finds
each position. A book with correct-looking keys computed from a *different*
board passes the item pass and still never fires in a game. Only replay catches
that.

```
verify: 87362 items searched, 0 missing, 0 with a changed weight
verify: replayed 200 games, 6000 positions, 3237 found in the book (54.0%)
verify: OK
```

54% rather than 100% is expected and correct: the tail of every game diverges
into lines too rare to survive `--mingame`.

### Duplicate games

Collections overlap, and they repeat themselves. Across the two databases used
here, 1,943 games are copies. A game counted twice weights the book towards
whichever games happened to be duplicated, so the writer hashes each game's
*move sequence* — not its tags, so a re-headed copy is still recognised — and
skips one it has seen.

### The result

| source | games |
|---|---|
| `xq01.pgn` | 90,655 usable of 91,435 |
| `cxq2200.pgn` | 18,708 usable of 19,929 |
| combined, deduplicated | **109,356** |

```
mrbkmake xq01.pgn xqbig.mrbk --pgn cxq2200.pgn --maxply 30 --mingame 3 --verify
```

→ 1,323,078 distinct positions, **87,362 items, 1.4 MB**, in 7.5 s.

---

## 2. The engines

Prebuilt xiangqi engines are almost all x86-64 or Windows, so on Apple Silicon a
source build is the realistic path.

| engine | protocol | note |
|---|---|---|
| Pikafish | UCI | native xiangqi, with NNUE |
| a private engine (two builds) | UCI | native xiangqi |
| Fairy-Stockfish | **UCI *and* UCCI** | built from source, `largeboards=yes` |

Fairy-Stockfish is the interesting one, and it earned its place:

### It names squares differently depending on the protocol

This is correct behaviour on its part — UCCI's standard is `a0`–`i9` — but it
means one binary needs a different `rankfrom1` depending on which protocol it
was asked to speak:

| protocol | ranks | first move from the start position |
|---|---|---|
| UCI | 1–10 | `b1c3` |
| UCCI | 0–9 | `a0a1` |

`-u` detects this correctly, because it probes with the protocol it detected.
Override the protocol afterwards and the stored notation is silently wrong, and
every game ends in an illegal move on move one.

---

### An illegal move says when the notation is the reason

Given the Fairy-Stockfish behaviour above, a `rankfrom1` mismatch loses every
game to

```
Illegal move b1c3 from FSF
```

which says nothing about why. So the report re-reads the move under the other
rank numbering and, if *that* is legal, says so:

```
Illegal move b1c3 from FSF
  That move is legal when ranks are numbered 1-10: the engine is being read
  with the wrong notation.
  Give it rankfrom1=true, or re-run -u so the notation is detected against the
  protocol it will actually play.
```

---

## 3. What passed

The matrix: four engines, four tournament types (roundrobin, knockout, swiss,
gauntlet), time controls from `0.05+0.0005` to `30+0.3`, concurrency 1 to 8,
plus `-repeat`, `-rounds`, `-resign`, `-draw`, `-sprt`, JSON-driven runs and
interrupt/resume, against both binaries.

- **`0.05+0.0005` works.** 12 games, no timeouts, no crashes, real 48-ply games
  ending in mate. The engines search depth 1 at 50 ms, which is the expected and
  correct outcome, not a failure.
- All four tournament types complete on both binaries across the whole ladder.
- `-sprt` stopped a two-engine match at 24 games with `LLR -3.077`, H0 accepted.
- Interrupt and resume reaches exactly the original game count — 8 played, 12
  final — rather than replaying.
- Book openings are drawn in pairs, the same opening played from both sides,
  which is what a tournament should do with them.

---

## 4. Notation auto-detection, verified against the real field

A field of ten engines, first checked on a Windows box, was rebuilt on Apple
Silicon and put through `banksia-xq -u`: the same check on different hardware,
from independently obtained binaries, plus an exhaustive synthetic sweep the
real field cannot provide.

### The field, rebuilt

Ten of the eleven entries. GGchess is **not** closed source, as is often said
-- it is `leedavid/NewGG` on GitHub, by the author of CCStockfish, and its
Makefile already carries an `ARCH=arm64` path. Only SA Chess remains a
Windows-only binary with no published source. A private engine contributes two builds.

| engine | how it was obtained here | protocol(s) it answers |
|---|---|---|
| Pikafish dev-20251103 | already present, arm64 | uci |
| H Super 1.1 | `HSuper1.1.zip` ships a native `hsuper-mac` | uci + ucci |
| CCStockfish 20221122 | built from the `20221122` tag; `entry.nnue` out of `Release.rar` via `bsdtar` | uci |
| Duffish 3 | built from source, `largeboards=yes`; net from `Duffish3.zip` | uci + ucci |
| Fairy-Stockfish 130926 | built from source | uci + ucci |
| Fairy-Stockfish 14 | built from the `fairy_sf_14` tag | uci + ucci |
| ElephantEye 3.31 | built from source | **ucci only** |
| GGchess 13092026 | built from source, `leedavid/NewGG`, `make ARCH=arm64` | uci |
| private engine (2 builds) | built from source, arm64 | uci |

Two things that cost time and are worth writing down. **CCStockfish's released
net does not load into a build of current master** — the format moved on, so the
source has to be built at the release tag that the net shipped with. And
**macOS needs no rar tool**: `bsdtar` reads `.rar` through libarchive, which is
how `entry.nnue` came out at exactly its published 43,749,551 bytes.

### What detection reported

All nine, from one `-u` run over one directory, no hand correction:

```
6 engines                notation: ranks 0-9, pieces n/b (accepted c3c4)
2 private builds         notation: ranks 0-9, pieces h/e (accepted c3c4)
ElephantEye, GGchess     notation: ranks 0-9            (replied to c3c4)
```

Every line matches the Windows check. The two interesting ones are exactly the
two that should be:

* **The private engine is the only one writing `h/e`**, and it is the only one
  reported that way.
* **ElephantEye and GGchess are the two engines with no `d` command**, and they
  are the only two reported without a letter set — the probe fell back to a
  depth-1 search, which can tell the rank base from where Black replies but
  cannot see a FEN. Reporting no letters there is right; guessing would not be.
  Between them they exercise that fallback over both protocols, ElephantEye on
  ucci and GGchess on uci.

GGchess also answers the handshake in an order nothing else does: it prints
`uciok` **immediately**, before a single `id` or `option` line, and then prints
the real `uciok` after them. A manager that takes the first one proceeds with an
empty option list and can set neither Hash nor Threads. Banksia keeps reading
and captures all thirteen options.

### The claim that matters, measured independently

The rank base is a property of the **protocol**, not of the engine. Asking each
engine directly — send a move legal
under exactly one numbering, then ask who is to move — confirms it:

| engine | over uci | over ucci |
|---|---|---|
| Fairy-Stockfish 130926 | **1-10** | 0-9 |
| Fairy-Stockfish 14 | **1-10** | 0-9 |
| Duffish 3 | 0-9 | 0-9 |
| H Super 1.1 | 0-9 | 0-9 |
| Pikafish, CCStockfish, private | 0-9 | — |

Banksia detects both Fairy-Stockfish builds as `ucci` with `rankFrom1: false`,
which is the self-consistent half of that table. Forcing `uci` while keeping
`rankFrom1: false` is the mismatch that loses every game, and the
[illegal-move diagnostic](#an-illegal-move-says-when-the-notation-is-the-reason)
names it when it happens.

If you must force a protocol, re-running `-u` afterwards does not re-measure.
`-u -d DIR` always rescans the directory and re-detects the protocol from
scratch — `JsonMaker::updateConfigs()`, which would re-probe an existing
catalogue and honour its declared protocol, is never reached from the console.
There is currently no console route to force a protocol and have the notation
re-measured for it.

### charSet: what an engine accepts, not what it prints

The rank probe reports the letters an engine *writes* in its FEN. That is only
half the question. Every engine to hand parses `n/b`, so an input-tolerance
probe would be untested against the only case it exists for; that problem is
solved with a mock.

**What it does.** After the rank probe, for non-UCCI engines only, it sends a
**mate in one** and asks the engine to prove it read the position:

```
1C1R1ab2/4k4/2n1bc2n/p1p1p1p2/5r2p/3R5/2P1P3P/N2cB4/9/3AK1B2 w - - 0 1
```

* Advisors, horses **and** elephants for both colours, so both disputed
  letters — horse `n`/`h`, elephant `b`/`e` — appear in both cases.
* The mate is **unique** (checked with MultiPV against two engines), so the
  right `bestmove`, `d4d8`, is proof the position was read correctly.
* Mate in one, found at depth 1 by anything, so the probe costs milliseconds.

If the engine answered `d` during the rank probe, the probe reuses it and
compares the echoed position; otherwise it asks for a short search and checks
the move. Sent in `n/b` first; if that is not taken, the same position spelled
`h/e`; if neither, it says so and keeps the default rather than recording a
guess.

**UCCI engines are skipped.** UCCI settles the letters by specification —
horse `n`, elephant `b` — so there is nothing to determine and no reason to
spend time determining it. Six of the eleven engines in the field skip it.

**Why the two questions are genuinely different.** The private engine is the
case that makes the point, and the two lines it produces disagree on purpose:

```
  notation: ranks 0-9, pieces h/e (accepted c3c4)     <- what it writes
  pieces: accepts n/b (echoed the position back)      <- what it reads
```

Setting `charSet` from the first line would have been inferring input tolerance
from output preference. Pikafish shows the cost of getting it wrong: handed the
`h/e` spelling it does not complain, it plays `i3i0` — a legal move from a
position that is not the one it was sent.

**Measured across the non-UCCI engines:**

| engine | accepts `n/b` | accepts `h/e` | probe says | how |
|---|---|---|---|---|
| Pikafish | yes | **no** (plays `i3i0`) | n/b | echoed position |
| CCStockfish | yes | **no** (no move) | n/b | echoed position |
| GGchess | yes | yes | n/b | solved the test mate |
| private, HCE | yes | yes | n/b | echoed position |
| private, NNUE | yes | yes | n/b | echoed position |

Every one matches what the engines actually do, tested directly. GGchess has no
`d`, so it is the one that goes through the search path — which is how that
path gets exercised by a real engine rather than only by the mock.

**And the branch no real engine reaches.** Nothing here refuses `n/b`, so the
`h/e` fallback would ship untested. `tests/mock-xq-engine.py` has `--accept`,
which separates what the mock parses from what it prints, and the suite runs
all four combinations of the two — including the two where they disagree:

```
ok  charset detection follows what an engine accepts, not what it prints
```

Twelve combinations pass when `--no-display` is folded in as well, so both the
`d` path and the search path are covered for each.

Detection of all eleven engines takes 29 seconds: the probe reuses the `d` the
rank phase already established.

### An exhaustive sweep the real field cannot give

Every real engine here reports ranks 0-9, and only two report `h/e`. The
combinations that never occur are precisely the ones a regression would hide in,
so `tests/mock-xq-engine.py` — an engine told what to be — covers all sixteen:
rank base x letter set x protocol x whether `d` is implemented.

```
passed 16, failed 0
```

Including the eight `--no-display` cases, where the letter set is correctly
reported as unknown rather than guessed.

### End to end

A ten-engine round robin, 90 games, from the pristine auto-detected catalogue:

```
games=90  illegal moves=0  timeouts=4  crashes=4
```

and the nine-engine run before GGchess joined:

```
games=72  illegal moves=0  timeouts=0  crashes=0
plies: min 21, median 78, max 500
terminations: mate 64, repetition 3, stalemate 2, fifty-moves 1,
              one-check-one-idle 1, length adjudication 1
```

**Every one of those eight failures is GGchess**, and it is the engine, not the
manager. It dies with SIGBUS on certain positions under a *time-based* search:

```
position startpos moves h2e2 h9g7 h0g2 ... a7c7 c0a2
go movetime 2000      -> exit 138 (SIGBUS), no bestmove   6 of 6 runs
go depth 10           -> bestmove g3g0 ponder f6f8        clean
```

Deterministic, reproducible standalone with no Banksia in the picture, on both
an arm64 and an x86_64 build of the same source — so it is a fault in the
engine rather than a porting artefact, and `Threads=1` does not avoid it. The
reproducer is kept beside the binaries. Banksia's part is right: it notices the
death, adjudicates the game, carries on, and counts it in the `#fails` column.

Real games, not a procession of ignored moves. The order — Pikafish, H Super,
CCStockfish, Duffish, then the Fairy-Stockfish builds, ElephantEye and the
private engine — reproduces a separate 1,320-game run on different hardware,
with 16 games per engine and error bars to match.


Two more, added after a full sweep of GitHub and SourceForge
([xiangqi-engine-catalogue.md](xiangqi-engine-catalogue.md)):

* **BitStronger 0.06** (SourceForge) — a third independent native UCCI
  implementation, detected correctly through the search fallback. It cannot
  finish a game, but that is the engine: standalone it returns two moves and
  hangs on the third search.
* **Tsito 0.8.4** (SourceForge) — builds and plays, but speaks only its own
  console dialect and a CXBoard variant, so `-u` correctly reports `not an
  engine` in 26 seconds rather than hanging on it.

The eleven-engine round robin plays 110 games with **no illegal moves**.

---

## 5. Which engines actually implement the repetition rules

Xiangqi's repetition rules — perpetual check and perpetual chase — are the part
engines most often leave out. An engine that does not know them will happily
repeat a chase it is not allowed to repeat, and the manager, which does know
them, rules the game lost.

That loss is invisible in the standings. It looks exactly like a game lost to
being outplayed, so a field can be quietly mis-measured: an engine is not weaker
than it appears, it is forfeiting points to a rule it never implemented.

So the tournament report ends with a table of them:

```
Rule violations (games lost by breaking a rule; drawn verdicts such as
"one check one idle" belong to neither side and are not counted):
  #  name                                lost  perpetual chase  perpetual check
  1. Fairy-Stockfish 14 LB                  2                2                0
  2. GGchess 13092026_MAXCPU:36             2                0                2
     all ---                                4                2                2
```

It is part of the report `TourStats::createTournamentStats()` renders.

**What counts.** Only a decisive game can be charged to one player:

| verdict | counted against |
|---|---|
| perpetual chase | the chasing side, which loses |
| perpetual check | the checking side, which loses |
| illegal move | the side that played it |
| *one check one idle* | nobody — it is a draw |
| *both sides checking* | nobody — a draw |
| *both perpetual chases* | nobody — a draw |

The drawn verdicts are the rules working as intended rather than a violation by
either engine, so counting them would overstate the problem. Illegal moves are
not a repetition rule but are a rule, and the loser broke it, so they earn a
column when they occur. Columns are only the reasons a given tournament actually
produced, so the table stays narrow and says exactly what went wrong.

**Measured over 180 games of the ten-engine field**, at 1s+0.01:

* **Fairy-Stockfish 14** loses to perpetual chase. Both Fairy-Stockfish builds
  do, across every run in this document — it is the clearest case of an engine
  that plays xiangqi well and does not implement the chase rule.
* **GGchess** loses to perpetual check.
* Pikafish loses to perpetual check in other runs; ElephantEye and the private
  engine to perpetual chase.

Nobody in the field is clean across all runs, which is the point of counting.

**One thing the counter had to get right.** `TourMng::collectStats()` walks every
match record from scratch and is called more than once per tournament — which is
why the player map it fills is a local. A violation counter that merely added
would report each violation once per call, so it is cleared and rebuilt with
the rest.
