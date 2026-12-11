# Xiangqi engines on Windows: a 40-engine field

The macOS companion to this document,
[xiangqi-engine-catalogue.md](xiangqi-engine-catalogue.md), built an
eleven-engine field on Apple silicon and made the point that **"a Xiangqi
engine" and "something a tournament manager can drive" are not the same set.**

This is the same exercise on Windows, and it goes further in both directions.
The field is **40 engines** rather than eleven, because a source the earlier
sweep did not reach -- `xqbase.com`'s own engine list -- turns out to hold
twenty-four more, including the commercial engine both catalogues record as
unobtainable. And the wider field shows what a xiangqi manager has to get right
that a chess manager never meets.

Measured on Windows 10 Pro 19045, Ryzen 1700 (8c/16t). The engine binaries are
not part of Banksia; they are not ours to redistribute.

Forty engines were obtained and verified; **39 are in the tournaments of §5-§7**.
Challenger (§2.3) was found after the ladder had started and is verified but
unrated.

---

## 1. The headline: `position startpos` breaks seven engines

Banksia sends a UCCI engine `position fen <start> moves ...`, never
`position startpos moves ...`. `startpos` is a UCI word. The UCCI specification describes its position command
as FEN-based, and a number of the older Chinese engines implement only that
form.

They do not *reject* the startpos line -- that would be easy to notice. They
accept it, ignore it, and answer from the start position. So the engine's first
move is plausible, and every move after it is illegal.

Measured directly, sending `startpos`:

```
=== 3DChess_UCCI-good.exe
  position startpos                    -> bestmove b2f2
  position startpos moves <4 plies>    -> bestmove b0a2     <- a start-position move
  position fen <the same position>     -> bestmove e2e6     <- correct
=== ANITA.EXE
  position startpos moves <4 plies>    -> bestmove h9g7     <- a *black* move, White to play
```

A seven-engine round robin, 42 games at 1+0.05, both ways:

| | illegal-move losses | engines losing every game |
|---|---:|---:|
| `position startpos` | **42 of 42** | 6 |
| `position fen` | **0** | 0 |

KOU is the clearest case. A crude probe made it look like a broken program --
it answered `bestmove ^<^<` from the start position. Given the FEN it plays
properly, and in that round robin it finished **second of seven**.

The FEN form comes from `BoardCore::getUciPositionString()`, switched on for the
UCCI protocol only (`UcciEngine::getPositionString()`). Engines that do support
`startpos` accept the FEN form too, so nothing is lost. The detection probe of
`-u` sends the FEN form as well, so these engines are not passed by detection
and then lost in every game.

---

## 2. Where the engines came from

### 2.1 xqbase.com -- twenty-four engines the earlier sweep missed

<http://www.xqbase.com/league/enginelist.htm> is a plain HTML table of UCCI
engines with direct `.7z` links. It is the single richest source found, and it
is on neither GitHub nor SourceForge, which is why a sweep of those two missed
it. The page is GB2312; decode it as `gb18030`.

`商业软件` in that table means commercial, `免费程序` freeware, `开放程序` open
source. Note the first row:

