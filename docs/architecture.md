# Architecture

Banksia runs engine-vs-engine tournaments from a terminal. It launches engines
as child processes, plays them according to a configuration, writes PGN and
logs, and prints standings, a cross table and per-engine statistics.

No GUI, no Qt, no network. It builds with nothing but a C++20 compiler, which
is what makes it usable on a headless test box or in CI — the place a
tournament manager is most useful.

## Why there are two binaries

`banksia` plays the chess family; `banksia-xq` plays the xiangqi family. They
are built from the **same sources, compiled twice**, and they exist separately
because `src/base/types.h` chooses the board with the preprocessor:

```c
#ifdef _CHESS_
#define PieceType    PieceTypeStd
#define BOARD_SZ     64
#define COLUMN_COUNT 8
#define ROW_COUNT    8
#else
#define PieceType    PieceTypeXq
#define BOARD_SZ     90
#define COLUMN_COUNT 9
#define ROW_COUNT    10
#endif
```

`PAWN`, `COVER` and `FlipMode` differ the same way. **A translation unit can
therefore serve only one family**, so one binary cannot play both.

Consequences worth stating, because each has been tried:

- **Do not define both `_CHESS_` and `_XIANGQI_`.** `#ifdef _CHESS_` simply
  wins, and xiangqi then plays silently on a 64-square board.
- The two targets compile the same core twice with different
  `target_compile_definitions`. That is deliberate, cheap, and not duplication.
- `_BANKSIA_` does **not** mean "this product". In the core it means *chess
  family*: it removes `Protocol::ucci`, defaults the variant to standard chess,
  and selects the `ChessBoard` branches. Defining it for the xiangqi target
  breaks that target.

### Could they be merged?

Less impossibly than the code suggests, but not for free. The board storage is
already dynamic (`BoardData::pieces` is a `std::vector`), the geometry macros
appear at only six sites, `ChessBoard` and `XqBoard` already derive from a
common `BoardCore` with virtual dispatch, and runtime variant checks
(`isChessFamily()`, `isXqFamily()`) are already used throughout.

The real obstacle is `PieceType`. It is used at hundreds of sites and names a
different enum in each build. Merging the two enums is mechanical, but it
changes the integer value of every piece type — and those values reach FEN
parsing, opening-book encodings and stored databases. The risk is the data
migration, not the edit.

Until someone wants a third variant, two binaries is the cheaper answer.

## Layout

```
src/
  base/       board core, pieces, moves, FEN, engine scores, shared types
  chess/      chess and chess960: move generation, hashing, ECO
  xq/         xiangqi and jieqi: move generation, hashing, ECO, chase rules
  game/       one game: clocks, result, PGN, match records, tournament stats
  mng/        the managers: tournament, book, backup, error reporting
  player/     engines and protocols - UCI, UCCI, WinBoard/XBoard, options
  book/       opening books: polyglot, EPD, PGN, and the xiangqi formats
  cli/        command-line parsing, the setting registry, self-tests
  elo/        ratings and SPRT
  fegtb/      Felicity xiangqi endgame tablebases (banksia-xq only): see fegtb.md
  3rdparty/   jsoncpp, LZMA, Fathom, tiny-process-library, cpptime
  console/    entry point, argument handling, terminal reporting
```

`base/` knows no particular variant: it includes no board, and what one variant does
differently — the jieqi reveal generator, attacker counts, xiangqi notations in PGN, stalemate, flips — is a
virtual function of `BoardCore` implemented by `ChessBoard`, `XqBoard` or `JieqiBoard`. Includes are written
from `src/` (`"game/game.h"`), never with `../`. What stays in `base/` on purpose is `types.h` and the
variant tables of `comm.cpp`.

Two rules keep it buildable anywhere:

- **Nothing in `src/` may depend on a GUI toolkit.** The core is pure
  standard C++; the build enforces that, because it has no toolkit on the
  include path at all.
- **Presentation belongs in `console/`.** The core reports through
  `banksia::printText()` rather than writing to `std::cout` directly.

## How a tournament runs

1. `console/main.cpp` parses the command line. Every option resolves into the
   same tournament object that a JSON file produces — the CLI is a resolver
   layer, not a second implementation.
2. `TourMng` builds the pairings, then runs up to `concurrency` games at once.
3. Each game owns two `Engine` objects. An engine is a child process with a
   reader thread; output is parsed per line into an `EngineScore`.
4. Results feed `TourStats`, which keeps the cross table and per-pairing
   counts. Ratings are computed from those at the end.
5. PGN is written as games finish, so an interrupted run keeps what it played.

### Resuming

Tournament state is checkpointed, so `-r` continues an interrupted run rather
than restarting it. This is not a nicety: a tournament worth running is usually
long enough that losing it to a reboot matters.

## Third-party code

Everything under `src/3rdparty/` carries its own licence and its own
copyright headers, which are left untouched:

| library | purpose | licence |
|---|---|---|
| jsoncpp | JSON | MIT |
| LZMA SDK | decompressing xiangqi endgame tablebases (`banksia-xq` only) | public domain |
| Fathom | Syzygy tablebase probing (chess) | MIT |
| tiny-process-library | launching engines | MIT |
| cpptime | the periodic timer behind the [tick system](tick-system.md) | MIT |

Banksia's own code is GPLv3+; see [LICENSE](../LICENSE).
