# Strength of the top15 and ai6 engines, with and without Stockfish 19's evaluation

Measured on one Mac (Apple M1 Pro, 10 cores, macOS 26) with Banksia. 41 engines, every pair
twice (colours swapped), **1597 games**.

## 1. The 41 engines

* **15 originals of top15**: the ten strongest C/C++ engines of the CCRL 40/15 list and the five strongest MIT-licensed
  ones, built from source for Apple Silicon (Stockfish 19 among them).
* **14 sf19eval copies** of them (all but Stockfish): the engine's own search with Stockfish 19's evaluation
  (`Eval::evaluate`, net `nn-1a298aa575a0`, optimism 0), called through a small bridge.
* **6 ai6 originals**, written by AI models in 24 hours each (Opus 5.5, Fable 5.1, Opus 5, Astra 6, Fable 5, Sonnet 5),
  and their **6 sf19eval copies**.

All run single-threaded, Hash 64 MB, no ponder, no tablebases, on native Apple Silicon except the originals of Integral,
Obsidian, Alexandria, Astra 7, Cataphract and Prune, which have no arm64 code and run under Rosetta 2 (§5).

## 2. How it was measured

| | |
|---|---|
| Manager | Banksia (`build/bin/banksia -t tour.json`), round robin, 2 games per pair, colours swapped |
| Time control | 10 s + 0.1 s, margin 0.5 s, no tablebases, Banksia's adjudication on |
| Openings | UHO 4060 v4 (`book-uho4060v4.epd`), the two games of a pair share one |
| Concurrency | 9 games at a time (18 engine processes on 10 cores), Hash 64, 1 thread |
| Games | 1597 (80 per engine), in 1 h 36 min |
| Rating | maximum-likelihood Elo (a script: Bradley-Terry, draws count half, no colour term) from all games, 95 % intervals from the Fisher information |
| **Anchor** | **Stockfish 19 = 3650**, its CCRL 40/15 rating (the best version on the list). Every Elo below is relative to it, so "our Elo" is on the CCRL scale only as far as Stockfish's gap to the field is the same on both |

Results: 1,061 mates, 356 repetitions, 91 insufficient material, 64 fifty-move, 13 adjudications, 12 stalemates, and
**43 games decided by an engine failure** (42 crashes and one time forfeit, §4).

## 3. The report

