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

#ifndef BANKSIA_GAME_GAMETIME_H
#define BANKSIA_GAME_GAMETIME_H

#include <stdio.h>
#include <functional>
#include <map>
#include <mutex>

#include "time.h"

namespace banksia {

    class GameTimeController : public Obj
    {
    public:
        GameTimeController();
        virtual ~GameTimeController();

        virtual const char* className() const override { return "GameTimeController"; }

        void createFrom(const TimeController&, Side side);

        void setupClocksBeforeThinking(Side side, int halfMoveCnt);

        /// wmstime, bmstime in milisecond
        void udateClockAfterMove(Side side, int halfMoveCnt, double moveElapse, int wmstime = -1,
                                 int bmstime = -1);

        bool isTimeOver(Side side, int additionalMs);
        virtual bool isValid() const override;
        double moveTimeConsumed() const;

        void updateTimeLeft(int wtime, int btime);
        double getTimeLeft(Side) const;


        double lastQueryConsumed = 0;

        void storeCurrentMoveTimeConsumed();
        void startMoveTimeClock();
        double getExtraTimeConsummed() const;

        const TimeController& getTimeController(Side side) const;
        TimeController& getTimeController(Side side);

        bool isMultMode() const;

        /// second unit, mostly for net playing
        double increment_extra_before[2] = { 0.0, 0.0 };
        double increment_extra_after[2] = { 0.0, 0.0 };

    private:
        TimeController timeControllers[2];
        double timeLeft[2];
        double extraTimeConsummed = 0;

        /// steady_clock, not system_clock: this is a stopwatch, and the wall
        /// clock can be stepped by NTP, by a manual change, or by a VM
        /// resuming from a snapshot. A backward step would make a move's
        /// elapsed time negative; a forward one would charge an engine for
        /// time it never used. Only differences are ever taken, so a clock
        /// with no relation to civil time is exactly what is wanted.
        std::chrono::steady_clock::time_point moveStartClock;
    };

} // namespace banksia


#endif /* BANKSIA_GAME_GAMETIME_H */
