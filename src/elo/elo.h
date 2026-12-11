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

#ifndef BANKSIA_ELO_ELO_H
#define BANKSIA_ELO_ELO_H

#include "game/tourstats.h"
#include "elo/elosolver.h"

#include "game/timemeasure.h"

namespace banksia {

    class TourStats;

    class Elo : public TimeMeasure
    {
    public:
        Elo(TourStats* ts, const bool* working);

        void calElo(TourStats*);

        /// A multiplier on every reported rating. 1.0, so the numbers printed are
        /// the ones the solver computed
        static double solverEloScale;

        const bool* working;

    private:
        /// The current path: builds the pairwise table from crossDetailMap in
        /// O(games) and fits with banksia::solveElo.
        void calEloSolver();

        TourStats* tourStats = nullptr;
    };

}

#endif /* BANKSIA_ELO_ELO_H */
