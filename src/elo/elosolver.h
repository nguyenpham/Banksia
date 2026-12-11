/*
 This file is part of Banksia, a chess and xiangqi tournament manager.

 Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)

 Banksia is free software: you can redistribute it and/or modify it under the
 terms of the GNU General Public License as published by the Free Software
 Foundation, either version 3 of the License, or (at your option) any later
 version.

 Banksia is distributed in the hope that it will be useful, but WITHOUT ANY
 WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
 A PARTICULAR PURPOSE. See the GNU General Public License for more details.

 You should have received a copy of the GNU General Public License along with
 this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef BANKSIA_ELO_ELOSOLVER_H
#define BANKSIA_ELO_ELOSOLVER_H

#include <cstddef>
#include <vector>

namespace banksia {

    /// Results between one ordered pair of players, both colours.
    ///
    /// `ij` counts are games with player `i` as White, from i's point of view;
    /// `ji` counts are games with player `j` as White, from j's point of view.
    /// Only pairs that actually played are stored, so a database with a hundred
    /// thousand players costs memory in the number of GAMES, not in players².
    struct EloPair
    {
        int i = 0, j = 0;
        int wij = 0, dij = 0, lij = 0; /// i as White: i won / drew / lost
        int wji = 0, dji = 0, lji = 0; /// j as White: j won / drew / lost

        /// Draw pseudo-counts, spread over each player's games, which keep an
        /// unbeaten or winless player from running off to infinity.
        double priorDrawIJ = 0.0, priorDrawJI = 0.0;
    };

    struct EloOptions
    {
        /// Pseudo-draws added per player, in the manner of a Bayesian prior. Zero
        /// gives the plain maximum-likelihood fit, which diverges for anyone with
        /// a 100% or 0% score.
        double priorDraws = 2.0;

        double confidence = 0.95;

        /// Iterations of the fit: Newton steps (MM sweeps before),
        /// capped at 500 whatever this says; tens are typical.
        int maxIterations = 10000;
        /// The fit stops when no rating, nor the advantage or draw parameter,
        /// would move by more than this (Elo), or when nothing can raise the
        /// likelihood any more -- in practice a few 1e-4 Elo, so this default
        /// means "to the precision of the arithmetic".
        double tolerance = 1e-5;

        /// Fit the White advantage and the draw tendency, or hold them fixed at
        /// the values supplied below.
        bool fitAdvantage = true;
        bool fitDraw = true;
        double advantage = 32.8; /// starting values, in Elo
        double drawElo = 97.3;

        /// Ratings are only determined up to a shift; this is the mean they are
        /// normalised to.
        double anchor = 0.0;
    };

    struct EloResult
    {
        std::vector<double> elo;
        std::vector<double> stdError; /// from the observed Fisher information
        std::vector<double> lower, upper;
        std::vector<int> games;

        double advantage = 0.0;
        double drawElo = 0.0;
        int iterations = 0;
        bool converged = false;
    };

    /// Fit ratings by maximum likelihood.
    ///
    /// The model is Rao-Kupper: a Bradley-Terry model extended with a draw
    /// parameter and a first-mover advantage. With gamma_i = 10^(elo_i/400),
    /// a = 10^(advantage/400) and d = 10^(drawElo/400) >= 1, a game with i as
    /// White against j has
    ///
    ///     P(i wins)  = gamma_i a / (gamma_i a + gamma_j d)
    ///     P(i loses) = gamma_j / (gamma_j + gamma_i a d)
    ///     P(draw)    = 1 - P(i wins) - P(i loses)
    ///
    /// Every term of the log-likelihood is a log-sigmoid of the rating difference,
    /// so it is concave and its Hessian in the ratings is a weighted graph
    /// Laplacian. The ratings, `advantage` and `drawElo` are fitted together by
    /// damped Newton steps whose linear system is solved by conjugate gradients
    /// (each CG iteration one pass over the pairs), `drawElo` within 0..800 and
    /// `advantage` within +-800. Every step is
    /// taken only if it raises the likelihood. Each connected component of the
    /// who-played-whom graph is centred on its own before the final shift to
    /// `anchor`, since ratings in different components cannot be compared.
    ///
    /// Cost is O(pairs) per CG iteration and O(players + pairs) in memory.
    ///
    /// Anyone with no games gets `elo = anchor`, an infinite standard error and an
    /// empty interval, rather than a fitted number that means nothing.
    EloResult solveElo(std::size_t playerCount, const std::vector<EloPair>& pairs,
                       const EloOptions& options = EloOptions(), const bool* keepWorking = nullptr);

    /// Log-likelihood of a rating vector, exposed for tests.
    double eloLogLikelihood(const std::vector<double>& elo, const std::vector<EloPair>& pairs,
                            double advantage, double drawElo);

}

#endif /* BANKSIA_ELO_ELOSOLVER_H */
