# Examples

Working examples of running Banksia, from a two-engine match to a full
tournament, plus the JSON files that describe the same thing on disk.

Everything here was run against the current build. Where an example names an
engine, substitute your own path — `engines/stockfish` is not shipped.

**Files in this folder**

| file | what it is |
|---|---|
| [`quick.json`](quick.json) | the smallest tournament worth writing down |
| [`tour.json`](tour.json) | a full tournament, every block annotated |
| [`sprt.json`](sprt.json) | an SPRT test between two engines |
| [`engines.json`](engines.json) | the engine catalogue the three refer to |

---

## Part 1 — the command line

Banksia accepts a whole tournament as arguments, in the spelling cutechess-cli
uses. Nothing below needs a JSON file.

### The simplest thing that works

Two engines, one game, ten seconds plus a tenth per move:

```bash
banksia -engine cmd=./stockfish -engine cmd=./crafty -each tc=10+0.1
```

`-each` applies to every engine; `-engine` introduces one. Names default to the
executable's filename, so the standings will say `stockfish` and `crafty`.

### Name them, play more, use the machine

```bash
banksia -engine cmd=./stockfish name=SF \
        -engine cmd=./crafty   name=Crafty \
        -each tc=10+0.1 \
        -games 2 -rounds 50 -concurrency 4 \
        -pgnout games.pgn
```

`-games 2` is the games per pairing and `-rounds 50` multiplies it, so this is
100 games. `-games 2` with the default colour swapping means each pairing plays
one game each way, which is what you want for almost everything.

### Engine options, and different clocks per engine

```bash
banksia -engine cmd=./sf-master name=master option.Hash=256 option.Threads=1 \
        -engine cmd=./sf-patch  name=patch  option.Hash=256 option.Threads=1 \
        -each tc=30+0.3 -games 2 -rounds 200 -concurrency 8 -pgnout patch.pgn
```

`option.NAME=VALUE` sets a UCI or WinBoard option on that engine only. To give
one side a handicap, put `tc=` on the engine rather than on `-each`:

```bash
banksia -engine cmd=./strong name=Strong tc=30+0.3 \
        -engine cmd=./weak   name=Weak   tc=60+0.6
```

### Limits other than a clock

```bash
banksia -engine cmd=./a name=A -engine cmd=./b name=B -each st=0.5     # 0.5s per move
banksia -engine cmd=./a name=A -engine cmd=./b name=B -each depth=8    # fixed depth
```

A per-move limit wins over a clock, as in cutechess. `nodes=` is accepted and
then refused with a message: the core has no node-limited mode, and playing at
some other limit silently would be worse.

### Openings

```bash
banksia -engine cmd=./a name=A -engine cmd=./b name=B \
        -each tc=10+0.1 -games 2 -rounds 500 \
        -openings file=books/8moves.epd format=epd order=random plies=8 \
        -srand 20260911 \
        -pgnout games.pgn
```

`-srand` fixes the seed so a run can be repeated; without it the seed is random
and printed at startup so you can put it back.

`-book` is Banksia's own spelling of the same idea, but it is **not an alias**
despite what `-h` says — it takes different parameter names:

```bash
banksia ... -book file=books/8moves.epd type=epd maxply=8 top100=20
```

`type` rather than `format`, `maxply` rather than `plies`, and `top100` (the
percent of top moves to choose among, 0 meaning always the best) has no
cutechess equivalent. Use `-openings` for a cutechess script and `-book` when
you want `top100`.

### Ending games early

```bash
banksia -engine cmd=./a name=A -engine cmd=./b name=B \
        -each tc=10+0.1 -games 2 -rounds 500 \
        -resign movecount=4 score=600 twosided=true \
        -draw movenumber=40 movecount=8 score=10 \
        -maxmoves 200 \
        -tb /path/to/syzygy -tbpieces 6
```

Adjudication changes results, so keep these settings identical across runs you
mean to compare.

### Is the patch stronger? (SPRT)

