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

/*
 Sequential Probability Ratio Test, with pentanomial (game-pair) statistics.

 Why these exist: a fixed-length match is either wasteful or underpowered, and
 you cannot peek at one and stop when it looks good without inflating the
 false-positive rate. SPRT is designed to be examined after every result. The
 pentanomial model then removes most of the noise, because both games of a pair
 share an opening and its bias cancels inside the observation instead of
 landing in the variance.

 Pure computation - no state, no threads, no I/O
 */

#ifndef BANKSIA_ELO_SPRT_H
#define BANKSIA_ELO_SPRT_H

#include <string>

namespace banksia {

    /// The five outcomes of a pair of games between the same two engines, with
    /// the same opening and the colours swapped. Scored from the first
    /// engine's point of view, out of 2 points.
    ///
    ///     ll   0     lost both
    ///     ld   0.5   lost one, drew one
    ///     dd   1     shared the pair (two draws, or a win and a loss)
    ///     wd   1.5   won one, drew one
    ///     ww   2     won both
    struct PentanomialCounts
    {
        int ll = 0, ld = 0, dd = 0, wd = 0, ww = 0;

        int total() const { return ll + ld + dd + wd + ww; }
        void clear() { ll = ld = dd = wd = ww = 0; }

        /// Record one pair from the two games' scores, each 0, 0.5 or 1.
        void addPair(double gameScore0, double gameScore1);
    };

    struct SprtParams
    {
        double elo0 = 0.0; /// H0: the change is worth this
        double elo1 = 5.0; /// H1: the change is worth this
        double alpha = 0.05; /// tolerated false positives
        double beta = 0.05; /// tolerated false negatives

        bool isValid(std::string& reason) const;
    };

    enum class SprtVerdict {
        continuing, /// neither bound reached; keep playing
        acceptH0, /// the change is not an improvement
        acceptH1 /// the change is an improvement
    };

    struct SprtStatus
    {
        bool valid = false; /// false when there is not enough data yet
        int samples = 0; /// pairs (pentanomial) or games (trinomial)
        bool pentanomial = true;

        double mean = 0.0; /// observed score, normalised to [0, 1]
        double variance = 0.0;
        /// Every sample was identical: the mean and variance include half a
        /// sample of each outcome (computeFrom in sprt.cpp).
        bool regularized = false;
        double llr = 0.0;
        double lowerBound = 0.0;
        double upperBound = 0.0;

        double logisticElo = 0.0; /// the familiar Elo
        double normalizedElo = 0.0; /// (800/ln10) * (mean - 0.5) / sigma

        SprtVerdict verdict = SprtVerdict::continuing;

        bool finished() const { return verdict != SprtVerdict::continuing; }
    };

    /// Expected score for an Elo difference, and the inverse.
    double eloToScore(double elo);
    double scoreToElo(double score);

    /// The SPRT stopping bounds: log(beta/(1-alpha)) and log((1-beta)/alpha).
    /// At alpha = beta = 0.05 these are -2.94 and +2.94.
    double sprtLowerBound(const SprtParams&);
    double sprtUpperBound(const SprtParams&);

    /// Generalised SPRT over game pairs.
    ///
    ///     LLR = n / (2 * var) * ( (mean - mu0)^2 - (mean - mu1)^2 )
    ///
    /// which needs only the observed mean and variance, and is the form every
    /// practical implementation uses.
    SprtStatus computeSprt(const PentanomialCounts&, const SprtParams&);

    /// The same over individual games, for when pairs are not available.
    /// Noisier: the opening's own bias stays in the variance.
    SprtStatus computeSprtTrinomial(int wins, int draws, int losses, const SprtParams&);

    /// Multi-line human-readable report.
    std::string sprtReport(const SprtStatus&, const SprtParams&, const PentanomialCounts&);

} // namespace banksia

#endif // BANKSIA_ELO_SPRT_H
