# Command line

Every option below is also reachable as a setting in `tour.json`, and
`-set PATH=VALUE` reaches any setting that has no dedicated flag. The command
line and the JSON produce the same tournament object -- the CLI is a resolver
layer, not a second implementation -- so anything you can express one way you
can express the other.

`banksia-xq` takes the same options; it plays the xiangqi family instead.

## Seeing what a command will do

```bash
banksia ... -dry-run      # resolve everything and show it, play nothing
banksia ... -explain      # show each setting and which layer set it
banksia ... -print-cli    # print the command line equivalent to the resolved setup
banksia ... -save-json t.json   # write the resolved tournament as JSON, exit
banksia -set --list       # every settable path
```

`-explain` is the one to reach for when a setting is not doing what you expect:
it names the layer -- default, JSON file, or command line -- that last set each
value.

## cutechess-cli compatibility

The engine and match options use cutechess-cli's spelling, so most command
lines port across unchanged. `--compat cutechess` accepts options that only
cutechess has, warning instead of failing, which is useful when adapting an
existing script.

One difference worth knowing: **`-maxmoves` counts full moves**, as in
cutechess. Internally the limit is plies, and the conversion happens at the
command line.

### One long command, then the short Banksia-only version of it

The example below has two parts. The **long** one uses only the engine/match/
tournament options this page says mirror cutechess-cli's spelling (no `-u`,
`-t`, `-configpath` or other Banksia-only utility flags) — paste it after
`cutechess-cli` or after `banksia` and either runs the same match. The
**short** one is the same match, for `banksia` only, with everything dropped
that Banksia already defaults to or auto-detects — cutechess-cli needs all of
it stated because it has no such defaults of its own to fall back on.

Fake engines in a fake folder, so this is copy-pasteable without owning either
binary:

```bat
:: long — cutechess-cli or banksia, unchanged
cutechess-cli -engine cmd=C:\eng\pikafish\pikafish.exe name=Pikafish proto=uci dir=C:\eng\pikafish tc=40/60+0.6 option.Hash=128 option.Threads=1 -engine cmd=C:\eng\rival\rival.exe name=Rival proto=uci dir=C:\eng\rival tc=40/60+0.6 option.Hash=128 option.Threads=1 -games 2 -rounds 50 -repeat -concurrency 4 -openings file=C:\books\8moves.epd format=epd order=random plies=8 -srand 42 -resign movecount=4 score=600 twosided=true -draw movenumber=40 movecount=8 score=10 -maxmoves 200 -pgnout C:\out\games.pgn -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05 -event "Pikafish vs Rival" -site "Home lab"

:: short — banksia only, the same match
banksia -engine cmd=C:\eng\pikafish\pikafish.exe tc=40/60+0.6 option.Hash=128 -engine cmd=C:\eng\rival\rival.exe tc=40/60+0.6 option.Hash=128 -rounds 50 -openings file=C:\books\8moves.epd plies=8 -srand 42 -resign movecount=4 score=600 twosided=true -draw movenumber=40 movecount=8 score=10 -maxmoves 200 -pgnout C:\out\games.pgn -sprt
```

What each dropped piece was doing, and why dropping it does not change the
match (source references are in `src/cli/cliclassa.cpp` unless noted):

