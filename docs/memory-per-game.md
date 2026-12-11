# Memory per game: what a 1,000,000-game tournament costs

Can a tournament manager hold about a million games without needing a large
server? **Yes, and almost all of the memory is one field.** In a straightforward
layout, 92 % of a game record is its opening, and a resume file built as one
JSON tree on every save adds another 3 KB per game on top. Banksia stores both
compactly, keeps each distinct opening once, lets go of the book once every game
has its opening, and slims the record itself:

| 999,600 game records | straightforward layout | Banksia |
|---|---:|---:|
| private memory, steady | **4,574 MB** | **151 MB** |
| private memory, peak | **7,868 MB** | **153 MB** (EPD book); 321 MB for the first seconds with a 170 MB Polyglot book |
| resume file | 320-335 MB | **37-38 MB** |
| one save of the resume file | ~25-35 s | ~0.3 s |

Steady, that is ~130 bytes a record over the ~20 MB the process needs anyway.

This page explains where the memory goes, what a finished game really needs,
how Banksia stores it, and what could still be trimmed.

## 1. Measured: where the memory goes

Test: `banksia.exe` (MSVC, Windows) started on a 50-engine chess field
([chess-engine-stress-test.md](chess-engine-stress-test.md)), round robin,
`games per pair` **816**, giving **999,600 game records**. Book: a 169.7 MB
Polyglot book, `maxply 16`, opening select type `allnew`. Concurrency 4, engine
logs off, resume file on. Memory sampled every 5-10 s with `Get-Process`; the
run is only for reading memory, so it is stopped after a few minutes.

With the straightforward layout:

| quantity | value |
|---|---|
| records created and openings generated | 999,600, all before the first game |
| steady working set, between saves | **4,493 MB** |
| working set during a save | 5,000-6,265 MB, peak **7,629 MB** |
| peak private bytes | **7,872 MB** |
| resume file | **334.9 MB**, rewritten in full on every save |

The manager alone is ~190 MB with only ~2,400 records (188 MB at start, 210 MB
after, in the small phases of the stress test), so the records account for
**(4,493 - 190) MB / 999,600 = 4.3 KB per game**, steady, and a save adds
**about 3.1 GB (3.1 KB per game)** on top.

### 1.1 Where the 4.3 KB goes

`sizeof` measured with MSVC x64 (chess and xiangqi builds give the same numbers):

| type | bytes |
|---|---|
| `MatchRecord` | 312 |
| `Hist` (one move, with all its analysis members) | **248** |
| `HistBasic` | 104 |
| `MoveFull` | 32 |
| `Result` | 40 |
| `EngineScore` | 264 |

A record is `new`-ed (8 byte pointer in `matchRecordList`, ~16 bytes of heap
header). Holding the opening as a `std::vector<Hist>` of up to `maxply` = 16
moves costs 16 x 248 = **3,968 bytes**. 312 + 8 + 16 + 3,968 = 4,304, which is
the measured 4.3 KB.

An allocation benchmark with the real `MatchRecord` (1M records, two long player
names each; private bytes):

| layout | B per record |
|---|---|
| `vector<Hist>` opening, built with `push_back` (16 moves) | 5,464 (`push_back` growth leaves spare capacity) |
| opening as 16 x `uint16_t` in a separate vector | **532** |
| no opening at all (the record alone) | **438** |

So the record itself is ~440 bytes; the opening is what makes it 4.3 KB.

### 1.2 Where the 3.1 KB per save goes

Building the resume file as one `Json::Value` holding every record, then styling
it into a string, costs ~3 KB per record as a tree: jsoncpp keeps each object
member in a `std::map` node, and a record has ~10 members (`players` array,
`startMoves`, `timerIds` array, `result`, `reason`, `gameIdx`, `round`, `pairId`,
`gameLen`), although it is only **335 bytes on disk**. That tree is the
difference between the 4.5 GB steady figure and the 7.6 GB peak, and it is built
under the locks that game start and finish need.

### 1.3 Repeated saves

