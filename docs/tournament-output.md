# Tournament output: everything Banksia writes, and how to use it

A tournament produces more than a standings table. This document lists every
output — the screen, the PGN, the engine logs, the resume file, the JSON files —
with what is in each one, when it is written, what it costs, what it is good for,
and how to set it up for the job at hand.

Every example below is **real output** of `banksia` and `banksia-xq` (macOS,
Apple Silicon), from test runs with Pikafish, Fairy-Stockfish 14 and ElephantEye
(xiangqi) and Stockfish, Arasan and Komodo (chess). Paths are shortened. Section
9 lists the output defects of version 3 that are fixed.

---

## 1. At a glance

| Output | Where | When written | Default: inline CLI | Default: `-u` tour.json | Typical size | Use it for |
|---|---|---|---|---|---|---|
| Screen, during the run | stdout | as games start | on (`-v on`) | on | a line per game | watching progress |
| Final report | stdout | once, when the tournament ends | always | always | 20–60 lines | the results: standings, Elo, cross table, engine behaviour |
| Result file | `logs.result.path` | when the tournament ends, and on `quit` | on, `logresult.txt` in the current directory | on, `logresult.txt` (absolute path) | the report | keeping the report without capturing the screen |
| `status` report | stdout | when you type `status` | — | — | same as the final report | results so far, mid-run |
| Errors, warnings | stderr (some stdout) | as they happen | always | always | small | noticing that something is wrong |
| Exit code | process | at exit | always | always | — | scripts and CI |
| PGN | `-pgnout` / `logs.pgn.path` | after **each** game | on, `games.pgn` in the current directory | on, `games.pgn` (absolute path) | 1–5 KB per game | the games themselves; re-rating; analysis; archive |
| Engine logs | `logs.engine.path` | batched, ~every 80 ms | **off** | **on**, `logengine.txt` | 5–250 KB per game | debugging engines and protocol problems |
| PGN journal | `banksiaplaying.json.journal` | between a game's end and the next resume save | with the resume file | with the resume file | one game | crash safety only (§5.5) |
| Resume file | `banksiaplaying.json` / `banksiaxqplaying.json` in the config folder | after each game | on | on (`base.resumable`) | ~40 bytes per scheduled game | resuming; machine-readable progress |
| `tour.json`, `engines.json` | cwd | `-u`, `-save-json` | on request | — | 5–15 KB | reproducing and editing a tournament |
| Resolved setup | stdout | `-dry-run`, `-explain`, `-print-cli`, `-set --list` | on request | — | — | checking a configuration before running it |

Two defaults are worth knowing before the first long run:

- **Engine logs are off** for a tournament defined on the command line, but
  **on** in a `tour.json` written by `-u`. A long run started from a generated
  file writes a log for every game unless you turn it off.
- **The PGN is always on.** Without `-pgnout` it is `games.pgn` in the current
  directory, appended to — a second tournament started in the same folder adds
  its games to the first one's file. Give each run its own `-pgnout`.

---

## 2. The screen

### 2.1 At start-up

```
Random seed: 3934218285 (generated; set openings.base.seed to reproduce this run)
BookXqPolyglot generateOpenings sz: 31, count: 6
Warning: concurrent engines (16) may use from 16 threads, more than the number of computer cores (8)
Note: option Hash for Pikafish overridden: 16 -> 64  (tournament 'override options'; -set override-options.base.mode=false to keep your value)
```

| Line | What it tells you | What to do with it |
|---|---|---|
| `Random seed: N` | the seed that chose the openings and pairings | **Record it.** Setting `openings.base.seed` (or `-srand N`) to it replays the same openings. It is printed only when the seed was generated. |
| `...generateOpenings sz: 31, count: 6` | the book produced openings for 6 games from 31 candidate lines | a `count` of 0, or far fewer than the games, means the book is empty or unreadable for this variant |
| `Warning: concurrent engines ...` | `concurrency × 2 × threads` reaches the core count | fair timing needs spare cores; reduce `-concurrency`. Printed when the count is **equal** to the cores as well. |
| `Warning: ... MB memory` | the hash tables together exceed ¾ of RAM | reduce hash or concurrency |
| `Note: option X for E overridden: a -> b` | the tournament's `override options` replaced an engine option | expected with the defaults (Hash 64 MB, Threads 1). If you meant your value, use the flag it names. |
| `Resuming the saved tournament "..."` | a resume file was found and accepted (§5.4) | read it: the **saved** settings are used, not your edited file |
| `Endgame database: N file(s) from PATH` | (xiangqi) tablebases loaded for adjudication | N = 0 means the path is wrong |

### 2.2 While playing

With `-v on` (the default) each game prints one line **when it starts** — not
when it ends:

```
1. Pikafish vs FSF14
2. FSF14 vs Pikafish
3. ElephantEye vs Pikafish
```

The number is the game's board number, the same as the PGN `[Board]` tag and
the engine-log file name. Results are not printed as games finish; ask with
`status` (§2.3).

