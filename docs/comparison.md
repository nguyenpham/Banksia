# Banksia compared with other tournament managers

Banksia against the three console tournament managers most used for engine testing:
cutechess-cli, fastchess and c-chess-cli.

The feature tables were checked against each program's own `--help` and documentation, and the
formats were played end to end. The head-to-head measurements (§5-§7) were made on a Ryzen 9 9950X3D
under Windows 11, with the rivals' latest releases. An earlier campaign on an 8-core Ryzen 7 1700 is
quoted where its result differs.

---

## 1. At a glance

| | Banksia | cutechess-cli | fastchess | c-chess-cli |
|---|---|---|---|---|
| games | chess, chess960, **xiangqi, jieqi** | chess + ~30 variants | chess, chess960 | chess, chess960 |
| formats | round robin, gauntlet, knockout, **swiss** | rr, gauntlet, knockout, pyramid | rr, gauntlet | rr, gauntlet |
| protocols | UCI, UCCI, WinBoard | UCI, WinBoard | UCI | UCI |
| pentanomial SPRT | ✅ | ❌ | ✅ | ❌ |
| JSON configuration, CLI ⇄ JSON | ✅ | ❌ | ❌ | ❌ |
| resume an interrupted run | ✅ | ❌ | ✅ | ❌ |
| runtime dependencies | none | Qt 6 | none | none |
| handle count over a long run (§6.3) | flat | **grows ~4 per game** | flat (a pool) | flat |
| memory with 1,000,080 games scheduled (§6.3) | 179 MB | 16 MB | 22 MB | 33 MB |
| time losses, 1 h at 2+0.02, 12 at once (§6.3) | **0** of 8,653 | **1,582** of 7,443 | 43 of 7,640 | 61 of 7,666 |
| scales to 40 games at once (§6.6) | ✅ | ❌ forfeits most games | ❌ no faster than 16 | ✅ |
| 10,000-game run (§6.3, 8-core machine) | ✅ all games | ❌ stopped twice, exit 0 | ✅ | ✅ |
| starts under heavy CPU load (§6.5) | ✅ | ✅ | ✅ | ✅ on 16 cores; ❌ crashed on 8 |
| **1,000,000-game tournament** (§4) | ✅ 1,000,500 games, peak 829 MB | 1 h of a 1M schedule (§6.3) | 1 h of a 1M schedule | 1 h of a 1M schedule |

---

## 2. What was compared, and how

| program | version tested | source |
|---|---|---|
| **Banksia** | 4.0 | this repository, MinGW GCC 16.2, `-static` |
| cutechess-cli | 1.5.1 (Qt 6.8.3), the latest release | official Windows release |
| fastchess | 1.8.3 alpha (the earlier campaign: 1.8.2 alpha) | official Windows release |
| c-chess-cli | `de8a371` (2023, the last commit) | built from source with MinGW GCC 16.2 (`python make.py -c gcc -s`); no Windows binary is published |

**Machines.**

| measurement | machine |
|---|---|
| head-to-head, §5-§7 | Windows 11, Ryzen 9 9950X3D (16 cores / 32 threads), 32 GB, Samsung 9100 Pro NVMe |
| earlier campaign, quoted where it differs | Windows 10, Ryzen 7 1700 (8 cores / 16 threads), 16 GiB |
| million-game runs, §4 | the same Ryzen 9 9950X3D machine |
| second time-control sweep, §7.2 | macOS, Apple Silicon |

In the head-to-head the managers ran **one after another, never in parallel**, with the same ten
engines (same versions, `Hash=64`, `Threads=1`): Stockfish 19, Berserk 14, Caissa 2.0, Clover 9.1,
Obsidian 16, Alexandria 9.1, PlentyChess 8, Viridithas 20, Smallbrain 7 and akimbo 1.0. Each was
checked with a UCI handshake and a depth-10 search; eight take `SyzygyPath` (not akimbo and
Alexandria). They played the same EPD book (53 positions of 8 plies from a Polyglot book) in random
order, at the same time control, with `-maxmoves 200` wherever the manager has it and the time
margin set explicitly to 0 for every manager that has one. 12 games at once unless stated (24 engine
processes on 16 cores; the earlier campaign: 6 on 8). Background CPU was recorded for every run. How
far these controls go, and where they fall short, is in §8.2.

`banksia` plays chess and chess960, `banksia-xq` xiangqi and jieqi; only the chess binary is
compared, since none of the others plays xiangqi. `banksia-xq` was measured on its own (§6.7).

---

## 3. Features

### 3.1 Formats, games, protocols

| | Banksia | cutechess | fastchess | c-chess-cli |
|---|---|---|---|---|
| round robin | ✅ | ✅ | ✅ | ✅ |
| gauntlet | ✅ | ✅ | ✅ | ✅ |
| knockout | ✅ | ✅ | ❌ | ❌ |
| swiss | ✅ | ❌ | ❌ | ❌ |
| pyramid | ❌ | ✅ | ❌ | ❌ |
| chess, chess960 | ✅ | ✅ | ✅ | ✅ |
| **xiangqi** | ✅ (`banksia-xq`) | ❌ | ❌ | ❌ |
| other variants | jieqi | **~30** (3check, atomic, crazyhouse, horde, makruk, …) | ❌ | ❌ |
| UCI | ✅ | ✅ | ✅ | ✅ |
| UCCI | ✅ | ❌ | ❌ | ❌ |
| WinBoard/XBoard | ✅ | ✅ | ❌ | ❌ |