| archive | engine | ver | licence | SHA-256 (first 32) |
|---|---|---|---|---|
| `xqcyclone.7z` | **象棋旋风 Cyclone** | 0.55 | **商业软件 commercial** | `1c5ae64b395f3130acad2fb8effffa39` |
| `bhws.7z` | 兵河五四 Binghewusi | 1.0 | open | `71caba1063a9f20219ca4c1f99434cff` |
| `bitstronger.7z` | 理治棋壮 BitStronger | 0.06 | open | `adc9e74b8543a053fa94dd498cbe70f9` |
| `mrsd.7z` | 梦入神蛋 ki11egg | 0.2 | open | `c87a4532c65a60a77ceb06f932ee51d4` |
| `mars.7z` | Mars | 0.3 | open | `5fa45b8f6b8f53af8ce423371e9d0eff` |
| `eleeye.7z` | ElephantEye | 3.15 | open | `f14ddbcc1e6d159f755d87fcaa9e3676` |
| `ufx.7z` | 决战象棋 Deep Ultimate Fight | 0.21.5 | free | `947ee212d270d2d9b0bc690a342fca27` |
| `eychessu.7z` | EyChessU | 1.844 | free | `c6f748573fc33786ae6250c621462a7e` |
| `swallow.7z` | 燕子象棋 Swallow | 0.9.1 | free | `ba12b1a75746196c27e33f62217f31bc` |
| `qstar.7z` | 棋星 QStar | 3.5.5 | free | `611f3a1421e11f350cced111e9ba2220` |
| `tht.7z` | 思想 Thought | 1.1 | free | `5a79b66ab262ea0fa03aa348f1efff0e` |
| `king.7z` | 棋王 King | 1.07 | free | `515cd2a2a159b1f79caa85dfe41ff53e` |
| `blcx.7z` | 兵临城下 BLCX | 0.55 | free | `9438a85891f1a451dd7d8a2da656b1db` |
| `xqspirit.7z` | 象棋精灵 XQSpirit | 0.3.11 | free | `2912bac509fca1d13a4b5df9703e054e` |
| `yssy.7z` | 饮水思缘 YSSY | 0.75 | free | `9cda675315e5ed916642ea8435d939ac` |
| `tlxj.7z` | 韬略玄机 TLXJ | 0.3 | free | `bea6b82b6d7a236986b8342720456b00` |
| `nymphchess.7z` | 棋妙 NymphChess | 0.159 | free | `8fb06b86e9efc4a307503ee4bde39d01` |
| `sixteeners.7z` | 十六人 Sixteener | 1.05 | free | `1b8d37d5a7c9412956aa7b2a0990246b` |
| `coony.7z` | Coony 1.04 / 1.05 / ucciegg | 1.05 | free | `b2370987e3c469ce74e0df1f5b4ebe3e` |
| `hice.7z` | HIce | 0.75 | free | `dd741d806643f499ff75fedc35203655` |
| `jupiter.7z` | Jupiter | 0.94 | free | `f3aac4ca147fb8f37dcea2312028ff2e` |
| `kou.7z` | 云中象 KOU | 0.0.3 | free | `a9b2f9d7be1f7598ef560df0935af262` |
| `anita.7z` | ANITA | 0.2 | free | `719d8d98a41484b2e608ce397219dcf9` |
| `lily.7z` | Lily | 0.9 | free | `179afe03b3ce8fc2f9baf10739cfdef9` |
| `3dchess.7z` | 3D Chess | 0.92 | free | `34c280db93d44c607d7317e5040815a2` |

**Cyclone is the one that matters.**
[xiangqi-engine-catalogue.md §2](xiangqi-engine-catalogue.md) lists it as
commercial, distributed through Chinese-language sites rather than public
release pages.
Version 0.55 is a free download from xqbase, it is a genuine UCCI engine, and
it is now in the field.

`eleeye.7z` is the only archive that would not extract (40 KB, bad header); the
3.31 build from GitHub is already in the field, so nothing was lost.

### 2.2 H.G. Muller's WinBoard engines -- a protocol the field had never tested

From <http://home.hccnet.nl/h.g.muller/>: **MaxQi 4.8F**, **XQWLight 0.6_WB**
(Huang Chen's engine with Muller's WinBoard interface) and **HaQiKi D 1.3**. All
three are xiangqi engines speaking **WinBoard/XBoard** rather than UCI or UCCI,
and they say so unambiguously:

```
feature variants="xiangqi" done=1
```

They are worth having precisely because nothing else in the field speaks that
protocol. See §4.2 -- they found a detection bug.

### 2.3 Challenger

<https://github.com/grefen/challenger> ships prebuilt Windows binaries inside
`Demov1.00.rar`. **Challenger 020514**, UCI, western letters, ranks 0-9.

Extracting it needs a real unrar. Windows' bundled `bsdtar` reads the archive
listing but fails on the executables with "Parsing filters is unsupported" and
writes truncated files that `file` reports as `data` rather than `PE32` -- a
silent corruption, since the file appears and has a plausible size. MSYS2's
`pacman -S unrar` is the fix.

### 2.4 Tooling notes

`.7z` needs a real 7-Zip: Windows' `tar.exe` opens the container and then fails
with "LZMA codec is unsupported". The standalone
<https://www.7-zip.org/a/7zr.exe> needs no installer and no admin rights, which
matters on a machine where an `.exe` installer would hang on a UAC dialog an
automated job cannot see.

All downloads were scanned with Windows Defender (`Start-MpScan`): **clean**.