A save is requested after every finished game. At a million records a save that
takes tens of seconds means the manager is saving nearly all the time: the
working set was raised for about 20-30 s of every ~50 s cycle.

### 1.4 What does not grow

A finished game in a console run is trimmed: its moves (with all the PVs) and
cached JSON are freed (`MatchRecord::releaseFinishedGameData()`), engine
statistics are accumulated once, and the PGN is appended and journalled.
**Playing games does not increase memory**; the cost is the whole list existing
from the start. The stress test agrees: 511-517 MB flat from game ~5,000 to game
36,750.

## 2. What a finished game really needs

The full moves, clocks, depths and scores of a game are **not** memory's job:
the PGN has them (3.2-4.1 KB per game with rich info) and the resume file has the
result. Member by member (MSVC x64):

| member | bytes | still read after the game is scored? | minimal form |
|---|---:|---|---|
| vtable pointer (`Obj` is virtual) | 8 | never used for a finished game | 0 |
| `jsonString` | 32 | a cache, rebuilt on demand | 0 |
| `ecoString` | 32 | no; the PGN ECO tag comes from the board | 0 |
| `gpu`, `human` (+ padding) | 8 | schedule games *not yet played* | 0 |
| `state` | 4 | yes (`completed` vs `error`) | 1 byte |
| `playernames[2]` | 64 (+ ~100 more on heap for names over 15 characters) | yes: standings, cross tables, Swiss/knockout pairing, side swapping, resume | 2 x `uint16` = 4 |
| `startFen` | 32 | only to start the game; chess960 needs it for a game not yet played | 0 |
| `startMoves` | the opening | only to start the game, or as the source for a pair-mate/`allone` copy | 0 |
| `gameMoves` | 24 (empty in a console run) | no: engine stats are added once at game end | 0 |
| `timerIds[2]` | 8 | yes: the cross/violation tables use the game's time control | 2 x `uint8` = 2 |
| `result.result` | 4 | yes | 1 |
| `result.reason` | 4 | yes: violations table, termination, crash/timeout counts | 1 |
| `result.comment` | 32 | only for reason `extracomment`; empty for nearly every game | 0 (side table, rare) |
| `prop` | 4 | a GUI row selection | 0 |
| `gameIdx` | 4 | yes (key, list order, resume, PGN `[Board]`) | 0-4 |
| `gameOrder` | 4 | schedule order of games not yet played | 0 |
| `gameLen` | 4 | the resume file writes it | `uint16` = 2 |
| `round` | 4 | yes: Swiss/knockout rounds, PGN `[Round]` | `uint16` = 2 |
| `pairId` | 4 | yes: SPRT couples | 4 |
| `pairOrder` | 4 | yes: pentanomial needs consecutive `pairOrder` (0,1),(2,3) | 1 |

Packed, a finished game needs about **22 bytes** (24-32 with alignment): 24-32 MB
for a million games. Everything else is either a cache, or something the game
needed only until it started. A game not yet played needs the same plus its
opening (16 x 2 bytes packed) and `gameOrder`; a game in play is a full
`MatchRecord` and `Game`, and at most `concurrency` of them exist.

## 3. How Banksia stores it

### 3.1 The opening

* An opening move is packed in 4 bytes (`from | dest << 8 | promotion << 16`; a
  board has at most 90 squares) instead of a 248-byte `Hist`, and the opening is
  kept in the opening pool of §3.3. `setOpening()`, `getStartMoves()` and
  `startMovesString()` convert; `playMatch()` unpacks it for the one game about
  to start. A book opening never carries more than the board recomputes.
* `releaseFinishedGameData(keepOpening)` also drops the opening of a finished
  game, and marks it `openingReleased`. The
  opening is kept only with `select type: allone`, where a later game copies
  it from a completed one (`TourMng::keepFinishedOpenings()`).