| dropped | why it is safe to drop |
|---|---|
| `name=Pikafish` / `name=Rival` | defaults to the executable's base file name (`baseNameOf(cmd)`), and gets replaced by the engine's own `id name` reply anyway once it starts — the flag only matters if two engines would otherwise share a name |
| `proto=uci` | `[default uci]`, this page's Full reference |
| `dir=C:\eng\pikafish` / `dir=C:\eng\rival` | defaults to `cmd`'s own folder (`getFolder(cmd)`) |
| `option.Threads=1` | kept as engine option in the short form too — dropping it is a further, *engine-level* default (whatever the engine itself starts with), not a Banksia default, so it changes what is being tested, not just the spelling. Left in the table for completeness: legitimate to drop only if the engine's own default thread count is already 1 |
| `-games 2` | `games per pair` already defaults to 2 (`base["games per pair"] = 2`, `src/cli/clitour.cpp`) |
| `-repeat` | implied by the defaults it would have set: `games per pair` 2 (above) plus `swap=true` `[default true]` — colours already alternate within the pairing — and `openings.base.pair select type` `one2games`, so the two games of each pair start from the same opening |
| `-concurrency 4` | `[[Defaults to the machine's core count]]` — dropping it does not reproduce identical behaviour, it switches from a fixed 4 to auto-detected (here, this machine's cores); that is the point of "auto detect" |
| `format=epd` | `[default auto]`, detected from the `.epd` extension |
| `order=random` | `[default random]` |
| `elo0=0 elo1=5 alpha=0.05 beta=0.05` | exactly `-sprt`'s own defaults — the long line spells them out, the short line's bare `-sprt` means the same thing |
| `-event` / `-site` | optional PGN metadata; no match behaviour depends on them |

Kept in both, because nothing auto-detects them: `cmd=`, `tc=`, `option.Hash=`
(an engine setting, not a Banksia default), `-openings file=` and `plies=`
(which book and how much of it is a real choice), `-srand` (reproducibility),
`-resign`/`-draw`/`-maxmoves` (adjudication is opt-in — no flag, no
adjudication), and `-pgnout` (nothing gets saved unless told to).

Check either version resolves the way you expect before spending a long run
on it: `banksia ... -dry-run` or `-explain` (see above).

## Full reference

The text below is `banksia -h` verbatim, so it cannot drift from the program.
Two things it does not show, because both depend on how the binary was built:

- **`-profile`** (profile engines: cpu, memory, threads) is compiled in on
  Windows only, so it appears in `-h` there and not elsewhere. Passing it on
  another platform is accepted and reports that it is Windows-only.
- **`-engine rankfrom1=` and `-engine charset=`** are offered by `banksia-xq`
  only -- the chess family has one rank numbering and one letter set, so
  neither would mean anything in the chess binary. `banksia-xq -h` lists them,
  and its examples include one. See
  [xiangqi notations](xiangqi-notations.md).

```
Usage: banksia <options>

Options:
  -h, --help       Show this help message
  -t PATH          Path to a tournament json file; runs/manages that tournament.
                   e.g. banksia -t tour.json
  -jsonpath PATH   Same as -t.
  -yes             Auto-answer yes when asked (e.g. to resume a tournament).
  -no              Auto-answer no when asked.
  -u               Create/update engines.json and tour.json instead of playing.
                   e.g. banksia -u -d /path/to/engines
  -d PATH          Folder holding the engines (searched recursively). Used with -u.
  -c VALUE         Concurrency: how many games/probes run at once (default 2).
  -v on|off        Verbose: show or hide individual matches (default on).
  -configpath PATH Folder holding the configuration files.
  -r               Recover from the previous interrupted session.
  -priority VALUE  Engines' process priority: normal, belownormal or idle
                   (default: the same as banksia's own). Fixed-node or
                   fixed-depth matches play the same at any priority.

Utilities:
  -save-json FILE  Resolve everything, write it as a tournament json, exit.
  -print-cli       Print the command line equivalent to the resolved setup.
  -dry-run         Resolve and show the tournament; play nothing.
  --strict         Treat warnings as failures (for scripts and CI).
  -explain [PATH]  Show each setting and which layer set it.
  --compat cutechess
                   Accept cutechess-only options, warning instead of failing.
  -set PATH=VALUE  Set any tournament setting directly, e.g.
                   -set base.games-per-pair=4 -set logs.engine.mode=true
                   -set --list shows every settable path.
  -perft DEPTH     Count legal move sequences to DEPTH and exit. Use with
                   -variant, -perft-fen FEN, -perft-threads N,
                   -perft-divide (count under each root move).

Engine and match options (the cutechess-cli spelling):
  -engine                         Define an engine inline - no engines.json needed. Repeat per engine. (repeatable)
      cmd=VALUE                   the engine executable
      conf=VALUE                  name of an engine in engines.json instead
      name=VALUE                  how to refer to it; defaults to the command's file name
      dir=VALUE                   working folder
      args=VALUE                  command-line arguments, space separated
      proto=uci|ucci|wb|xboard    engine protocol [default uci]
      tc=VALUE                    this engine's clock (time odds)
      st=VALUE                    seconds per move
      depth=VALUE                 fixed search depth per move
      nodes=VALUE                 fixed node count per move (`go nodes N`)
      timemargin=VALUE            grace seconds before flagging
      initstr=VALUE               sent verbatim after the handshake
      elo=VALUE                   known rating, for the Elo anchor
      gpu=VALUE                   engine needs an accelerator [default false]
      ponder=VALUE                allow pondering [default false]
      option.=VALUE               set an engine option, e.g. option.Hash=128
  -each                           Apply the same -engine settings to every engine.
      cmd=VALUE                   the engine executable
      conf=VALUE                  name of an engine in engines.json instead
      name=VALUE                  how to refer to it; defaults to the command's file name
      dir=VALUE                   working folder
      args=VALUE                  command-line arguments, space separated
      proto=uci|ucci|wb|xboard    engine protocol [default uci]
      tc=VALUE                    this engine's clock (time odds)
      st=VALUE                    seconds per move
      depth=VALUE                 fixed search depth per move
      nodes=VALUE                 fixed node count per move (`go nodes N`)
      timemargin=VALUE            grace seconds before flagging
      initstr=VALUE               sent verbatim after the handshake
      elo=VALUE                   known rating, for the Elo anchor
      gpu=VALUE                   engine needs an accelerator [default false]
      ponder=VALUE                allow pondering [default false]
      option.=VALUE               set an engine option, e.g. option.Hash=128
  -games                          Games each pairing plays.
  -rounds                         Multiply the games per pairing by this. -games 2 -rounds 100 plays 200.
  -repeat                         Shorthand for -games 2 with colours swapped.
  -noswap                         Do not alternate colours within a pairing.
  -recover                        Continue an interrupted tournament.
  -openings                       Opening book, in the cutechess spelling. Same thing as -book. (repeatable)
      file=VALUE                  opening or position file
      format=auto|epd|pgn|polyglot
                                  detected from the file extension when 'auto' [default auto]
      order=random|sequential     how positions are picked [default random]
      plies=VALUE                 plies to take from the book
      policy=VALUE                how openings are shared between games
  -srand                          Random seed, so a run can be reproduced.
  -maxmoves                       Adjudicate a draw after this many moves.
  -tb                             Syzygy tablebase folder(s) for adjudication.
  -tbpieces                       Tablebase piece limit.
  -resign                         Adjudicate a loss when an engine's score stays far enough below zero.
      movecount=VALUE             consecutive moves below the score before resigning
      score=VALUE                 centipawns below zero
      twosided=VALUE              require both engines to agree on the verdict [default false]
  -draw                           Adjudicate a draw when both scores stay near zero.
      movenumber=VALUE            do not adjudicate before this move
      movecount=VALUE             consecutive moves within the score
      score=VALUE                 centipawns either side of zero
  -pgnout                         Write games to this PGN file.
  -sprt                           Stop as soon as the result is decided, instead of playing a fixed
                                    number of games. Two engines only; uses pentanomial (game-pair)
statistics, so it needs paired games - -games 2 with colours swapped.
      elo0=VALUE                  H0: the change is worth this many Elo [default 0]
      elo1=VALUE                  H1: the change is worth this many Elo [default 5]
      alpha=VALUE                 tolerated false positives [default 0.05]
      beta=VALUE                  tolerated false negatives [default 0.05]

Tournament options:
  -tournament roundrobin|knockout|swiss|gauntlet
                                  Tournament format. Defaults to roundrobin when not given.
      rounds=VALUE                number of Swiss rounds (Swiss only) [default 6]
      games=VALUE                 games played by each pairing [default 1]
      tiebreak=VALUE              extra games a level knockout pairing may play before it is settled (knockout only) [default 10]
      swap=VALUE                  alternate colours within a pairing [default true]
  -gauntlet                       Gauntlet players. Implies -tournament gauntlet.
      players=VALUE               comma-separated gauntlet players; they meet everyone else
  -bye                            Record a bye. Repeat the option for more than one player. (repeatable)
      player=VALUE                player receiving the bye
      count=VALUE                 how many byes already given [default 1]
  -lockside                       Force a player to always take one colour. Repeatable. (repeatable)
      player=VALUE                player to pin to one colour
      side=white|black|any        white or black
  -inclusive                      Score only the games involving certain players.
      players=VALUE               only games involving these players are scored
      side=white|black|any        restrict further to games where they had this colour [default any]
      mode=VALUE                  enable inclusive scoring [default true]
  -seeding none|similar|strong-weak
                                  Seeded pairing.
      mode=none|similar|strong-weak
                                  pairing seed strategy [default none]
      first-round-only=VALUE      seed the first round only [default true]
  -shuffle none|players|games|carousel
                                  Randomise player or game order.
  -timer                          Define a named time control, so different players can have different (repeatable)
                                    clocks (time odds). Repeat once per timer.
      id=VALUE                    timer number, referenced by engines
      tc=VALUE                    time control, e.g. 40/60+0.6
      margin=VALUE                grace seconds before flagging [default 0.8]
  -crosstable point|detail|detailplus|wdl
                                  Detail level of the printed crosstable.
  -resume auto|yes|no             What to do with a saved, unfinished tournament. 'auto' asks.
  -concurrency                    Games in parallel: -concurrency 8. Defaults to the machine's core count.
      threads=VALUE               budget by total engine threads instead of by game count
  -book                           Opening book or position file. Repeatable. (repeatable)
      file=VALUE                  book or position file
      type=auto|epd|pgn|polyglot|mrbk
                                  detected from the file extension when 'auto' [default auto]
      maxply=VALUE                plies to take from the book [default 12]
      top100=VALUE                percent of top moves to choose among; 0 always plays the best [default 20]
      mode=VALUE                  enable this book [default true]
  -adjudicate on|off              Finish dead games early. On by default.
      maxmoves=VALUE              draw once this many moves have been played
      tablebase=VALUE             adjudicate from tablebases [default true]
      tbpieces=VALUE              tablebase piece limit [default 7]
  -elo-offset                     Anchor the Elo scale to a player of known strength.
      player=VALUE                anchor player
      value=VALUE                 that player's assumed rating [default 0]
  -variant chess|chess960|xiangqi|jieqi
                                  Chess variant. Defaults to what this build plays.
  -event                          PGN Event tag.
  -site                           PGN Site tag.

Examples - a whole tournament on the command line, no json at all.
Each is one line; they are shown with Windows paths but nothing about them
is platform-specific.

  Two engines, one game each way, 10 seconds plus 0.1 per move:
    banksia -engine cmd=c:\eng\sf.exe -engine cmd=c:\eng\rival.exe -each tc=10+0.1

  Name them, set options, 100 games four at a time, save the pgn:
    banksia -engine cmd=c:\eng\sf.exe name=A -engine cmd=c:\eng\rival.exe name=B -each tc=30+0.3 option.Hash=256 -games 2 -rounds 50 -concurrency 4 -pgnout c:\out\games.pgn

  Openings and a fixed seed, so the run can be repeated:
    banksia -engine cmd=c:\eng\sf.exe name=A -engine cmd=c:\eng\rival.exe name=B -each tc=60+0.6 -games 2 -rounds 200 -openings file=c:\book\8moves.epd order=random plies=8 -srand 42

  Adjudicate dead games, so a long run is not spent on drawn endings:
    banksia -engine cmd=c:\eng\sf.exe name=A -engine cmd=c:\eng\rival.exe name=B -each tc=60+0.6 -games 2 -rounds 200 -draw movenumber=40 movecount=8 score=10 -resign movecount=4 score=600

  Is the patch stronger? Stops as soon as it can decide:
    banksia -engine cmd=c:\eng\base.exe name=base -engine cmd=c:\eng\patch.exe name=patch -each tc=10+0.1 -games 2 -rounds 5000 -concurrency 8 -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05

  Other formats, all without a tournament file:
    banksia ... -tournament swiss rounds=7
    banksia ... -tournament knockout
    banksia ... -gauntlet players=A

Examples using json:
  banksia -t tour.json
  banksia -u -d c:\eng
  banksia -u -c 4 -t tour.json -d c:\eng
  banksia -u -c 4                 (update json files in the current folder)

FAQ:
  Q0. Do I need a json file at all?
  A0. No. Everything above the "using json" line defines a whole tournament
      on the command line. Add -save-json my.json to freeze one as a file.

  Q1. How do I create engines.json?
  A1. banksia -u -d c:\eng
      engines.json and tour.json are written to the current folder, or to
      -configpath PATH when it is given.
      tour.json can then be edited and used to run a tournament.

  Q2. How do I run a tournament?
  A2. Edit tour.json, then: banksia -t tour.json
```