Other lines that can appear mid-run:

- **An illegal move** prints one line to stderr naming the game, the move, the
  engine and the position — and, for xiangqi, whether the move would have been
  legal in the other rank numbering:

  ```
  Game 2: Illegal move h1g3 from FSF14
    That move is legal when ranks are numbered 1-10: the engine is being read with the wrong notation.
    Give it rankfrom1=true, or re-run -u so the notation is detected against the protocol it will actually play. (position rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1)
  ```

- `SPRT reached a conclusion; ending the tournament.` — the test has decided;
  no new games start, games in flight finish, then the final report prints.

### 2.3 Interactive commands

While a tournament runs, the console reads commands from stdin:

| Command | Effect |
|---|---|
| `status` | prints the full report (§2.4) for the games finished so far, plus the SPRT block for an SPRT run |
| `v on` / `v off` | shows / hides the per-game start lines |
| `help` | lists the commands |
| `quit` | stops the tournament **without a report**; the resume file keeps every finished game, so `-r` continues it |

Any other input prints `bogus: unknown command!` and the help. Commands can also
be piped in (`(sleep 60; echo status) | banksia ...` works). When stdin is closed
(`< /dev/null`, `nohup`, CI) there are no commands; the tournament still runs and
ends by itself.

`status` mid-run looks exactly like the final report, with `Played games`
showing progress:

```
Brief:
   Total games  : 12
   Played games : 1
```

### 2.4 The final report

Printed once, when the last game ends (or when an SPRT decides). Real output from
a three-engine xiangqi round robin:

```
Brief:
   Total games  : 6
   Played games : 6 (completed)
   Win/Draw/Loss: 3 (50.0%) / 0 (0.0%) / 3 (50.0%)
   Total timeout: 0
   Total crashes: 0
   Created      : 2026.09.15 18:08:04
   Timer        : movetime: 0.1
   Settings     : Threads: 1; Hash: 64; Ponder: no
   Event        : Computer event
   Site         : Somewhere on Earth
   Books        : xqbig

Result:
-------------------------------------------------------------------------
  #  name         games    wins   draws  losses   score    elo    +    -
  1. Pikafish         4       4       0       0       4    340  404  404
  2. ElephantEye      4       2       0       2       2      0  322  322
  3. FSF14            4       0       0       4       0   -340  404  404

Cross table:
-------------------------------------------------------------------------
  #  name            score   games         1         2         3
  1. Pikafish            4       4         x       2.0       2.0
  2. ElephantEye         2       4       0.0         x       2.0
  3. FSF14               0       4       0.0       0.0         x

Tech:
-------------------------------------------------------------------------

Tech (average nodes, depths, time/m per move, others per game), counted for computing moves only, ignored moves with zero nodes:
  #  name           nodes/m         NPS  depth/m   time/m    moves     time   #fails
  1. Pikafish          126K     1340705     38.4      0.1     22.7      2.1
  2. ElephantEye       341K     6425183      6.2      0.1     22.3      1.2
  3. FSF14               0K           0      0.0      0.0      0.0      0.0        4
     all ---           227K     3159805     22.4      0.1     16.9      1.2        4

Rule violations (games lost by breaking a rule; drawn verdicts such as
"one check one idle" belong to neither side and are not counted):
  #  name             lost  illegal move
  1. FSF14               4             4
     all ---             4             4
```

This table told the whole story of a broken engine setup before anyone opened a
file: FSF14 scored 0, searched **0 nodes**, has **4 `#fails`**, and lost all 4
games by **illegal move**. It was run inline, without `-u` notation detection,
and Fairy-Stockfish numbers ranks 1–10 over UCI
([xiangqi-notations.md](xiangqi-notations.md)).

#### Brief

| Line | Meaning |
|---|---|
| Total games | games scheduled (for SPRT, the upper bound: `-games 2 -rounds 200` shows 400) |
| Played games | games finished; `(completed)` when all are |
| Win/Draw/Loss | from **White's** point of view (xiangqi: Red's). A large White excess is first-move advantage, or an unbalanced book |
| Total timeout / crashes | games lost on time / by an engine crash. **Anything above 0 needs a look** — it is usually the setup, not the engine |
| Created | when the tournament started (a resumed run keeps the original) |
| Timer | the time control as parsed — check it says what you meant |
| Settings | the uniform engine settings imposed by `override options` |
| Books | opening books in use |

#### Result

| Column | Meaning |
|---|---|
| `#` | rank, sorted by score |
| games, wins, draws, losses | counted from this player's side |
| score | win = 1, draw = ½; shown as `.0`/`.5` when anyone has an odd number of draws |
| elo, `+`, `-` | maximum-likelihood rating fitted to **this tournament only**, with its confidence interval (default 95%). See [rating.md](rating.md). |

Read the interval before the rating: with `+404 -404`, 340 and 0 are not
distinguishable. **A difference smaller than the intervals is not a result.**