---

## 3. Are they real xiangqi engines?

Three independent checks, because the question is easy to answer wrongly:

1. **Handshake** -- `ucci`/`uci` answered with `ucciok`/`uciok` and an `id name`.
2. **A legal move from a real position**, driven properly: waiting for
   `bestmove` rather than piping `go` and `quit` together, which aborts the
   search and makes every engine look as though it answers `a0a1`
   (a small probe script).
3. **Complete games under a clock** against known engines -- the only check that
   catches the `startpos` failure of §1, because that one produces a *plausible*
   first move and only then falls apart.

Check 3 is what the tournaments of §6 and §7 are. Every engine listed in §7
played 76 complete games.

Three files in the field were correctly rejected as not being engines:
`mrsd/keplugin.exe`, `mars/SRC/MAKEFILE.BAT` and `coony/MAKBOOK.EXE` -- a
plugin, a batch file and a book-making tool.

`coony/UCCIEGG.EXE` and `mrsd/QH2UCCI.EXE` are protocol adapters rather than
engines in their own right, but they answer UCCI, play legal xiangqi and score
points, so they are kept and named as what they are.

---

## 4. Auto-detection: what `-u` gets right, and what it did not

`banksia-xq -u -d <folder>` over all 41 executables: **38 detected, 3 rejected**,
in about two minutes at `-c 4`, with no hand correction.

Protocol (uci vs ucci), rank numbering (0-9 vs 1-10) and the piece-letter set
are right for every engine it accepts -- including the three engines with no `d`
command, which fall back to the depth-1 search probe.

### 4.1 `-u` blocks forever without `-yes`

`-u` asks a question, and with stdin closed -- a background job, a CI step, a
tool harness -- it waits for an answer that can never come. It sat for seven
minutes at 0.7 s of CPU with no child process before this was noticed. `-yes`
is the workaround; not prompting when stdin is not a terminal would be the fix.

### 4.2 WinBoard engines are never detected

All three engines of §2.2 are rejected as `not an engine`, each after **74
seconds**.

This is not missing support. Told explicitly, Banksia drives them perfectly:

```
banksia-xq -engine cmd=...\MaxQi.exe    name=MaxQi    proto=wb \
           -engine cmd=...\XQWLight.exe name=XQWLight proto=wb \
           -each st=0.3 -rounds 1 -games 2
```

plays two complete games with real node counts and depths, and both engines go
on to place mid-field in a 39-engine round robin (§7).

The fallback chain *is* tried. Watching the process table during a detection run
shows three distinct engine processes started -- at 0.8 s, 12.8 s and 24.8 s --
which is `ucci`, then `uci`, then `wb`. The `wb` attempt then gets 49 seconds
and still ends in rejection, so the defect is in the acceptance path for `wb` in
`JsonEngine::tickWork()`, not in `WbEngine` itself.

Until it is fixed, WinBoard engines must be added to `xqengines.json` by hand
with `"protocol": "wb"`. The three in this field carry the comment `added by
hand: auto-detection rejects WinBoard engines`.

### 4.3 `charSet` means piece letters -- and there is a separate encoding bug

Two different things get called "charset" here, and only one of them works.

**The piece-letter set** -- `n`/`b` (UCCI) versus `h`/`e` (wiki) -- is what
Banksia's `charSet` field means, and detection gets it right: it probes, and
where an engine accepts both it settles on the standard set. Nothing in the
40-engine field needed correcting.

**Text encoding is not handled at all.** Chinese engines return their `id name`
and `id author` as GBK bytes. Banksia stores those bytes unchanged, so
`xqengines.json` -- a file that is supposed to be UTF-8 -- ends up holding
invalid sequences, and five engines carry unreadable names:

```json
"author" : "\ufffd\u0778",
"name"   : "Ѹ\ufffd\u04c7\u03c20.56"          // 兵临城下 0.56
```

The affected engines are 兵临城下 (BLCX), 棋妙 (NymphChess), 韬略玄机 (TLXJ),
3D Chess and Lily. They play correctly; only their names are mangled -- in the
JSON, in the standings and in the PGN tags.

The fix is to transcode engine output from the system code page to UTF-8 when
it is not already valid UTF-8: on Windows `MultiByteToWideChar(CP_ACP, ...)`,
elsewhere an iconv. That is a larger change than the others here and has not
been made.

