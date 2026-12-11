# `src/fegtb` — Felicity endgame tablebases

`src/fegtb/` is the prober of **Felicity EGTB** 1.0, the xiangqi (and chess)
endgame tablebases of <https://github.com/nguyenpham/FelicityEgtb>. Only
`banksia-xq` compiles it (see `CMakeLists.txt`); chess tablebase adjudication in
`banksia` uses Syzygy through Fathom.

The files keep Felicity's MIT licence header; MIT code may be part of a GPLv3
program. They compile here because the Felicity core uses the same class and
function names as Banksia's (`BoardCore`, `XqBoard`, ...), and they include the
core from the source root (`"base/comm.h"`, `"xq/xq.h"`,
`"3rdparty/lzma/LzmaDec.h"`). A few functions (`EgtbDb::probeByChildren`,
`EgtbFile::computeSize`, `explainScore`, `matchChilrenScore`,
`removeAllProbedBuffers`, `setFolders`, `verifyEgtbFileSides`, `holdWhole`) are
used only by Felicity's generator; they are kept so the folder stays identical to
the library, and cost `banksia-xq` nothing at run time.

The library is also compiled into Qt applications, so it must not use `slots`,
`signals` or `emit` as identifiers: Qt defines them as macros.

## Using it

Point `endgames.egtbpath` at a folder of `.fexq` files and turn on tablebase
adjudication:

```jsonc
"endgames": { "egtbpath": "/path/to/fegtb" },
"game adjudication": { "mode": true, "tablebase": true }
```

`banksia-xq` reports `Endgame database: N file(s)` when the tournament starts.
From then on, a position covered by the tablebases ends the game: a draw, a win
or a loss from the probed score, reason `adjudication by egtb`. A
perpetual-check/chase score is left to the repetition rules rather than
adjudicated.

Example: a 6-game tournament (Pikafish vs Fairy-Stockfish 14) from six
one-attacker endgame positions, with all 324 one-attacker endgames: every game
ended `[Termination "adjudication by egtb"]` — 1-0 for KR vs KAB (the tablebase
says mate in 12), draws for KC/KN vs KAB — which is what xiangqi theory says.

## What the prober reads

* **A full set or a one-side cut.** An endgame whose folder holds the file of one
  side only is read: the other side's score is rebuilt by a one-ply search
  (`EgtbDb::getScoreOnePly`, called from `getScoreAndIdx`). So the folder may hold
  a full set or a cut set (about half the size) and nothing else changes. Checked
  against the full set: every 97th position of all 324 one-attacker endgames,
  29,654,657 positions, 0 mismatches; a rebuilt probe takes ~5 µs in memory. The
  children are combined with the generator's own rule
  (`EgtbFile::pickBestFromRivalScore(best, child, true)`): a child in a
  perpetual-check cycle gives "toward", and "toward" past the 60-move rule is a
  draw.
* **Rebuild exceptions.** The positions a one-ply rebuild cannot get (inside a
  perpetual cycle whose children give "toward") are listed at the end of the kept
  file (`EGTB_PROP_REBUILD_EXCEPTIONS`, `getRebuildException`), and
  `getScoreAndIdx` takes the listed value. Files without the bit are read as
  before.
* **Per-file header fields.** A file may store, in unused bytes of its 128-byte
  header, its own piece order, block size and LZMA lc/lp/pb, and may mark its
  illegal cells as don't-care (the prober then tells an illegal position by the
  board: the side not to move in check). Files that use these fields carry the
  signature 556683, which the loader accepts next to the original 556682, so an
  older prober refuses them instead of reading them wrongly.
* **Large files.** Block tables with 5-byte items (compressed data over 2 GB) are
  read per side; reads of more than 2 GB are split into 256 MB pieces (one
  `ifstream::read` of more than 2 GB fails at once with the MinGW-w64 libstdc++).
* **A checksum** in bytes 112..127 of every header (`fegtbchecksum.*`). The
  console does not verify it.

## Memory modes, the block cache and open files

