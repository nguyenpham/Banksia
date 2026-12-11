# Chess engine stress test: 50 engines, ~100,000 games, one machine, 3 days

A large-scale exercise of `banksia` (the chess binary) itself: build a field of 50+ free engines, run round robins among the top
10 and among the whole field (~50,000 games each), and swiss/knockout/gauntlet
tournaments with the whole field (1,000+ games each), all with a big polyglot
book and Syzygy tablebases (manager and engines), fair per-engine settings
(16 MB hash, 2 threads, no ponder), full logging (engine logs, PGN, results),
and full resource measurement (CPU, memory, output sizes) — on a Ryzen 7 1700
(8C/16T), inside a 3-day time budget.

This page covers the *manager* side: how the tournaments are configured, and
the throughput math the whole plan is sized against.

## Feasibility, worked out before running anything

Requested volume: 50,000 (top-10 round robin) + 50,000 (all-engine round
robin) + 1,000+ each for swiss/knockout/gauntlet with all 50 ≈ 103,000+ games.

Each game uses 2 engines × 2 threads = 4 threads *if both engines are
searching at once*. They are not: with pondering off (as required here), only
the side to move burns CPU, so Banksia's own concurrency accounting
(`TourMng::countMaxThreads`, `src/mng/tourmng.cpp`) charges a game
`max(threads_white, threads_black)` = 2 threads, not the sum. A 16-thread
budget therefore runs 8 games at once, not 4 — confirmed by observation
(16 engine child processes, ~95-100% CPU) with the concurrency set as a thread
budget.

Measured throughput from the seeding round robin (phase A, below): **~21-23
games/minute** at TC 8+0.08 across the 50-engine field on this hardware, i.e.
roughly **18,000-30,000 games/day**. Over a 3-day budget that is in the
60,000-90,000 range — short of the full ~103,000 requested. The plan (an
orchestration script) runs the mandatory small tournaments
(swiss/knockout/gauntlet, capped at ~2h each, comfortably enough for 1,000+
games) first so they are guaranteed to finish, then splits whatever time is
left between the two 50,000-game round robins, sizing each from the *measured*
rate rather than a guess, and reports actual counts rather than pretending the
full request fit.

## Setup

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 14
build/bin/banksia.exe -u -d C:/chess/engines -configpath C:/chess/config -c 4
```

`-u -d` scans the engines folder (50 `.exe`s) and writes `engines.json` +
`tour.json`, which a small Python generator then reads as its base template for
every phase's tournament file, filling in the settings every phase shares (book,
tablebases, override options, logging, time control) and sizing each tournament
type's own fields to hit a target game count from the measured rate.

Shared settings, every phase:

* **Time control**: 8s + 0.08s/move (the standard short control ["STC"] used
  for engine-development SPRT testing), whole game, not cyclic.
* **Book**: a big polyglot book, `book.bin` (169.7 MB, 11.1M entries),
  `maxply 16, top100 20`.
* **Tablebases**: `endgames.syzygypath` set to two Syzygy folders (3-4-5 and
  6 men), used for both the manager's own
  adjudication (`game adjudication.tablebase = true, tablebase max pieces = 7`)
  and, via `override options`, passed to every engine's own `SyzygyPath`
  option.
* **Override options**: `threads = 2`, `memory = 16` (MB), applied to every
  engine's `Threads`/`Hash` option regardless of what name or default the
  engine itself declares — this is what makes "fair, identical conditions
  for every engine" actually enforceable across a 50-engine field with 50
  different option layouts, rather than hand-editing each one.
* **Ponder**: off (`base.ponder = false`) — also what makes the thread-budget
  concurrency math above hold.
* **Logging**: engine I/O logs, one file per game (`logs.engine`), PGN with
  rich info — clock/depth/score per move (`logs.pgn`), and the result log
  (`logs.result`) all on, per phase.
* **Concurrency**: thread-budget mode, `concurrency: 16, concurrencyThreads:
  true`.

## Things worth knowing when generating tournament files

* **There is no `"rounds"` field in the tournament JSON.** Cutechess-style
  `-games 2 -rounds N` on the CLI is multiplied into a single `"games per
  pair"` number before it ever reaches the file — verified with
  `-save-json` on a throwaway 3-engine probe (`-games 2 -rounds 3` produced
  `"games per pair": 6`, no `"rounds"` key anywhere). A generator for round
  robins and gauntlets computes a single `games per pair` value directly for
  this reason; swiss and knockout use real, separate fields (`swiss rounds`, and `games per pair` alone for
  knockout — a knockout bracket has a fixed `n-1` pairings regardless of
  round count, so hitting a game-count target there means raising
  `games per pair`, not adding rounds).
