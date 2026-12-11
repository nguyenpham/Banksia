# Xiangqi engine roundup — everything findable, one place

A superset list of xiangqi engines beyond the field Banksia was tested with,
for anyone planning a testing pass across Linux/macOS/Windows (including GPU).
**This page is only the roundup** — nothing in §3–§6 has been downloaded,
built, or run. The engines that were tested are in
[xiangqi-engine-catalogue.md](xiangqi-engine-catalogue.md) (§1 the eleven
engines in the field; §2 a GitHub "looked at, not obtained" table; §3 a
SourceForge sweep: 33 projects, one usable engine, BitStronger) and
[xiangqi-engines-on-windows.md](xiangqi-engines-on-windows.md) (the
xqbase.com engines).

Searches (GitHub topics, GitHub web search, plain web
search, both English and Chinese terms): `xiangqi` and `chinese-chess`
GitHub topic pages, `chinese-chess-engine` topic page, "xiangqi engine
github", "xiangqi UCI chinese chess open source", "象棋引擎 UCCI 开源
github", "中国象棋引擎 github UCI 源代码", "chinese chess engine neural
network AlphaZero github MCTS", "xiangqi engine rust OR go OR java github",
"github xiangqi engine student project", "Cyclone 旋风 象棋 引擎 github OR
Mingshou 象棋名手 github OR BugChess github", plus direct fetches of the
`xqbase` GitHub org and a couple of promising individual repos for detail.
Not exhaustive — GitHub's own search surfaces different repos on different
days — but broad.

---

## 1. Already in the field (11) — see catalogue §1

Pikafish, Fairy-Stockfish (both tags), H Super, Duffish, CCStockfish,
GGchess/NewGG, ElephantEye, BitStronger, and a private engine (HCE + NNUE). Built,
playing, detected by `banksia-xq -u` with no hand correction.

## 2. Already catalogued as a candidate, not obtained — see catalogue §2-3

Pikafish-HCE, GGzero (no public weights, see catalogue §2), ElephantArt, Chameleon, wukong-xiangqi,
ChineseChessEngine, moonfish, Tsito 0.8.4 (builds, but speaks only CXBoard's
own dialect, not UCI/UCCI/WinBoard — undrivable), plus 32 other SourceForge
projects that turned out to be GUIs, unrelated software, or dead ends.

---

## 3. Newly found

### 3.1 GPU / neural-network engines

All of
these need a trained network to be worth anything, the same caveat that
sank GGzero — check weight availability before spending build effort.

| project | URL | what it is | notes |
|---|---|---|---|
| **px0** | <https://github.com/official-pikafish/px0> | UCI xiangqi engine playing via neural nets from the **PikaXiangqiZero** project; lc0-style architecture. | Found while chasing GGzero, not by the searches above. CUDA (+cuDNN), DirectML, ONNX (cpu/cuda/trt/rocm/dml), SYCL (AMD/Intel, experimental), Metal (Apple), CPU via CBLAS. Build: meson + ninja, C++20. **Weights published at px0.org**, not a private group — the credible GPU candidate. Not yet fetched or built. |
| **BetaElephant** | <https://github.com/milkpku/BetaElephant> | MCTS + policy/value DNNs (trained via supervised + reinforcement learning), UCCI. | C++ engine, Python training, **TensorFlow C++ API** required to load trained models. MIT license. Build: `mcts-xboard/` → `./compile`. Some components marked "under development" in the repo; no Elo/results published that this search surfaced. |
| **ChineseChess-AlphaZero** | <https://github.com/NeymarL/ChineseChess-AlphaZero> | AlphaZero/AlphaGo Zero methods for Xiangqi — self-play worker + optimisation worker. | Python. 1.2k stars, the most popular of this group. Needs self-play training or a published model to be strong; check the repo's releases/wiki for a downloadable model before assuming one exists. |
| **icyChessZero** | <https://github.com/bupticybee/icyChessZero> | Chinese chess AlphaZero program. | Jupyter Notebook — unusual packaging for something meant to run as an engine; check whether it exposes a UCI/UCCI entry point at all before counting it as drivable by Banksia. 421 stars. |
| **alphazetacchess** | <https://github.com/v-azhu/alphazetacchess> | "alpha zeta chinese chess" — built incrementally from a rule-correct game toward search + NN hybrid. | Early-stage per its own description; check current state before relying on it. |
| CCZero (SourceForge) | <https://sourceforge.net/projects/cczero-zero.mirror/> | Already in catalogue §3 — Windows `.7z` GPU/CPU builds plus a selfplay/UCI-client source tarball. | Listed again here only because it belongs next to the other GPU candidates; not new. |

### 3.2 Traditional (non-neural) engines, open source, not yet in either list