```bash
banksia -engine cmd=./sf-master name=master \
        -engine cmd=./sf-patch  name=patch \
        -each tc=10+0.1 option.Hash=128 option.Threads=1 \
        -games 2 -rounds 5000 -concurrency 8 \
        -openings file=books/8moves.epd order=random plies=8 \
        -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05 \
        -pgnout sprt.pgn
```

The test stops as soon as it can decide, so `-rounds` is only an upper bound.
It compares exactly two engines and scores game *pairs*, which is why
`-games 2` with swapped colours is not optional: an opening's bias then lands in
both halves of a pair and cancels inside the observation.

### Xiangqi

`banksia-xq` takes everything above, plus one engine parameter of its own for
the rank numbering the engine expects:

```bash
banksia-xq -engine cmd=./engine-a name=A proto=wb rankfrom1=true \
           -engine cmd=./engine-b name=B proto=wb \
           -each tc=10+0.1 -games 2 -rounds 20 -concurrency 4
```

`rankfrom1=false` is the default (ranks 0-9, as UCCI numbers them); `true` means
1-10. There is a matching `charset=auto|1|2` for the piece letters -- `1` writes
`n`/`b`, `2` writes `h`/`e`, and `auto`, the default, leaves Banksia on its own
set:

```bash
banksia-xq -engine cmd=./engine-a name=A proto=wb rankfrom1=true charset=2 \
           -engine cmd=./engine-b name=B \
           -each tc=10+0.1
```

`banksia-xq -u -d DIR` detects the protocol and the rank numbering per engine
and records them, so both are usually already right in `engines.json`. A UCCI
engine ignores both and says so. See
[xiangqi notations](../docs/xiangqi-notations.md) for the whole picture,
including why the letters are reported but not detected.

### Other formats

```bash
banksia ... -tournament swiss rounds=7          # Swiss
banksia ... -tournament knockout                # single elimination
banksia ... -gauntlet players=Challenger        # one engine against the field
banksia ... -tournament roundrobin games=4 swap=true
```

Supporting options that apply to any format:

```bash
banksia ... -bye player=Alice count=1           # record a bye
banksia ... -lockside player=Alice side=white   # pin a player to one colour
banksia ... -inclusive players=Alice,Bob        # score only these players' games
banksia ... -recover                            # continue an interrupted run
```

### A long unattended run

```bash
banksia -engine cmd=./a name=A -engine cmd=./b name=B -engine cmd=./c name=C \
        -each tc=60+0.6 option.Hash=256 option.Threads=1 \
        -games 2 -rounds 1000 -concurrency 8 \
        -openings file=books/8moves.epd order=random plies=8 \
        -draw movenumber=40 movecount=8 score=10 \
        -resign movecount=4 score=600 \
        -pgnout campaign.pgn \
        -recover
```

`-recover` picks a stopped run back up rather than starting over.

---

## Part 2 — running cutechess-cli scripts

The options above are cutechess-cli's own spelling, so many scripts run
unchanged. This is a real cutechess-cli command line and Banksia takes it as it
stands:

```bash
banksia -engine cmd=./sf-master proto=uci name=master \
        -engine cmd=./sf-patch  proto=uci name=patch \
        -each tc=10+0.1 \
        -games 2 -rounds 500 -repeat -concurrency 8 \
        -openings file=books/8moves.epd format=epd order=random plies=8 \
        -resign movecount=4 score=600 \
        -draw movenumber=40 movecount=8 score=10 \
        -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05 \
        -pgnout out.pgn \
        -recover -srand 42
```

For a script that also uses options Banksia has no concept of, add
`--compat cutechess`:

```bash
banksia --compat cutechess -engine cmd=./a -engine cmd=./b -each tc=10+0.1 ...
```

Options Banksia does not implement are then reported and ignored rather than
failing the run, so an existing harness can be pointed at Banksia to see how far
it gets before anything is rewritten. Without the flag, an unknown option is an
error — which is the right default, because silently ignoring a `-resign` that
your script relies on would change the results without saying so.