*Own evaluation* is what the original engine uses: NNUE, or HCE (handcrafted). *CCRL Elo* is the CCRL rating of the engine's best version
(for top15 often a 4-CPU entry; for the ai6 engines the figures in the repositories' official results). *Our Elo (original)* and *with Stockfish 19 NNUE* are from this tournament, with the 43 failure
games left out (§4); ± is the 95 % interval. All values are on the Stockfish = 3650 anchor.

| Engine | Group | Own evaluation | CCRL Elo | Our Elo (original) | Our Elo with Stockfish 19 NNUE | Copy − original | Our − CCRL (original) |
|---|---|---|--:|--:|--:|--:|--:|
| Stockfish | top15 | NNUE | 3650 | 3650 ±0 | — | — | +0 |
| PlentyChess | top15 | NNUE | 3643 | 3541 ±130 | 3611 ±132 | +70 | -102 |
| Integral | top15 | NNUE | 3638 | 3472 ±135 | 3580 ±131 | +108 | -166 |
| Obsidian | top15 | NNUE | 3636 | 3404 ±130 | 3552 ±130 | +149 | -232 |
| Alexandria | top15 | NNUE | 3635 | 3457 ±129 | 3576 ±131 | +119 | -178 |
| Stormphrax | top15 | NNUE | 3634 | 3529 ±130 | 3534 ±129 | +5 | -105 |
| Caissa | top15 (MIT) | NNUE | 3631 | 3484 ±129 | 3551 ±130 | +67 | -147 |
| Astra 7 | top15 | NNUE | 3629 | 3430 ±129 | 3558 ±130 | +128 | -199 |
| Berserk | top15 | NNUE | 3628 | 3495 ±129 | 3594 ±132 | +99 | -133 |
| Tarnished | top15 | NNUE | 3626 | 2688 ±264 | 3568 ±130 | +880 | -938 |
| Halogen | top15 | NNUE | 3625 | 3507 ±131 | 3523 ±129 | +16 | -118 |
| Renegade | top15 (MIT) | NNUE | 3583 | 3429 ±129 | 3523 ±129 | +94 | -154 |
| Arasan | top15 (MIT) | NNUE | 3583 | 3217 ±139 | 3358 ±131 | +141 | -366 |
| Cataphract | top15 (MIT) | NNUE | 3569 | 3296 ±134 | 3379 ±130 | +83 | -273 |
| Prune | top15 (MIT) | NNUE | 3545 | 3164 ±144 | 3315 ±133 | +151 | -381 |
| Opus 5.5 (AI) | ai6 | NNUE (own, self-play trained) | 3463 | 3209 ±140 | 3501 ±129 | +292 | -254 |
| Fable 5.1 (AI) | ai6 | NNUE (own, self-play trained) | 3264 | 2987 ±167 | 3414 ±129 | +427 | -277 |
| Opus 5 (AI) | ai6 | HCE | 3232 | 2963 ±171 | 3425 ±129 | +461 | -269 |
| Astra 6 (AI) | ai6 | HCE + small NN residual | 3143 | 2867 ±191 | 3315 ±133 | +448 | -276 |
| Fable 5 (AI) | ai6 | HCE | 3045 | 2824 ±199 | 3334 ±132 | +509 | -221 |
| Sonnet 5 (AI) | ai6 | HCE | 2702 | 2518 ±319 | 3258 ±136 | +740 | -184 |

Reading it:

* **Every copy gained**, but Stormphrax (+5) and Halogen (+16) hardly, within the error.
  The top15 copies gain 5–150 Elo (Tarnished's +880 is a bug, §4); the six ai6 engines gain
  **+290 to +740**: Opus 5.5 +292, Fable 5.1 +427, Astra 6 +448, Opus 5 +461, Fable 5 +509, Sonnet 5 +740. The weaker the
  original evaluation, the bigger the gain (the four HCE engines of ai6 gain the most), which is what one would expect when the
  evaluation is the part that was replaced.
* With the same evaluation the engines differ only in **search, speed and time management**. The 14 top15 copies and Stockfish
  span 3315–3650 (Stockfish itself 3650, the best copy PlentyChess 3611); the six ai6 copies span 3258–3501. So Stockfish's evaluation lifts an AI-written engine
  to about the level of the weaker top15 copies, not to the top: Opus 5.5 with it (3501) is level with Halogen, Stormphrax and Renegade copies and is 150 Elo behind Stockfish.
* "Our Elo" of the originals is below their CCRL Elo for every engine (−100 to −380; average about −200 without Tarnished). Reasons are in §5.
* The six ai6 originals come out in the CCRL order (Opus 5.5, Fable 5.1, Opus 5, Astra 6, Fable 5, Sonnet 5)
  except Astra 6 and Fable 5 swapping places (2867 vs 2824, inside the error). As copies the order is Opus 5.5 (3501) > Opus 5 (3425) ≈ Fable 5.1 (3414) > Fable 5 (3334) > Astra 6 (3315) > Sonnet 5 (3258).

## 4. Failures (43 games)

| Engine | Failures | Notes |
|---|--:|---|
| Tarnished 6.0 (original) | 22 crashes | plus the depth-1 bug below; the copy has neither |
| Integral v8 (original, Rosetta) | 14 crashes, 1 time forfeit | the copy has none |
| Halogen 16.8.0 (original) | 5 crashes | the copy has none |
| Obsidian 16.0 (original, Rosetta) | 1 crash | the copy has none |

None of the 14 sf19eval copies and none of the six ai6 engines (originals or copies) crashed or lost on time. The copies' threads have 16 MB stacks
(macOS gives 512 KB). Every crash of the originals turned out to be a thread-stack overflow: macOS gives a
thread 512 KB, and these engines need more. A crash is a loss for the engine in Banksia. The Elo of
§3 leaves these 43 games out, so that it measures playing strength; with them counted as losses (the "as played" column of §6) Integral's original is 3371 instead of 3472 and Tarnished's 2621 instead of 2688.

**Tarnished 6.0** has a second, separate defect that is kept in its Elo: an uninitialised table makes about every second search stop at depth 1
(average depth 7.3 per move and 30 moves per game, against 18.2 and 64 for the copy). Its original is therefore much weaker than the engine is meant to be (CCRL 3626);
the copy, fixed, gets 3568.

## 5. Caveats

* **Rosetta.** The originals of Integral, Obsidian, Alexandria, Astra 7, Cataphract and Prune were built for x86-64 only and
  run under Rosetta 2. Average NPS in the games, original (Rosetta) vs copy (native): Integral 354 k vs 626 k, Astra 7 285 k vs 642 k, Obsidian 522 k vs 767 k,
  Alexandria 623 k vs 807 k, Cataphract 647 k vs 784 k, Prune 797 k vs 566 k (the copy's Stockfish evaluation costs more than Prune's own). For those six,
  "copy − original" mixes the evaluation with the change of platform and speed. The ai6
  originals and copies, and the originals of PlentyChess, Stormphrax, Berserk, Caissa, Halogen, Renegade, Arasan and Tarnished, are native in both columns.
* **Load.** 9 games on 10 cores; NPS is about 30 % below an idle machine. All engines suffer alike but the time control (10+0.1) is shorter than CCRL's 40/15.
* **Statistical power.** 80 games per engine: ±130 Elo for most, up to ±320 for the weakest. Differences under about 150 Elo are not significant; the tables are for orders of magnitude and
  for the large gains, not for ranking neighbours.
* **Anchor.** One engine fixes the scale (Stockfish 19 at its CCRL value). Gaps shrink in a field where most engines are strong, so "our − CCRL" is mostly a scale effect of this particular field
  and of the hardware, and the CCRL values are of the best version, not necessarily the one built.
* **Evaluation conversion.** Each copy uses Stockfish's centipawns scaled to the engine's own units; its search margins were tuned for the original evaluation. Nothing was retuned, so the copies are not at their best.

## 6. Full ranking

All 41 engines, by Elo (crash games left out). "As played" counts crashes and the time forfeit as losses.

| # | Engine | Elo | ± (95 %) | Elo as played (crash = loss) | Games | Score |
|--:|---|--:|--:|--:|--:|--:|
| 1 | Stockfish 19 | 3650 | 0 | 3650 | 80 | 62.5 |
| 2 | PlentyChess 8.0.0 sf19eval | 3611 | 132 | 3611 | 80 | 59.5 |
| 3 | Berserk 14 sf19eval | 3594 | 132 | 3598 | 80 | 58.5 |
| 4 | Integral v8 sf19eval | 3580 | 131 | 3580 | 80 | 57.0 |
| 5 | Alexandria-9.0.0 sf19eval | 3576 | 131 | 3580 | 80 | 57.0 |
| 6 | Tarnished v6.0 (Eternal) sf19eval | 3568 | 130 | 3569 | 80 | 56.0 |
| 7 | Astra 7.0 sf19eval | 3558 | 130 | 3563 | 80 | 55.5 |
| 8 | Obsidian 16.0 sf19eval | 3552 | 130 | 3557 | 80 | 55.0 |
| 9 | Caissa 2.0 sf19eval ARM NEON RELEASE | 3551 | 130 | 3551 | 80 | 54.5 |
| 10 | PlentyChess 8.0.0 | 3541 | 130 | 3546 | 80 | 54.0 |
| 11 | Stormphrax 8.0.0 sf19eval | 3534 | 129 | 3534 | 80 | 53.0 |
| 12 | Stormphrax 8.0.0 | 3529 | 130 | 3534 | 80 | 53.0 |
| 13 | Renegade 1.3.1 sf19eval | 3523 | 129 | 3523 | 80 | 52.0 |
| 14 | Halogen 16.8.0 sf19eval | 3523 | 129 | 3523 | 80 | 52.0 |
| 15 | Halogen 16.8.0 | 3507 | 131 | 3479 | 80 | 48.0 |
| 16 | Opus 5.5 chess 24hrs sf19eval | 3501 | 129 | 3507 | 80 | 50.5 |
| 17 | Berserk 14 | 3495 | 129 | 3496 | 80 | 49.5 |
| 18 | Caissa 2.0 ARM NEON RELEASE | 3484 | 129 | 3490 | 80 | 49.0 |
| 19 | Integral v8 | 3472 | 135 | 3371 | 80 | 38.0 |
| 20 | Alexandria-9.0.0 | 3457 | 129 | 3458 | 80 | 46.0 |
| 21 | Astra 7.0 | 3430 | 129 | 3431 | 80 | 43.5 |
| 22 | Renegade 1.3.1 | 3429 | 129 | 3436 | 80 | 44.0 |
| 23 | Opus 5 chess 24hrs sf19eval | 3425 | 129 | 3426 | 80 | 43.0 |
| 24 | Fable 5.1 chess 24hrs sf19eval | 3414 | 129 | 3415 | 80 | 42.0 |
| 25 | Obsidian 16.0 | 3404 | 130 | 3398 | 80 | 40.5 |
| 26 | Cataphract 1.5.1 sf19eval | 3379 | 130 | 3387 | 80 | 39.5 |
| 27 | Arasan v26.0 sf19eval | 3358 | 131 | 3360 | 80 | 37.0 |
| 28 | Fable 5 chess 24hrs sf19eval | 3334 | 132 | 3343 | 80 | 35.5 |
| 29 | Astra 6 chess 24hrs sf19eval | 3315 | 133 | 3326 | 80 | 34.0 |
| 30 | Prune 3.2.1 sf19eval | 3315 | 133 | 3326 | 80 | 34.0 |
| 31 | Cataphract 1.5.1 | 3296 | 134 | 3308 | 80 | 32.5 |
| 32 | Sonnet 5 chess 24hrs sf19eval | 3258 | 136 | 3271 | 80 | 29.5 |
| 33 | Arasan v26.0 | 3217 | 139 | 3232 | 80 | 26.5 |
| 34 | Opus 5.5 chess 24hrs | 3209 | 140 | 3225 | 80 | 26.0 |
| 35 | Prune 3.2.1 | 3164 | 144 | 3182 | 80 | 23.0 |
| 36 | Fable 5.1 chess 24hrs | 2987 | 167 | 2996 | 80 | 13.0 |
| 37 | Opus 5 chess 24hrs | 2963 | 171 | 2996 | 80 | 13.0 |
| 38 | Astra 6 chess 24hrs | 2867 | 191 | 2886 | 80 | 9.0 |
| 39 | Fable 5 chess 24hrs | 2824 | 199 | 2869 | 80 | 8.5 |
| 40 | Tarnished v6.0 (Eternal) | 2688 | 264 | 2621 | 80 | 3.0 |
| 41 | Sonnet 5 chess 24hrs | 2518 | 319 | 2587 | 80 | 2.5 |