Banksia's format ticks come from runs, not from the help text: round robin, gauntlet (the gauntlet
engine in every game), Swiss over three rounds with no pairing repeated, knockout to completion, and
SPRT stopping on its own bound (101 games of a possible 400, LLR 3.063 against ±2.944). cutechess-cli
has by far the widest chess-variant coverage; Banksia is the only one that plays xiangqi.

### 3.2 Configuration

| | Banksia | cutechess | fastchess | c-chess-cli |
|---|---|---|---|---|
| command line | ✅ | ✅ | ✅ | ✅ |
| **JSON configuration** | ✅ | ❌ | ❌ | ❌ |
| config file for engines | `engines.json` | `engines.json` | `config.json` | ❌ |
| engine catalogue by probing a folder | ✅ (`-u -d DIR`) | ❌ | ❌ | ❌ |
| **round-trip CLI ⇄ JSON** | ✅ (`-save-json`, `-print-cli`) | ❌ | ❌ | ❌ |
| **resume an interrupted run** | ✅ (`-r`) | ❌ | ✅ | ❌ |
| dry run / explain settings | ✅ (`-dry-run`, `-explain`) | ❌ | ❌ | ❌ |
| cutechess option compatibility | ✅ (`--compat cutechess`) | — | partial | partial |

**A short run is short everywhere.** Banksia uses cutechess-cli's spelling, so an existing script
usually works after changing the program name, and `--compat cutechess` accepts cutechess-only
options with a warning rather than failing:

```bash
banksia -engine cmd=./sf name=SF -engine cmd=./bk name=BK \
        -each tc=10+0.1 -games 2 -rounds 50 -concurrency 4 -pgnout out.pgn
```

**The difference appears at depth.** In the others, what can be set is bounded by which flags exist.
In Banksia the command line is a layer over the same tournament object the JSON describes, so it can
reach anything the JSON can, and the result can be inspected before any engine starts:

```bash
banksia -t tour.json -set override-options.base.mode=false
banksia -set --list          # every settable path
```

| | shows |
|---|---|
| `-dry-run` | the resolved tournament, plays nothing |
| `-explain` | every setting **and which layer set it** — default, JSON, or command line |
| `-print-cli` | the command line equivalent of the resolved setup |
| `-save-json FILE` | the resolved tournament as JSON |
| `--strict` | turns warnings into failures, for CI |

None of the other three has an equivalent of `-explain`: a mistyped or shadowed option shows up only
when the games come out wrong. `-u -d DIR` starts each engine in a folder, asks what it is and writes
`engines.json` from the answers, so the catalogue reflects what engines report, not their file names.

The tournament JSON is the tournament itself, not a report: `-save-json` writes it, `-t` reads it
back and `-print-cli` turns it into a command line. Because match records are JSON with a defined
schema, the results of a long tournament can be processed by any program.

**A large engine catalogue costs nothing at start-up.** Catalogues of 2, 100, 400 and 2,000 entries
(copies of the test engines), the same 2-game match at 1+0.01, five times per size; fastchess and
c-chess-cli have no catalogue:

| entries | Banksia: wall (median of 5) / peak private | cutechess-cli: wall / peak private | catalogue file |
|--:|---|---|--:|
| 2 | 4.36 s / 5.3 MB | 7.18 s / 4.6 MB | 1 KB |
| 100 | 3.15 s / 5.6 MB | 4.95 s / 4.7 MB | 133 KB |
| 400 | 4.30 s / 8.1 MB | 5.82 s / 5.0 MB | 536 KB |
| 2,000 | 4.09 s / 27.6 MB | 4.66 s / 6.5 MB | 2.7 MB |

The wall times (two games and two engine starts) vary more between sizes than they grow. Banksia
parses the whole catalogue into objects, ~11 KB an entry; cutechess-cli ~1 KB.

### 3.3 Openings, adjudication, output

| | Banksia | cutechess | fastchess | c-chess-cli |
|---|---|---|---|---|
| EPD / PGN openings | ✅ / ✅ | ✅ / ✅ | ✅ / ✅ | ✅ / ❌ |
| Polyglot `.bin` | ✅ | ✅ | ❌ | ❌ |
| xiangqi book formats | ✅ | ❌ | ❌ | ❌ |
| random / sequential, reproducible seed | ✅ (`-srand`) | ✅ | ✅ | ✅ |
| move limit | ✅ `-maxmoves` | ✅ | ✅ | ❌ |
| score-based draw / resign | ✅ | ✅ | ✅ | ✅ |
| **Syzygy adjudication** | ✅ `-tb`, `-tbpieces` | ✅ | ✅ | ❌ |
| PGN output | ✅ | ✅ | ✅ | ✅ |
| EPD output | ❌ | ✅ | ✅ (`-epdout`) | ✅ (`sample`) |
| SPRT | ✅ | ✅ | ✅ | ✅ |
| **pentanomial (game-pair) SPRT** | ✅ | ❌ (trinomial) | ✅ | ❌ |
| Elo with confidence intervals | ✅ | ✅ | ✅ | ✅ |
| **cross table** | ✅ (4 detail levels) | ❌ | ❌ | ❌ |
| **per-engine nodes / NPS / depth / time** | ✅ | ❌ | ❌ | ❌ |
| engine logs | ✅ | ✅ | ✅ | ✅ |
| **engine profiling** (cpu, memory, threads) | ✅ `-profile` | ❌ | ❌ | ❌ |

