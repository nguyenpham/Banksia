# How many games: the limits of Banksia on a 32 GB PC

Worked out from run 2 of [stress-1m-1s.md](stress-1m-1s.md): 30 engines, 1,000,500 games,
concurrency 40. Other figures come from [memory-per-game.md](memory-per-game.md).

The PC:
- CPU: Ryzen 9 9950X3D, 16 cores / 32 logical CPUs.
- RAM: 32 GB (31.1 GB visible).
- Page file: system-managed, 2 GB at rest.
- C: is a Samsung 9100 Pro NVMe with 458 GB free. It holds the run and the Syzygy tables.

Figures marked **measured** come from this run's `monitor.csv` (one row every 5 s) or from timing
on this PC. Figures marked *estimate* are worked out from them.

## 1. Short answer

| | where the limit comes from | games in one tournament |
|---|---|---:|
| **Banksia** | memory, then disk; the resume-file save costs ≤ ~5 % of throughput at any size (§3.2) | **tens of millions**; 1 M measured |
| the same, memory only | about 0.13-0.25 KB a record | 80-150 million (*estimate*) |
| the same, the counters | `int gameIdx` | 2,147,483,647 |
| the same, disk (the PGN) | 2.4 KB a game, 458 GB free on C: | about 190 million |

How many games run **at once** is a different limit. It is set by the CPU first and by the engines'
memory second, not by banksia's (§3.3):
- **16** without overload.
- **32** as the most the CPU can serve.
- **about 45** before 32 GB runs out, with 16 MB hash and the desktop in use.

## 2. Measured in run 2

| | value |
|---|---:|
| banksia private memory at start, all 1,000,500 records made | **265 MB** |
| banksia private memory while 40 games run | **660-830 MB**, peak **829 MB** |
| growth with games played | none: 664 MB in the first hour, 769-818 MB in later hours |
| resume file `banksiaplaying.json` near the end (~830,000 played) | **52 MB** |
| one save of it | **0.22-0.37 s** (6 saves timed over 100 s) |
| PGN | 1,987 MB for 832,868 games = **2.4 KB a game** |
| engine processes | 80 normally (2 per game), up to **148** while finished ones exit and new ones start |
| one engine process's memory (16 MB hash, 1 thread, most with an NNUE net) | **113 MB** mean |
| all engines together | up to **22.8 GB** |
| system commit charge | mean **25.2 GB**, peak **41.9 GB**: the page file grew |
| lowest available RAM | **4.4 GB** |
| the same PC before the run: commit / available | 15.1 GB / 20.4 GB |

The PC was not idle. Development tools, Chrome, LibreHardwareMonitor, Defender, and for some hours
a Task Manager of 2.3 GB were also running, and memory was twice critically low.

So banksia itself is small: under 1 GB for a million games. **The engines use 95 % of the memory
a tournament takes.**

## 3. `banksia` and `banksia-xq`

### 3.1 Memory per game

- A record takes about **0.13 KB**, measured at 999,600 records in
  [memory-per-game.md](memory-per-game.md) (151 MB steady).
- This run's start gives **0.25 KB** or less: 265 MB with 1,000,500 records, the 30 engines'
  descriptions and the ~20 MB the process needs anyway.
- A finished game's moves are freed once its PGN is written (`releaseFinishedGameData`), so the
  memory does not grow as games are played. Run 2 shows that: flat for 17 hours.
- Each running game adds about **10-14 MB** in banksia: the board, the two engines' I/O threads and
  pipe buffers. From 265 MB at start to ~660-830 MB with 40 games.

With 20 GB left for banksia that is **80-150 million records** (*estimate*). Another limit is
reached first.

### 3.2 The resume file

**A save does not touch the engines' clocks.** `TourMng::tickWork()` saves the resume file on the
tick thread, which also starts games. But a move is received, timed and answered on the engine's
own thread (`Engine::read_stdout()` → `Game::moveFromPlayer()` → `startThinking()`), and the clock
is charged from the engine's `bestmove`, not from the tick. While a save runs, games in progress go
on as before. A slot whose game has just ended waits for the save to finish before its next game
starts. The cost is throughput, not fairness.

