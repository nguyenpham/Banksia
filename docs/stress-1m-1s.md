# Banksia at its limits: a million games of 1-second sudden death

The test: `banksia` (the chess binary) at its limits with a round robin of top engines whose
strengths are not too far apart, **over a million games at 1 second per side, sudden death** (no
increment), with Syzygy tablebases, the PGN logged, and measurements of the peaks of CPU and memory,
of games lost by illegal moves, time-outs and crashes, and of the PC's temperatures.

Machine: AMD Ryzen 9 9950X3D (16 cores / 32 threads), 31 GB RAM, Windows 11, C: Samsung 9100 Pro
1 TB NVMe, D: Seagate ST4000DM004 4 TB (SMR hard disk). `banksia` built with MSYS2 GCC 16.2,
`-static`; its self-test passes.

## 1. Decisions taken before running

### 1.1 Syzygy: 3-6 men, not 7

The full 7-man set is **18.4 TB** (WDL alone 9.3 TB); this PC has a 4 TB D: with 3.66 TB free. So
the run uses **Syzygy 3-6 (1,020 files, 151 GB)**. At 1 second per game the engines reach few
positions with 7 men deep enough for 7-man probes to matter. All 1,020 files were checked against
Lichess's `sha256.all` first.

### 1.2 Everything time-critical on the SSD

D: (SMR) stalled badly while the 6-man download was being written: 1.3 s per read, ~1 MB/s. In that
state even starting an engine from D: hung: Stockfish 19 (`stockfish-windows-x86-64-universal.exe`,
100 MB with the net embedded) printed its banner and then did not answer `uci` for over 90 s, and
`banksia.exe -save-json` / `-dry-run` started from D: produced nothing for a minute, while robocopy
was reading 161 GB from the same disk. Not bugs in either program: the pages of the executable could
not be read. So the run uses a working folder on C:, deleted after the run:

| working folder | what |
|---|---|
| `engines\<slug>\` | the engines' folders, copied whole |
| `syzygy\` | Syzygy 3-6 in one folder (the 3-man `KPvK`/`KQvK`/`KRvK` in their current Lichess builds; all 1,020 files checked against `sha256.all`) |
| `books\UHO_4060_v4.epd` | the openings (241,670 positions) |
| `tools\banksia.exe` | a copy of the build |
| `qual\`, `qual2\`, `main\` | the runs |

### 1.3 Settings

| setting | value | why |
|---|---|---|
| time control | 1 s per side, whole game, no increment (`tc=1`, PGN `0/1+0`) | the request |
| flag margin | **0.1 s** (`timemargin=0.1`) | banksia's default 0.8 s would let a 1-second clock overrun by 80 % before flagging: most time losses would be hidden |
| engines | 1 thread, 16 MB hash, no ponder (`override options`) | fair and identical; 16 MB is plenty at ~20 ms a move |
| tablebases | `SyzygyPath` of every engine (via override) and banksia's adjudication, `tablebase max pieces 6` | the request |
| openings | UHO 4060 v4 EPD, random order, each opening twice with colours swapped | unbalanced openings cut the draw rate; pairs cancel the opening's bias |
| concurrency | **30 games** | 32 logical CPUs; with ponder off only the side to move thinks, so 30 games keep ~30 single-thread searches busy and leave 2 for banksia, the OS and the monitor |
| logs | PGN with rich info (score/depth/time/nodes per move), `logresult.txt`; engine I/O logs **off** | engine logs are 50+ KB a game: 50+ GB for the run |

Draw-by-length adjudication stays at banksia's default (500 plies).

## 2. Choosing the engines

Candidates: the 24 strongest UCI engines of a Windows engine catalogue (CCRL 3615-3650) that passed its smoke test, plus RubiChess, Gaia and Seer later.
Each was started from the SSD and timed through `uci` / `isready` (31-474 ms):

- **Hobbes 3.0**: exits at once, never answers: out.
- **No Syzygy support** (no `SyzygyPath` option): Alexandria, Dragon, Tarnished, Quanticade,
  Raphael, Horsie, Starzix, Lizard, Booot, Titan: out (the test is with tablebases).
- **Triumviratus**: a Stockfish derivative: out, to keep one engine per family.

### 2.1 Qualification 1: 16 engines, 480 games, no tablebases

40 s for 480 games at concurrency 30. It showed:

- **Stormphrax 8.0.0 and pawnocchio 2.0.1 refuse sudden death.** On `go wtime 1000 btime 1000 winc 0
  binc 0` they print `info string Sudden death (0 increment) time controls not enabled, see the
  EnableWeirdTCs option` and answer `bestmove 0000`. Both have an `EnableWeirdTCs` option; with it on
  they play.
- Astra lost 41 of 60 games on time (it keeps searching with 12 ms left), Coda 20.
- **`override options` wins over `option.Hash`.** `-each option.Hash=16` was replaced by 64, the
  `override options` default (`memory 64`, on by default). banksia prints a note per engine saying
  so; the run sets `override-options.base.memory=16` explicitly.

### 2.2 Qualification 2: 19 engines, 2,052 games, final settings

12 games per pair, Syzygy on, 3 min 37 s (9.5 games/s). Time losses per engine:

| engine | games | score | time losses |
|---|---:|---:|---:|
| Stockfish 19 | 216 | 81.9 % | 0 |
| Caissa 2.0 | 216 | 72.0 % | 0 |
| Clover 9.1 | 216 | 69.7 % | 0 |
| PlentyChess 8.0.0 | 216 | 69.0 % | **19 (8.8 %)** |
| Seer 2.8.0 | 216 | 67.8 % | 0 |
| Reckless 0.9.0 | 216 | 67.4 % | 0 |
| Obsidian 16.0 | 216 | 66.0 % | 0 |
| Stormphrax 8.0.0 (EnableWeirdTCs) | 216 | 66.0 % | 0 |
| PZChessBot 7.1 | 216 | 61.6 % | 3 (1.4 %) |
| Coda 0.9.5 | 216 | 61.3 % | **31 (14.4 %)** |
| Cinder 0.6.1 | 216 | 58.8 % | 3 (1.4 %) |
| pawnocchio 2.0.1 (EnableWeirdTCs) | 216 | 47.7 % | **18 (8.3 %)** |
| Halogen 16.0.0 | 216 | 44.7 % | 0 |
| Viridithas 20.0.0 | 216 | 27.8 % | 0 |
| Gaia 4.4.2 | 216 | 24.1 % | 0 |
| Integral v8 | 216 | 23.1 % | 0 |
| Astra 7.0 | 216 | 22.9 % | **158 (73 %)** |
| Berserk 4.7.0 | 216 | 18.3 % | 0 |
| RubiChess 20240817 | 216 | 0 % | **216 (100 %)** |

RubiChess never answers its first `go` within the second (log: `ucinewgame`, `position`, `go`, then
nothing until banksia's `stop`). Started by hand it prints `info string Failed to open network.` and never
searches. Its net (`nn-bc638d5ec9-20240730.nnue`) is in the release zip next to the `windows\` folder,
and the working copy had only taken the `windows\` folder. With the net copied in, it plays (§6.1).

### 2.3 The first field: 14 engines (run 1)

Those with no or almost no time losses: **Stockfish 19, Caissa 2.0, Clover 9.1, Seer 2.8.0,
Reckless 0.9.0, Obsidian 16.0, Stormphrax 8.0.0, PZChessBot 7.1, Cinder 0.6.1, Halogen 16.0.0,
Viridithas 20.0.0, Gaia 4.4.2, Integral v8, Berserk 4.7.0** (CCRL 3588-3650, a 62-point spread). At 1 s the spread is wider than on CCRL (Stockfish 82 %, Berserk 18 %
in qualification 2): fast-game time management matters as much as strength.

14 players = 91 pairs; 10,990 games per pair = 1,000,090 games.

## 3. Run 1 (14 engines, stopped)

A script writes `tour.json` + `engines.json` through banksia's own `-save-json`, starts a monitor (one
CSV row every 5 s, §6.4), then runs `banksia -t tour.json -yes -v off`; a report script reads the PGN
(streamed) and the CSV and prints the results, the abnormal endings per engine, the Syzygy
adjudications and the peaks.

Run 1 ran at concurrency 30, then 44. After **168,550 games** with **no crash, no illegal move and no
abort** it was stopped, to replay with 30 engines at concurrency 40 (§6). Time losses up to then: 253
in 143,170 games (0.18 %). What it showed:

1. **A new pair of engine processes for every game: about 40 % of the CPU sits idle.** At concurrency 30
   (30 single-thread searches, 32 logical CPUs) the CPU averaged only **59 %**, at 10.4 games/s.
   Measured over 10 s: 56 engine processes were started, and `banksia` itself used 1.5 cores. Each
   game slot lasted ~2.9 s (30 / 10.4), of which the engines search at most 2 s and in practice
   ~1.5 s; the rest is process start, net and Syzygy initialisation, the UCI handshake and banksia's
   bookkeeping, when nothing searches. Total CPU swings between ~35 % and 100 % every few seconds.
   Keeping engines alive between games (`ucinewgame` instead of a restart) would recover most of it
   for very fast games; one engine process per game is by design.

   Raising concurrency mid-run (stop banksia, edit `concurrency` in `tour.json`, `-resume yes`; the
   resume file is written to a temporary file and renamed, so killing banksia is safe; the
   unfinished games are replayed):

   | concurrency | games/s | CPU mean | time losses |
   |---:|---:|---:|---|
   | 30 | 10.4 | 59 % | 253 / 143,170 (0.18 %) |
   | 44 | 12 | 74 % | 0.19-0.21 % (Caissa-Clover: 6 / 3,230) |
   | 52 | 14 | (bursts at 100 %) | **2.7 %** (Caissa-Clover: 179 / 6,745) |

   At 52 the bursts oversubscribe the CPU and engines flag on time because they are starved, not
   because of their time management: the run went back to 44. 44 is the limit for this machine at
   1 s: average CPU stays below 95 % because of the restarts, not because of the concurrency setting.
2. The engine-thread warning (`concurrent engines (60) may use from 60 threads, more than the
   number of computer cores (32)`) counts both engines of every game; with ponder off only one of
   them thinks at a time.

### 3.1 Temperatures

CPU temperature needs LibreHardwareMonitor (a kernel driver, admin rights), configured to serve its
readings on `127.0.0.1:8085`. With it, the monitor records Tctl, CCD1/2 and package power (Tctl
~66-71 °C, ~160-175 W at concurrency 44-52) and, in run 2, the SSD's temperature and lifetime
read/write counters. The ACPI thermal zone Windows exposes reads a constant 16.9 °C: not a real
sensor.

## 6. Run 2: 30 engines, concurrency 40, 1,000,500 games

From scratch, non-stop, over a million games, with 30 engines and concurrency 40; monitoring
temperatures, CPU, memory peaks and the SSD (Syzygy is read from it), and counting the Syzygy
adjudications.

### 6.1 Choosing 30 engines

The 31 candidates of §2 were tested again on the SSD:

- **Hobbes 3.0 works**: it answers `uci` and plays. Its failure in §2 happened while D: was stalled.
- **RubiChess works** once its net is in its folder (§2.2).
- **Alexandria 9.1.0 is out**: with no increment and 1 s it answers `go wtime 1000 btime 1000 winc 0
  binc 0` at depth 0 in 0 ms (`info score cp 0 depth 0 ... time 0`). With `winc 10`, or 10 s, it
  searches normally. At 1-second sudden death it plays without searching (7.5 % in qualification 3).
- **Astra 7.0 is out**: 80 % of its games lost on time even at concurrency 16 (qualification 4).
- **Triumviratus 8.0** (a Stockfish derivative, left out in §2 to keep one engine per family) and
  **Arasan 26.1** (CCRL 3583, the next engine of the catalogue; `OwnBook=false`, `Use
  tablebases=true`) come in.

The field (CCRL 3583-3650): Stockfish, Reckless, PlentyChess,
pawnocchio, Integral, Cinder, Coda, Obsidian, Triumviratus, Stormphrax, Hobbes, Viridithas, Caissa,
Arasan, Berserk, Dragon, Tarnished, Halogen, Quanticade, Clover, PZChessBot, Raphael, Horsie, Starzix,
Lizard, RubiChess, Booot, Titan, Gaia, Seer. Ten have no `SyzygyPath` option (Dragon, Tarnished,
Quanticade, Raphael, Horsie, Starzix, Lizard, Booot, Titan, Hobbes): they play without tablebases;
banksia's Syzygy adjudication applies to their games like any other.

Security: the engine copies (Arasan included) were scanned: 41 files, 0 Defender detections, 0
packed.

### 6.2 Qualifications 3-5 (30 engines, 6 games per pair, 2,610 games each)

| | concurrency | field | CPU mean | time losses |
|---|---:|---|---:|---:|
| 3 | 40 | with Alexandria and Astra | 88 % | 560 (21.5 %) |
| 4 | 16 | Triumviratus for Alexandria | 47 % | 214 (8.2 %), 140 of them Astra |
| 5 | 40 | **the final field** | 90 % | **495 (19.0 %)** |

**Concurrency 40 overloads the CPU** (32 logical CPUs; peaks at 100 %). Engines that keep a safety
margin (Stockfish, Obsidian, Caissa, Clover, Starzix, Stormphrax, Viridithas, Gaia, Dragon, Berserk,
Triumviratus) lose none on time either way. Engines that do not, lose many more at 40 than at 16:
Halogen 0 → 15.5 %, Hobbes 0 → 24 %, pawnocchio 0 → 30 %, PZChessBot 1 → 22 %, Quanticade 9 → 64 %,
Coda 16 → 24 %. At 40, time losses measure the engines' time management under overload as much as their
play. The run keeps concurrency 40, and §7 reports time losses per engine and per pair. Raphael answered `a1a1` 1-3 times per qualification at 40 and never at 16: an illegal move
that shows only under load.

Syzygy in qualification 5: 550 games (21 %) adjudicated by the tablebases, all at 6 men (banksia
adjudicates as soon as a position is in the tables).

### 6.3 Settings

As §1.3, except: **concurrency 40**; **2,300 games per pair**, 30 players = 435 pairs = **1,000,500
games**. The run script holds a Windows keep-awake request (`SetThreadExecutionState`,
ES_SYSTEM_REQUIRED) while banksia runs, since the power plan slept after 15 minutes without input;
the plan itself was then set to never sleep or hibernate. At ~14 games/s that is about 20 hours.

### 6.4 Monitoring

The monitor, one row every 5 s: CPU total / busiest logical CPU / clock, memory available and
committed, banksia's working set, private bytes, threads, handles, engine processes and their memory,
GPU temperature and power, CPU Tctl / CCD1 / CCD2 and package power (LibreHardwareMonitor), C: free,
PGN size, and for the **SSD** (C:, Samsung 9100 Pro, where the Syzygy tables are): read and write MB/s,
busy %, read latency and banksia's own write MB/s (performance counters, sampled in the same
`Get-Counter` call), the SSD temperature and its lifetime Data Read / Data Written (LHM; the run's
total is the last row minus the first). The monitor itself reads nothing from the disk.

## 7. Results of run 2

Run 2 ran for **21 h 02 min**, non-stop. It played **all 1,000,500 games** in one banksia process,
never restarted or resumed.

That is **47,550 games an hour, 13.2 a second**. The rate varied from 42,000 to 51,000 an hour,
depending on which engines were paired.

### 7.1 Banksia

| | |
|---|---:|
| games | **1,000,500 of 1,000,500** |
| banksia crashes, hangs, aborted games | **0** |
| engine crashes | **2** (Titan) |
| illegal moves | **459** |
| time losses | **144,138 (14.4 %)** |
| banksia private memory | mean 743 MB, **peak 829 MB** |
| banksia working set | peak 635 MB |
| banksia threads / handles | peak 298 / 8,462 |

Memory did not grow with the games played: 664 MB in the first hour, 769-818 MB in later hours.

A resume-file save took **0.22-0.37 s** near the end (52 MB): about one save every 16 s. After a
save banksia waits 20 times that save's duration before the next; the PGN journal holds every game
finished in between, so a crash loses none of them.

The game-count limits this implies for this PC are in [limits-32gb.md](limits-32gb.md).

Results:
- 478,191 wins for White, 148,886 draws and 373,423 wins for Black.
- Games were 85.3 plies on average (median 84, longest 500).

How the games ended:

| termination | games |
|---|---:|
| mate | 505,763 |
| **adjudication by egtb (Syzygy)** | **254,483** |
| timeout | 144,138 |
| repetition | 92,378 |
| stalemate | 2,847 |
| illegal move | 459 |
| fifty moves | 428 |
| adjudication by lengths | 2 |
| crash | 2 |

### 7.2 Syzygy adjudications

**254,483 games (25.4 %)** were ended by banksia's Syzygy adjudication:
- 116,660 wins for White, 84,592 wins for Black and 53,231 draws (20.9 % of the adjudications).
- **All of them at 6 men.** Banksia adjudicates as soon as a position is in the tables, and a game
  reaches 6 men before 5.

The adjudication covers every game, including those of the 10 engines with no `SyzygyPath` option
(marked * below).

Per pair:
- **Most**: Obsidian-Titan 1,290 of 2,300 games, Stockfish-Triumviratus 1,281, Obsidian-Seer
  1,275, PlentyChess-RubiChess 1,268.
- **Fewest**: Berserk-Raphael 9, Berserk-Starzix 35, Dragon-Raphael 36, Arasan-Berserk 38. These
  pairs mostly end in mate or on time before 6 men.

What reading the tables cost the SSD, from LHM's lifetime counters (last row minus first):
- **1,543 GB read** during the run: 20.4 MB/s on average, peak 420 MB/s. That is the 151 GB of
  tables about ten times over: the engines probing (20 of the 30 have `SyzygyPath`) and banksia's
  adjudication.
- **182 GB written.** The PGN is 2.5 GB of it. Most of the rest is presumably the resume file:
  ~40 MB on average, rewritten every ~16 s (*estimate*).
- The SSD was busy 7.3 % of the time on average, with a read latency of 0.29 ms mean, 24 ms peak.
- SSD temperature: mean 54.1 °C, **peak 57 °C**.

### 7.3 Per engine

Score, abnormal endings and the Syzygy-adjudicated games from each engine's side. 66,700 games each.

| engine | score | time losses | illegal | crash | Syzygy adj.: won / drawn / lost | total |
|---|---:|---:|---:|---:|---:|---:|
| Stockfish | 84.9 % | 11 (0.0 %) | 0 | 0 | 12,925 / 5,354 / 2,119 | 20,398 |
| Triumviratus | 78.2 % | 7 (0.0 %) | 0 | 0 | 9,848 / 4,997 / 4,561 | 19,406 |
| Raphael * | 74.4 % | 949 (1.4 %) | 443 | 0 | 6,723 / 5,796 / 6,515 | 19,034 |
| Clover | 72.0 % | 2 (0.0 %) | 0 | 0 | 10,991 / 4,996 / 6,439 | 22,426 |
| Caissa | 69.9 % | 94 (0.1 %) | 0 | 0 | 10,360 / 4,366 / 4,094 | 18,820 |
| Obsidian | 69.7 % | 0 (0.0 %) | 0 | 0 | 14,553 / 5,110 / 4,816 | 24,479 |
| PlentyChess | 65.5 % | 7,358 (11.0 %) | 0 | 0 | 11,298 / 4,271 / 3,765 | 19,334 |
| Starzix * | 65.0 % | 30 (0.0 %) | 0 | 0 | 6,979 / 4,115 / 7,798 | 18,892 |
| Cinder | 62.6 % | 1,649 (2.5 %) | 0 | 0 | 8,020 / 2,891 / 7,475 | 18,386 |
| Reckless | 61.7 % | 73 (0.1 %) | 0 | 0 | 8,824 / 4,291 / 6,685 | 19,800 |
| Stormphrax | 60.6 % | 42 (0.1 %) | 0 | 0 | 10,280 / 4,382 / 7,188 | 21,850 |
| Arasan | 60.4 % | 9,120 (13.7 %) | 0 | 0 | 7,702 / 4,903 / 4,442 | 17,047 |
| Seer | 56.8 % | 447 (0.7 %) | 0 | 0 | 8,656 / 4,832 / 8,481 | 21,969 |
| PZChessBot | 56.1 % | 5,372 (8.1 %) | 0 | 0 | 7,964 / 4,466 / 5,273 | 17,703 |
| Horsie * | 55.2 % | 11,035 (16.5 %) | 0 | 0 | 7,086 / 3,334 / 4,473 | 14,893 |
| Titan * | 54.6 % | 2,731 (4.1 %) | 0 | 2 | 7,754 / 5,460 / 10,749 | 23,963 |
| Lizard * | 47.1 % | 9,538 (14.3 %) | 0 | 0 | 3,006 / 1,444 / 4,530 | 8,980 |
| RubiChess | 47.1 % | 1,503 (2.3 %) | 0 | 0 | 6,132 / 3,715 / 14,478 | 24,325 |
| Hobbes * | 42.6 % | 8,543 (12.8 %) | 3 | 0 | 6,403 / 3,610 / 8,329 | 18,342 |
| pawnocchio | 40.5 % | 12,628 (18.9 %) | 0 | 0 | 4,812 / 4,365 / 7,135 | 16,312 |
| Booot * | 40.3 % | 27,027 (40.5 %) | 0 | 0 | 3,216 / 2,073 / 2,182 | 7,471 |
| Coda | 38.6 % | 12,488 (18.7 %) | 0 | 0 | 5,011 / 4,355 / 10,194 | 19,560 |
| Viridithas | 32.9 % | 1 (0.0 %) | 0 | 0 | 3,664 / 2,502 / 13,114 | 19,280 |
| Gaia | 31.3 % | 0 (0.0 %) | 0 | 0 | 4,868 / 1,696 / 4,954 | 11,518 |
| Halogen | 29.3 % | 4,382 (6.6 %) | 13 | 0 | 4,114 / 2,124 / 9,054 | 15,292 |
| Tarnished * | 29.3 % | 1,370 (2.1 %) | 0 | 0 | 2,158 / 1,981 / 7,214 | 11,353 |
| Integral | 28.5 % | 304 (0.5 %) | 0 | 0 | 3,554 / 1,825 / 7,914 | 13,293 |
| Quanticade * | 17.0 % | 26,067 (39.1 %) | 0 | 0 | 2,056 / 1,761 / 4,047 | 7,864 |
| Berserk | 15.5 % | 7 (0.0 %) | 0 | 0 | 1,534 / 981 / 7,124 | 9,639 |
| Dragon * | 12.5 % | 1,360 (2.0 %) | 0 | 0 | 761 / 466 / 6,110 | 7,337 |

\* no `SyzygyPath` option: the engine plays without tablebases.

Banksia's own table (`run.log`, Elo ±3-4) puts the same engines from Stockfish +333 to Dragon −418.
At 1 s and overloaded, that is a ranking of time management as much as of strength (§6.2).

### 7.4 Time losses

**144,138 (14.4 %).** That is more than the 4.4 % of the first 9,249 games, and less than the 19 %
of qualification 5.

Games are played pair by pair, so the rate follows which engines are on. Per 50,000 games it ran
from **0.4 % to 27.5 %**: 5.8, 7.8, 12.3, 19.1, 25.4, 8.8, 9.5, 17.0, 16.7, 12.9, 9.9, 17.3, 7.9,
11.3, 14.1, 8.6, 14.9, 27.5, 19.9, 21.6, and 0.4 for the last 500.

The monitor shows no trend behind it: no slowdown, heat or memory growth.

- Seven engines lost under 0.02 % on time: Obsidian 0, Gaia 0, Viridithas 1, Clover 2, Triumviratus 7,
  Berserk 7, Stockfish 11. They keep a safety margin, as in §6.2.
- Booot (40.5 %) and Quanticade (39.1 %) lost the most.
- Only **38 of the 435 pairs** had no time loss.
- Worst pairs: Booot-Lizard 1,949 of 2,300, Lizard-Quanticade 1,868, Booot-Triumviratus 1,783,
  Coda-Lizard 1,754.

### 7.5 Illegal moves and crashes

**459 illegal moves**, all from three engines:
- **Raphael, 443**: its `a1a1` under load, as in qualification. The worst pairs were against
  Triumviratus (92) and Stockfish (90): Raphael's opponent sets how short Raphael's time gets.
- **Halogen, 13**: its output arrived garbled. Ten times the move was just `h`, and once each
  `d6info`, `bestmove` and `g1h1`: two lines run together or a line cut short. No other engine's
  output was split like this. Not investigated further.
- **Hobbes, 3**: `a4a3`, `a5b6`, `e4e5`, ordinary illegal moves.

No engine answered `bestmove 0000` (banksia rules a null move in a live game an illegal move). A
`bestmove` that arrives when none is expected is logged (`Unexpected bestmove ignored`) and dropped.

**2 engine crashes, both Titan** (as White against Lizard), boards 971,334 and 972,686. Lizard was given the win. No other engine crashed.

### 7.6 The PC

| | mean | peak |
|---|---:|---:|
| CPU total (performance counter) | 84.8 % | 100 % |
| busiest logical CPU | 97.9 % | 100 % |
| CPU clock (% of base 4.3 GHz) | 119 % | 131 % |
| CPU Tctl | 67.1 °C | **78.9 °C** |
| CCD1 / CCD2 | 62.1 / 61.7 °C | **81.6 / 81.0 °C** |
| CPU package power | 169.9 W | **200.3 W** |
| GPU (idle) | 33.8 °C | 37.5 °C |
| engine processes | 77 | 148 |
| engines' memory | 8.5 GB | **22.8 GB** |
| commit charge | 24.5 GB | **41.9 GB** (the page file grew) |
| available RAM | 14.8 GB | **4.4 GB lowest** |
| SSD temperature | 54.1 °C | 57 °C |

Task Manager showed the CPU at a steady 25 % while every other source said 85-100 %. The other
sources: the performance counter, WMI's `LoadPercentage` at 99 %, LHM's CPU Total, 178 W of package
power, and Tctl at 66 °C. Task Manager probably misses the work of the engine processes that exit
between its samples: two start and end per game, several every second. The Task Manager window then
grew to 2.3 GB.

Twice the PC ran critically low on memory (other programs were running too). Banksia was not
affected either time.

### 7.7 Not banksia's

- Raphael's `a1a1` under load.
- Titan's two crashes.
- Halogen's split output lines.