Two differences worth knowing before comparing numbers with cutechess-cli:

- **`timemargin` defaults to 0.8s here, and to none in cutechess-cli and
  fastchess.** For a run you intend to compare against theirs, set
  `-each timemargin=0` explicitly.
- **`-games` and `-rounds` multiply.** `-games 2 -rounds 500` is 1000 games,
  the same as cutechess-cli.

---

## Part 3 — the JSON files

JSON is better for anything run more than once: it is reviewable, diffable, and
`-t` takes it directly. Both routes produce the same tournament object.

### Run one

```bash
banksia -t quick.json
banksia -t tour.json
banksia -t sprt.json
```

Each expects an engine catalogue. `"engine configurations": {"path": ""}` means
`engines.json` beside the tournament file; name a different file to share one
catalogue between tournaments.

### Build the engine catalogue by asking the engines

Rather than writing [`engines.json`](engines.json) by hand, let Banksia start
each engine and record what it says about itself:

```bash
banksia -u -d /path/to/engines
```

That writes `engines.json` and a starter `tour.json` next to the binary, with
every option each engine declared. `-c 4` probes four at a time.

### Convert a command line into JSON

```bash
banksia -engine cmd=./a name=A -engine cmd=./b name=B \
        -each tc=10+0.1 option.Hash=128 \
        -games 2 -rounds 50 -concurrency 4 -pgnout games.pgn \
        -save-json my-tour.json
```

`-save-json` resolves everything — defaults included — and writes both
`my-tour.json` and the `engines.json` it refers to, playing nothing. It is the
quickest way to get a correct file to edit, and the surest way to see what a
command line actually resolved to.

There is also `-print-cli`, which prints a command line for a resolved
tournament. Be aware that it currently emits the tournament structure only: the
engines, the time control and `-pgnout` are missing from its output, so it is a
useful summary rather than a command you can run.

### See where every setting came from

```bash
banksia -t tour.json -explain          # each setting and the layer that set it
banksia -t tour.json -dry-run          # resolve and print; play nothing
banksia -t tour.json --strict          # treat warnings as errors, for CI
```

### Change one setting without editing the file

```bash
banksia -t tour.json -set base.concurrency=8 -set logs.engine.mode=true
banksia -set --list                    # every settable path
```

### What the blocks mean

[`tour.json`](tour.json) carries a `"guide"` string in each block describing its
fields; those strings are ignored by the loader and are there to be read. In
short:

| block | controls |
|---|---|
| `base` | format, concurrency, games per pairing, event and site tags |
| `engine configurations` | where the engine catalogue lives |
| `players` | which engines from the catalogue play |
| `time control` | mode, clock, increment, moves, flagging margin |
| `openings` | book files and how positions are shared between games |
| `logs` | PGN, per-engine conversation, result summary |
| `endgames`, `game adjudication` | tablebases and ending games early |
| `override options` | settings forced onto every engine |
| `inclusive players` | scoring only some players' games |
| `sprt` | the hypothesis test, when present ([`sprt.json`](sprt.json)) |

An engine option with `"overridable": false` is left alone by
`override options` — useful for a `SyzygyPath` or a net path that differs per
engine.

---

## Two things to know before your first run

**Engine paths are yours to fill in.** The catalogue here names
`engines/stockfish` and friends, which do not exist in this repository. A
tournament whose engines cannot start plays no moves, and Banksia says so and
exits non-zero:

```
Error: the tournament finished without playing a single move. Every game ended
before any move was made -- check the engine commands, the opening book, and the
engine logs.
```

On macOS you may also see `libc++abi: terminating ...` lines when an engine
binary is missing. Those come from the forked child after its `exec` fails, not
from the tournament, which continues and reports correctly.

**A book entry with `"mode": false` is still opened.** If its `path` names a
file that does not exist you get `Error: book empty. Cannot load book ...` even
though the book is switched off. The examples here leave disabled book paths
empty to avoid it.
