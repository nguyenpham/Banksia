# Ratings and SPRT

Banksia reports an Elo for every player at the end of a tournament, with a
confidence interval:

```
  #  name         games    wins   draws  losses   score    elo    +    -
  1. stockfish       18       9       9       0    13.5    139  119  109
  2. alexandria      18       6      10       2    11.0     66  112  108
```

## What the numbers mean

The ratings are a **maximum-likelihood fit to the results of this tournament
alone**. They are not a pool rating, and they carry no memory of any other
event. A player's number says how it did against the specific opponents it
faced, on the scale where 400 Elo is roughly a tenfold odds ratio.

The `+` and `-` columns are the confidence interval, by default 95%. They are
usually much wider than people expect: eighteen games against nine opponents
locates a player to within a hundred Elo or so, no better. **A 40-point gap
between two engines with ±110 intervals is not a result.**

Only players who actually played are rated. Someone with no games is reported
at the anchor with no interval, rather than given a fitted number that would
mean nothing.

## The model

Rao-Kupper: a Bradley-Terry model extended with a draw parameter and a
first-mover advantage. With `γᵢ = 10^(eloᵢ/400)`, `a` for the advantage of
moving first and `d ≥ 1` for the draw tendency, a game with `i` moving first
against `j` has

```
P(i wins)  = γᵢ·a / (γᵢ·a + γⱼ·d)
P(i loses) = γⱼ / (γⱼ + γᵢ·a·d)
P(draw)    = 1 − P(i wins) − P(i loses)
```

`a` and `d` are fitted from the games too, not assumed. A tournament of quick
games between close engines has a far higher draw parameter than one of long
games between mismatched ones, and pretending otherwise distorts every rating
in the table.

The fit is by **Newton's method with conjugate gradients**.
Every term of the likelihood is a log-sigmoid of a rating difference, so it is
concave, and its curvature in the ratings is a weighted graph Laplacian: each
Newton step is a sparse linear solve whose iterations are single passes over
the pairings. The ratings, the advantage and the draw parameter are fitted
together, a step is taken only if it raises the likelihood, and a tournament
settles in 6 to 25 steps. It costs O(games) per pass, so rating a database
with a hundred thousand players is a matter of seconds.

Minorization-maximization, the textbook method for this family, reaches the
same optimum (tournament ratings agree within 0.15 Elo) but needs hundreds to
thousands of passes on a tournament and never finishes on a large database.

Confidence intervals come from the observed Fisher information. They are
calibrated: on synthetic pools with known true ratings, the predicted standard
error matches the actual error to within 3% at every size tested.

### A prior, deliberately

A player who wins every game has no finite maximum-likelihood rating — the
likelihood keeps rising as its rating goes to infinity. Banksia adds a small
number of pseudo-draws spread across each player's own games, which keeps such
a player finite while barely moving anyone with a normal score. Without it a
clean sweep produces `+∞`, which is not more honest, only less useful.

### Scale

Ratings are reported exactly as the solver computes them, on the usual scale
where 400 Elo is a tenfold odds ratio, in the standings and in the SPRT block
alike. Version 3 printed numbers from different, BayesElo-derived code; do not
put the two in one table.

Three routes to the number agree. A 51-game match scoring 43/51:

| | Elo |
|---|---|
| implied by the score, 43/51 = 0.843 | +292.2 |
| the SPRT block | +288.1 |
| the solver's own fit | +299.9 |

### The column is a rating, not a difference

Each row shows that player's rating relative to the field, anchored so the
ratings sum to zero. That is the right thing for a tournament: it says where an
engine stands among all of them.

For a two-engine match it is worth keeping in mind, because the two rows are
then `+x` and `−x` and the **difference between the engines is 2x**. Other
tools report the difference directly — cutechess-cli prints "Elo difference" —
so a head-to-head that Banksia shows as ±150 is the same result another tool
calls 300. The SPRT block prints the difference, which is why the two numbers
in a `-sprt` run are not expected to be equal.

Small samples inflate. With eight games and one player unbeaten the fit is
genuinely uncertain and the maximum-likelihood estimate runs high; the ± column
says so. Ratings settle against the score as the sample grows — over 51 games a
0.843 score gives +292 by score, +288 by SPRT and +300 by the fit.

## SPRT

A fixed-length match is either wasteful or underpowered, and you cannot watch
one and stop when it looks good — peeking inflates the false-positive rate
badly. The sequential probability ratio test is designed to be examined after
every result:

```bash
banksia \
  -engine cmd=./new name=new -engine cmd=./old name=old \
  -each tc=10+0.1 \
  -games 2 -rounds 20000 -repeat \
  -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05
```

- `elo0` is the null hypothesis — the change is worth this much.
- `elo1` is the alternative — the change is worth at least this much.
- `alpha` and `beta` are the false-positive and false-negative rates you accept.

The test stops as soon as the evidence crosses either bound, and reports which.
Give it a large `-rounds`: that is a ceiling, not a target, and a test that
reaches it was inconclusive.

### Pentanomial statistics, and why the pairing matters

Banksia scores SPRT on **game pairs**, not single games. Both games of a pair
start from the same opening with the colours swapped, so the opening's bias
appears in both and cancels inside the observation instead of inflating the
variance.

This is why `-sprt` needs `-games 2` with colours swapped, and why it refuses
to run on unpaired games. It typically reaches a verdict in noticeably fewer
games than counting wins and losses individually — the same evidence, measured
with less noise.

Two engines only. An SPRT between more than two is not a well-posed question.

## Rating a database

Banksia's rating fit costs O(games), not O(players squared), so it will happily
read a whole game database rather than one tournament. A 3.46-million-game
database with 284,432 players is rated in **10.8 seconds** on an Apple M1 Pro,
converged in 11 Newton steps; minorization-maximization took 637 seconds on the
same machine and still stopped at its iteration cap.

**Be careful what you conclude from the result.** A database is not a
tournament, and three things change with it:

- **Ratings float per island.** The likelihood has one flat direction per
  connected component of the who-played-whom graph; Banksia removes it by
  centring each component on its own, which is what lets the fit converge. A fit
  that stops at its iteration limit says so rather than reporting the numbers as
  though they had settled.
- **Not everyone is comparable.** A rating is only meaningful within a connected
  component of the who-played-whom graph. In a 2,000-game slice, 51% of players
  were outside the largest component, in 204 separate islands. Their numbers sit
  in the same column and cannot be compared with each other.
- **The top of the list is noise.** 74% of players in an 8,000-game slice have
  exactly one game and 85% have two or fewer. A single win produces a very high
  rating with a wide interval, and sorting by the rating puts those players
  first. Read the interval, or sort by its lower bound.

None of this affects a tournament, where everyone has played tens of games
against a connected field. It is specific to database-shaped input.

## Reading a result honestly

- **A confidence interval is not decoration.** If two intervals overlap
  substantially, the tournament did not separate those engines.
- **Elo from a small tournament is noisy in a way ordering hides.** Ranks look
  authoritative; the intervals are what tell you whether to believe them.
- **Adjudication changes ratings.** `-draw` and `-resign` end games early, and
  aggressive settings shift results measurably. Keep them fixed across runs you
  intend to compare.
- **Time control is part of the result.** Ratings measured at 10+0.1 do not
  transfer to 60+0.6.
