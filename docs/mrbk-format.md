# The `.mrbk` opening book format

An opening book for xiangqi, read by `banksia-xq`. It is Polyglot's idea — a flat, sorted
array of `(position key, move, weight)` searched by binary search — rebuilt for a
9×10 board, with the parts of Polyglot that were wrong for xiangqi replaced
rather than worked around.

This document is the format as the code implements it. Every number in it was
read back out of a real book (`xqbig.mrbk`, 87,362 items) or computed from the
tables in `src/xq/xq_hash.cpp`, not taken from the struct declarations alone.

---

## 1. Why not just use Polyglot

Chess Polyglot is a good design and most of it survives. Four things could not.

| | chess Polyglot | `.mrbk` |
|---|---|---|
| board | 64 squares, 6 piece types | **90 squares, 7 types** (+ a covered piece for jieqi) |
| byte order | **big-endian** on disk | **little-endian** (native) |
| record | key, move, `weight:16`, `learn:32` | key, move, **`learn:16`, `weight:32`** |
| header | none — the file is only records | **128-byte header**: signature, variant, description |
| move field | 12 bits (6+6) + promotion + castling | **14 bits (7+7)**, 2 spare |

The board is the forcing one: 90 squares need 7 bits per endpoint, so Polyglot's
6-bit fields do not fit, and its castling encoding is meaningless. Once the
record has to change anyway, the rest follows.

**Byte order.** Polyglot is big-endian, which cost every reader a byte-swap on
every field of every record — `BookPolyglotItem::convertToLittleEndian()` still
does it for chess books. `.mrbk` is written in native little-endian and read by
pointing a struct at the bytes. Every platform Banksia builds for is
little-endian; if that ever stops being true this is the line that has to
change.

**Weight width.** Polyglot's 16-bit weight saturates at 65,535. A book built
from a hundred thousand games passes that on common openings — the start
position in `xqbig.mrbk` gives `h2e2` a weight of 53,199 from 109,356 games, and
a larger corpus would overflow. `.mrbk` gives weight the 32 bits and demotes
`learn` to 16, which nothing has ever used.

**A header.** Polyglot files are anonymous: nothing distinguishes one from a
different-sized file of random bytes, which is how a truncated or foreign file
gets loaded as an opening book. `.mrbk` starts with a signature.

---

## 2. File layout

```
+----------------------------------+
|  header            128 bytes     |
+----------------------------------+
|  item[0]            16 bytes     |
|  item[1]            16 bytes     |
|  ...                             |
+----------------------------------+
```

`file size == 128 + 16 * item count`, exactly. A reader derives the item count
from the file size; there is no count field.

### 2.1 Header — 128 bytes

| offset | size | field | meaning |
|---|---|---|---|
| 0 | 2 | `signature` | **21356** (`0x536C`, the ASCII bytes `l`, `S`). A file whose first two bytes are anything else is not an `.mrbk`. |
| 2 | 1 | `variation` | 0 = xiangqi, 1 = jieqi, written from the book's variant; a reader set to xiangqi or jieqi refuses a book of the other one (§10). |
| 3 | 1 | reserved | 0 |
| 4 | 28 | reserved | 0 |
| 32 | 96 | `info_copyright` | NUL-terminated UTF-8 description, free text. |

The struct declares 128 bytes for `info_copyright`, but only the first 96 are
part of the file: `BookXqPolyglotHeader_size` is 128 and both reader and writer
move exactly that many bytes. `setDescription()` truncates to fit.

### 2.2 Item — 16 bytes

| offset | size | type | field |
|---|---|---|---|
| 0 | 8 | `u64` | `key` — Zobrist hash of the position |
| 8 | 2 | `u16` | `move` |
| 10 | 2 | `u16` | `learn` — always 0; reserved |
| 12 | 4 | `u32` | `weight` |

All little-endian.

---

## 3. The position key

A 64-bit Zobrist hash, XOR of one random word per occupied point, plus one word
if **Red** is to move.

```c
key = 0
for each occupied point p:
    key ^= ZobristTableXq[row(piece)][p]
if side to move is Red:
    key ^= ZobristPlayer          // 0xA0CE2AF90C452F58
```

### 3.1 Square numbering

`p` runs 0..89, **starting at Black's back rank**: `p = (9 - rank) * 9 + file`,
with file `a`..`i` = 0..8 and rank 0..9 counted from Red's side. So p=0 is a9,
p=8 is i9, p=81 is a0, p=89 is i0.

### 3.2 Table rows

`ZobristTableXq` is `[16][90]`. The row encodes piece type **and colour**:

| piece | Red row | Black row |
|---|---|---|
| king | 0 | 7 |
| advisor | 1 | 8 |
| elephant | 2 | 9 |
| rook | 3 | 10 |
| cannon | 4 | 11 |
| horse | 5 | 12 |
| pawn | 6 | 13 |
| covered (jieqi) | 14 | 15 |

That is `row = (type - 1) + 7 * sd` for an ordinary piece and `14 + sd` for a
covered one, where `sd` is 0 for Red and 1 for Black.

> **The colour used to be missing.** The row was the piece type alone, so a red
> rook and a black rook on the same point hashed identically and any two
> positions differing only in which side owned which piece collided. That is
> survivable inside one game, where pieces do not change colour, and not
> survivable at all in a book, where positions from a hundred thousand games
> share one key space.

The table is generated with splitmix64 from a fixed seed, so it is identical
everywhere and a book written on one machine reads on another. It is byte for
byte the same table in every program that uses the format, which is what
lets them share book files.

### 3.3 Conformance vector

The opening position

```
rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w
```

must hash to

