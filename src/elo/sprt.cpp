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


#include "sprt.h"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace banksia {

    /// 800/ln(10) ~= 347.43. Normalized Elo is the score advantage measured in
    /// standard deviations and then scaled by this, so that a given bound means the
    /// same amount of testing whatever the draw rate or opening book.
    static const double kEloPerT = 800.0 / std::log(10.0);

    void PentanomialCounts::addPair(double gameScore0, double gameScore1)
    {
        const double total = gameScore0 + gameScore1; /// 0 .. 2
        if (total < 0.25)
            ll++;
        else if (total < 0.75)
            ld++;
        else if (total < 1.25)
            dd++;
        else if (total < 1.75)
            wd++;
        else
            ww++;
    }

    bool SprtParams::isValid(std::string& reason) const
    {
        if (alpha <= 0.0 || alpha >= 1.0) {
            reason = "alpha must be between 0 and 1";
            return false;
        }
        if (beta <= 0.0 || beta >= 1.0) {
            reason = "beta must be between 0 and 1";
            return false;
        }
        if (elo1 <= elo0) {
            reason = "elo1 must be greater than elo0";
            return false;
        }
        return true;
    }

    double eloToScore(double elo)
    {
        return 1.0 / (1.0 + std::pow(10.0, -elo / 400.0));
    }

    double scoreToElo(double score)
    {
        if (score <= 0.0) return -800.0;
        if (score >= 1.0) return 800.0;
        return -400.0 * std::log10(1.0 / score - 1.0);
    }

    double sprtLowerBound(const SprtParams& p)
    {
        return std::log(p.beta / (1.0 - p.alpha));
    }
    double sprtUpperBound(const SprtParams& p)
    {
        return std::log((1.0 - p.beta) / p.alpha);
    }

    /// Shared core: given the sample scores and their frequencies, run the test.
    static SprtStatus computeFrom(const double* scores, const int* counts, int n, const SprtParams& params,
                                  bool pentanomial)
    {
        SprtStatus status;
        status.pentanomial = pentanomial;
        status.lowerBound = sprtLowerBound(params);
        status.upperBound = sprtUpperBound(params);

        int total = 0;
        for (auto i = 0; i < n; ++i) {
            total += counts[i];
        }
        status.samples = total;
        if (total < 2) {
            return status; /// not enough to say anything
        }

        /// The mean and variance of the samples, each outcome weighted by its
        /// count plus `pseudo` (see below).
        double mean = 0.0, variance = 0.0;
        auto moments = [&](double pseudo) {
            double weight = 0.0, sum = 0.0;
            for (auto i = 0; i < n; ++i) {
                const double w = counts[i] + pseudo;
                weight += w;
                sum += scores[i] * w;
            }
            mean = sum / weight;
            variance = 0.0;
            for (auto i = 0; i < n; ++i) {
                const double d = scores[i] - mean;
                variance += d * d * (counts[i] + pseudo);
            }
            variance /= weight;
        };
        moments(0.0);

        /// A variance of zero means every sample was identical: every pair won
        /// (a much stronger engine), every pair drawn (two deterministic
        /// engines). The test divides by the variance, so it used to stop at
        /// "no result yet" -- for ever: a 1000-0 match played all its games and
        /// never accepted H1. As fishtest regularises, each
        /// outcome then gets a small pseudo-count, half a sample (Jeffreys'
        /// prior). It is far too little to decide anything from a handful of
        /// samples (2 won pairs: LLR 0.04) and is outweighed as they accumulate
        /// (about 20 won pairs accept H1 at 0/5 Elo, about 190 drawn pairs H0).
        /// Only while every sample is identical: the first different one brings
        /// back the plain estimate, exactly as before.
        if (variance <= 0.0) {
            moments(0.5);
            status.regularized = true;
        }

        status.mean = mean;
        status.variance = variance;

        if (variance <= 0.0) {
            return status; /// not reached with the pseudo-counts; kept as a guard
        }

        const double sigma = std::sqrt(variance);
        status.normalizedElo = kEloPerT * (mean - 0.5) / sigma;
        status.logisticElo = scoreToElo(mean);

        const double mu0 = eloToScore(params.elo0);
        const double mu1 = eloToScore(params.elo1);

        /// GSPRT approximation from the observed mean and variance.
        const double d0 = mean - mu0;
        const double d1 = mean - mu1;
        status.llr = total * (d0 * d0 - d1 * d1) / (2.0 * variance);

        status.valid = true;
        if (status.llr >= status.upperBound) {
            status.verdict = SprtVerdict::acceptH1;
        } else if (status.llr <= status.lowerBound) {
            status.verdict = SprtVerdict::acceptH0;
        }
        return status;
    }

    SprtStatus computeSprt(const PentanomialCounts& c, const SprtParams& params)
    {
        /// Pair scores normalised to [0, 1]: 0, 0.5, 1, 1.5, 2 points out of 2.
        static const double scores[5] = { 0.0, 0.25, 0.5, 0.75, 1.0 };
        const int counts[5] = { c.ll, c.ld, c.dd, c.wd, c.ww };
        return computeFrom(scores, counts, 5, params, true);
    }

    SprtStatus computeSprtTrinomial(int wins, int draws, int losses, const SprtParams& params)
    {
        static const double scores[3] = { 0.0, 0.5, 1.0 };
        const int counts[3] = { losses, draws, wins };
        return computeFrom(scores, counts, 3, params, false);
    }

    std::string sprtReport(const SprtStatus& s, const SprtParams& p, const PentanomialCounts& c)
    {
        std::ostringstream os;
        os << std::fixed;

        os << "SPRT: elo0=" << std::setprecision(2) << p.elo0 << " elo1=" << p.elo1 << " alpha=" << p.alpha
           << " beta=" << p.beta << "\n";

        if (!s.valid) {
            os << "  " << s.samples << (s.pentanomial ? " pair" : " game") << (s.samples == 1 ? "" : "s");
            if (s.pentanomial && s.samples > 0) {
                os << ", pentanomial [LL LD DD/WL WD WW] = [" << c.ll << " " << c.ld << " " << c.dd << " "
                   << c.wd << " " << c.ww << "]";
            }
            /// fewer than 2 samples (zero variance is tested, see computeFrom)
            os << " - not enough to test yet";
            os << "\n";
            return os.str();
        }

        os << "  " << s.samples << (s.pentanomial ? " pairs" : " games") << ", score " << std::setprecision(4)
           << s.mean << ", elo " << std::setprecision(2) << s.logisticElo << ", nElo " << s.normalizedElo
           << "\n";

        if (s.regularized) {
            os << "  every " << (s.pentanomial ? "pair" : "game")
               << " had the same outcome: tested with half a sample of each outcome added\n";
        }

        if (s.pentanomial) {
            os << "  pentanomial [LL LD DD/WL WD WW] = [" << c.ll << " " << c.ld << " " << c.dd << " " << c.wd
               << " " << c.ww << "]\n";
        }

        os << "  LLR " << std::setprecision(3) << s.llr << "  (" << s.lowerBound << ", " << s.upperBound
           << ")";

        switch (s.verdict) {
            case SprtVerdict::acceptH1:
                os << "  -- H1 accepted: the change is an improvement\n";
                break;
            case SprtVerdict::acceptH0:
                os << "  -- H0 accepted: the change is not an improvement\n";
                break;
            case SprtVerdict::continuing:
                os << "  -- continuing\n";
                break;
        }
        return os.str();
    }

} // namespace banksia