**The throttle has no ceiling.** After a save, banksia waits 20 times that save's duration
(`saveMatchRecordsDue()`). A fixed ceiling (say 60 s) would let saving take a growing share of the
time past ~3 s a save. Without one, saving takes ≤ ~5 % of the time at any size, and at most that
share of throughput. The PGN journal holds every game finished between two saves, so a
crash loses none of them.

| records | resume file | one save | wait after it | share of time saving |
|---:|---:|---:|---:|---:|
| 1 M (measured) | 52 MB | 0.3 s | 6 s | 5 % |
| 10 M | ~0.5 GB | ~3 s | ~60 s | 5 % |
| 100 M | ~5 GB | ~30 s | ~10 min | 5 % |

The rows above 1 M are *estimates*: the 1 M measurement scaled linearly. At 100 M the journal holds
about ten minutes of games (~30,000 at 1 s), a few tens of MB, read once on a resume.

So the save is not what stops a tournament. The limits are memory (§3.1) and
the disk (§3.4). Not tried above 1 M.

### 3.3 Games at once (concurrency)

Engines take two processes per game. With 2 to 2.85 processes per game (the overlap measured: 148
for 40 games), the memory a game slot takes is about:

| engine hash | memory per engine (*estimate*: 113 MB measured at 16 MB) | per game slot, with the overlap | slots in 19 GB (busy desktop) | slots in 25 GB (quiet PC) |
|---:|---:|---:|---:|---:|
| 16 MB | 113 MB | ~0.42 GB | **~45** | ~60 |
| 64 MB | ~160 MB | ~0.6 GB | ~32 | ~42 |
| 256 MB | ~350 MB | ~1.3 GB | ~15 | ~19 |
| 1 GB | ~1.1 GB | ~4 GB | ~4-5 | ~6 |

- **19 GB** = 31 GB minus ~11 GB of everything else (as during run 2) minus ~1 GB of banksia.
- **25 GB** = the same with only Windows running (~5 GB).

The CPU limits it first:
- **Up to 16 games** (one engine thinking per logical CPU, since each game has one side to move):
  time losses come from the engines themselves: 8.2 % in a qualification run, two thirds of them
  one engine, since dropped.
- **Up to 32**: all CPUs busy.
- **Run 2 at 40**: the CPU is at 85-100 % by the performance counters (Task Manager shows 25 %:
  it misses the short-lived engine processes), ~178 W, time losses 14 % and rising. Most of
  these are engines with no time margin under overload ([stress-1m-1s.md](stress-1m-1s.md) §6.2).

### 3.4 Disk

- The PGN is **2.4 KB a game** at 1 s. Longer games are bigger.
- 458 GB free on C: is about **190 million** such games.
- The resume file (§3.2) and the journal are small next to it.
- The Syzygy tables (151 GB, 3-6 men) are only read: about 56 MB/s mean in this run, `monitor.csv`.

### 3.5 Time

- At 1 s and concurrency 40 the PC plays **42,000-51,000 games an hour**: about 1 M a day, 3 M in
  three days, 10 M in ten days.
- Long tournaments end on time, not memory.

## 4. How to measure again

- Sample CPU, memory, processes and disk every 5 s into a CSV while the tournament runs
  ([stress-1m-1s.md](stress-1m-1s.md) lists what was recorded).
- Save time: sample every 50 ms whether `banksiaplaying.json.writing` exists. Run from PowerShell in
  the tournament folder:

  ```powershell
  $f='banksiaplaying.json.writing'; $on=$false; $d=@(); $end=(Get-Date).AddSeconds(100)
  while ((Get-Date) -lt $end) { $e=Test-Path $f
    if ($e -and -not $on) { $t0=Get-Date; $on=$true } elseif (-not $e -and $on) { $d+=((Get-Date)-$t0).TotalMilliseconds; $on=$false }
    Start-Sleep -Milliseconds 50 }
  $d
  ```
- Memory per record without engines: [memory-per-game.md](memory-per-game.md).