---

## 5. Super-fast games: down to 0.05+0.005

The question was whether Banksia and the engines survive an absurd control.
**Banksia does, comfortably, at every control tried.** 39 engines, double round
robin, 1 482 games each, `-concurrency 14`:

```
0.05+0.005   1482 games in  4m58s   0 illegal moves, 0 manager crashes
0.05+0.005   1482 games in  4m45s   margin 0.05 -- the strictest run
0.1+0.001    1482 games in  5m01s   0 illegal moves, 0 manager crashes
1+0.05       1482 games in  6m47s
5+0.1        1482 games in 18m11s
10+0.1       1482 games in 30m55s
```

Six complete double round robins — **8 892 games** — in a little under 100
minutes of wall clock on one desktop.

At 0.05+0.005 an engine has **fifty milliseconds for the whole game** plus five
per move. Banksia schedules 14 concurrent games of that on a 16-thread desktop
without losing one to its own bookkeeping. The wall-clock is flat from 0.05 s to
0.1 s, which says the tournament is bounded by process startup and handshake,
not by the clock: **~5 minutes is the floor for 1 482 games of 39 engines here**,
whatever the control below 0.1 s.

The engines are a different story, and the interesting part is that the failure
is graceful. Banksia notices, adjudicates and carries on; nothing hangs the
tournament.

The measure here is Banksia's `#fails` column, which is **games lost to an
abnormal cause — illegal move, crash or timeout** (`TourStats`,
`abnormalCnt`). It is per game, not per move, and the illegal
component is zero at every control, so what remains is crashes and timeouts.

| control | margin | engines with no abnormal loss | total abnormal losses / 1 482 |
|---|---|---:|---:|
| **0.05+0.005** | 0.4 | 6 of 39 | 1 352 |
| **0.05+0.005** | **0.05** | **2 of 39** | 1 419 |
| 0.1+0.001 | 0.4 | 6 of 39 | 1 369 |
| 1+0.05 | 0.4 | 12 of 39 | 1 235 |
| 5+0.1 | 0.4 | 13 of 39 | 1 203 |
| 10+0.1 | 0.4 | **14 of 39** | 1 183 |

Giving the field **two hundred times** more thinking time (0.05 s to 10 s)
removes only 13 % of the abnormal losses, and the count is almost flat from 5 s
to 10 s. Most of them, though, were not the engines: see §8 — the runs of §5–§7
gave UCCI engines their clock in milliseconds where most of them read seconds.

**The `margin` is the setting that actually bites at these controls.** The
ladder used `time-control.margin=0.4`, which at a 0.05 s base is nine times the
clock in grace. Re-run with `margin=0.05` — grace equal to the whole budget,
which is the strictest setting that is still meaningful — the field collapses
from six clean engines to **two**:

> **Pikafish 2026-01-02** and **HaQiKi D 1.3**.

Those are the only two engines of forty that play 76 games at 0.05+0.005 with a
0.05 s grace and never lose one to a crash, a timeout or an illegal move. One is
the strongest xiangqi engine in existence; the other is a 2009 WinBoard hobby
engine by H.G. Muller that Banksia's own auto-detection refuses to recognise
(§4.2).

The strict margin also compresses the whole rating list toward zero, because
being flagged is now the dominant result: H Super falls from 1092 to 361 and
GGchess from 925 to 292. Those numbers measure clock discipline, not strength,
and that is why the ladder in §6 quotes the `margin=0.4` runs.

The six that survive 0.1 s cleanly are Pikafish, Fairy-Stockfish (both builds),
CCStockfish, a private engine — and **HaQiKi D 1.3**, which is the surprise: a 2009
WinBoard engine coming through a 0.1 s budget that H Super, GGchess and Duffish
each fail at least once. Two behaviours are worth naming:

* **SA Chess ignores the clock.** It spends ~0.3 s per move whatever it is
  given: 43 abnormal losses of 76 at 0.1 s, 33 at 1 s, 17 at 5 s. It is the one
  engine in the field that climbs steadily as the control lengthens purely
  because the clock stops catching it — 18th at 1 s, 10th at 5 s.