* **`-gauntlet players=...`** becomes a **top-level** `"gauntlet players"`
  array (with a space, like Banksia's other multi-word keys) in the JSON, not
  a nested `"gauntlet": {"players": [...]}` object — also confirmed with a
  `-save-json` probe rather than guessed.
* A resumable tournament (`resumable: true`, the default and used everywhere
  here) picks up **its own saved settings** from `banksiaplaying.json` on
  resume, ignoring anything changed in the `.json` file since — a leftover
  `banksiaplaying.json` from an earlier, differently-configured run of the
  same output path silently resurrected the *old* settings. Delete it before
  starting a phase fresh if the tournament file changed. (A resumed tournament
  says that it is using the settings it was saved with.)

## Two engines fetched, then rejected

Of the engines sourced for the 50-engine field, two downloaded and extracted
fine but failed a UCI handshake on this machine: a 32-bit GUI-subsystem Arasan
binary that never connects over stdio, and a Trinket build that hits an illegal
instruction on this Zen 1 CPU.

## Orchestration

The orchestration script runs unattended for the whole 3-day budget:

1. Waits for phase A (seeding: all 50 engines, round robin, 2 games/pair,
   already launched separately before the orchestrator) to finish.
2. Parses its PGN for a score-based ranking and picks the top 10.
3. Measures actual throughput from the resource monitor's CSV rather than the
   pre-run estimate above.
4. Runs, in order, D (swiss, all 50, ≥1,000 games), E (knockout, all 50,
   ≥1,000 games), F (gauntlet, top 3 vs the other 47, ≥1,000 games), each
   capped at a wall-clock time comfortably above what 1,000+ games needs at
   the measured rate — guaranteeing these smaller, explicitly-required
   tournaments actually complete before the two large round robins could
   otherwise consume the whole budget.
5. Runs B (top-10 round robin) and C (all-engine round robin), each sized
   from *whatever time is actually left* at that point (not the original
   estimate), split evenly, each with its own wall-clock cap so neither can
   run past the 3-day deadline (minus a 3h buffer reserved for writing the
   final report).

Every phase is resumable and every wall-clock cutoff is a plain
`terminate()` of the `banksia` process — safe because of that resumability;
a forced stop mid-tournament loses at most the games in flight at that
instant, not any already-recorded result.

Resource monitoring (a PowerShell script, one CSV row every 60s: CPU%, `banksia.exe` RSS, its child engine process count and their total
RSS, available memory, and the running size of `logs/` and `pgn/`) runs for
the whole duration, independent of which phase is active.

## Final results

> **Every game of this run began from the same opening.**
> All 77,884 games start `1.e4 e5 2.Nf3 Nc6 3.Bc4 Bc5 4.O-O Nf6 5.d3 O-O 6.c3
> d6 7.h3 h6 8.Re1 a6` — checked phase by phase in the PGNs
> (A 2,450/2,450, B 31,596/31,596, C 36,750/36,750, D 2,200/2,200,
> E 2,350/2,350, F 2,538/2,538 share their first 16 plies). Every phase log says
> `BookPolyglot generateOpenings sz: 1`. The cause is the settings, not a
> Banksia defect: `book.bin` has about two moves per position (start position:
> `e2e4` weight 255, `d2d4` 127, read with python-chess 1.11.2), and `top100 20`
> keeps `max(1, 2 × 20 / 100) = 1` of them at every ply, so the book has exactly
> one line to give. Banksia now warns when a book gives far fewer openings than
> games. The standings below are therefore for that one opening; for a
> representative ranking use `top100 100` or a wider book. See
> [memory-per-game.md](memory-per-game.md) §6.

The full run: **77,884 games in 66.8 hours**, across all six phases.

| phase | format | field | games | duration | games/h |
|---|---|---|---:|---:|---:|
| A | round robin (seeding) | all 50 | 2,450 | 1.9h | 1,298 |
| D | swiss | all 50 | 2,200 | 2.0h | 1,100 |
| E | knockout | all 50 | 2,350 | 1.8h | 1,287 |
| F | gauntlet | top 3 vs. 47 | 2,538 | 2.0h | 1,295 |
| B | round robin | top 10 | 31,596 | 30.8h | 1,025 |
| C | round robin | all 50 | 36,750 | 28.3h | 1,299 |

B and C were sized against measured throughput rather than the requested
~50,000 each, per the feasibility math above; C was told to finish
uncapped once it was clearly going to land close to target rather than
being cut off by its wall-clock cap (it finished on its own, before the cap
would have mattered).

The same core of ten engines (Stockfish, PlentyChess, Alexandria, Berserk,
Obsidian, Caissa, Integral, Viridithas, Stormphrax, Halogen) placed in the
top 10 of every round-robin and gauntlet phase — knockout's single-elimination
format is the one exception, where a first-round loser gets as few as 50
games and the ranking is correspondingly noisy.
