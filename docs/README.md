# Banksia documentation

Banksia is a chess and xiangqi tournament manager for the terminal. It launches
engines as child processes, plays them against each other, and reports
standings, a cross table and per-engine statistics.

### Using it

- [What's new](whats-new.md) — everything that changed since version 3, and
  the bugs of version 3 that are fixed
- [Getting started](getting-started.md) — build it, and run your first
  tournament in one command
- [Command line](command-line.md) — every option, generated from `banksia -h`
- [Tournament JSON](tournament-json.md) — every configuration key, with the
  ones that actually matter marked
- [Tournament output](tournament-output.md) — everything a run writes: the screen
  and final report, PGN, engine logs, the resume file and JSON; what each is good
  for, and recipes
- [Ratings and SPRT](rating.md) — what the Elo column means, how wide the
  intervals really are, and why SPRT needs paired games

### Xiangqi and jieqi

- [Xiangqi notations](xiangqi-notations.md) — the piece letters (`n`/`h`,
  `b`/`e`) and rank numbering xiangqi is written with, which of them Banksia
  reads, and how to tell it which to write
- [Jieqi FEN and notation](jieqi-notation.md) — the covered-piece letter, the
  captured-piece bracket, and how a reveal is written
- [Xiangqi books and engines](xiangqi-book-and-engines.md) — building a 109,000-game
  opening book, and the engines it was tested against
- [The .mrbk book format](mrbk-format.md) — the xiangqi opening book format:
  what it keeps from chess Polyglot, what it had to change, and the byte layout
- [Xiangqi ECO recognition](xiangqi-eco.md) — how an opening is named from two
  Zobrist keys, and how the 482 keys are generated and verified
- [Xiangqi engine catalogue](xiangqi-engine-catalogue.md) — every engine found on
  GitHub and SourceForge, with URLs, which ones Banksia can actually drive, and why
- [Xiangqi engine roundup](xiangqi-engine-roundup.md) — everything findable, in one place
- [Xiangqi engines on Windows](xiangqi-engines-on-windows.md) — a field of 40 engines
  from xqbase.com (Cyclone included), 4,446 games from 0.1+0.001 to 5+0.1
- [Felicity endgame tablebases](fegtb.md) — `src/fegtb`, xiangqi tablebase
  adjudication in `banksia-xq`: what the prober reads, memory modes, the block cache

### Measurements

- [Compared with other managers](comparison.md) — Banksia against cutechess-cli,
  fastchess and c-chess-cli: features, size, memory, CPU, stability, fast time
  controls and the million-game runs
- [A million games at 1 second](stress-1m-1s.md) — 30 engines, 1 s sudden death,
  Syzygy 3-6, concurrency 40: 1,000,500 games in 21 h with no Banksia crash or
  abort, peak 829 MB
- [Limits on a 32 GB PC](limits-32gb.md) — how many games a tournament can hold
  (tens of millions: memory and disk) and how many can run at once (16-45, set by
  the CPU and the engines' memory)
- [Memory per game](memory-per-game.md) — what a 1M-game tournament costs in
  memory (~150 MB) and on disk (a 37 MB resume file), and how
- [Chess engine stress test](chess-engine-stress-test.md) — 50 free chess
  engines, ~100,000 games across round robin/swiss/knockout/gauntlet on one
  machine in 3 days, and the concurrency-by-threads math it is sized against
- [Engine strength, with and without Stockfish 19's evaluation](all-engines-strength.md) —
  41 engines, 1,640 games, Elo anchored on Stockfish 19

### Inside

- [Architecture](architecture.md) — how it is put together, and why there are
  two binaries rather than one
- [The tick system](tick-system.md) — the 50 Hz clock everything background
  runs on, what it costs, and what was measured
- [Orphan engines](orphan-engines.md) — how the operating system ends the
  engines however Banksia dies

## Two programs

| binary | plays |
|---|---|
| `banksia` | chess and chess960 |
| `banksia-xq` | xiangqi and jieqi |

Same code, compiled twice. The board geometry is fixed at compile time, so one
binary cannot play both families — see
[architecture.md](architecture.md#why-there-are-two-binaries).

## The short version

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j

./build/bin/banksia \
  -engine cmd=./stockfish name=SF \
  -engine cmd=./berserk   name=BK \
  -each tc=10+0.1 option.Hash=64 option.Threads=1 \
  -games 2 -rounds 50 -concurrency 4 \
  -openings file=book.epd format=epd order=random \
  -pgnout games.pgn
```

No configuration file is needed for that. For anything you will run twice, let
Banksia write the files instead:

```bash
./build/bin/banksia -u -d /path/to/engines   # catalogue the engines
./build/bin/banksia -t tour.json             # play
./build/bin/banksia -t tour.json -r          # resume after an interruption
```

## Requirements

A C++20 compiler and CMake 3.16. Nothing else — no Qt, no submodules, no
network at build time, no code generation. That is deliberate: the machine
where a tournament manager is most useful is usually a headless one.

## Verifying a build

```bash
./build/bin/banksia -self-test     # command-line and settings self-tests
./build/bin/banksia-xq -self-test
```
