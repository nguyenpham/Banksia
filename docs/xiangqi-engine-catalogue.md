# A catalogue of Xiangqi engines, and which of them Banksia can drive

Everything found on GitHub and SourceForge, with its URL, what it turned out to
be, and whether it reached the board. The point is not the list — it is that
**"a Xiangqi engine" and "something a tournament manager can drive" are not the
same set**, and the difference is most of the work.

Measured on Apple Silicon (macOS, arm64). The binaries are not part of
Banksia: they are not ours to redistribute and several are tens of megabytes of
neural network.

---

## 1. In the field: eleven engines Banksia drives

All eleven are detected by `banksia-xq -u` with no hand correction, and all
eleven play. Protocol and notation are what detection reported; the notation
column was independently confirmed by asking each engine directly.

| engine | source | protocol | ranks | letters | `d`? |
|---|---|---|---|---|---|
| **Pikafish** dev-20251103 | <https://github.com/official-pikafish/Pikafish> | uci | 0-9 | n/b | yes |
| **Fairy-Stockfish** 130926 | <https://github.com/fairy-stockfish/Fairy-Stockfish> | uci **+ucci** | **1-10 / 0-9** | n/b | yes |
| **Fairy-Stockfish 14** | same repo, tag `fairy_sf_14` | uci **+ucci** | **1-10 / 0-9** | n/b | yes |
| **H Super** 1.1 | <https://github.com/huangyitang123/hsuperchange> | uci **+ucci** | 0-9 | n/b | yes |
| **Duffish** 3 | <https://github.com/lxsgx23/Duffish> | uci **+ucci** | 0-9 | n/b | yes |
| **CCStockfish** 20221122 | <https://github.com/leedavid/CCStockFish> | uci | 0-9 | n/b | yes |
| **GGchess** 13092026 | <https://github.com/leedavid/NewGG> | uci | 0-9 | — | **no** |
| **ElephantEye** 3.31 | <https://github.com/xqbase/eleeye> | **ucci only** | 0-9 | — | **no** |
| **BitStronger** 0.06 | <https://sourceforge.net/projects/bitstronger/> | **ucci only** | 0-9 | — | **no** |
| **Private** (HCE) | a private test engine | uci | 0-9 | **h/e** | yes |
| **Private** (NNUE) | the same, with a network | uci | 0-9 | **h/e** | yes |

Two newer Pikafish builds are both detected by `-u` as uci with 0-9 ranks, like the
dev-20251103 build above: **Pikafish 2026-09-06** (the latest official release) and **Pikafish
dev-20260923-b562d6ae** (the latest development build). They need a **different net** from dev-20251103 —
50.7 MB, architecture (62083, 1024, 32, 32, 1), against 38.6 MB (17280, 2560, 15, 32, 1) — and each
generation refuses the other's, while all of them look for `pikafish.nnue`. So each build sits in its
own folder with its own net; a catalogue entry's working folder is that folder. `-u` follows
**symbolic links** when it scans a folder.

Three engines have no `d` command and are detected through the depth-1 search
fallback instead — and they are spread across both protocols, which is what
makes them worth having: ElephantEye and BitStronger on ucci, GGchess on uci.

### How each was obtained

* **Pikafish** — built for arm64 from source.
* **Fairy-Stockfish, Fairy-Stockfish 14** — `make ARCH=apple-silicon largeboards=yes`.
* **H Super** — no source in the repo, but `HSuper1.1.zip` on the release page
  ships a native **`hsuper-mac`** alongside the Windows builds. x86_64, runs
  under Rosetta.