`-elo-offset player=NAME value=N` anchors the scale so NAME is rated N.

`base.wdlType` (JSON) shows the W/D/L columns as counts (`0`), percentages (`1`)
or both (`2`); `base.scoreType` does the same for the score column (`"point"`,
`"percent"`, or `"both"`; the old spelling `"performant"` is still read).

#### Cross table

Each cell is the row player's score against the column player. Selected with
`-crosstable` (JSON `base.crosstableScore`):

| Mode | Cell | Example (same pairing) | Use |
|---|---|---|---|
| `point` (default) | total points | `2.0` | a normal round robin |
| `wdl` | wins/draws/losses | `3/0/1` | seeing whether points came from wins or draws |
| `detail` | every game in order, `1` `=` `0` | `11=0` | spotting a trend — an engine that starts well and collapses (a leak, a hash that fills) |
| `detailplus` | as `detail`, with `-` for games not yet played | `100=` | the same, mid-run |

The cross table and the Tech table are built only for fewer than 1000 players.

#### Tech

Averages over **the engine's own computed moves** — book moves and moves
reported with zero nodes are excluded.

| Column | Meaning | What to look for |
|---|---|---|
| nodes/m | average nodes per move, thousands | `0K` means the engine reports no `info nodes` — or never really moved |
| NPS | nodes per second over the whole tournament | one engine far below its usual speed: oversubscribed CPU, wrong build (x86 under Rosetta), debug binary |
| depth/m | average reported depth | only comparable between versions of the same engine |
| time/m | seconds per move, to the millisecond | an engine using more than the time control allows |
| moves | the engine's computed moves per game | very short games: early crashes or illegal moves |
| time | seconds used per game | |
| #fails | games lost by **illegal move, crash or timeout** | shown only when non-zero somewhere; **every one deserves an explanation** |

`profile` adds cpu/think/mem/threads columns; it is implemented on Windows only
(`-profile` prints `Sorry: profile has been implemented for Windows only.`
elsewhere).

#### Rule violations (banksia-xq only)

Decisive games lost by breaking a rule, one column per rule: `perpetual chase`,
`perpetual check`, `illegal move`. Drawn rule verdicts ("one check one idle",
both sides chasing) belong to neither player and are not counted.

A few perpetual-chase losses are normal xiangqi. **Many** in one engine means it
does not implement the Asian rules and should not be in a rules-judged
tournament unmodified; illegal moves mean a notation or protocol problem.

#### SPRT block

For an `-sprt` run the report ends with:

```
SPRT: elo0=0.00 elo1=150.00 alpha=0.05 beta=0.05
  8 pairs, score 0.5938, elo 65.92, nElo 187.20
  pentanomial [LL LD DD/WL WD WW] = [0 0 6 1 1]
  LLR -0.427  (-2.944, 2.944)  -- continuing
```

When the test has decided, the block shows the test **as it stood when it
stopped**, and then what the games already in flight added:

```
SPRT: elo0=0.00 elo1=150.00 alpha=0.05 beta=0.05
  7 pairs, score 0.7143, elo 159.18, nElo 851.04
  pentanomial [LL LD DD/WL WD WW] = [0 0 1 6 0]
  LLR 20.946  (-2.944, 2.944)  -- H1 accepted: the change is an improvement
  The test stopped at that point. 3 more pairs were already being played and finished afterwards;
  counting them too gives 10 pairs, LLR 11.360. They do not change the decision: SPRT is valid where it stops.
```

| Field | Meaning |
|---|---|
| pairs | complete game pairs (same opening, colours swapped) — SPRT counts pairs, not games |
| score, elo, nElo | the first player's score and its Elo / normalised Elo estimate |
| pentanomial | pair outcomes: both lost, loss+draw, two draws or win+loss, win+draw, both won |
| LLR (lower, upper) | log-likelihood ratio and the two bounds; below the lower bound accepts H0, above the upper accepts H1 |

See [rating.md](rating.md) for the statistics. The decision is the first part;
the extra games are reported for completeness and cannot overturn it.

### 2.5 stderr and the exit code

| Exit | When |
|---|---|
| `0` | the tournament finished; or `quit`; or a utility (`-dry-run`, `-save-json`, ...) succeeded |
| `1` | bad options or configuration; could not start; **the tournament finished without a single move played** (every game ended before a move — a bad engine command, an unreadable book) |

On stderr: `Error: ...` lines for configuration problems, `Game N: Illegal move
...` lines, `Error: cannot write to '...'` when an output file cannot be written,
and the no-moves error:

```
Error: the tournament finished without playing a single move. Every game ended before any move was made -- check the engine commands, the opening book, and the engine logs.
```

A non-zero exit is not the only failure signal. A run where every game was lost
on time or by illegal move exits 0 — check `Total timeout`, `Total crashes` and
`#fails` in scripts too (§8.5).

### 2.6 Saving the screen to a file