* **Cyclone 0.55 is not helped by time at all**: 52, 49 and 51 abnormal losses
  at 0.1 s, 1 s and 5 s. That is not slowness. Driven by hand it answers *every*
  `go` — `go time 1000 increment 100`, `go movetime 1000`, even `go depth 6` —
  in 0.00 s with a move and no `info` line, and its whole tech row is zeros
  (0 nodes, 0 NPS, depth 0.0). It is not searching. Something about how it is
  being driven leaves it returning an instant move and then dying or hanging
  later in the game, and the failure is independent of the clock. **Its Elo
  here should not be read as its playing strength** — see §6.

**A super-fast round robin is the cheapest test of protocol compatibility.**
Sent `startpos` (§1), this same field loses 408 games on illegal moves; sent the
FEN, none. Five minutes of wall clock, and the difference is unmissable.

---

## 6. Strength, from quick to long

Double round robin, 39 engines, 76 games each, 1 482 games per control, one
thread per engine, openings from `xqbig.mrbk` (`.mrbk` format, see
[mrbk-format.md](mrbk-format.md); 4 446 positions; `pair select type`
`one2games`, so both colours of a pair get the same opening). Elo is Banksia's, anchored at the field mean.

Ordered by the 10+0.1 result, the longest and most trustworthy of the six. The
**perp** column is the engine's total games lost to a perpetual — check plus
chase — across *all six* tournaments (8 892 games); a `·` means none.

| # | engine | 0.05 | 0.1 | 1+0.05 | 5+0.1 | **10+0.1** | perp |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | H Super 1.1 | 1092 | 894 | 1287 | 1248 | **1312** | · |
| 2 | Pikafish 2026-01-02 | 896 | 717 | 1365 | 1257 | **1269** | **8** |
| 3 | CCStockfish 2022-11-22 | 558 | 638 | 1187 | 1057 | **1172** | · |
| 4 | Fairy-Stockfish 051125 LB | 646 | 675 | 1011 | 1125 | **1106** | · |
| 5 | GGchess 9.00 | 925 | 810 | 790 | 921 | **1011** | **1** |
| 6 | Duffish 3 | 702 | 707 | 810 | 931 | **781** | · |
| 7 | SA Chess 1.6 | -253 | -179 | -1 | 550 | **739** | · |
| 8 | 兵河五四 Binghewusi 1.20 | 590 | 474 | 682 | 624 | **697** | **5** |
| 9 | Fairy-Stockfish 14 LB | 558 | 474 | 447 | 548 | **551** | **6** |
| 10 | 象棋精灵 XQSpirit | 429 | 390 | 448 | 586 | **440** | **1** |
| 11 | HaQiKi D 1.3 *(wb)* | 799 | 675 | 451 | 407 | **440** | · |
| 12 | ElephantEye 3.31 | 183 | 276 | 480 | 619 | **439** | · |
| 13 | 决战象棋 UFX 0.21.5 | -159 | -160 | 177 | 299 | **407** | **4** |
| 14 | 云中象 KOU | 243 | 249 | 573 | 441 | **404** | · |
| 15 | 十六人 Sixteener 1.06 | 715 | 646 | 169 | 235 | **200** | **6** |
| 16 | XQWLight 0.6 *(wb)* | 97 | 111 | 245 | 129 | **106** | **6** |
| 17 | MaxQi 4.8F *(wb)* | 335 | 390 | 65 | 26 | **87** | **3** |
| 18 | Private (HCE) | 305 | 389 | 47 | 93 | **29** | · |
| 19 | EyChessU 1.844 | -450 | -405 | -509 | -181 | **-34** | · |
| 20 | 理治棋壮 BitStronger 0.06 | -545 | -495 | -648 | -609 | **-281** | · |
| 21 | 燕子象棋 Swallow 0.9.1 | -326 | -216 | -378 | -326 | **-395** | · |
| 22 | Coony 1.04 | -308 | -355 | -472 | -568 | **-476** | · |
| 23 | ANITA 0.2 | -414 | -371 | -492 | -528 | **-477** | · |
| 24 | 象棋旋风 Cyclone 0.55 | -344 | -337 | -359 | -429 | **-517** | · |
| 25 | 思想 Thought 1.1 | -361 | -405 | -453 | -548 | **-517** | · |
| 26 | 棋妙 NymphChess 0.159 | -450 | -388 | -417 | -548 | **-518** | · |
| 27 | Jupiter 0.91 | -432 | -354 | -491 | -470 | **-537** | **1** |
| 28 | Coony 1.05 | -361 | -286 | -416 | -470 | **-558** | · |
| 29 | HIce 0.7.5 | -255 | -371 | -454 | -529 | **-558** | · |
| 30 | 棋王 King 1.07 | -378 | -389 | -510 | -529 | **-558** | · |
| 31 | ucciegg | -343 | -355 | -434 | -469 | **-559** | · |
| 32 | 饮水思缘 YSSY | -414 | -321 | -434 | -490 | **-578** | · |
| 33 | 韬略玄机 TLXJ 0.3 | -308 | -269 | -490 | -529 | **-578** | · |
| 34 | 兵临城下 BLCX 0.56 | -432 | -287 | -415 | -547 | **-578** | · |
| 35 | 棋星 QStar 3.5.5 | -451 | -494 | -530 | -608 | **-578** | · |
| 36 | 梦入神蛋 ki11egg 0.2 | -468 | -458 | -547 | -609 | **-662** | · |
| 37 | 3D Chess | -566 | -494 | -529 | -649 | **-728** | · |
| 38 | Mars 0.3 | -468 | -574 | -648 | -764 | **-752** | · |
| 39 | Lily 0.9 | -585 | -553 | -606 | -692 | **-753** | · |

