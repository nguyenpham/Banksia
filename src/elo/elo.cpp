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

#include <algorithm>
#include <cmath>
#include <mutex>
#include <limits>
#include <cstdlib>
#include <unordered_map>


#include "elo.h"
#include "base/comm.h"


using namespace banksia;

//////////////////////////////


Elo::Elo(TourStats* ts, const bool* working) : working(working)
{
    calElo(ts);
}

/// Ratings are reported on a scale calibrated against Banksia 3's output, so
/// numbers published from earlier versions stay comparable. Measured over four
/// real tournaments, the least-squares factor mapping the solver's
/// maximum-likelihood ratings onto the old scale was 0.387 over 90 games, 0.424
/// over 270 and 0.498 over 900, pooling to 0.434; it drifts because the old
/// prior shrinks small samples harder, so no single number reproduces it
/// exactly. 0.45 sits in the middle of the observed range.
///
/// This was 0.45, to map onto the numbers Banksia 3's BayesElo-derived code
/// printed so older publications stayed comparable. Two things make that
/// indefensible here. The legacy code is not in this repository, so the scale
/// matched a version nobody can run from this tree; and it was applied to the
/// standings column but not to the SPRT block, so the same program reported a
/// result twice on two different scales with nothing saying so.
///
/// Measured on a 51-game match scoring 43/51: the score implies +292.2 Elo,
/// the SPRT block printed +288.1, and the solver's own fit is +299.9 -- all
/// three agree. Scaled, the standings column read +67.5, and a reader had no
/// way to tell which number to trust.
double Elo::solverEloScale = 1.0;

void Elo::calElo(TourStats* _tourStats)
{
    tourStats = _tourStats;
    if (!tourStats) {
        return;
    }

    calEloSolver();
}

/// Build the pairwise table and fit.
///
/// crossDetailMap already IS the list of pairings that played, so this is
/// O(games) in the number of games rather than O(players^2).
void Elo::calEloSolver()
{
    std::vector<TourPlayer*> players;
    std::unordered_map<std::string, int> indexOf;
    players.reserve(tourStats->tourPlayerMap.size());
    for (auto&& s : tourStats->tourPlayerMap) {
        indexOf[s.second.name] = static_cast<int>(players.size());
        players.push_back(&s.second);
    }
    if (players.empty()) {
        return;
    }

    /// Keys are built by crossKey(), so the separator cannot occur in a name and
    /// the split is exact. Both orderings of every pairing are stored
    /// (tourstats.cpp), so taking only i < j picks exactly one of each mirror.
    std::vector<EloPair> pairs;
    pairs.reserve(tourStats->crossDetailMap.size() / 2 + 1);

    for (auto&& entry : tourStats->crossDetailMap) {
        if (!*working) {
            return;
        }
        if (entry.second.isEmpty()) {
            continue;
        }
        const std::string& key = entry.first;

        const auto pos = key.find(CrossKeySeparator);
        if (pos == std::string::npos) {
            continue;
        }
        const auto a = indexOf.find(key.substr(0, pos));
        const auto b = indexOf.find(key.substr(pos + 1));
        if (a == indexOf.end() || b == indexOf.end()) {
            continue;
        }
        const int i = a->second, j = b->second;
        if (i >= j) {
            continue; /// the mirror of one already taken
        }

        EloPair pair;
        pair.i = i;
        pair.j = j;
        pair.wij = entry.second.w_ij;
        pair.dij = entry.second.d_ij;
        pair.lij = entry.second.l_ij;
        pair.wji = entry.second.w_ji;
        pair.dji = entry.second.d_ji;
        pair.lji = entry.second.l_ji;
        pairs.push_back(pair);
    }

    EloOptions options;
    options.anchor = 0.0;
    options.confidence = 0.95;
    options.priorDraws = 2.0;

    const EloResult result = solveElo(players.size(), pairs, options, working);
    if (!*working) {
        return;
    }

    /// The fit stops either at its tolerance or at maxIterations, and says which.
    /// Running out of iterations happens on database-shaped input, where most
    /// players have one or two games and many sit in small components the data
    /// cannot place against each other.
    if (!result.converged) {
        printText("Warning: the rating fit did not converge after " + std::to_string(result.iterations)
                  + " iterations. Ratings are approximate; players with very few games are the "
                    "least trustworthy part of the table.");
    }

    for (std::size_t k = 0; k < players.size(); ++k) {
        TourPlayer* p = players[k];
        p->elo_value = solverEloScale * result.elo[k];
        if (result.games[k] > 0 && std::isfinite(result.stdError[k])) {
            p->elo_plus = solverEloScale * (result.upper[k] - result.elo[k]);
            p->elo_minute = solverEloScale * (result.elo[k] - result.lower[k]);
        } else {
            p->elo_plus = p->elo_minute = 0;
        }
        p->updateEloRect();
    }
}