* `TourMng::createOpenings()` never uses a released record as a source, so a
  later game of the same pairing gets a book opening, not an empty one, and it
  counts released records as openings already handed out, so later rounds do
  not repeat them. It returns at once when no game needs an opening (it runs
  after every finished game), looks a pairing's completed games up in a map,
  and walks only the pairing's own records — no loop over all records inside a
  loop over all records.
* `BookMng` moves the list of generated openings rather than copying it, and
  frees it once the openings are handed out (`generateOpenings_release()`).
* PGN-book openings are stored cut to `maxply`.
* A resumed console run releases its finished games the same way, after the
  engine statistics are rebuilt from them.

### 3.2 The resume file

* `TourMng::writeMatchRecordsFile()` writes it a record at a time: the settings
  as a `Json::Value` (a few KB), then one string per game formatted by
  `MatchRecord::toCompactLine()`, buffered, into `banksiaplaying.json.writing`,
  renamed into place. The file is still one JSON document; the format is in
  [tournament-output.md](tournament-output.md) §5.2.
* `straightLoadMatchRecords()` reads both that form (`records`) and the object
  form (`recordList`). `loadCompactLine()` builds the record's JSON object and
  calls the same `load()`, so both forms load through one path.
* `toCompactLine()` formats directly rather than through `saveToJson()`: going
  through it made a save at a million records take ~20 s. `-self-test`
  (`testCompactRecord`, `src/cli/clitest.cpp`) checks that a record round-trips
  to the same `saveToJson()` — for a game not yet played, a finished one with its
  opening released, and one with a FEN, moves and a comment holding `|`, `%`, a
  quote and a backslash. Checked to fail with the comment's escaping removed
  (3 failures).
* `ChessBoard::moveString_coordinate()` concatenates strings rather than
  building an `ostringstream` per move; with 16 million calls per save that
  alone was ~10 s.
* `pairOrder` is saved and restored.
* Each distinct opening is written once, in a `record openings` table
  (`"fen|moves"`); a game's line names it as `@k` in its `startMoves` field.
  When loading, an entry is parsed once and its pool index reused for every
  other line naming it. Lines without the table still load.

Save time at a million records, step by step: through `saveToJson()` per
record, 19-26 s (running 58 % of the time); formatting directly, 12 s; without
the `ostringstream`, 2.1 s.

### 3.3 Openings stored once, books freed, a slimmer record

* **`OpeningPool`**: every distinct opening of the process once — the moves of
  all openings end to end in one `uint32_t` arena, each entry `{fen index,
  offset, count, eco index}`, FENs and ECO names interned; deduplicated through a
  64-bit hash of the content, compared in full. Thread-safe, never shrinks. A
  record holds a `uint32_t openingIdx` (0 is "no opening"); `createOpenings()`
  copies the index between the games of a pairing, and a released game only
  drops its index.
* **Books let go**: `Book::releaseData()` (EPD, PGN, Polyglot, `.mrbk`) frees what
  `loadData()` read. In a console run of a round robin or gauntlet (formats that
  never add games), once every game has its opening,
  `TourMng::releaseBooksIfDone()` releases every book, once per tournament, with
  `Opening book released from memory: every game has its opening.` Knockout and
  Swiss keep their books for later rounds. Disabled books are not read at all.
* **`PlayerName`**: a record's two names are pointers into one interned set
  (8 bytes each instead of 32 + a heap block for names over 15 characters). It
  converts to `const std::string&` and compares like a string.
* **`BANKSIA_SLIM_RECORD`** (set for both binaries in `CMakeLists.txt`): the JSON
  cache moves into a `Lazy<RareFields>` (8 bytes, allocated only when something
  asks for the JSON text); the ECO is in the opening pool.
* **`MatchRecord::operator new/delete`**: records come from chunks of 4,096 with
  a free list, instead of a heap block each. `MatchState` is a `uint8_t` enum and
  the booleans sit together.
* The pools and the chunk arena are created on first use and never destroyed:
  the global `TourMng` outlives function-local statics and deletes its records
  in its destructor.

## 4. What is left