Any manager can hand an engine `SyzygyPath` as an ordinary option; manager-side *adjudication* is
the differentiator, and c-chess-cli has none (nor a move limit), so its games end only by rule or
score adjudication. fastchess 1.8.3 also has an NDJSON `-events` stream; it still plays round robin
and gauntlet only, UCI only, and needs `-recover` for an unattended run.

### 3.4 Size and build

| | binary (Windows) | runtime dependencies | build needs |
|---|---|---|---|
| **Banksia** | 6.8 MB `banksia`, 6.4 MB `banksia-xq` (MinGW, `-static`; 4.4 / 3.9 MB stripped) | none (imports only `KERNEL32`, `msvcrt`, `SHELL32`) | CMake 3.16 + a C++20 compiler; one `CMakeLists.txt`, no submodules, no network |
| cutechess-cli | 0.95 MB | **Qt 6** (52 MB folder with its DLLs) | Qt 6 development packages |
| fastchess | 4.2 MB | none | make or CMake, C++17 |
| c-chess-cli | 0.13 MB (GCC 16.2, stripped) | none | make; hardcodes `-mpopcnt`, so arm64 needs an edit |

c-chess-cli is the smallest self-contained program of the group.

---

## 4. Scale: memory per game and million-game tournaments

The head-to-head tiers of §6 stop at 10,000 games. Engine testing runs far longer, so Banksia was
also measured at a million games: the memory a million scheduled games takes, and real tournaments of
that size.

### 4.1 Memory per game

What a game record costs while a tournament holds it. A round robin creates every game's record
before the first game, so this cost is paid at start-up, for the whole tournament.

| | per game record | 1M-game tournament, manager only | resume file at 1M games |
|---|---:|---:|---:|
| **Banksia** | **~130 B** | **151 MB** steady (EPD book); 321 MB for the first seconds with a 170 MB Polyglot book, which is released once every game has its opening | **37 MB**, 0.2-0.4 s a save |

Measured on 999,600 records (a 50-engine round robin, 816 games per pair), private bytes every 5 s.
A finished game keeps only what standings, pairings, SPRT and resume need; the moves, clocks and
scores are in the PGN. Openings are stored once per distinct line, player names once per player, and
the book is freed when it is no longer needed. Method and data: [memory-per-game.md](memory-per-game.md).

At ~130-250 B a record, memory alone would allow 80-150 million games on a 32 GB PC; the PGN on disk
(2.4 KB a game) runs out first ([limits-32gb.md](limits-32gb.md)).

Giving every game of a million its opening takes ~45 s, once, before the first game starts.

### 4.2 A million games at 1 second

A round robin of 30 top engines (CCRL 3583-3650), **1 second per side, sudden death**, Syzygy 3-6 men
for the engines and for adjudication, concurrency 40, rich PGN. Full report:
[stress-1m-1s.md](stress-1m-1s.md).

