# Banksia — a chess and xiangqi tournament manager

![banksia](banksia.jpg)

Banksia runs engine-vs-engine tournaments from a terminal. It launches engines
as child processes, plays them against each other, writes PGN and logs, and
prints standings, a cross table and per-engine statistics.

No GUI, no network, no submodules. It builds with nothing but a C++20 compiler,
which is what makes it usable on a headless test box or in CI — the place a
tournament manager is most useful.

## Version 4

Version 4 is a substantial update, rebuilt on the core developed for
[Banksia GUI](https://banksiagui.com) since version 3.

- **Xiangqi as well as chess.** Two programs are built: `banksia` for the chess
  family and `banksia-xq` for the xiangqi family.
- **A command line, not only JSON.** Engines and tournaments can be described
  entirely on the command line, in the spelling cutechess-cli uses, so existing
  scripts port with little change. JSON still works and is better for anything
  you run twice — both produce the same tournament.
- **SPRT with pentanomial statistics**, scoring game pairs rather than single
  games so an opening's bias cancels instead of adding variance.
- **New ratings.** A maximum-likelihood Rao-Kupper fit by
  minorization-maximization, with calibrated confidence intervals, fast enough
  to rate a database rather than only a tournament.
- **More tournament formats** — round robin, knockout, swiss, gauntlet — with
  seeding, byes, locked colours, time odds and resumable runs.
- **Adjudication** by move limit, score, or Syzygy tablebases.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Produces `build/bin/banksia` and `build/bin/banksia-xq`. Build one only with
`-DBANKSIA_BUILD_XQ=OFF` or `-DBANKSIA_BUILD_CHESS=OFF`.

Requires CMake 3.16 and a C++20 compiler. Verify with:

```bash
./build/bin/banksia -self-test
```

**Windows** (MSYS2 MinGW64, from an MSYS2 MINGW64 shell):

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXE_LINKER_FLAGS=-static
cmake --build build -j
```

`-static` links the GCC runtime in, so `banksia.exe` / `banksia-xq.exe` run anywhere, including from Git
Bash, whose own `libstdc++-6.dll` is incompatible with MSYS2's (without it the programs exit silently
with code 127 there). Both self-tests pass.

## A tournament in one command

```bash
banksia \
  -engine cmd=/path/to/stockfish name=SF \
  -engine cmd=/path/to/berserk   name=BK \
  -each tc=10+0.1 option.Hash=64 option.Threads=1 \
  -games 2 -rounds 50 -concurrency 4 \
  -openings file=book.epd format=epd order=random \
  -pgnout games.pgn
```

## A tournament from files

```bash
banksia -u -d /path/to/engines    # start each engine found, ask what it is
banksia -t tour.json              # play
banksia -t tour.json -r           # resume an interrupted run
```

Games cut off when the system shuts down, restarts (Windows Update) or the console is closed are not scored:
they stay unplayed and a resumed run plays them again.

`-u` asks each engine to identify itself rather than guessing from filenames,
so the catalogue reflects what the engines actually report.

Before a long run:

```bash
banksia -t tour.json -dry-run     # resolve everything, play nothing
banksia -t tour.json -explain     # show each setting and which layer set it
```

## Testing one version against another

```bash
banksia \
  -engine cmd=./new name=new -engine cmd=./old name=old \
  -each tc=10+0.1 \
  -games 2 -rounds 20000 -repeat \
  -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05 \
  -openings file=book.epd format=epd order=random \
  -concurrency 8
```

Stops as soon as the evidence decides, instead of playing a fixed number of
games.

## Documentation

- [What's new in version 4](docs/whats-new.md)
- [Getting started](docs/getting-started.md)
- [Command line](docs/command-line.md) — every option
- [Tournament JSON](docs/tournament-json.md) — every configuration key
- [Ratings and SPRT](docs/rating.md) — what the Elo column means
- [Xiangqi notations](docs/xiangqi-notations.md) — `n` or `h`, `b` or `e`, ranks from 0 or 1
- [Jieqi FEN and notation](docs/jieqi-notation.md) — covered pieces, captured material, reveals
- [Architecture](docs/architecture.md) — how it is built, and why two binaries
- [Compared with other managers](docs/comparison.md) — features, size, memory, CPU, stability

Worked examples — command lines from a two-engine match to a full campaign,
cutechess-cli compatibility, and the JSON files that say the same thing on
disk — are in [examples](examples).

## GUI

A graphical application built on this core is available at
[banksiagui.com](https://banksiagui.com).

## Terms of use

Banksia's own code and data are released under the **GPLv3+** licence; see
[LICENSE](LICENSE).

Everything under `src/3rdparty` is third-party, copyrighted by its
authors and used under its own terms — jsoncpp (MIT), the LZMA SDK (public
domain), Fathom (MIT), tiny-process-library (MIT) and cpptime (MIT). Those
files keep their original headers.

## Credits

Banksia was written by Nguyen Hong Pham (axchess at yahoo dot com).