```
138564303962928357        0x01EC4780144274E5
```

If an implementation does not reproduce that, nothing else will match either —
a book whose keys are derived independently loads cleanly, reports its size, and
never returns a move.

---

## 4. The move

14 bits of the 16, two endpoints of 7:

```
bits  0..6   from square   (0..89)
bits  7..13  destination   (0..89)
bits 14..15  reserved, written as 0
```

```c
move = from | (dest << 7);
from = move & 0x7f;
dest = (move >> 7) & 0x7f;
```

There is no promotion field. Xiangqi has no promotion. A jieqi book (§10) stores
no reveal either: what a covered man turns out to be is drawn by the arbiter,
not chosen by the player, so the book advises the move and nothing else. The
two spare bits stay 0.

Worked example, from the real file: `move = 0x1158` → `from = 0x58 = 88`,
`dest = 0x1158 >> 7 = 34`. Square 88 is h0, square 34 is h6: **h0h6**, the
rook lift.

---

## 5. Weight

An unsigned 32-bit number, meaningful only relative to the other moves stored
under the same key. Nothing in the format says how to compute it. The usual convention,
and the one the reader's percentages assume, is

```
weight = 2 * (games the mover won) + (games drawn)
```

counted from the side that played the move — so a move's weight is **how well it
did**, not how often it was played. A move that only ever lost weighs 0 and is
not written at all.

The start position of `xqbig.mrbk`, built from 109,356 games:

| move | weight | share |
|---|---|---|
| h2e2 | 53,199 | 44.5% |
| c3c4 | 28,261 | 23.6% |
| g0e2 | 13,859 | 11.6% |
| g3g4 | 4,959 | 4.1% |
| b0c2 | 4,947 | 4.1% |
| … 30 more | | |

The central cannon at 44.5% is what a xiangqi player would expect, which is a
cheap sanity check on any book that claims to be built from real games.

---

## 6. Ordering, and the invariant that matters

**Items are sorted by key, ascending.** This is not a convention — it is what
makes the file work. Lookup is a binary search over the raw array, so an
out-of-order file silently fails to find positions that are in it.

`BookXqPolyglot::isValid()` checks it on load:

```c
u64 preKey = 0;
for (i64 i = 0; i < itemCnt; i++) {
    if (preKey > items[i].key) return false;
    preKey = items[i].key;
}
```

Within one key, items **should** be ordered by descending weight. The reader does
not require it — `search()` insertion-sorts what it finds — but a writer that
gets it right saves the reader the work, and the "best move first" that `probe()`
and the opening generator assume is then simply the first item.

Duplicate `(key, move)` pairs are not expected and not rejected; a writer should
merge them.

---

## 7. How a book is used at play time

Two parameters, both per book, both from the tournament configuration:

| parameter | default | meaning |
|---|---|---|
| `maxply` | 12 | stop consulting the book after this many plies |
| `top100` | 20 | choose uniformly among the top this-percent of moves by weight |

```c
size_t k = std::max<size_t>(1, vec.size() * top100 / 100);
auto i = k <= 1 ? 0 : (rand() % k);
```

`top100 = 0` or a single stored move means the heaviest move every time —
deterministic, and every game from that position identical. The default 20 keeps
openings varied without wandering into lines that only ever lost.

A book is consulted through `search(key)`; a position that is not in the book
simply ends the book line, which is why a truncated or wrongly-keyed book
produces games that look normal and start from move one.

---

## 8. Reading and writing it

The reader is `BookXqPolyglot` (`src/book/`). Banksia **reads but cannot write**
`.mrbk`, deliberately: a tournament manager consumes books, it does not build
them.

A writer should replay every game on a real board rather than reimplement the
move rules, so the keys it stores are by construction the ones the reader
computes, and then verify the finished file: read it back through the reader,
check every item is found with its weight intact, and replay real games to
confirm the reader actually reaches those positions — the second check being the
one that catches a book whose keys are self-consistent but computed from a
different board.

---

## 9. Reading one by hand

```python
import struct

d = open("book.mrbk", "rb").read()
sig, variation = struct.unpack_from("<HB", d, 0)
assert sig == 21356, "not an .mrbk"
description = d[32:128].split(b"\0")[0].decode("utf-8", "replace")

n = (len(d) - 128) // 16
for i in range(n):
    key, move, learn, weight = struct.unpack_from("<QHHI", d, 128 + i * 16)
    frm, dest = move & 0x7f, (move >> 7) & 0x7f
    sq = lambda p: f"{chr(ord('a') + p % 9)}{9 - p // 9}"
    print(f"{key:#018x} {sq(frm)}{sq(dest)} {weight}")
```

Because the keys are sorted, `bisect` over an array of them is a complete
reader.

---

## 10. Jieqi books

A jieqi book is an `.mrbk` file like a xiangqi one:

| | |
|---|---|
| key | the same Zobrist hash: a covered man uses rows 14/15 (§3.2), a revealed man its real type. A jieqi position and a xiangqi one never share a key |
| move | from and destination only (§4). The reveal is the arbiter's draw from the bag; when a book move turns a covered man over, the game draws its identity as for an engine's move |
| header | `variation` = 1 |
| weight | as for xiangqi (§5), from the mover's results |

In a jieqi tournament (`banksia-xq -variant jieqi`) the books are read after the tournament's variant
is set, so `.mrbk`, EPD and PGN books all serve jieqi; book lines are walked with the full jieqi move
check, which draws each reveal; and a book of the other game is refused with
`Error: the opening book … is a xiangqi book, not jieqi; not used`. `tests/run-tests.sh` has the test
"a jieqi tournament uses its opening book".