| | |
|---|---:|
| games | **1,000,500 of 1,000,500**, one process, never restarted or resumed |
| duration | 21 h 02 min, 47,550 games an hour |
| Banksia crashes, hangs, aborted games | **0** |
| engine crashes / illegal moves | 2 (Titan) / 459 (443 of them Raphael's `a1a1` under load) |
| Syzygy adjudications | 254,483 games (25.4 %) |
| Banksia private memory | 265 MB at start (all records made), mean 743 MB, **peak 829 MB**; no growth with games played |
| the engines' memory | up to 22.8 GB — about 95 % of what the tournament used |
| resume-file save near the end | 0.22-0.37 s for 52 MB |
| CPU | 84.8 % mean of 32 logical CPUs; Tctl peak 78.9 °C |

An earlier run with 14 engines played **168,550 games** at concurrency 30-44 with no crash, illegal
move or abort before it was stopped to replay with the larger field.

What these runs show about Banksia's own limits:

* **One engine process per game.** Banksia starts a fresh pair of engines for every game. At 1 s per
  side that start-up (process, net, tablebases, handshake) is a large share of each game: at
  concurrency 30 on 32 logical CPUs the CPU averaged only 59 %; raising concurrency to 40-44
  recovers most of it.
* **Time losses at 1 s are the engines'.** 14.4 % of games were lost on time, almost all by engines
  without a safety margin; seven engines (Stockfish, Obsidian, Clover, Gaia, Viridithas,
  Triumviratus, Berserk) lost under 0.02 %.

The other three have not played a million games; with a million scheduled, each played one hour
(§6.3).

---

## 5. Head-to-head: what the measurement columns mean

Only the **manager** process is sampled (every 2 s on Windows): engine cost is identical across
managers by construction, and including it would bury what is being measured. The engine CPU column
is a control only where engines live much longer than 2 s: at 2+0.02 an engine that plays one game
is mostly never sampled, so it is left out there.

| column | what it is |
|---|---|
| **wall** | seconds from launching the manager to its exit |
| **games** | `[Event ` tags in the PGN the manager wrote — what was produced, not what was asked for |
| **timeouts**, **crashes** | games whose `[Termination]` says time forfeit, or engine death |
| **manager CPU** | user + system time of the manager process; % of one core, or seconds |
| **engine CPU** | the same over every engine process — a **control**: if it differs much between managers, the tournaments were not equivalent |
| **RSS** | physical RAM, including shared DLL pages |
| **private** | memory committed to the process alone |
| **handles** | Windows kernel handles held at one instant (files, pipes, processes, threads) |
| **sysAvg** | system-wide CPU over the run, so a busy machine is not mistaken for a slow manager |

* **CPU in seconds is the figure to trust**: a percentage depends on the window and flatters a run
  that took longer. In the 180-game tier cutechess-cli spent 100 s of CPU refereeing what Banksia
  refereed with 17 s.
* **RSS and private are both reported** because Windows trims the working set under pressure: a leak
  can hide behind a flat RSS line, not behind private bytes.
* **A handle leak is a handle count that climbs with the games.** A healthy manager launches
  thousands of engine processes and holds a constant count, because it closes each engine's handles
  when the game ends. A large *constant* count is not a leak: Banksia holds ~1,100-1,200 handles
  with 12 games at once (101 with 4), flat from the first game to the last.
* **Disk writes** are the process's write counter, which on Windows also counts every `WriteFile` to
  a pipe: for a manager that writes only the PGN and its log, most of it is the UCI text sent to the
  engines.

---

## 6. Head-to-head: memory, CPU and stability

### 6.1 A 90-game tournament

10 engines, tc 10+0.1, 12 games at once, Syzygy for the engines and for adjudication:

| manager | wall | peak RSS | private | manager CPU | handles (peak) | timeouts | crashes |
|---|---|---|---|---|---|---|---|
| **Banksia** | 237 s | 35.1 MB | 40.6 MB | **9.1 s** | 1,019 | 0 | 0 |
| c-chess-cli | 257 s | **6.8 MB** | **3.0 MB** | **8.4 s** | **188** | 0 | 0 |
| cutechess-cli | 241 s | 36.6 MB | 33.2 MB | **55.7 s** | 830 | 0 | 0 |
| fastchess | 279 s | 20.4 MB | 23.2 MB | 10.1 s | 738 | 0 | 0 |

Engine CPU landed between 964 % and 1,069 % of one core for all four: they played the same
tournament. c-chess-cli's games are the longest (150 plies against 117-128: it has no move limit and
no tablebase adjudication), which is most of its longer wall time.

### 6.2 A 180-game tournament

The same engines, two rounds; with games per hour, plies and engine starts:

| manager | wall | private | manager CPU | games / hour | plies / game | plies / s | engine starts / game | timeouts | crashes |
|---|---|---|---|---|---|---|---|---|---|
| **Banksia** | 465 s | 53.8 MB | **16.7 s** | 1,392 | 120 | 46.5 | 1.96 | 0 | 0 |
| c-chess-cli | 510 s | **3.3 MB** | **14.9 s** | 1,272 | 147 | 51.8 | 1.63 | 0 | 0 |
| cutechess-cli | 450 s | 41.4 MB | **100.4 s** | 1,442 | 116 | 46.5 | 2.00 | 0 | 0 |
| fastchess | 506 s | 31.8 MB | 21.6 s | 1,282 | 127 | 45.2 | **0.56** | 0 | 0 |

* **No timeouts** (on the 8-core machine, 6 games at once: 37-54 for everyone; that was the machine).
* **Games per hour mostly follows game length**: per ply the four are within ~6 % of each other
  (45-52 plies a second for the whole tournament).
* **fastchess keeps its engines between games** (101 engine processes for 180 games), which saves the
  start-up (NNUE load) of every game; the others start engines for almost every game.
* Every manager writes the PGN (550-690 KB) and its log; fastchess also rewrites its resume file
  `config.json` (24 KB) after every game.

### 6.3 Long runs: a million games scheduled, one hour each

10 engines, a round robin of 11,112 rounds = **1,000,080 games scheduled**, tc 2+0.02, 12 at once,
engines with `SyzygyPath`, no manager adjudication by tablebases, `-recover` for cutechess-cli and
fastchess, stopped after 3,600 s (a full million at this field is ~5 days per manager):

| manager | games in 1 h | plies / game | timeouts | private MB, start → end | handles at 25 / 50 / 75 / 100 % | manager CPU, % of a core |
|---|---|---|---|---|---|---|
| **Banksia** | **8,653** | 129 | **0** | 176 → 179 | 1,135 / 1,112 / 1,102 / 1,172 | 50 % ¹ |
| c-chess-cli | 7,666 | 138 | 61 | 33.3 → 33.1 | 188 / 188 / 188 / 188 | 11 % |
| cutechess-cli | 7,443 | 132 | **1,582** | 14.2 → 15.8 | **7,760 / 15,168 / 22,676 / 30,168** | **107 %** |
| fastchess | 7,640 | 138 | 43 | 15.4 → 21.7 | 743 / 749 / 755 / 761 | 17 % |

¹ From a 10-minute run with the same settings, the first 2 minutes left out.

* **cutechess-cli 1.5.1 leaks about one handle per engine process**: 4.05 per game, linear from the
  first quarter to the last (the earlier campaign: ~4 per game at every length measured, 90 to 3,000
  games, no plateau). Over a 100,000-game campaign that is ~400,000 handles.