The final report is also written to `logs.result.path` — `logresult.txt` by
default — rewritten whole when the tournament ends and when you `quit`, identical
line for line to what is printed (`-set logs.result.mode=false` turns it off). For
everything else on the screen, capture it:

```bash
banksia-xq -t tour.json -v off 2>&1 | tee run.log          # watch and keep
banksia-xq -t tour.json -v off > run.log 2>&1 < /dev/null  # unattended
```

- Use `-v off` for anything long: the per-game lines add nothing a file needs.
- Keep stdin redirected (`< /dev/null`) for unattended runs, and pass `-r`
  (or `-yes`, `-resume yes`) or `-no`, so a leftover resume file has an answer.
  Without one, a run with no input now stops at once with exit code 1 and says
  which flag to add (§5.4).
- `quit` prints no report, but writes the standings so far to the result file
  when at least one game has finished. Type `status` first to see them.
- The report is fixed-width text for a monospace font; paste it into Markdown
  inside a code block.

---

## 3. The PGN

### 3.1 What a game looks like

```
[Event "Computer event"]
[Site "Somewhere on Earth"]
[Date "2026.09.15"]
[Time "18:14:59"]
[Round "1"]
[Board "1"]
[White "Arasan"]
[Black "SF15"]
[Result "1-0"]
[Termination "mate"]
[TimeControl "depth: 3"]
[PlyCount "119"]
[FEN "rnbqkb1r/pp2pp1p/2p2np1/3p4/3PP3/2N4P/PPP2PP1/R1BQKBNR w KQkq - 0 1"]
[SetUp "1"]

1.e5 {+1.5/3 62 993}  Nfd7 {+0.9/3 0 205}  2.h4 {+1.7/3 2 505}  h5 {+1.3/3 0 194}
3.e6 {+2.2/3 3 482}  fxe6 {+0.2/3 0 126}  4.Bd3 {+2.8/3 2 527}  Rg8 {+1.5/3 0 74}
```

| Tag | Content |
|---|---|
| Event, Site | `base.event`, `base.site` (`-event`, `-site`) |
| Date, Time | when the game **finished** |
| Round | the round number — see §8 for how it is numbered per format |
| Board | the game's number in the tournament; matches the screen line and the engine-log file |
| White, Black, WhiteElo, BlackElo | player names; Elo only when an engine has `elo` set |
| Result, Termination | `1-0` `0-1` `1/2-1/2`; the reason (§3.2) |
| ECO, Opening | the recognised opening, when there is one (xiangqi: [xiangqi-eco.md](xiangqi-eco.md)) |
| TimeControl | as parsed, e.g. `movetime: 0.1`, `depth: 3`, `40/300+0` |
| PlyCount | half-moves in the game |
| FEN, SetUp | present when the game did not start from the initial position (EPD books, chess960) |
| Variant | `xiangqi`, `jieqi`, `chess960` — absent for standard chess |

**Move comments** are `{score/depth milliseconds nodes}`, from the moving
engine's point of view, score in pawns: `{+1.5/3 62 993}` = +1.5, depth 3,
62 ms, 993 nodes. A WDL triple follows when the engine reports one. **Book moves
have no comment**, so the first commented move is where the engines took over.
A game lost on time ends with `{White forfeits on time}`.

Games are appended **in the order they finish**, not by board number.

### 3.2 Termination values

`mate`, `stalemate`, `repetition`, `resign`, `fifty moves`,
`insufficient material`, `illegal move`, `timeout`, `crash`, `abort`,
`adjudication by lengths`, `adjudication by egtb`,
`adjudication by engines' scores`, and for xiangqi `perpetual chase`,
`both perpetual chases`, and rule verdicts written as free text (e.g.
`perpetual check`). Counting them is the fastest health check of a run:

```bash
grep -h '^\[Termination' games.pgn | sort | uniq -c | sort -rn
```

Illegal moves, timeouts and crashes should be zero or explained. A high share of
`adjudication by lengths` means the length limit is too short or the engines
shuffle in drawn positions.

### 3.3 One file or one file per game

| Setting | Result |
|---|---|
| `logs.pgn.one-file=true` (default) | every game appended to one file |
| `one-file=false` | one file per game: `games-1).pgn`, `games-2).pgn`, ... |
| `one-file=false` + `game-title-surfix=true` | `games, 1) Arasan (0-1) SF15.pgn`, `games, 2) SF15 (draw) Arasan.pgn` |

One file is the right choice almost always: every rating and analysis tool reads
it. The per-game names contain spaces and parentheses — quote them in the shell.
Characters a file name cannot hold (`/ \ : * ? " < > |`) are replaced by `_`, and
a draw is written `draw` (§9). If a file cannot be written, Banksia prints
`Error: cannot write to '...'` once for that path.

### 3.4 Paths

A relative PGN path is relative to the **current working directory** of the
process, not to the tournament file. The default is `games.pgn`; `-u` writes it
as an absolute path in the folder the tournament file is written to. Only when the path
is set to an empty string does Banksia fall back to `tourgames.pgn` next to the
tournament file. Use absolute paths for anything
long-running.