Reading it:

* **The top six are the same six at every control**, in shifting order, and they
  reproduce the macOS catalogue's ordering on different hardware and a different
  opening book — the cross-check worth having. **H Super takes first place at
  10+0.1**, ahead of Pikafish by 43 Elo, which is inside the error bar; it also
  led at both 0.05 s controls. Below the top six the ordering moves by more than
  its error bars, so treat rows 7-18 as one band.
* **The error bars are ±110 to ±280 Elo.** 76 games per engine settles the broad
  ordering and nothing finer; neighbouring rows are not distinguishable.
* **The perpetual column belongs to the strong.** Forty-one games in 8 892
  were lost to a perpetual, and they are concentrated at the top: Pikafish alone
  accounts for **8** of them, all perpetual check, and ten engines account for
  every one. Only a single engine below row 17 ever commits one. See §7.
* **Speed rewards a different engine than depth.** Across the 0.05 s → 10 s
  span, Sixteener goes 715 → 200 and HaQiKi D 799 → 440, while CCStockfish goes
  558 → 1172 and Fairy-Stockfish 051125 646 → 1106. An engine with a cheap
  shallow search looks strong exactly as long as nobody is allowed to think.
* **Three engines move for reasons that are not strength.** SA Chess climbs
  18th → 10th → **7th** as the clock lengthens, purely because it stops being
  flagged (§5). BitStronger is the extreme: 36th at 5 s and **20th** at 10 s, a
  328-Elo jump — though it still loses 44 of 76 games abnormally even there, so
  what the long clock buys it is the chance to finish some games at all.
  Sixteener falls 7th → 15th the other way.
* **Cyclone's rating is not a measurement of Cyclone.** It sits between −337
  and −517 at every control and gets *worse* as the clock lengthens; it reports
  zero nodes and zero depth throughout, and loses 51 to 55 of its 76 games
  abnormally at every control alike;
  it is not searching (§5). Its reputation as a strong commercial engine is
  neither confirmed nor refuted here — the engine is simply not being driven
  into a state where it plays. That is the most interesting loose end in this
  document. (§8 explains part of it: Cyclone does not ask for milliseconds.)

---

## 7. Rule statistics: perpetual check and chase

Banksia counts the games each engine loses to a xiangqi rule, separately from
illegal moves. Drawn verdicts such as "one check one idle" belong to neither
side and are not counted.

| control | margin | games | illegal move | perpetual chase | perpetual check | total |
|---|---|---:|---:|---:|---:|---:|
| 0.05+0.005 | 0.4 | 1 482 | **0** | 2 | 2 | 4 |
| 0.05+0.005 | 0.05 | 1 482 | **0** | 1 | 2 | 3 |
| 0.1+0.001 | 0.4 | 1 482 | **0** | 2 | 4 | 6 |
| 1+0.05 | 0.4 | 1 482 | **1** | 1 | 1 | 3 |
| 5+0.1 | 0.4 | 1 482 | **0** | 7 | 7 | 14 |
| 10+0.1 | 0.4 | 1 482 | **0** | 8 | 4 | 12 |
| **all** | | **8 892** | **1** | **21** | **20** | **41** |