* **cutechess-cli loses 21 % of its games on time** at 2+0.02 with 12 games at once (181 of 426 at
  1+0.01), and its manager uses more than a core: most likely it is saturated and late reading
  `bestmove`, and the delay is charged to the engines (not proven). At 10+0.1 (§6.1, §6.2) it had
  none.
* **Memory**: with a million games scheduled Banksia holds 179 MB (every record made up front, ~130 B
  each, §4.1) against 16-33 MB for the rivals, which create a game when it starts; that is what lets
  Banksia save, resume and show a cross table of the whole schedule. **No manager's memory grows**
  while playing. The handle counts of the other three are flat.
* **Banksia played the most games** (+13 % on fastchess and c-chess-cli, +16 % on cutechess-cli): its
  games are a little shorter (129 plies against 132-138: `-maxmoves 200` and score adjudication) and
  it lost none on time. fastchess started only 99 engine processes for 7,640 games and still played
  fewer, so engine start-up is not what limits throughput at 2+0.02 with 12 games on 16 cores.
* **The resume file at a million games.** `banksiaplaying.json` is ~42 MB at this size. A save waits
  20 times the last save's duration and at least the file's size at 0.5 MB/s, so the file is
  rewritten about every 84 s: ~2.5 GB of writes an hour, against 0.2-0.7 GB for the rivals (which
  write the PGN and logs only, pipes included). Finished games between two saves are in the PGN
  journal, so a crash loses nothing: killed between two saves 200 s into a million-game run, then
  resumed, Banksia restored 180 games from the journal and the PGN held 648 games, none twice.
* **Manager CPU.** Most of Banksia's 50 % is the games themselves, not the million records: with the
  same two engines it is 47 % at 9,000 scheduled and 51 % at a million. The tick thread used ~5 % of
  the time; the rest is the threads that read the engines' output.

The earlier campaign also ran **10,080 games per manager** (tc 2+0.02, 4 at once, 8-core machine):
Banksia, fastchess and c-chess-cli played all of them; **cutechess-cli stopped at 2,861 and 3,212
games**, both times on `Could not initialize player berserk: no response to ping`, and exited 0
(§6.4).

### 6.4 What happens when an engine misbehaves

From the earlier campaign; nothing in the later runs contradicts it.

| | engine stalls mid-game | engine fails to start (seen only with cutechess-cli) |
|---|---|---|
| **Banksia** | the engine loses the game, the tournament continues | not seen in any run |
| c-chess-cli | plays on | not seen |
| fastchess | **the whole tournament stops** unless `-recover` is given | not seen |
| cutechess-cli | plays on | **the whole tournament stops**, even with `-recover`, and **exits 0** |

* **fastchess** stopped after 423 of 1,744 planned games (`Game 408 stalled / disconnected and no
  recover option set`), and lost the last 13 of a 180-game tier the same way. With `-recover` it
  played all 1,742 games. This is a default, not a defect — but at 3 a.m. in an unattended campaign
  it costs every game that would have followed. 1.8.3 still needs `-recover`.
* **cutechess-cli** never finished the 10,000-game run: it stopped at 2,861 games, then at 3,212 with
  `-recover`, both times on `Could not initialize player berserk: no response to ping`, and **reported
  success both times** after playing under a third of the games. A results script that checks exit
  codes records that as a clean run, which makes this the most dangerous behaviour found. Whether the
  handle leak causes the failed start is not established (the counts at the two failures differ).

### 6.5 Crashes

A 12-game tournament (4 engines, 2+0.02, 6 at once) repeated per manager: **30 runs each on an idle
machine, all clean; 25 runs each with 32 CPU burners (one per logical CPU), all clean**, every exit
code 0, every run 12 games.

| | Banksia | cutechess-cli | fastchess | c-chess-cli |
|---|---|---|---|---|
| idle, clean runs | 30 / 30 | 30 / 30 | 30 / 30 | 30 / 30 |
| 32 burners, clean runs | 25 / 25 | 25 / 25 | 25 / 25 | **25 / 25** |
| mean wall s (idle / load) | 12.0 / 12.6 | 10.8 / 12.0 | 13.3 / 15.0 | 14.6 / 15.0 |

**c-chess-cli's crash did not reproduce on this machine, but its cause is still in the code.** On the
8-core machine with 16 CPU burners, c-chess-cli crashed 25 times out of 25 (access violation after
~4.3 s, no games played) while Banksia completed all 25. The cause is in `src/main.c` (line 203 of
`de8a371`): the deadline handler writes to `worker->log` without checking it, and the log exists
only with `-log`. A CPU-starved engine misses the 4,000 ms `uci` handshake, the handler runs, and the
NULL write crashes. On 16 fast cores no engine missed the deadline even with 32 burners, so the
handler never ran. Adding `-log` hides it. A busy CI machine is exactly where engine testing runs.

### 6.6 High concurrency

180 games, 10 engines, tc 2+0.02, `-recover`, fastchess with `-force-concurrency` (it refuses more games
than logical CPUs without it). 32 logical CPUs: 40 at once is 80 engine processes. Wall / time
losses / plies per game / manager CPU in % of a core:

| manager | 16 at once | 32 at once | 40 at once |
|---|---|---|---|
| **Banksia** | 76 s / 9 ² / 134 / 19 | **42 s** / 3 ² / 133 / 43 | **35 s** / 18 ² / 126 / 47 |
| c-chess-cli | 70 s / 1 / 139 / 14 | 41 s / 1 / 138 / 31 | 36 s / 29 / 124 / 32 |
| cutechess-cli | 66 s / **86** / 110 / 136 | 32 s / **144** / 55 / 147 | 28 s / **153** / 44 / 142 |
| fastchess | 108 s / 1 / 136 / 14 | **83 s** / 6 / 141 / 23 | **82 s** / 27 / 125 / 19 |

² Measured with version 3's clock rule, which charged the exact time used, fractions of a
millisecond included. Banksia now charges whole milliseconds, rounded down, as cutechess-cli and
fastchess do (§7.2). Run five times more at 16 at once, Banksia lost **2 games of 900** on time
(the exact clock: 17 of 900; fastchess 3 of 720, c-chess-cli 1 of 720).

* **cutechess-cli breaks down**: it loses most games on time at 16 and above, its manager at 136-147 %
  of a core; its short wall times are games ended by forfeit (44-55 plies at 32-40 against 123-141).
* **fastchess does not get faster after ~16** (82-83 s at 32 and 40, against 35-42 s for the others;
  on the 8-core machine at 32 the same pattern: 147.9 s against 78-82 s). Its manager is not saturated
  (14-23 % of a core); the cause is not established.
