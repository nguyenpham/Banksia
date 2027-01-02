# What's new in version 4

Version 3.0 was released in July 2019: a chess-only tournament manager written
in C++11, about 12,000 lines of its own code, driven by two JSON files.

Version 4.0 is a rebuild rather than an update. It is about 50,000 lines of its
own code. Most of what version 3 did, version 4 still does
— often under the same JSON keys — but very little of the code is shared.

## Next version (not released yet)

- **FEN move numbers.** The full-move number written into FENs and EPD
  (`fmvn`) was one too low after Black's move (`… w - - 0 1` after 1.e4 e5),
  and from a starting FEN of a later move it did not move on until the number
  of plies caught up. It is now the starting FEN's number plus one for every
  move of Black since.

- **Chess: taking back promotions.** When a promoted queen and the first one were
  both taken, going back over the game could write past the board's piece list,
  or leave a pawn out of it (a legal game: 1. b4 Nf6 2. b5 Ne4 3. b6 Nc3 4. bxa7
  d5 5. axb8=Q Nxd1 6. Qxc8 Qxc8). The list is now made anew from the board.
  Checked: 2,000 random games taken back, 735 wrong before, 0 after; `-self-test`
  of both programs; `tests/run-tests.sh` 7 passed, 1 skipped.

## Version 4.0.2

A bug-fix release.

- **Asian rules: the verdict no longer depends on how the board is turned.**
  When two pieces attack the same piece, the judge decided whether the
  attack was protected from the record of whichever attacker it found first,
  and that order followed the order of the pieces in the position. So the
  same perpetual chase could be a loss when played by one colour and a draw
  when the board was mirrored or the colours were swapped. Each attack now
  keeps the protection of its own attacker. Every perpetual chase is judged
  the same way in all four orientations of the board.

## Version 4.0.1

A bug-fix release.

- **Asian rules: a rook guarding from behind the attacker is a real protector.**
  When a rook or cannon attacks a piece and a rook of the other side stands
  behind the attacker on the same line, that rook recaptures along the line the
  attacker has just left. It was treated as a false protector, like a cannon
  that loses its screen, so a chase of a protected piece could be judged a
  perpetual chase. Only a cannon behind the attacker is a false protector now.
- **A resumed SPRT scored the wrong engine.** The players' list of a resumed
  tournament was rebuilt from the game records, which start with the Black
  player of the first game, so the SPRT could score the other engine and flip
  its verdict. The order of the `players` list is kept now.
- **A resumed SPRT paired games of different openings.** With `one2games`,
  after a resume following an odd number of finished games every later
  opening was played across two SPRT pairs. A game whose partner finished
  before the resume now plays its opening alone, and later openings pair as
  before.

## At a glance

| | version 3.0 | version 4.0 |
|---|---|---|
| games | chess | chess and chess960 (`banksia`); xiangqi and jieqi (`banksia-xq`) |
| protocols | UCI, WinBoard | UCI, WinBoard, and UCCI for xiangqi |
| configuration | two JSON files | JSON, or the whole tournament on the command line |
| formats | round robin, knockout, swiss | + gauntlet; seeding, byes, locked colours, time odds |
| opening books | EPD, PGN, Polyglot | + `.mrbk` for xiangqi and jieqi |
| adjudication | game length, Syzygy | + score-based draw and resign; xiangqi tablebases |
| statistics | per-player score, LOS, Elo from win fraction | maximum-likelihood ratings with confidence intervals; SPRT |
| engine processes | killed on a normal exit | killed by the OS if the manager dies in any way |
| language, build | C++11, CMake 3.7, VS and Xcode projects | C++20, CMake 3.16, one `CMakeLists.txt` |
| licence | stated three different ways | GPLv3+ |

## Xiangqi and jieqi

Two programs are now built from the same sources:

| binary | plays |
|---|---|
| `banksia` | chess and chess960 |
| `banksia-xq` | xiangqi and jieqi |