| project | URL | language | protocol | notes |
|---|---|---|---|---|
| **harmless** | <https://github.com/timebug/harmless> | C | UCCI | 117 stars. Bundled as a submodule in `bigbowl99/ChineseChess-engines` (below) alongside ElephantEye, BitStronger, MRSD2, mars — so that repo is a useful second source for build fixes on old engines. |
| **elephantfish** | <https://github.com/bupticybee/elephantfish> | Python | unclear (name references the classic "sunfish" 111-line chess engine lineage) | 277 stars, "a 124-line Chinese chess engine". Likely a standalone script, not a UCI/UCCI process — check before assuming Banksia can drive it. |
| **godogpaw** | <https://github.com/hmgle/godogpaw> | Go | UCCI | 8 stars. Small, but a genuine second Go-language UCCI engine (the field has none yet). |
| **cchess** | <https://github.com/lshwayne96/cchess> | Java | unclear | "Chinese Chess engine with AI", 7 stars. Protocol not confirmed by this search — check before use. |
| **lingine** | <https://github.com/tuasananh/lingine> | Rust | **UCI**, explicitly | Bitboard move generation, Negamax + alpha-beta. A genuine UCI-speaking Rust engine — worth an early look since UCI needs no protocol translation. |
| **xiangqi_rust** | <https://github.com/hezhaoyun/xiangqi_rust> | Rust | unclear | Bitboard, NegaMax, alpha-beta, Zobrist hashing, transposition table — described as a learning project that grew into "a capable Xiangqi AI". Check for a UCI/UCCI front-end before assuming Banksia can drive it. |
| **x7** | <https://github.com/zyk17/x7> | Rust + Python | described as a "UCI engine" | Found via a search snippet only; not independently verified. |
| **xiangqigame** | <https://github.com/duanegoodner/xiangqigame> | C++ (Python CLI wrapper) | unclear, likely none (Python-wrapped, not a standalone process) | Minimax + alpha-beta. The Python wrapper suggests it is meant to be driven as a library, not launched as a UCI/UCCI subprocess — check before counting it as drivable. |
| **HyperLitikBot/XiangqiChess** | <https://github.com/HyperLitikBot/XiangqiChess> | unclear | described as "UCI xiangqi engine" | Found via search snippet only; not independently verified. |
| **XiangqiChess (ChineseChessAI)** | <https://github.com/dengl11/ChineseChessAI> | JavaScript | none apparent | A CS221 class project. Almost certainly not drivable as a subprocess engine; listed for completeness only. |
| **PikaCat-OuO/ChineseChess** | <https://github.com/PikaCat-OuO/ChineseChess> | C++ (Qt GUI + engine) | unclear | Personal project combining a Qt interface with its own AI engine; whether the engine half exposes UCCI separately from the GUI is unconfirmed. |
| **StevenBaby/chess** | <https://github.com/StevenBaby/chess> | Python (PySide GUI) | UCCI (drives an external engine) | This is a **GUI that drives a UCCI engine**, not an engine itself — listed because the README surfaced it as a UCCI-related hit; re-check before counting it as a test subject. |
| **xqbase/xqwlight** | <https://github.com/xqbase/xqwlight> | JavaScript (also has C++/Java/ActionScript ports per its own description) | unclear, likely none as shipped (an "algorithm", not necessarily a UCI/UCCI binary) | The **canonical upstream repo** for XQWLight — the `XQWLight.exe` in the xqbase.com archive (WinBoard protocol, see [xiangqi-engines-on-windows.md](xiangqi-engines-on-windows.md)) may or may not trace back to this exact source; worth cross-checking. `xqbase`'s only two Xiangqi repos are this and `eleeye` — everything else in that org (`coyote`, `tuna`, `ddns`, `metric`, `util`, `jswin`) is unrelated infrastructure/tooling, and `chess` (Java ME / Flash, last updated 2016) is a mobile/web chess client, not an engine. |
| **bigbowl99/ChineseChess-engines** (mirror: `yytdfc/ChineseChess-engines`) | <https://github.com/bigbowl99/ChineseChess-engines> | — (a collection, not one engine) | — | Not itself an engine — a curated bundle of ElephantEye, BitStronger, MRSD2 (ki11egg 0.2), mars, and harmless (as a submodule), "modified to support Linux compilation... encoding standardised to UTF-8 where needed." Useful as a **second source with Linux build fixes** for old engines (mars and MRSD2/ki11egg both failed or were skippable on the original build attempt per catalogue §3 — this repo's patches might unblock them). |

### 3.3 GUIs and platforms that bundle or drive engines (not engines themselves)

Listed because a couple of them are the only lead found on
otherwise-undocumented closed engines, and because the "public-Xiangqi"
family keeps recurring across searches:

| project | URL | why it's here |
|---|---|---|
| **imbatony/electorn-chinese-chess** (飞将象棋) | <https://github.com/imbatony/electorn-chinese-chess> | Electron GUI bundling **four** engines: ElephantEye (already have it), **Cyclone (旋风)**, **GGchess (佳佳)** (already have it as NewGG), and **Sachess (南奥)** (already have it as SA Chess). Confirms Cyclone binaries circulate bundled into GUIs even though there is no standalone public release — worth extracting from this repo if Cyclone stays otherwise unobtainable (§4 below). Its own README says it is Windows-only "due to engine limits." |
| **public-Xiangqi** (three forks: `10Pastore`, `egBean`, `sojourners`) | e.g. <https://github.com/sojourners/public-Xiangqi> | "A cross-platform chess interface program that supports uci and ucci protocol engines" — a GUI/interface layer, 349 stars on the most-starred fork. Not an engine, but a candidate test harness alongside Banksia/cutechess-cli if any engine misbehaves against both. |

---

## 4. Closed-source / commercial — confirmed to exist, no GitHub source

Catalogue §2 already names these as "the real gap." Where they actually live:

* **Cyclone / 象棋旋风** — official site **<http://www.ccyclone.com>**
  (download page at `ccyclone.com/download.html`). A search
  snippet describes an updated **cyclone-nn** variant
  supporting multiple rule sets. Debuted 2006; UCCI Chinese Chess Engine
  League champion multiple times (2008 world, 2007/2010/2017/2019 national,
  per the same snippet — **unverified beyond the search result; re-check on
  the official site before quoting these as fact**).
  [xiangqi-engines-on-windows.md](xiangqi-engines-on-windows.md) plays a
  Cyclone build from xqbase.com.
  No GitHub source; the only *binary* lead found is bundled inside
  `imbatony/electorn-chinese-chess` above.
* **Mingshou / 象棋名手** — a trial binary (`Xqmseng.exe`) is referenced in
  forum/download-site posts alongside GGchess and Cyclone as one of "three
  high-level UCI Chinese chess engines." No official site or GitHub source
  surfaced.
* **BugChess** — no GitHub repository, official site, or download lead
  surfaced by any search. Still the least-documented of
  the three; may need a more targeted Chinese-language search or may simply
  not have a public presence at all.

---

## 5. Platform coverage, at a glance (unverified claims, for triage only)

Not measured — read from each project's own description, the same caution
as everywhere else in this doc. Useful only to decide what to try first on
which OS:

* **Portable source, should build anywhere with a compiler**: harmless (C),
  elephantfish (Python), godogpaw (Go), cchess (Java), lingine (Rust),
  xiangqi_rust (Rust), x7 (Rust/Python), xiangqigame (C++/Python), px0
  (C++20, meson — explicitly cross-platform: CUDA/DirectML on Windows,
  Metal on Apple, ONNX/CBLAS elsewhere).
* **Needs a GPU stack specifically**: px0 (CUDA or DirectML or ROCm/SYCL),
  BetaElephant (TensorFlow C++), ChineseChess-AlphaZero and icyChessZero
  (Python/likely needs a training-capable GPU for anything beyond a toy
  model), CCZero (Windows `.7z` GPU builds already exist per catalogue §3).
* **Windows-only by its own README**: electorn-chinese-chess (because of its
  bundled closed engines, not the Electron shell itself).
* **Unclear / not yet checked**: everything else in §3.2's "protocol"
  column marked "unclear" — that column is exactly the list of things a
  `banksia-xq -u` probe would resolve fastest.

---

## 6. Candidates worth trying first (not decided, just surfaced)

In rough order of "most likely to be worth the build effort first":

1. **px0** — real GPU path, real weights, active maintainer (Pikafish team).
   The obvious next step for a GPU engine.
2. **lingine** — explicitly UCI, Rust, no protocol-translation risk.
3. **godogpaw** — UCCI, Go, small enough to build-and-probe in minutes.
4. **BetaElephant** — real weights-trained MCTS+DNN engine, MIT-licensed,
   if the TensorFlow C++ dependency is acceptable.
5. **bigbowl99/ChineseChess-engines**'s Linux patches — worth diffing
   against the original sources before re-attempting mars or MRSD2/ki11egg,
   which the original SourceForge sweep (catalogue §3) could not get
   building on a modern toolchain.
6. Everything in §3.2 marked "unclear" protocol — a five-minute
   `banksia-xq -u` run each would turn "unclear" into a real verdict.
7. **electorn-chinese-chess**'s bundled Cyclone binary, if Cyclone's own
   site turns out not to offer a plain download — extracting an engine
   binary out of an Electron app's resources is more work than a release
   page, so try the official site first.