* **Banksia and c-chess-cli scale to 40** (76 → 42 → 35 s); the forfeits at 40 rise together in both
  (80 engines on 32 CPUs: the engines').
* **Who lost on time under the exact clock.** 11 of Banksia's 12 forfeits at 16 and 32 were
  Caissa's, which plays its clock down to the last tens of milliseconds; under fastchess Caissa lost
  1, 1 and 14 at 16, 32 and 40. With the engine traffic logged, Banksia's charge matched the `time`
  of the engine's last `info` line within 0-2 ms on every move for the engines that print one at the
  end of the search (Stockfish, Clover, Obsidian, Alexandria, 2,100-2,800 moves each), so Banksia
  was not slow to read `bestmove` under load. What mattered was the rounding: at 2+0.02 a side makes
  ~60-100 moves, and the managers that drop the fraction of a millisecond leave an engine ~30-70 ms
  more by the end of a game, about Caissa's margin when it flags.

### 6.7 Xiangqi: a long `banksia-xq` run

None of the other managers plays xiangqi, so `banksia-xq` was measured alone, the same way as §6.3:
10 xiangqi engines (Pikafish in two builds, hsuper 1.1, Duffish 3 and 1.1, ccstockfish, Fairy-Stockfish,
ggchess 9.00, and a private engine in NNUE and HCE builds), `Threads=1`, `Hash=64`, 2+0.02, 12 at once,
**1,000,080 games scheduled**, a 10-ply EPD book in random order, the manager sampled every 5 s and
stopped after 2 hours. The schedule is pair by pair, so the 2 hours played only the first pairing:
the run measures the manager, not the field.

| | |
|---|---|
| games in 2 h | **9,043** (4,519 an hour), 205 plies on average |
| results | 882 / 340 / 7,821 (1-0 / 0-1 / draw) |
| terminations | repetition 3,212, fifty moves 2,107, score adjudication 1,337, insufficient material 1,050, mate 871, stalemate 238, perpetual chase 112, one check one idle 107, length 8, perpetual check 1 |
| lost on time, crashes, illegal moves | **0** |
| manager private memory | 183 MB at 10 min → 197 MB at 2 h (~1.7 KB a game: the finished records) |
| manager handles / threads | 880-1,030 / 46-51, flat |
| manager CPU | 2,686 s in 7,200 s = **37 % of a core** |

So xiangqi behaves like chess at a million scheduled (§6.3): no leak and no forfeit.

---

## 7. Tablebases and fast time controls

### 7.1 What tablebases do to a tournament

Syzygy 3-6 men (1,020 files, ~151 GiB, every file checked against the distributor's SHA-256
manifest). Six engines, 60 games each, `timemargin=0`, 12 at once; "on" means both halves — the
engines get `SyzygyPath` *and* the manager adjudicates. c-chess-cli has no tablebase adjudication and
is left out.

| tc 6+0.06 | wall | forfeits | manager CPU | avg plies | draws |
|---|---|---|---|---|---|
| **tablebases off** | | | | | |
| Banksia | 113 s | 0 | 7.8 s | 145 | 70% |
| cutechess-cli | 108 s | 0 | **44.9 s** | 151 | 63% |
| fastchess | 122 s | 0 | 11.8 s | 161 | 67% |
| **tablebases on** | | | | | |
| Banksia | 108 s | **0** | 6.1 s | **125** | 60% |
| cutechess-cli | 104 s | **2** | **33.8 s** | **127** | 65% |
| fastchess | 106 s | **0** | 7.6 s | **122** | 70% |

| tc 60+0.6 | wall | forfeits | manager CPU | avg plies | draws |
|---|---|---|---|---|---|
| **off**: Banksia / cutechess-cli / fastchess | 1,037 / 1,158 / 1,146 s | 0 / 0 / 0 | 15.1 / **88.8** / 21.6 s | 142 / 154 / 164 | 70 / 72 / 68% |
| **on**: Banksia / cutechess-cli / fastchess | 1,049 / 1,027 / 1,055 s | 0 / 0 / 0 | 13.9 / **67.5** / 17.7 s | 130 / 126 / 136 | 72 / 83 / 58% |

Games get 8-24 % shorter with tablebases: endings get resolved instead of shuffled out. **On this
machine probing costs no forfeits**, at 6+0.06 or 60+0.6. On the 8-core machine, with 16 GiB of RAM
and a slower disk, forfeits rose from ~0 to 13-22 of 60 **on every manager** at 6+0.06 with only 4
games at once: probe latency, 151 GiB of tables not fitting in RAM so that probes reached the disk on
the engine's clock. **A tablebase tournament needs fast storage and plenty of RAM, or a longer time
control.** (The million-game run of §4.2 read 1.5 TB from its NVMe over 21 hours for the same
reason.) Draw rates over 60 games are within noise of each other.

### 7.2 How fast a time control can each manager referee?

Real engines cannot answer this alone: their own clock management dominates. So the Windows sweep uses
a stub that answers every `go` in microseconds with a legal move (c-chess-cli's own random mover,
answering at depth 1 with score 0 so no score adjudication triggers) — **any** forfeit is then the
manager's own overhead — and then Stockfish 19 against itself. 40 games per control, one at a time,
`timemargin=0`, `-maxmoves 200`:

| time control | stub: forfeits, Banksia / cutechess-cli / fastchess / c-chess-cli | Stockfish 19: forfeits of 40, same order |
|---|---|---|
| 0.2+0.002 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| 0.1+0.001 | 0 / 0 / 0 / 0 | **0** / 0 / 0 / **20** |
| 0.05+0.0005 | 0 / 0 / 0 / 0 | 34 / 37 / **0** / 40 |
| 0.035+0.00035 | 0 / 0 / 0 / 0 | 40 ³ / 40 / 39 / 40 |
| 0.025+0.00025 | 0 / 0 / 0 / 0 | 40 ³ / 39 / 39 / 40 |
| 0.01+0.0001 | 0 / 0 / 0 / 0 | 40 ³ / 40 / 40 / 40 |

³ Measured with version 3's exact clock; at these controls every manager loses (almost) every game.

* **No manager has a fast-control floor of its own**: with the stub none forfeits a game, down to
  0.01+0.0001 (~0.17 ms a move over ~300 plies).
* **With Stockfish the difference is how the clock is charged, not overhead.** Logging the engine
  traffic at 0.1+0.001 (8 games each, Stockfish 19 against itself) and comparing what each manager
  took off the clock (from consecutive `go` lines) with the `time` of Stockfish's last `info` line:

  | manager | moves | charged, mean | Stockfish reported, mean | charged − reported: mean / median / max | first `go` |
  |---|--:|--:|--:|---|---|
  | Banksia, version 3's exact clock | 1,019 | 2.45 ms | 2.42 ms | **+0.04** / 0 / +2 ms | `wtime 100 btime 100` |
  | cutechess-cli | 907 | 2.12 ms | 2.71 ms | **−0.59** / −1 / +4 ms | `wtime 101 btime 101` |
  | fastchess | 763 | 1.87 ms | 2.60 ms | **−0.73** / −1 / **0** ms | `wtime 101 btime 101` |

  cutechess-cli and fastchess take off 0.6-0.7 ms a move less than the engine itself measured
  (fastchess never more), consistent with dropping the fraction of a millisecond. A Stockfish move
  costs ~2.5 ms there against a 1 ms increment, so the clock drains every move, and that quarter left
  on the clock is what keeps the games alive. The exact clock lost 16 of 40 here; Banksia now charges
  whole milliseconds, rounded down, and flags only *past* the time left, as the others do: 0 of 40.
  They also give the first move's increment at the start (101 ms where Banksia starts at 100 ms);
  1 ms, minor.
* **Increments below a millisecond.** `winc`/`binc` and `movetime` are rounded to the nearest
  millisecond: 0.0005 s is sent as `winc 1`. Version 3 truncated (`winc 0`: at 0.05+0.0005 the engine
  was told it had no increment).

On Windows a Banksia game also has a fixed cost of ~0.8 s however short the clock (stub: 0.80-0.85 s a
game; the others under 0.05 s): engine start, `ucinewgame`/`isready`, the state machine's 80 ms tick
between game phases ([tick-system.md](tick-system.md)). It matters only one game at a time; with 12
at once Banksia played the most games (§6.3).

A second sweep on **macOS with a real engine** (Stockfish 15.1 against itself, concurrency 1) shows
the practical floor for real play rather than raw overhead:

| time control | budget per move | timeouts | wall/game |
|---|---|---|---|
| 0.2+0.002 … **0.05+0.0005** | ≥ 0.91 ms | **0 / 40** each | ~0.86 s |
| 0.035+0.00035 | 0.64 ms | **24 / 40** | 0.86 s |
| 0.025+0.00025 and below | ≤ 0.46 ms | **20 / 20** | 0.80 s |

Charged time matches Stockfish's own measurement within 1 ms (832 moves). Wall time per game stays at
~0.86 s however short the clock, the same fixed per-game cost as on Windows, so **concurrency, not a
shorter clock, is the lever for throughput** — the same 50 games took 43.8 s at concurrency 1 and
10.9 s at concurrency 4. The floor with a real engine is per platform and per engine version; the
manager's own floor is below every step measured. A supported fast-control floor is in
[getting-started.md](getting-started.md), "Very fast time controls".

---

## 8. Conclusion

### 8.1 Which one to choose

**Banksia** — for xiangqi and jieqi, Swiss or knockout, resumable long runs, a cross table and
per-engine node/depth/time statistics, a JSON setup that round-trips with the command line, and one
small binary with no runtime dependencies. It has played a **1,000,500-game tournament in one process
with no crash, hang or aborted game, under 1 GB of memory**. Two advantages do not show in a feature
tick:

* **Ratings you can trust the error bars on.** A maximum-likelihood Rao-Kupper fit (Bradley-Terry
  with a draw parameter and a first-move advantage), both *fitted from the games* rather than
  assumed; confidence intervals from the observed Fisher information, matching the actual error
  within 3% on synthetic pools with known ratings ([rating.md](rating.md)). Its SPRT scores game
  *pairs*, so an opening's bias cancels inside the observation; fastchess matches it there,
  cutechess-cli's SPRT is trinomial.
* **Results are data**: the tournament and its match records are JSON with a defined schema.

It also lost no game on time in an hour at 2+0.02 with a million scheduled (§6.3), scales to 40
games at once (§6.6), and charges the engines whole milliseconds, rounded down, like cutechess-cli and
fastchess (§7.2).

Its weak points: one engine process per game and a fixed ~0.8 s per game, which cost throughput at
very fast controls one game at a time (§4.2, §7.2); and with a million games scheduled, ~180 MB of
memory where the rivals need 16-33 MB, ~45 s at the start to give every game its opening, and a
resume file of ~40 MB rewritten every minute or so (§6.3).

**cutechess-cli** — for its variant coverage, around thirty chess variants, far beyond anything else
here — but not for campaign-length or high-concurrency runs on Windows: its handle leak is unbounded
(still in 1.5.1), it did not survive a 10,000-game run in two attempts and reported success both
times, it uses the most CPU of the group, and at 2+0.02 it loses 21 % of its games on time with 12 at
once and most of them with 16 or more (§6.3, §6.6). For short and medium runs at moderate
concurrency none of this shows.

**fastchess** — a lean, dependency-free binary with pentanomial SPRT and low overhead, if round robin
and gauntlet are enough. Its handle count is a flat pool and it keeps engines alive between games.
Pass `-recover` for unattended runs; above ~16 games at once it gets no faster (§6.6).

**c-chess-cli** — when the smallest footprint matters; it is markedly the leanest, and it scales to 40
games at once. Pass `-log` on a loaded machine until the NULL-pointer crash is fixed (§6.5), and not if
you need a move limit or tablebase adjudication.

### 8.2 On bias: this comparison was written by Banksia's authors

A comparison written by the authors of one entrant is worth exactly as much as its method, so here
is the method and what went wrong with it. The rule: **a difference between managers counts only if
it survives every attempt to explain it away as a difference in how they were run.**

**Each rival was configured from its own documentation until it ran at its best.** Each of these at
first made a rival look broken:

* `arg=` (cutechess-cli) versus `args=` (fastchess): the wrong one gave a fastchess that played zero
  games, one log line away from being written up as "broken".
* fastchess's `-recover` and `-force-concurrency`: without them it stops on one unresponsive engine,
  or refuses concurrency above the CPU count. Both behaviours are reported, default and overridden.
* c-chess-cli has no move limit, working folder or tablebase adjudication: noted in the affected runs,
  not worked around silently, because its games are then not the same games.

**Conditions that needed work to be equal.**

* **Time margin.** Banksia's default grace before flagging is 0.8 s; cutechess-cli and fastchess
  default to 0. Every forfeit column comes from runs with the margin set explicitly and equally.
* **Background load is recorded, not trusted.** One tier ran while an orphaned engine had used
  72,218 s of CPU (system CPU 24% instead of 17.4%). It was kept and labelled, and re-run on a clean
  machine.

**One number always flatters someone**, so each table carries the counts that make its headline
falsifiable — games actually played, timeouts, crashes, plies, and growth *shape* rather than a peak.
Wall-clock alone would have produced a false ranking three times: adjudication shortens games,
forfeits shorten games, and a peak cannot tell a pool from a leak.

**The harness was audited too**, and was wrong more often than any manager: a progress logger read a
frozen count, an analysis script missed one of two directory layouts and printed `no results` for a
fully measured tier, and a ply counter read all of c-chess-cli's PGN as one game because it writes no
`[Event` tag. Each was caught by checking output against something independent; none changed a
conclusion.

**Banksia's own defects are reported as plainly as the rivals'.** This work found defects in Banksia
too — among them a Swiss tournament that ended after round one, and the clock and increment rounding
of §7.2. All are fixed, and the measurements above are from the fixed code wherever they depend on
it; the few cells that are not are marked.

**Where this comparison is still weak**, so a reader can discount accordingly:

* Banksia's authors wrote it. The mitigations: every claim carries its measurement, failed and
  contaminated runs are kept and labelled, and Banksia's own defects are listed above.
* The head-to-head is **Windows on one machine**; a Linux repeat was not done, and §7.2's macOS sweep
  covers Banksia only.
* Only Banksia has played a million games; the rivals were measured with a million scheduled for one
  hour each.
* The engine set is fixed; these are manager measurements, never engine-strength measurements.