Two binaries rather than one because the board geometry is fixed at compile
time; see [architecture.md](architecture.md#why-there-are-two-binaries). They
take the same options. `banksia-xq` writes `xqtour.json` and `xqengines.json`,
so the two can share a folder.

The xiangqi side brings:

- **UCCI** alongside UCI and WinBoard.
- **The Asian rules** for repetition and perpetual chase, which decide a large
  share of xiangqi games and which a chess-style three-fold rule gets wrong.
- **Opening books** in the `.mrbk` format ([mrbk-format.md](mrbk-format.md)).
- **Endgame tablebases** for adjudication.
- **Jieqi**, the covered-piece variant, with its own FEN and move notation;
  see [jieqi-notation.md](jieqi-notation.md). Banksia is the arbiter for it:
  when a covered man moves, Banksia draws what it turns out to be from that
  side's bag, weighted by what is left, and reports the draw in the move it
  echoes back. An engine sends the bare move and does not choose.

**Notation.** Xiangqi is written down in more than one way: a horse is `n` to a
UCCI engine and `h` to many others, and ranks are numbered 0-9 or 1-10.
Banksia reads every combination, and `-engine` and `-each` take
`rankfrom1=true|false` and `charset=auto|1|2` to say which one to write:

```bash
banksia-xq -engine cmd=./engine name=A proto=wb rankfrom1=true charset=2 -each tc=10+0.1
```

`banksia-xq -u -d DIR` works out the **protocol** by trying `ucci`, then `uci`,
then WinBoard, the **rank numbering** by playing a move that is legal under one
numbering and not the other, and the **letter set** by sending a mate in one and
seeing whether the engine reads the position -- what an engine prints is not
evidence of what it accepts. UCCI engines skip the last, being pinned to `n/b`.
A WinBoard engine is not probed, so `rankfrom1=` has to be set by hand for one.
When an engine's move is illegal but would be legal under the other rank
numbering, the error says which setting to change.

The whole subject is one page: [xiangqi notations](xiangqi-notations.md). The
engines that were tested and the opening book built to test them are written up
in [xiangqi-book-and-engines.md](xiangqi-book-and-engines.md) and
[xiangqi-engine-catalogue.md](xiangqi-engine-catalogue.md).

## A tournament on the command line

Version 3 had ten options, and a tournament could only be described in JSON.
Its README asked for help adding command-line parameters. Version 4 accepts a
complete tournament as arguments, in the spelling cutechess-cli uses, so
existing scripts port with little change:

```bash
banksia -engine cmd=./sf name=SF -engine cmd=./bk name=BK \
        -each tc=10+0.1 option.Hash=64 -games 2 -rounds 50 -concurrency 4 \
        -openings file=book.epd order=random -srand 42 -pgnout out.pgn
```

JSON still works and is still the better choice for anything run more than
once. Both produce the same tournament object — the command line is a resolver
over the JSON, not a second implementation — so `-save-json` turns a command
line into a file and `-print-cli` turns a file back into a command line.

`-set PATH=VALUE` reaches any setting that has no flag of its own, and
`-set --list` prints every path. `-h` ends with worked examples, each a single
line that can be pasted as it stands. Every option is in
[command-line.md](command-line.md).

Options that inspect a tournament without playing it:

| option | shows |
|---|---|
| `-dry-run` | the resolved tournament |
| `-explain` | every setting, and which layer — default, JSON, command line — set it |
| `-print-cli` | the command line equivalent to the resolved setup |
| `-save-json FILE` | the resolved tournament, written as JSON |
| `--strict` | turns warnings into failures, for scripts and CI |
| `--compat cutechess` | accepts cutechess-only options with a warning instead of an error |
| `-self-test` | runs the built-in command-line and settings tests |

A mistyped option or parameter is an error with a suggestion (`Did you mean
'-concurrency'?`), not something silently ignored.

## Tournaments

Round robin, knockout and swiss carry over from version 3, and swiss now plays
all of its rounds. New:

- **Gauntlet** (`-gauntlet players=A,B`): the named players meet everyone else.
- **Seeding** (`-seeding similar|strong-weak`), for the first round or all of
  them.
- **Byes** (`-bye`) and **locked colours** (`-lockside player=A side=white`).
- **Time odds** through named timers (`-timer id=1 tc=60+1`), or `tc=` on a
  single `-engine`.
- **Shuffling** of players or games (`-shuffle`).
- **Concurrency by threads** (`-concurrency threads=16`) instead of by game
  count, and a separate limit for engines that need a GPU. The default
  concurrency is now the machine's core count.
- **Cross-table detail** (`-crosstable point|detail|detailplus|wdl`).
- **Reproducible runs**: `-srand` seeds opening choice, shuffling and swiss
  pairing among equal scores, whether or not a book is configured.

**Inclusive players**, **override options** and **resuming** are still here.
`-r` or `-recover` continues an interrupted run; `-resume auto|yes|no` replaces
answering the prompt. A resumed tournament now says that it is using the
settings it was saved with rather than the current file.

**Tournaments of a million games** fit in about 150 MB: a finished game keeps
only its result and pairing, openings are stored once per distinct line and
player names once per player, and the book is freed once every game has its
opening. The resume file holds a game in about 40 bytes: 37 MB and 0.2-0.4 s a
save at a million games. Details and measurements:
[memory-per-game.md](memory-per-game.md). A game that finishes between two
saves goes to a small journal first, so a crash neither loses it nor writes it
to the PGN twice. Games cut off when the system shuts down or restarts, or the
console is closed, are not scored: they stay unplayed and a resumed run plays
them again.

## Openings

EPD, PGN and Polyglot books, as before, plus `.mrbk` for xiangqi and jieqi
([mrbk-format.md](mrbk-format.md) §10). Chess960
positions are generated. A book given on the command line has its format taken
from the extension; `-book` also takes `maxply=` and `top100=`.

Books are checked as they load: a position with no kings, or a chess FEN handed
to the xiangqi binary, is rejected rather than played. A book file that does
not exist, or a xiangqi book in a jieqi tournament (or the reverse), is an
error, not a silent start from the initial position.

## Time controls

The `standard`, `movetime`, `depth` and `infinite` modes carry over. On the
command line: `tc=40/60+0.6`, `st=` for seconds per move, `depth=` for a fixed
depth.

Engines are charged the time they used in whole milliseconds, rounded down, and
lose on time only *past* the time left, as cutechess-cli and fastchess do.
Version 3 charged fractions of a millisecond and flagged at the exact time,
which at fast controls cost engines games that other managers do not (see
[comparison.md](comparison.md) §7.2). The increment is rounded to the nearest
millisecond (version 3 truncated it: an increment of 0.0005 s was sent as
`winc 0`), and `movetime` is sent in milliseconds (version 3 sent the setting
in seconds, `movetime 0.200000`). `timemargin=` sets the grace before an engine
loses on time; it defaults to 0.8 seconds.

## Adjudication

Version 3 adjudicated by game length and by Syzygy tablebase. Version 4 keeps
both and adds adjudication by engine score, in cutechess's form:

```bash
-draw movenumber=40 movecount=8 score=10 -resign movecount=4 score=600 twosided=true
```

`-maxmoves` and `-tb`/`-tbpieces` cover the other two. Syzygy is chess only;
`banksia-xq` has its own xiangqi endgame tablebase support.

## Rule violations

Xiangqi's repetition rules -- perpetual check and perpetual chase -- are the
part engines most often leave out, and a game lost to one looks in the standings
exactly like a game lost to being outplayed. The report now ends with a table of
the games each engine lost by breaking a rule, and to which rule:

```
Rule violations (games lost by breaking a rule; drawn verdicts such as
"one check one idle" belong to neither side and are not counted):
  #  name                                lost  perpetual chase  perpetual check
  1. Fairy-Stockfish 14 LB                  2                2                0
  2. GGchess 13092026_MAXCPU:36             2                0                2
     all ---                                4                2                2
```

Columns are only the reasons the tournament actually produced. Drawn verdicts --
"one check one idle", both sides checking, both sides chasing -- are the rules
working as intended and belong to neither player, so they are not counted.
Illegal moves are not a repetition rule but are a rule, and earn a column when
they occur. Xiangqi only.

## Ratings

Version 3 printed, per player, an Elo difference computed from its win fraction
and a likelihood of superiority. Its README listed ratings with error margins
as work it wanted help with.

Version 4 fits ratings to every game at once: a maximum-likelihood Rao-Kupper
model — Bradley-Terry with a draw parameter and a first-mover advantage —
solved by Newton's method with conjugate gradients: the same ratings as the
textbook minorization-maximization (within 0.15 Elo on the tournaments
compared) in a tenth of the passes, and a 3.46-million-game database in 11
seconds instead of over ten minutes, converged.

- The draw tendency and first-move advantage are **fitted from the games**
  rather than assumed, which matters because a fast tournament between close
  engines draws at a very different rate from a slow one between mismatched
  ones.
- Confidence intervals come from the observed Fisher information and are
  **calibrated**: against synthetic pools with known true ratings, the
  predicted standard error matches the actual error to within 3%.
- Cost is O(games), so a database of millions of games can be rated, not only a
  tournament. A fit that stops at its iteration limit says so.
- `-elo-offset player=A value=2700` anchors the scale to a known player.

The numbers are the solver's own, on the usual scale where 400 Elo is a tenfold
odds ratio, and they are not directly comparable with version 3's column. See
[rating.md](rating.md).

## SPRT

`-sprt elo0=0 elo1=5 alpha=0.05 beta=0.05` stops a two-engine match as soon as
the evidence decides, instead of playing a fixed number of games. It scores
**game pairs** with a pentanomial model rather than single games: both games of
a pair are played from the same opening with colours swapped, so the opening's
bias cancels inside the pair instead of adding variance. It warns when `-games`
is odd. When a test reaches its bound the run ends like any other tournament,
with standings and ratings.

A test that cannot conclude is flagged before it starts — a fixed depth with no
book makes every pair identical, leaving nothing to measure.

## Engines

- **Engines die with their manager.** If Banksia was killed in version 3, its
  engines could be left running at 100% CPU, one per game in flight. An engine
  that is searching is not reading its input, so it never sees the pipe close.
  Version 4 has the operating system end them however the manager dies —
  `SIGKILL`, a crash, the OOM killer: a Job object on Windows,
  `PR_SET_PDEATHSIG` on Linux, and a small `kqueue` watcher per engine on macOS
  and the BSDs. cutechess-cli, fastchess and c-chess-cli all leaked in the same
  test. See [orphan-engines.md](orphan-engines.md).
- **`initStrings` are sent.** Version 3 read them from `engines.json` and never
  sent them. They now go to the engine after the handshake and its options.
- **An overridden option is reported**, once per engine, so `option.Hash=16`
  quietly becoming the tournament's 64 no longer goes unnoticed.
- **A run in which nothing was played fails.** In version 3 a wrong engine
  command or an unreadable book produced a standings table and exit 0; it now
  exits non-zero and says why.
- **On Windows an engine inherits only its own three pipes.** Version 3's
  engines inherited every open file of the manager, so an engine started while
  the resume file was being written held it as long as it ran, and later saves
  failed with a sharing violation.
- `-profile` (CPU, memory and threads per engine) is still Windows-only.

## Build, platforms and tests

- **C++20 and CMake 3.16**, and nothing else — no submodules, no code
  generation, no network at build time.

  ```bash
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
  ```

  Both binaries land in `build/bin`; `-DBANKSIA_BUILD_XQ=OFF` or
  `-DBANKSIA_BUILD_CHESS=OFF` builds one. The build is warning-free with
  `-Wall -Wextra`.
- The Visual Studio and Xcode projects and the hand-written `g++` recipe are
  gone; CMake generates both kinds of project.
- **Release binaries** for Linux x64, Windows x64 and macOS arm64 are built and
  published by GitHub Actions from a version tag.
- **Tests.** `-self-test` checks the command line and settings. The `tests/`
  folder adds behavioural tests that play real tournaments, a deliberately
  unhelpful engine for the orphan test, and a mock xiangqi engine for notation
  detection.
- Resume state and other files are written to a temporary file and moved into
  place in one step (`MoveFileEx` on Windows, never a delete first), with a
  retry, so a virus scanner holding a just-closed file on Windows cannot lose
  the resume state.

## Documentation

Version 3's documentation was its README. Version 4 has a [docs](README.md)
folder, and `jsonexamples/` is now [examples](../examples/README.md), with worked
command lines beside the JSON files. Version 3's example `engines.json` had a
missing comma and could not be loaded; the new examples were all run against
the current build.

## Licence

Version 3 stated three different licences: an Apache-2.0 `LICENSE` file, a
README claiming GPLv3+, and MIT headers in the sources. **Banksia is GPLv3+.**
The `LICENSE` file carries the GPL-3.0 text and every source file of Banksia's
own carries a matching header.

Third-party code under `src/3rdparty` keeps its own licences and headers —
jsoncpp (MIT), LZMA SDK (public domain), Fathom (MIT), tiny-process-library
(MIT) and cpptime (MIT).

## Upgrading from version 3

A version 3 `tour.json` mostly loads as it is: `base`, `players`,
`time control`, `engine configurations`, `override options`,
`inclusive players`, `game adjudication`, `endgames` and `logs` keep their
names, and `type` is still required. Check these:

- **Opening selection.** Version 4 splits the choice in two: `select type` is
  `allnew`, `allnewsequence` or `allone`, and `pair select type` is `none`,
  `one` or `one2games`. Version 3's `"select type": "samepair"` is still read,
  as `pair select type` `one`; `allone fen` and `allone san moves` are not.
  See [tournament-json.md](tournament-json.md#openings--how-games-are-seeded).
- **PGN `rich info`.** A version 3 `tour.json` says `"rich info": false`,
  which version 4 obeys: the PGN gets no move comments. Set it to `true`, or
  remove the key (a missing key now means `true`).
- **Game length.** `"draw if game length over"` still counts plies. `-maxmoves`
  on the command line counts full moves, as cutechess does, and is converted.
- **Override options match by exact name**, as in version 3.
- **Time margin.** The command line defaults to 0.8 seconds of grace; version 3
  defaulted to none.
- **Ratings** are on a different model and scale; do not put version 3 and
  version 4 numbers in the same table.

## Fixed since version 3

Besides the fixes described above (engines left running, `initStrings`, the
clock, the increment and `movetime`, inherited handles on Windows, the example
`engines.json`):

- **Drawn games were lost with one file per game.** With `one file: false` and
  `game title surfix`, a game's PGN and engine-log names included its result,
  and `1/2-1/2` contains `/`: every drawn game was silently not written. Unsafe
  characters now become `_`, a draw is `draw`, and a failed write prints an
  error.
- **`0.5-0.5` was not read as a draw**, so a book built from a collection that
  spells draws that way silently lost those games.
- **`moves` was required** in a standard time control.
- **The opening comment went on the wrong move.** The ECO lookup used the
  position *before* each move, so the opening's name landed one move late and a
  line ending exactly on an opening's position was named after its parent. See
  [xiangqi-eco.md](xiangqi-eco.md).
- **Folders were read from `dirent::d_type` alone.** On file systems that
  return `DT_UNKNOWN` (XFS without `ftype`, many NFS and FUSE mounts) every
  subfolder was taken for a file, and a symbolic link to a folder was never
  followed. Both are now `stat`ed, and each real folder is entered once, so a
  link back up the tree cannot recurse forever.
- **The forked engine process called `exit()`** when it could not start the
  engine, running the manager's own exit handlers and flushing its buffers a
  second time; it now calls `_exit()` ([orphan-engines.md](orphan-engines.md)).
- **A one-past-the-end write in cpptime**, the timer library: its bounds check
  used `<` where `<=` was needed ([tick-system.md](tick-system.md) §4).

## Known limitations

- The two families are separate binaries; one program cannot play both.
- `-sprt` compares exactly two engines.
- Ratings describe the tournament that produced them. They are not a pool
  rating and carry no memory of other events.