**Rule losses rise sharply with the control** — 4, 3, 6, 3, then 14 and 12 at
the two long ones — which is the opposite of the abnormal losses of §5, and for
a good reason: a perpetual is something an engine has to be given time to find.
At 0.05 s most games are decided by a blunder long before anyone gets to repeat
a position. **The two long controls produced 26 of the 41 perpetuals** on a
third of the games.

The balance between the verdicts also shifts with the clock: check leads at the
fast controls (Pikafish's eight all come from there), chase at the slow ones
(8 chase against 4 check at 10+0.1).

Every engine that ever lost a game to a rule, over all 8 892 games:

| engine | chase | check | total |
|---|---:|---:|---:|
| **Pikafish 2026-01-02** | 0 | **8** | **8** |
| Fairy-Stockfish 14 LB | 6 | 0 | 6 |
| 十六人 Sixteener 1.06 | 2 | 4 | 6 |
| XQWLight 0.6 *(wb)* | 2 | 4 | 6 |
| 兵河五四 Binghewusi 1.20 | 5 | 0 | 5 |
| 决战象棋 UFX 0.21.5 | 4 | 0 | 4 |
| MaxQi 4.8F *(wb)* | 0 | 3 | 3 |
| GGchess 9.00 | 0 | 1 | 1 |
| 象棋精灵 XQSpirit | 1 | 0 | 1 |
| Jupiter 0.91 | 1 | 0 | 1 |

Ten engines of forty. **The engines that break the Asian rules are,
disproportionately, ones that search well** — seven of these ten are in the top
fifteen of the rating list, and only one engine below row 17 (Jupiter, at row
27) ever commits one. That is not a paradox: a weak engine rarely reaches a
position where a perpetual is the best practical try, and an engine that finds
the repetition will take it unless it has implemented the rule forbidding it.

**Pikafish is the standout, with 8 of the 41** and every one of them a perpetual
check. It is the strongest engine in the field and the one most often
adjudicated against — the manager doing its job, not a fault in the engine.
Note that it commits none at all at 10+0.1; all eight come from the faster
controls, which fits the idea that a perpetual is a practical try reached under
time pressure rather than a considered choice.

The split between the two verdicts is real: chase is committed mostly by the
mid-field (Fairy-Stockfish 14, Binghewusi, UFX — 15 of the 21 chases between
them, and no checks at all), while check belongs to Pikafish and the two
WinBoard engines. Only Sixteener and XQWLight commit both in quantity.

The single illegal move in 8 892 games is XQWLight, a WinBoard engine, at
1+0.05 — unrelated to §1, which was UCCI-only.

**All 41 of these games — the complete set, every perpetual check and perpetual
chase across all six tournaments — are in
[xiangqi-perpetuals.pgn](xiangqi-perpetuals.pgn)**, extracted from the six
source PGNs by matching
`[Termination "perpetual chase"]` / `[Termination "perpetual check"]`. Each
game carries two added tags, `[Tournament ...]` naming which of the six it
came from and `[Control ...]` its time control and margin, since `Board` and
`Round` numbers repeat across the six source files and would otherwise be
ambiguous once combined. The per-control and per-verdict counts in the
extracted file match this section's tables exactly (2+2, 1+2, 2+4, 1+1, 7+7,
8+4 chase+check by tournament; 21 chase, 20 check, 41 total).

---

## 8. The UCCI time unit, and what it did to §5–§7

