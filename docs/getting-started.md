# Getting started

## Build

Nothing is needed but a C++20 compiler and CMake 3.16. No Qt, no submodules, no
code generation, no network access at build time.

```bash
git clone https://github.com/nguyenpham/Banksia.git
cd Banksia
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Two programs appear in `build/bin`:

| binary | plays |
|---|---|
| `banksia` | chess and chess960 |
| `banksia-xq` | xiangqi, and jieqi when enabled |

They are separate programs because the board geometry is fixed when the code is
compiled — see [architecture.md](architecture.md). Build only one if you prefer:

```bash
cmake -S . -B build -DBANKSIA_BUILD_XQ=OFF      # chess only
cmake -S . -B build -DBANKSIA_BUILD_CHESS=OFF   # xiangqi only
```

Verify the build:

```bash
./build/bin/banksia -self-test
```

### Tested toolchains

| platform | compiler | notes |
|---|---|---|
| macOS (Apple silicon) | Apple clang, libc++ | the primary development platform |
| Windows | MSVC 2022 17.14 | build with Ninja, not the Visual Studio generator |
| Windows | MSYS2 MinGW64, GCC | link with `-static` (below) |
| Linux (Ubuntu 24.04) | GCC 13.3, libstdc++ | |

On MSYS2, link the GCC runtime in so the programs run from any shell (Git Bash carries an incompatible
`libstdc++-6.dll`; without `-static` the programs exit silently with code 127 there):

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXE_LINKER_FLAGS=-static
cmake --build build -j
```

Worth remembering when editing anything under `src/`: **three standard libraries have to be satisfied,
not two.** libc++ and MSVC's STL pull in headers such as `<cmath>` through others; libstdc++ does not.

## A tournament in one command

No configuration files are needed. Engines can be given on the command line, in
the spelling cutechess-cli uses:

```bash
banksia \
  -engine cmd=/path/to/stockfish name=SF \
  -engine cmd=/path/to/berserk   name=BK \
  -each tc=10+0.1 option.Hash=64 option.Threads=1 \
  -games 2 -rounds 50 -concurrency 4 \
  -pgnout games.pgn
```

That is 100 games, colours swapped within each pairing, four at a time.

## A tournament from files

For anything you will run more than once, let Banksia write the files:

```bash
banksia -u -d /path/to/engines     # scan a folder, write engines.json + tour.json
banksia -t tour.json               # play it
```

`-u` starts each engine it finds, asks it what it is, and records the answer —
so the catalogue reflects what the engines actually report rather than what
their filenames suggest. Edit `tour.json` to taste and run it again; see the
[tournament JSON reference](tournament-json.md).

An interrupted tournament resumes:

```bash
banksia -t tour.json -r
```

## Before committing to a long run

```bash
banksia -t tour.json -dry-run    # resolve everything, play nothing
banksia -t tour.json -explain    # show each setting and which layer set it
banksia -t tour.json --strict    # treat warnings as failures, for CI
```

`-dry-run` is worth the habit. A tournament that will take a day is worth ten
seconds of checking that it is the tournament you meant.

## Testing one change against another

`-sprt` stops as soon as the result is decided rather than playing a fixed
number of games:

```bash
banksia \
  -engine cmd=./engine-new name=new \
  -engine cmd=./engine-old name=old \
  -each tc=10+0.1 \
  -games 2 -rounds 20000 -repeat \
  -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05 \
  -openings file=book.epd format=epd order=random \
  -concurrency 8
```

Two engines only. It uses pentanomial (game-pair) statistics, so it needs
paired games — `-games 2` with colours swapped — because both games of a pair
share an opening and its bias then cancels inside the observation instead of
landing in the variance. See [rating.md](rating.md).

## Very fast time controls

Banksia charges each move in whole milliseconds, rounded down, as cutechess-cli and fastchess do, so an
engine that plays its clock to the edge survives under Banksia exactly as it does under them
([comparison.md](comparison.md)).

* **Banksia's own floor is below 0.01+0.0001**: an engine that answers at once lost no game down to
  that control (Windows).
* **With real engines, keep about 2 ms a move or more.** On Windows (Ryzen 9 9950X3D) Stockfish 19
  against itself played 0.2+0.002 and 0.1+0.001 without a time loss, and at 0.05+0.0005 lost 34 of 40. A Stockfish move costs ~2.5 ms of process and pipe time there, whatever the
  clock. The floor is per engine, machine and system, so try a short run before a long one.
* Give the engines room with `-each timemargin=SECONDS` (a grace before a flag falls) if a few
  time losses at the edge are not what you want to measure.
* For throughput, **raise `-concurrency`, not the speed of the clock**: a game also costs a fixed
  ~0.8 s on Windows (engine start, `ucinewgame`, the state machine's ticks), so below ~1 s a game
  one at a time is mostly that fixed cost.
* UCI `winc`/`binc` and `movetime` are whole milliseconds: an increment is sent rounded to the
  nearest one, so anything below 0.5 ms goes out as `winc 0` (the engine is not told about it, but
  the clock still adds it).

## Openings

```bash
-openings file=book.epd format=epd order=random
-openings file=book.pgn format=pgn plies=8
-openings file=book.bin format=polyglot
```

`format=auto` is the default and reads the extension.

## Adjudication

Long dead-drawn games waste more time than anything else in a tournament:

```bash
-maxmoves 200                              # draw after 200 moves
-draw movenumber=40 movecount=8 score=10   # both sides near zero for 8 moves
-resign movecount=4 score=800              # one side hopeless for 4 moves
-tb /path/to/syzygy -tbpieces 6            # tablebase adjudication (chess)
```

## Where to look next

- [Command line](command-line.md) — every option
- [Tournament JSON](tournament-json.md) — every configuration key
- [Ratings and SPRT](rating.md) — what the Elo column means
- [Architecture](architecture.md) — how it is put together, and why two binaries