A resumed tournament keeps appending to the same file.

### 3.5 What to use it for

- **Re-rating** with Ordo or BayesElo — a
  second opinion, and the only way to combine several runs into one rating.
- **Opening statistics**: `[ECO]`/`[Opening]`, or the first commented move, give
  performance per opening — useful to find book lines that are lost by force.
- **Finding the games behind a number**: filter by `[Termination]` and replay the
  illegal-move or timeout games.
- **Building opening books** — e.g. `mrbkmake` for `.mrbk`
  ([xiangqi-book-and-engines.md](xiangqi-book-and-engines.md)).
- **Speed and depth analysis** from the move comments: time use by move number,
  depth at a given time control.
- **Archive**: the PGN plus `tour.json` and `engines.json` is a complete record of
  a run.

---

## 4. Engine logs

### 4.1 Format

Every line to and from every engine, prefixed with the time and the engine name;
`<` is sent **to** the engine, `>` is received **from** it, and lines from Banksia
itself carry the application name:

```
18:08:04 banksia-xq>
1. Pikafish vs FSF14

18:08:05 Pikafish< uci
18:08:05 Pikafish> id name Pikafish dev-20251103-910f52de
18:08:05 Pikafish> uciok
18:08:05 Pikafish< setoption name EvalFile value /Users/nguyenpham/bsg/xq/engines/pikafish.nnue
18:08:05 Pikafish< setoption name Hash value 64
18:08:05 Pikafish< isready
...
18:08:05 FSF14> bestmove h1g3 ponder h10g8
18:08:05 banksia-xq> Illegal move h1g3 from FSF14
18:08:05 FSF14< quit
```

That last excerpt is the answer to the report in §2.4: FSF14 replied `h1g3` and
`h10g8`, a rank 10 that does not exist in 0–9 numbering. The log shows the
exact `setoption` lines sent, so it also settles "did my option reach the
engine?".

### 4.2 Settings

| Setting | Default | Effect |
|---|---|---|
| `logs.engine.mode` | CLI: `false`; `-u`: `true` | on/off |
| `logs.engine.path` | `logengine.txt` | base name; relative to the cwd |
| `logs.engine.one-file` | `false` | `false`: a file per game. `true`: all games in one file, every line prefixed with the board number: `2.18:26:52.418 SF15> bestmove e2e4` |
| `logs.engine.game-title-surfix` | `true` | per-game names carry the players: `logengine, 3) ElephantEye vs Pikafish.txt` |
| `logs.engine.show-time` | `true` | the `HH:MM:SS.mmm` prefix, local time to the millisecond, enough to see how long a move took |
| `logs.engine.separate-by-sides` | `false` | one log per side of the board: `logengine, 1) SF15 vs Arasan, white.txt` holds only White's engine and Banksia's own lines; with `one-file=true`, `logengine, white.txt` and `logengine, black.txt` |

Log lines are collected in memory and written in batches about every 80 ms, so a
log can trail the game by a moment and the last lines of a crash are usually
there.

### 4.3 Cost

Measured at 0.1 s/move on xiangqi: 6–9 KB for a short game between UCI engines,
**230–240 KB** for a game involving ElephantEye, which prints an `info` line per
root move. A 1 000-game run can be hundreds of megabytes, and writing it costs
CPU on the same machine that is timing the engines. Turn them off for long runs;
turn them on to diagnose.

### 4.4 What to use them for