| mode | what is in memory |
|---|---|
| `tiny` | blocks are decompressed on demand, into a cache |
| `smart` | small endgames loaded whole, large ones as `tiny` |
| `all` | every endgame loaded whole |

In `tiny` mode `EgtbFile` holds its files open and keeps a direct-mapped cache of
decompressed blocks: 1 MB per side by default, 64 MB for all endgames together
(`EgtbFile::setBlockCacheBytes()` / `setBlockCacheBudget()`; 0 keeps a single
block), plus a floor of 256 slots a side outside the budget
(`EGTB_FAST_MIN_SLOTS`). Slots are allocated only for an endgame and side
actually probed, and returned to the budget when the file's buffers are
released.

Measured on the one-attacker set, 200,000 probes, `tiny` mode:

| endgame | probe pattern | one block, file reopened | file kept open | + 1 MB cache |
|---|---|---:|---:|---:|
| `kckaabb` (4.3 MB of blocks) | random | 50,300/s | 107,411/s | **28,571,428/s** |
| `kraabbkaabb` (97 MB of blocks) | random | 13,311/s | 15,245/s | 15,749/s |
| `kraabbkaabb` | 256 positions repeatedly | - | 15,494/s | **34,088/s** |

The cache helps as far as it covers what is probed: an endgame that fits runs at
memory speed, a working set that fits doubles even the largest endgame, and
uniformly random probes over 97 MB are still bounded by the ~60 µs LZMA decode of
a block (that is what `smart`/`all` are for). Adjudication in a game costs one
`EgtbDb::probe()` per position — about 1,900 of those per second on the largest
endgame.

**At most 128 tablebase files are open at once** (`EgtbFile::setMaxOpenFiles`),
the least recently used closed first. A long tournament over a large set (the
one-attacker set is 648 files, the two-attacker one ~2,200) would otherwise run
out of handles (512 in MSVC's C runtime, 256 for a macOS app by default) and then
adjudicate nothing.

**Many threads.** In `tiny` mode a block is read with an offset and no lock
(`EgtbPosFile`: `pread`; on Windows `ReadFile` with an OVERLAPPED offset), with
per-block locks, so probing threads do not queue on one reader while another
decodes. Past `maxOpenFiles` such handles it falls back to a seek and read under
the side's lock. A block that fails to load (LZMA allocates on every decode) is
tried again up to three times before the probe reports "missing". 8 threads x
200,000 probes against a fully loaded copy: 0 mismatches.

## Robustness

* `EgtbDb` builds its key tables itself on first use (`std::call_once`), so no
  host can forget to.
* A missing side file, a missing sub-endgame or a load error returns "missing";
  nothing in the prober calls `exit()`.
* `EgtbDb::probe()` refuses a board that is not valid (returns "missing") rather
  than generating moves from an inconsistent piece list. Separately,
  `XqBoard::isXqFenValid` rejects more than 2 Advisors/Elephants/Rooks/Cannons/
  Horses or 5 Pawns a side, so such a position never reaches a game: an opening
  book line with three Advisors is reported (`ignored 1 line(s) that are not
  valid positions`) and the run continues.
* `EgtbFile::setupBoard` sets up the piece and captured counters that
  `XqBoard::isValid` checks.

## Verification

* `banksia-xq -self-test` and `tests/run-tests.sh` pass.
* `tests/fegtb-check/` (`build.sh`, `tbcheck.cpp`): this tree's prober, linked
  from `banksia-xq`'s objects, probes every position and every child of a sample
  written by Felicity's sampler. On the 1-0 set plus 7 small 1-1 endgames (331
  endgames, 20 positions each): 6,595 positions, 58,942 children, **0
  mismatches** in `tiny` and in `all` mode. On a cut set with rebuild exceptions
  (the 1-0 cut set and 60 small 1-1 endgames cut to `.w`): 6,620 positions,
  58,942 children, 0 mismatches, and the 70 exception positions right.
* 8 threads x 100,000 probes over all 331 endgames with 16 open files: 0
  mismatches.
* `tbdump` of every index gives byte-identical output in `tiny`, `smart` and
  `all`.
* Probing scores cross-checked against Felicity's own tools on the same files:
  identical.