UCCI's unit of time is the **second**. Milliseconds are an opt-in
(<http://www.xqbase.com/protocol/cchess_ucci.htm>, `option usemillisec`): unless
the engine reports `option usemillisec`, the interface gives times in seconds;
if it does, the interface switches millisecond mode on with
`setoption usemillisec true`. Only ElephantEye, EyChessU and ki11egg of this
field declare it.

The runs of §5–§7 were made with a build that sent milliseconds to every UCCI
engine, so the 20 xqbase engines without that option believed they had 1000
times their clock and lost on time. An engine log of BitStronger at 1+0.05:

```
BS< go time 1000 increment 50 opptime 1000 oppincrement 50
BS> info depth 5 score -54
banksia-xq> Timeleft for BS: 1.00, used: 1.84
BS< stop
```

Banksia follows the specification (`UciEngine::ucciUsesMillisec()`, `ucciTime()`,
`sendOptions()` in `src/player/uciengine.cpp`): milliseconds and
`setoption usemillisec true` for an engine that declares the option, whole
seconds (never 0 while the clock runs) for the others, for `go time` and for the
UCCI form of a fixed move time. A 45-engine double round robin at 1+0.05 (1980
games, Ryzen 9 9950X3D), both ways:

| | games lost on time (`Total timeout`) | engines with no abnormal loss (`#fails` empty) |
|---|---:|---:|
| milliseconds to every UCCI engine | 1439 | 17 of 45 |
| seconds unless `usemillisec` | **434** | 23 of 45 |

YSSY, Thought, King and 3D Chess rose by 820-870 Elo each (from about -690 to
+140..+190), into the middle of the table. So read the abnormal-loss counts of
§5 and the lower half of §6 as an upper bound. What is left is engine behaviour
that no unit fixes: BitStronger spends ~6 s per move whatever it is told,
EyChessU ~1.7 s, SA Chess ~0.25 s (all fine at 10+0.1), and the three WinBoard
engines lose with **FEN** openings because they ignore the start position (they
play whole games with move-list openings).

### Open issues the field found

| # | issue | where |
|---|---|---|
| 1 | **WinBoard engines were not auto-detected.** The `wb` attempt is made and gets 49 s, then rejects a working engine. `proto=wb` drives the same binary perfectly | §4.2; workaround is a hand-written catalogue entry |
| 2 | **Engine names in GBK are stored unchanged**, putting invalid UTF-8 into `xqengines.json` and mangling five engines' names | §4.3 |
| 3 | `-u` blocks forever on a prompt when stdin is closed | §4.1; workaround is `-yes` |
| 4 | Under concurrency on Windows, the resume file rename races: `Error: cannot move ...\\banksiaxqplaying.json.tmpNNNN.NN into place at ...\\banksiaxqplaying.json`. Note the doubled separator in the path. It does not stop the tournament, and `base.resumable=false` does not suppress it | |
| 5 | **Cyclone 0.55 never searches under Banksia** — it answers every `go` in 0.00 s with no `info` line, reports zero nodes at every control, and loses 51 of 76 games abnormally. Driven by hand it behaves the same way, so this may be the engine rather than the manager | §5/§6 |

---

## 9. Reproducing this

```bat
:: 1. the field -- 40 engines, one folder each, book/data beside the exe,
::    all under C:\xq\engines

:: 2. detect. -yes matters: without it -u waits on a prompt forever
banksia-xq -u -yes -d C:\xq\engines -c 4

:: 3. add the three WinBoard engines by hand ("protocol": "wb"), §4.2

:: 4. point the tournament at the .mrbk book
::    openings.books += { "type":"mrbk", "mode":true,
::                        "path":"C:\\xq\\books\\xqbig.mrbk",
::                        "maxply":12, "top100":20 }

:: 5. run a control
banksia-xq -t xqtour.json -yes ^
  -set time-control.mode=standard -set time-control.time=1 ^
  -set time-control.increment=0.05 -set time-control.moves=0 ^
  -set base.games-per-pair=2 -set base.concurrency=14 ^
  -set override-options.base.mode=true -set override-options.base.threads=1 ^
  -set logs.pgn.mode=true -set logs.pgn.path=t2-quick.pgn -v off
```

The six tournaments are `t0-ultra` (0.05+0.005), `t0-strict` (the same at margin
0.05), `t1-fast`, `t2-quick`, `t3-long` and `t4-vlong` (10+0.1).

The `perp` column is produced, not transcribed: a script parses each
tournament's "Rule violations" table and sums per engine, which is also how the
totals in §7 are checked against the per-tournament `all ---` rows.

[xiangqi-perpetuals.pgn](xiangqi-perpetuals.pgn) was produced from the six
tournaments' PGNs by keeping every game whose `[Termination]` is
`perpetual chase` or `perpetual check`, in the order of the tournament list
above: grep each `.pgn` for the two `Termination` values, keep the whole game
block from its `[Event` line to the next, add `[Tournament ...]` and
`[Control ...]` tags for provenance, concatenate.