| Question | Look for |
|---|---|
| Why an illegal move? | `grep -n 'Illegal move' logengine*` then the `position ... moves` line before it — compare notation (ranks 0–9 vs 1–10, `h`/`e` vs `n`/`b`) |
| Why a timeout? | the time between `go` and `bestmove`; a `go` the engine does not understand (e.g. `movetime` to a UCCI engine) |
| Why a crash? | the line `Error: <engine> exited unexpectedly, killed by signal 10` (the signal number is the OS's — on macOS 10 is SIGBUS, 11 SIGSEGV, 6 SIGABRT — or `exit code N`), and before it the last line from the engine. A SIGBUS on macOS from a deep search is a thread-stack overflow: see below |
| Did my option arrive? | `grep setoption` |
| Which build was actually used? | `id name` |
| Does the engine hang on `stop`? | `stop` sent and no `bestmove` after it |

**Engine that dies: the log says how.** When an engine process ends although nobody asked it to
stop, Banksia writes `Error: <name> exited unexpectedly, killed by signal N` (or `exit code N`) to the engine
log, rather than leaving only a pipe that went quiet. With the macOS crash reports
(`~/Library/Logs/DiagnosticReports/<engine>-*.ips`) the cause of the 43 crashes of
[all-engines-strength.md](all-engines-strength.md) §4 was found at once: `EXC_BAD_ACCESS / SIGBUS`,
*Thread stack size exceeded due to excessive recursion*. macOS gives a secondary thread 512 KB of stack
(Linux 8 MB), and engines that search in a `std::thread` overflow it in deep recursions. Not a Banksia
fault: the engine needs a larger thread stack.

With `one-file=true`, one game's lines can be extracted by their prefix:
`grep '^12\.' logengine.txt`.

---

## 5. The resume file

### 5.1 Where and when

`banksiaplaying.json` (`banksiaxqplaying.json` for banksia-xq), in the config
folder: `-configpath`, else the folder of the tournament file, else the current
directory. It is rewritten after every finished game (a short delay batches
games finishing together), atomically — a temporary file renamed into place — so
it is never half-written.

The temporary file is `banksiaplaying.json.writing`, and it replaces the old file
in one step (`MoveFileEx(REPLACE_EXISTING)` on Windows, never a delete first,
retried for ~2 s). After a save Banksia waits 20 times that save's duration
before the next; the journal of §5.5 holds the games in between. At a million
scheduled games the file is a few tens of MB and one save takes well under a
second ([memory-per-game.md](memory-per-game.md)).

### 5.2 Contents

Each game is **one string** in `records`, naming its players by index into
`record players`, and `record format` says what the fields are. The object form
further below, one object per game in `recordList`, is still read.

```json
{
  "base" : { "elapsed" : 26, "saved at" : "2026.09.30 00:46:14", ... },
  ...
  "record format" : "gameIdx|black|white|result|reason|round|pairId|timerIds|gameLen|startFen|startMoves|gameMoves|reason comment",
  "record players" : [ "BER", "SF", "IGEL", "KOI" ],
  "records" : [
    "0|0|1|1-0|mate|1|1||0||||",
    "71|2|3|*|*|1|6||0|rnbqk2r/ppp2ppp/3b1n2/3pp3/8/3P1NP1/PPP1PPBP/RNBQK2R w KQkq -|||"
  ]
}
```

The two player fields are `playernames[0]` then `[1]`, **Black first**, as in `players` below.

Same fields as the object form, in that order (both lines are from a real run
with an EPD book): game 0 is finished and its opening already released (see
[memory-per-game.md](memory-per-game.md)); game 71 is not played
yet and keeps its opening, here a FEN. A book of moves fills the `startMoves`
field instead (`...|0||e2e4 e7e5 g1f3 b8c6 f1b5 ||`). `timerIds` is empty with a
single time control, as in the object form.

A file also carries `record openings`, each distinct opening once as
`"fen|moves"`, and a game's line names its entry as `@k` in the `startMoves`
field (`...|0||@2||`) — a 1M-game file is 37 MB instead of 111 MB. Lines with
the opening written out, as above, load too. The `pairId` field is written
`pairId:pairOrder`. The white/black columns are the
record's `players[0]`/`players[1]` — the same **Black-first** order as the table
below. A `|` or `%` inside a field is written `%7C` / `%25`. A game is ~40 bytes
here against ~335 in the object form. The object form:

```json
{
  "base" : { "elapsed" : 26, "saved at" : "2026.09.15 18:09:56", "startTime" : 1789459770,
             "type" : "roundrobin", "games per pair" : 4, "variant" : "xiangqi", ... },
  "time control" : { ... },
  "players" : [ ... ],
  "recordList" : [
    { "gameIdx": 0, "pairId": 1, "round": 1,
      "players": ["Fairy-Stockfish 14 LB", "ElephantEye"],
      "result": "1-0", "reason": "perpetual chase",
      "startMoves": "c3c4 g6g5 h2g2 h7e7 b0c2 h9g7 c0e2 b9a7 ", "gameLen": 0 },
    { "gameIdx": 2, ..., "result": "*", "reason": "*" }
  ]
}
```

| Field | Meaning |
|---|---|
| `base.saved at` | human-readable time of the last save — the quickest "is it still running?" check |
| `base.elapsed` | seconds of play so far, carried across resumes |
| `recordList[]` | **one record per scheduled game**, played or not |
| `gameIdx` | zero-based; `[Board]` in the PGN is `gameIdx + 1` |
| `players` | **`[Black, White]`** — Black first. The game above is ElephantEye (White) vs Fairy-Stockfish (Black), and `1-0` is a White win. |
| `result`, `reason` | `*` for a game not yet played |
| `startMoves` / `startFen` | the opening assigned to the game, fixed when the schedule is made — so a resumed run plays the same openings |
| `pairId`, `round` | pairing and round (Swiss and knockout count rounds from 0 here; the PGN tag from 1) |
| `gameLen` | always 0 in the console: finished games' moves are released once written to the PGN |

Size grows with the **scheduled** games: an SPRT run of up to 400 games had a
119 KB file after 17.

### 5.3 Monitoring a run with it

This works while the tournament runs, from another terminal or machine, with no
interaction with the process; it reads both forms:

```bash
python3 - <<'EOF'
import json, collections
d = json.load(open('banksiaxqplaying.json'))
if 'records' in d:          # compact form: "idx|white|black|result|reason|..."
    rl = [dict(zip(('gameIdx', 'w', 'b', 'result', 'reason'), s.split('|')[:5])) for s in d['records']]
else:
    rl = d['recordList']
done = [r for r in rl if r['result'] != '*']
print(f"{len(done)}/{len(rl)} games, saved at {d['base']['saved at']}")
print(collections.Counter(r['reason'] for r in done).most_common())
EOF
```

### 5.4 Resuming

| You run | With a resume file that has unplayed games |
|---|---|
| `-r` / `-recover` / `-yes` / `-resume yes` | resumes; prints `Resuming the saved tournament "...": 1 of 12 games already played.` |
| `-no` / `-resume no` | discards it and starts afresh |
| none of those, at a terminal | asks, and waits for `y` or `n`: |
| none of those, stdin closed | exits with code 1 without guessing — see below |

```
A saved, unfinished tournament was found: 3 of 8 games played (/runs/d3/banksiaplaying.json).
Resume it? [y/n]  (-r or -yes resumes without asking; -no starts afresh)
```

With no input to answer from, it stops rather than guess — resuming replays
settings you may have changed, discarding throws away finished games:

```
Error: a saved tournament needs an answer, but there is no input to read it from.
  Run again with -r to resume it, or -no to discard it and start afresh.
```

A resumed run uses **the settings saved in the resume file**, not the tournament
file you may have edited since — Banksia says so. To change settings, delete the
resume file and start again.

A completed tournament removes the file. `quit` and a crash leave it with the finished games,
ready for `-r`.

### 5.5 After a crash

Killing Banksia with `SIGKILL` leaves no engine processes behind (they are reaped
by the OS mechanisms in [orphan-engines.md](orphan-engines.md)), and `-r` continues
the run with every finished game recorded **exactly once**, in both the standings
and the PGN.

A finished game reaches the PGN at once but the resume file a moment later, so a
crash in between would replay it and leave it in the PGN twice. A small journal,
`banksiaplaying.json.journal`, closes that gap: each game's result and
exact PGN text go into it just before the PGN is written, and it is cleared
whenever the resume file is saved. On resume, journalled games get their result
back and are appended to the PGN only if that exact text (with `\n` or `\r\n`
line ends) is not already there:

```
Recovered from the interruption: 1 finished game(s) restored to the tournament, 0 written to the PGN.
```

The journal exists only between a game's end and the next save; seeing it after a
crash is normal, and deleting it by hand just means those games are played again.
It is not written when resuming is off (`base.resumable: false`).

A quick check that a PGN has no game twice:

```bash
grep -h '^\[Board' games.pgn | sort | uniq -d     # prints nothing when clean
```

---

## 6. JSON configuration output

| Command | Writes | Notes |
|---|---|---|
| `-u -d ENGINES` | `tour.json` + `engines.json` (`xqtour.json` + `xqengines.json`) in `-configpath` when given, else the current directory | probes every executable; prints each detection with the notation it measured. Log and PGN paths are written as absolute paths into the same folder. Engine logs **on**. |
| `-save-json FILE` | FILE, plus `engines.json` beside it when engines were given inline | freezes a command-line tournament as files; exits |
| `-dry-run` | stdout: the resolved tournament JSON and the equivalent command line | exits; plays nothing |
| `-print-cli` | stdout: a command line that reproduces the tournament | engines as given (`-engine cmd=...`) or from the catalogue (`-engine conf=NAME`), named options, `-sprt`, and `-set` for everything else that differs from the defaults. The one thing with no command-line form, the `override options.options` list, is named on stderr. |
| `-explain [PREFIX]` | stdout: each setting, its value, and the layer that set it (`default`, `tournament file`, `command line`, `command line (-set)`) | the answer to "why is this value what it is?" |
| `-set --list` | stdout: every settable path | |

`-u` detection output is worth keeping — it records what each engine is:

```
  notation: ranks 0-9, pieces n/b (accepted c3c4)
OK, an engine detected: Fairy-Stockfish 14 LB, ucci
  notation: ranks 0-9 (replied to c3c4)
OK, an engine detected: ElephantEye, ucci
All engines / executable files are checked, finishing! Total engines: 3
```

`-explain logs` on an inline tournament:

```
  Setting                               Value                     From
  logs.engine.mode                      false                     default
  logs.pgn.path                         /runs/t1/games.pgn       command line
  logs.result.mode                      true                      default
```

### Three output settings

| Setting | Effect |
|---|---|
| `logs.result` (`logresult.txt`) | the final report written to a file (§2.6) |
| `logs.pgn.rich info` | the move comments of §3.1. Default `true`; `false` writes bare moves. **A `tour.json` generated by version 3 has `"rich info": false`** — set it to `true` to get the comments. |
| `logs.engine.separate by sides` | per-side engine logs (§4.2) |

---

## 7. Choosing outputs: recipes

### 7.1 A quick check that engines work

```bash
banksia-xq -engine cmd=./a name=A -engine cmd=./b name=B -each st=0.1 -games 2 \
           -set logs.engine.mode=true -set logs.engine.path=$PWD/logengine.txt -pgnout $PWD/games.pgn
```

Read the report: `#fails`, timeouts, crashes, `0K` nodes. Keep the engine logs
until the setup is proven, then delete them.

### 7.2 A long unattended tournament

```bash
banksia-xq -t tour.json -v off -yes < /dev/null > run.log 2>&1
```

- PGN on, one file, absolute path.
- **Engine logs off** (`logs.engine.mode false` in the file — a `-u` file has it
  on).
- Record the `Random seed` line (it is in `run.log`).
- Monitor with the resume file (§5.3), not the screen.
- `-yes` so a crash can be restarted with the same command.
- Afterwards: count terminations (§3.2), check `#fails`, archive
  `tour.json` + `engines.json` + `games.pgn` + `run.log`.

### 7.3 An SPRT test

```bash
banksia -engine cmd=./new name=new -engine cmd=./base name=base -each tc=10+0.1 \
        -games 2 -rounds 5000 -openings file=book.epd -sprt elo0=0 elo1=5 \
        -pgnout $PWD/sprt.pgn -v off > sprt.log 2>&1 < /dev/null
```

The verdict is the `LLR` line and whether it is outside its bounds; read the
pentanomial counts to see whether the result came from wins or from avoiding
losses. Type `status` to see the LLR mid-run in an interactive session.

### 7.4 Debugging one engine

Engine logs on, one file per game, `-concurrency 1` so timestamps are not
interleaved with other games' load, few games. Start from the `#fails` and Rule
violations tables, find the games in the PGN by `[Termination]`, open the log with
the same board number.

### 7.5 Scripts and CI

- Check the exit code (`1` = could not run, or nothing played), **and** parse
  `Total timeout`, `Total crashes` and the `#fails` column — a completed but
  broken run exits 0.
- `--strict` makes configuration warnings fatal.
- Validate a setup without running engines: `-dry-run --strict`.
- Turn a `tour.json` into a single command for a script: `banksia -t tour.json -print-cli`.

### 7.6 Reporting results to others

Quote the Result table **with its intervals** and the Brief (time control,
settings, book, game count). Give the seed so the openings can be replayed.
Publish the PGN so others can re-rate it. For small differences use SPRT, not a
round-robin table.

---

## 8. Output by tournament format

| Format | Report | PGN `[Round]` |
|---|---|---|
| round robin | full report | `1` for every game (the rounds of repeated pairings are not numbered) |
| gauntlet | full report; the cross table leaves the cells of pairs that never meet blank | one round per opponent: `1`, `2`, `3`, ... |
| Swiss | full report | `1`, `2`, ... |
| knockout | full report, plus a `Knockout: ... goes through` line for a pairing settled after its tie-break limit | `1`, `2`, ...; tie-break games keep their round |

The resume file keeps Swiss and knockout rounds counted from 0 (§5.2); only the
PGN tag is shifted.

An engine defined **inline** gets no notation detection, so a xiangqi engine with
1–10 rank numbering loses every game by illegal move (the FSF14 example of §2.4).
Build the catalogue with `-u`, or set `rankfrom1` explicitly
([xiangqi-notations.md](xiangqi-notations.md)).

---

## 9. Output defects of version 3, fixed

| Defect in version 3 | Effect | Now |
|---|---|---|
| Per-game PGN and engine-log names included the result, and `1/2-1/2` contains `/` | with `one file: false` and `game title surfix`, every drawn game was silently not written: the file path named a directory that does not exist | unsafe characters become `_`, a draw is `draw`, the extension is found in the file name only (a dot in a folder name no longer takes the suffix), and a failed write prints an error. Self-tested (`testLogPaths`). |
| On Windows, engines inherited every open file of the manager | an engine started while the resume file was being written held it for as long as it ran; later saves failed with a sharing violation (Windows error 32) for seconds at a time and left `banksiaplaying.json.tmp*` files behind; at concurrency ≥ 2, 2–12 failed saves per 36–72-game test | the child inherits only its three pipe ends (`PROC_THREAD_ATTRIBUTE_HANDLE_LIST`, `3rdparty/process/process_win.cpp`): 0 failures and 0 temp files in the same tests |
| `-u -d` read a folder only from `dirent::d_type` | a symbolic link to a folder was probed as an engine (`not an engine: …`), and on file systems that return `DT_UNKNOWN` (XFS without `ftype`, many NFS and FUSE mounts) every subfolder was listed as a file, so engines in subfolders were never found | `DT_LNK` and `DT_UNKNOWN` entries are `stat`ed and a linked folder is descended; each real folder (device, inode) is entered once, so a link back up the tree (`loop -> ..`) cannot recurse forever. Checked: two linked engine folders plus a `..` link → both engines found, the scan ends |