Steady, ~130 bytes a record over the ~20 MB the process needs anyway. Further
trimming is possible and not done:

* **A completed game as a few bytes**: two participant indexes, result, reason,
  `gameIdx`, `round`, `pairId` — 16-24 bytes, ~24 MB for a million games. That
  means a second, slim record type for completed games with `MatchRecord`
  materialised only for games in play: a redesign of `TourMng`'s core container,
  not a trim.
* **Generate openings lazily.** With a book that does produce a million
  openings, the start-up still builds all of them in full inside
  `BookPolyglot::generateOpenings` before they are packed — about 4 GB for a
  moment, by §1.1's arithmetic. The fix is to make `FenMoves` pack its moves too,
  or to generate openings in batches; the latter changes the meaning of
  `openings.base.seed` (the order of book draws).
* **Engine statistics after a resume.** The per-side statistics that
  `addEngineStats()` computes from a game's moves are added to a map and not
  kept per game; the map is rebuilt on resume from moves a console run has
  already freed, so after a resumed tournament the nodes/depth/time report
  covers only games played since the resume. Keeping 36 bytes a game would make
  it exact.

Expected per million games, round robin, `allnew`:

| | steady | peak (during a save) |
|---|---:|---:|
| straightforward layout (measured) | 4.5 GB | 7.6 GB |
| Banksia (measured) | 0.15 GB | 0.15 GB (0.32 GB while a 170 MB book is read) |
| two record types (estimate) | ~0.05 GB | ~0.06 GB |

Plus the engines (about 0.5-2 GB for 16 engines at 16 MB hash, measured in the
stress test) and the book (the ~190 MB base includes the 170 MB Polyglot book).

## 5. Checked

MSVC 14.44 on Windows; GCC 14.2 (MSYS2) compiles the same files for both
variants.

* `-self-test`: both binaries, including `testCompactRecord` (the pool stores
  one copy of an opening and a different FEN is a different one; a line with
  `@k` loads twice to the same record and the same pool entry; equal names share
  one copy; a freed record's slot is reused).
* `tests/run-tests.sh` with Stockfish and Berserk: 7 of 7.
* Openings, the straightforward and the compact layout on the same cases
  (engines at depth 3, a 200-position EPD book): round robin with openings shared
  per pairing, per two games and not shared; knockout with tie-breaks and shared
  openings; Swiss with shared openings. Identical except the knockout tie-break:
  a level knockout pairing's tie-break gets a **new** opening, as intended, where
  copying the tied games' opening back would make fixed-depth engines replay the
  game they drew.
* The book is released in a round robin and kept in a knockout and a Swiss.
* Kill and resume (72 games, killed after ≥ 25): 72 of 72, three runs; a file in
  the object form resumed by the compact writer: 72 of 72, pairings still
  sharing their opening; a file holding 3 openings in its table for 36 unplayed
  games: 72 of 72; `banksia-xq` with a PGN book and three engines, killed
  after 18 of 24: 24 of 24.

A finished game's opening is not in the resume file; it is in the PGN.

## 6. Two things to know about books

* **A book can give far fewer openings than it seems to.** A Polyglot book with
  about two moves per position (start position: `e2e4` 255, `d2d4` 127) and
  `top100 20` keeps `max(1, 2 * 20 / 100) = 1` of them at every ply, so every
  game begins with the same 16 plies. Banksia warns when a book gives few
  openings.
* `plies` decides where a game leaves its PGN-book opening; the stored opening
  is cut to it.

## 7. How to reproduce

```bat
:: a round robin of many engines with games per pair raised to give ~1M records,
:: engine logs off, pgn/result paths and the tour file itself in a scratch folder
:: (the resume file goes next to the tour JSON)
banksia.exe -t <scratch>\tour.json -yes
:: sample banksia.exe every 5 s: PrivateMemorySize64, PeakWorkingSet64;
:: time a save by watching for banksiaplaying.json.writing every 100 ms
```

Stop it after a few minutes (`Stop-Process`, and the child engines): the run is
only for reading memory.