* **Duffish** — built from source; net `xiangqi-agg20260512.nnue` out of `Duffish3.zip`.
* **CCStockfish** — **must be built at the `20221122` tag**. A build of current
  master rejects the released `entry.nnue` ("network file was not loaded
  successfully") because the format moved on. The net is inside `Release.rar`,
  and macOS needs no rar tool: `bsdtar` reads it through libarchive.
* **GGchess** — `make ARCH=arm64`. It is often taken for closed source,
  circulating as a Windows binary. **It is not** — it is `leedavid/NewGG`, by the author of CCStockfish, and its Makefile
  already carries an arm64 path.
* **ElephantEye** — one `g++` line, as its own README describes.
* **BitStronger** — from SourceForge; see §3.

---

## 2. GitHub: what else is there

| project | URL | verdict |
|---|---|---|
| Pikafish-HCE | <https://github.com/skystarspython/Pikafish-HCE> | builds and runs; a Pikafish fork with the hand-crafted eval. Not added — it duplicates Pikafish's protocol and notation exactly, so it tests nothing new. |
| GGzero / 佳佳象棋 | <https://github.com/leedavid/leela-chess-to-Chinese-Chess> | AlphaZero-style, needs a GPU and a network. Not attempted, even with a GPU (RTX 3060 Ti) at hand: the source (GPL-3.0) is there and would build, but there is **no public trained network**. Every v10.x release (the CUDA/AlphaZero-style engine, as opposed to the earlier traditional-eval `v0.72` whose asset is literally `NewGG.exe` — already have that as GGchess, §1) has *no release assets at all*; the `v10.90cuda10` release note says, citing the GPL, that the software is no longer given out publicly, private/internal use only, distributed through a QQ group (`779375937`) instead. A GPL source clone with a randomly-initialised network is not a working engine. **`official-pikafish/px0`** — same lc0-style approach (CUDA/cuDNN/DirectML/ONNX backends, meson+ninja), actively maintained by the Pikafish team, weights published at px0.org rather than a private group — looks like the real path to "a GPU neural xiangqi engine on this machine", but was not pursued. |
| ElephantArt | <https://github.com/CGLemon/ElephantArt> | builds (CMake). A research NN engine; excluded. |
| Chameleon | <https://github.com/leedavid/Chameleon> | Stockfish-derived UCI xiangqi engine; not attempted. |
| wukong-xiangqi | <https://github.com/maksimKorzh/wukong-xiangqi> | didactic engine, no engine binary target in the repo layout. |
| ChineseChessEngine | <https://github.com/nqviet/ChineseChessEngine> | Visual Studio project only, no portable build. |
| moonfish | <https://github.com/walker8088/moonfish> | Python; not attempted. |
| Duffish, HSuper, CCStockfish, NewGG, eleeye, Fairy-Stockfish, Pikafish | see §1 | in the field |

Commercial engines — **Cyclone (旋风)**, **Mingshou (象棋名手)**, **BugChess** —
remain the real gap. They are distributed through Chinese-language
sites rather than public release pages.

---

## 3. SourceForge: what a full sweep turns up

Searched across `xiangqi`, `chinese chess`, `ucci`, `xqwizard`, `elephant chess`,
`co tuong` and `cchess`, over the mac/linux/windows directories: **33 distinct
projects**. Almost none of them is an engine.

### The ones that matter

| project | URL | outcome |
|---|---|---|
| **bitstronger** | <https://sourceforge.net/projects/bitstronger/> | **BitStronger 0.06** — a genuine native UCCI engine. Source is in `bitstronger_0.06-win32-i386-bin_src_docs.rar`; builds on arm64 with one `g++` line. **In the field.** The project page says it moved to <https://github.com/sswv/bitstronger>. |
| **xqwizard** | <https://sourceforge.net/projects/xqwizard/> | The XQWizard GUI, Qianhong, and **ElephantEye 3.15 source** (`eleeye.tar.gz`) — older than the 3.31 already built from GitHub, so not used. Also XQWizard Light source, a teaching engine. |
| **xiangqi-engine** | <https://sourceforge.net/projects/xiangqi-engine/> | **Tsito 0.8.4** — a real engine, builds cleanly with `./configure && make`. But see below. |
| **ki11egg** | <https://sourceforge.net/projects/ki11egg/> | MRSD 0.2 ("Chinese Chess with strong AI"). Source downloads; the build fails on a modern toolchain (2000s-era C++). Not pursued. |
| **cczero-zero.mirror** | <https://sourceforge.net/projects/cczero-zero.mirror/> | CCZero — Windows `.7z` GPU/CPU builds plus a selfplay/UCI-client source tarball. Needs a GPU stack; not attempted. |
| **aigochess** | <https://sourceforge.net/projects/aigochess/> | Windows binaries only, built on the western "faile" engine. Not a xiangqi UCCI engine. |
| **uccilerator** | <https://sourceforge.net/projects/uccilerator/> | Described as "a Chinese chess engine using UCCI protocol" — the most promising name in the whole sweep. **It has no released files**; the code is in SVN, and SourceForge's code browser is behind a Cloudflare challenge that returns 403 to a script. Not retrievable here. |
| **c2hess** | <https://sourceforge.net/projects/c2hess/> | "Deeper — Chinese Chess". No released files; CVS only. |
| **palmxq** | <https://sourceforge.net/projects/palmxq/> | Palm OS. |

### Tsito: an engine that is not a *usable* engine

Worth its own note, because it is the clearest case of the distinction this
document is about. Tsito 0.8.4 builds, plays, and prints a proper board — using
the **`h`/`e`** letter set and 0-9 ranks:

```
 9 r---h---e---a---k---a---e---h---r
 ...
 0 R---H---E---A---K---A---E---H---R
   a   b   c   d   e   f   g   h   i
```

But it speaks neither UCI nor UCCI, and its only machine protocol is
`-cxboard` — the dialect of **CXBoard**, itself a SourceForge project
(<https://sourceforge.net/projects/cxboard/>). In that mode it rejects
`protover 2` and does not answer `new` or `go`, so Banksia's WinBoard path
cannot drive it either.

Banksia handles it the right way: `-u` probes it, gets nothing usable, and
reports

```
  not an engine: .../tsito
All engines / executable files are checked, finishing! Total engines: 0
```

in 26 seconds, rather than hanging on a program that answers no handshake.

### The other 24 projects

GUIs, games, servers and unrelated software that the search terms happen to
match: `adaptive-chinese-chess`, `aichinesechess`, `bluedjgame`, `cchess`,
`chessd`, `chessol`, `chinesechese`, `chinesechess`, `chschess`, `cxboard`
(a GUI), `darkchess` (banqi, a different game), `divgen`, `fourchess`,
`gcompris`, `jp-cchess`, `linkfive` (gomoku), `mychinesechess`,
`nimzo-3d-chess-gui`, `openuci` (western chess), `r-c`, `sasuketiimer`,
`xiangqi-chess`, `xiangqi` (an online league), `xqxml` (an XML standard).

**SourceForge yielded exactly one engine the field did not already have.** That
is worth knowing before anyone repeats the search: the living Xiangqi engine
work is on GitHub, and SourceForge is largely an archive of 2000s-era GUIs.

---

## 4. Downloading from SourceForge, since it fights back

Neither `curl -L` on `/download` nor `downloads.sourceforge.net` returns a file
to a script — both give a two-byte body or an HTML interstitial, and `urllib`
is refused outright where `curl` is served. The interstitial does carry the real
link, in a `data-release-url` attribute with a signed `ts=` token:

```python
page = curl("https://sourceforge.net/projects/%s/files/%s/download" % (project, path))
url  = html.unescape(re.search(r'data-release-url="([^"]+)"', page).group(1))
curl(["-o", out, url])
```

That two-step fetch is what actually retrieves the archives.

---

## 5. The field, played

An eleven-engine round robin, 110 games, from the pristine auto-detected
catalogue with no hand correction:

```
games=110  illegal moves=0  timeouts=21  crashes=1
```

**No illegal moves** is the result that matters here: it is what a wrong
notation would produce, and every engine's was right.

```
  1. H Super 1.1                     +774      7. Fairy-Stockfish 14 LB    -142
  2. Pikafish dev-20251103           +725      8. Fairy-Stockfish 130926   -219
  3. CCStockfish 20221122            +538      9. Private (HCE)            -469
  4. Duffish 3                       +318     10. Private (NNUE)           -673
  5. ElephantEye                      +85     11. BitStronger 0.06         -947
  6. GGchess 13092026                 +11
```

The top four reproduce the order of a separate 1,320-game run on different
hardware. ElephantEye and GGchess place higher here than there, which is what
20 games per engine and ±210 Elo error bars will do.

### The two engines that cannot finish a game

Twenty of the twenty-one timeouts are **BitStronger**, and all of them are the
engine. It answers the UCCI handshake, is detected correctly, and plays its
opening move — then, standalone with no Banksia in the picture, it returns two
`bestmove`s and hangs on the third search. Under a clock it also searches past
its budget and does not answer `stop`. Neither `depth=` nor `st=` rescues it.
So it is in the field as a **detection** subject, not as an opponent.

The single crash is **GGchess**, whose position-specific SIGBUS is documented in
[xiangqi-book-and-engines.md](xiangqi-book-and-engines.md).

Banksia's part is right in both cases: it notices the overrun, sends `stop`,
adjudicates, and carries on with the tournament.

---

## 6. What the field is for

Detection and notation results are in
[xiangqi-book-and-engines.md](xiangqi-book-and-engines.md) §5, along with the
exhaustive synthetic sweep and the defects the exercise found.
