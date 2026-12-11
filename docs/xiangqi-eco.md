# Xiangqi ECO (ECCO) recognition, and the keys it depends on

How Banksia names a xiangqi opening, why the names depend on the Zobrist table,
and how the 482 keys are generated and checked.

---

## 1. How an opening is recognised

The table is `ecoXqVec` in `src/xq/xq_eco.cpp`. It holds **241 records** of
the Chinese ECCO classification — codes `A01`…`E48`: 54 A, 24 B, 50 C, 50 D, 63 E.

A record carries **no moves and no FEN that the lookup uses**. It is found by
key only:

```cpp
Eco("A01", -1, "Advisor opening", "", 14630223807570476701ULL, 3092645457501853638ULL),
//                                    ^ hash                   ^ flipHash
```

| field | what it is |
|---|---|
| `hash` | Zobrist key of the position the opening line reaches, side to move included |
| `flipHash` | key of the same position mirrored left-right (`FlipMode::horizontal`), so a line played on the other wing is recognised as the same opening |

`XqBoard::ecoXqInit()` puts both keys of every record into `ecoXqMap`, and
`XqBoard::getEco(key)` is a map lookup. Everything that shows an opening name goes
through it:

| caller | where the name appears |
|---|---|
| `BoardCore::commentEco()` ← `Game` (`src/game/game.cpp`) | the opening comment/ECO written into tournament PGN |
| `BoardCore::getLastEco()` ← `src/book/book.cpp` | opening names attached to book moves |

Both look up the position **after** each move, the last one included: the
opening comment goes on the move that reaches the opening, and a line that ends
exactly on an opening's position is named by that opening, not its parent.

Some records reach the same position by different move orders: **18 positions
are shared by 37 records**. A shared key maps to the last such record in the
table.

## 2. The keys belong to one Zobrist table

The keys are only meaningful for the Zobrist table they were computed with:
`ZobristTableXq[16][90]`, generated with splitmix64 and indexed by Banksia's own
piece encoding and squares 0..89 — the table `.mrbk` books use, see
[mrbk-format.md §3](mrbk-format.md#3-the-position-key).

If the table changes and the keys do not, **nothing fails**: `getEco()` simply
never finds a key, and every xiangqi game and book move has **no opening name**.
The check below tells the two states apart at once:

```
keys from another table:  records 241 | key matches 241 | getEco 0   | mirrored 0
keys from this table:     records 241 | key matches 241 | getEco 241 | mirrored 241
```

## 3. How the keys are computed

Set up the position, take `board.key()`, flip horizontally, take `board.key()`
again.

A small program linked against Banksia's `src/` walks `ecoXqVec` and, for every
record, computes the pair **two ways** — by playing the record's `moveString`
from the start position with `parsePv`, and by loading the record's `fen` — and
reports any disagreement:

```cpp
extern const std::vector<banksia::Eco> ecoXqVec;
banksia::AnalysisGameMng gameMng;      // globals the library expects the host
banksia::TourMng tourMng;              // to define, as console/main.cpp does
fegtb::EgtbDb* egtbDb = nullptr;

for (auto&& e : ecoXqVec) {
    XqBoard a, b;
    a.newGame();
    a.parsePv(e.moveString, true, moveFormat_ucci);   // play the line
    auto m0 = a.key(); a.flip(FlipMode::horizontal); auto m1 = a.key();
    b.newGame(e.fen);                                  // or load the FEN
    auto f0 = b.key(); b.flip(FlipMode::horizontal); auto f1 = b.key();
    // require: every move parsed, m0 == f0, m1 == f1
    printf("%d\t%s\t%llu\t%llu\t%llu\t%llu\t%s\n", i, e.ecoString.c_str(),
           e.hash, e.flipHash, m0, m1, e.moveString.c_str());
}
```

Run against the table the keys were originally made with, the program
reproduces **all 241 key pairs exactly**, which proves the method is the one the
table was made with; against the current table, moves and FEN agree for all
241.

A second program asks the real `getEco()`: it plays every line with
`moveFromString_coordinate` + `checkMake` and counts the hits — the numbers in
§2.

## 4. Regenerating the keys

Whenever `ZobristTableXq`, `ZobristPlayer`, `zobristRow()` or the square
numbering changes, **the keys in `xq_eco.cpp` must be regenerated**, or opening
recognition dies silently.

1. Build the program of §3 with the new table, and run it. It must report
   `problems 0`.
2. Replace `hash`/`flipHash` record by record (by index, checking first that
   the ECO code and the old keys match), so that order, codes and names stay
   untouched.
3. Rebuild the program; require `stored == computed` for all 241.
4. Confirm `getEco()` finds all 241 positions and their mirrors.

## 5. Thread safety

`ecoInit()` (`src/chess/chess_eco.cpp`) and `ecoXqInit()` (`src/xq/xq_eco.cpp`)
build the lookup maps on first use, under `std::call_once`: the games of a
tournament run on several threads, and two threads filling the maps together
would corrupt them and give wrong openings.
