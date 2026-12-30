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

#include <cmath>
#include "gametime.h"

using namespace banksia;

GameTimeController::GameTimeController() { }

GameTimeController::~GameTimeController() { }

void GameTimeController::createFrom(const TimeController& tc, Side side)
{
    timeControllers[static_cast<int>(side)].cloneFrom(tc);
    startMoveTimeClock();
    setupClocksBeforeThinking(side, 0); // when halfmove = 0, side be ignored
}

bool GameTimeController::isMultMode() const
{
    return !timeControllers[0].equal(timeControllers[1]);
}

const TimeController& GameTimeController::getTimeController(Side side) const
{
    /// two clocks: Side::none (a board without a position) read past them (2026-12-30)
    return timeControllers[side == Side::black ? 0 : 1];
}

TimeController& GameTimeController::getTimeController(Side side)
{
    /// two clocks: Side::none (a board without a position) read past them (2026-12-30)
    return timeControllers[side == Side::black ? 0 : 1];
}

void GameTimeController::startMoveTimeClock()
{
    moveStartClock = std::chrono::steady_clock::now();
}

// unit: second
double GameTimeController::moveTimeConsumed() const
{
    /// No floor: an engine that answers at once is charged nothing extra. At fast time
    /// controls a 10ms floor alone would spend a whole clock (a 244-ply game is 122 moves a
    /// side). The only division by elapsed time, the NPS column in tourstats, guards itself
    /// with max(0.1, elapsed).
    ///
    /// Whole milliseconds, rounded down, as cutechess-cli and fastchess charge.
    auto diff = std::chrono::steady_clock::now() - moveStartClock;
    auto ms = extraTimeConsummed * 1000 + std::chrono::duration<double, std::milli>(diff).count();
    /// the epsilon keeps a stored whole number of ms (extraTimeConsummed) from
    /// rounding down to the one below after the trip through seconds
    return std::floor(ms + 1e-6) / 1000; // convert into second
}

void GameTimeController::storeCurrentMoveTimeConsumed()
{
    /// "=", not "+=": moveTimeConsumed() already includes extraTimeConsummed,
    /// so a second pause in the same move counted the first part twice
    extraTimeConsummed = moveTimeConsumed();
}

double GameTimeController::getExtraTimeConsummed() const
{
    return extraTimeConsummed;
}

double GameTimeController::getTimeLeft(Side side) const
{
    auto sd = static_cast<int>(side);
    assert(sd == 0 || sd == 1);
    return timeLeft[sd];
}

/// additionalMs is in milliseconds: the caller passes ms (the online-EGTB pause, 10 s).
bool GameTimeController::isTimeOver(Side side, int additionalMs)
{
    auto sd = static_cast<int>(side);
    TimeController& tc = timeControllers[sd];
    if (tc.mode != TimeControlMode::movetime && tc.mode != TimeControlMode::standard
        && tc.mode != TimeControlMode::allmoves) {
        return false;
    }

    lastQueryConsumed = moveTimeConsumed();
    /// ">", not ">=": using exactly the time left is not over it (cutechess-cli and
    /// fastchess flag only past it); with whole milliseconds charged the two now meet
    if (lastQueryConsumed > timeLeft[sd] + tc.margin + additionalMs / 1000.0) {
        return true;
    }
    return false;
}


void GameTimeController::setupClocksBeforeThinking(Side side, int halfMoveCnt)
{
    auto sd = static_cast<int>(side);
    TimeController& tc = timeControllers[sd];

    extraTimeConsummed = 0;

    if (tc.mode == TimeControlMode::movetime || halfMoveCnt == 0) {
        timeLeft[sd] = tc.time;

        if (halfMoveCnt == 0 || timeControllers[1 - sd].mode == TimeControlMode::movetime) {
            timeLeft[1 - sd] = timeControllers[1 - sd].time;
        }
    } else if (tc.mode == TimeControlMode::standard || tc.mode == TimeControlMode::allmoves) {
        assert(halfMoveCnt);
        if (halfMoveCnt > 1) { /// ignored for 0, 1 (first move)
            timeLeft[sd] += (tc.incrementMode ? tc.increment : 0) + increment_extra_before[sd];
        }

        /// Reset times after n moves
        if (tc.moves && tc.mode == TimeControlMode::standard) {
            int fullCnt = halfMoveCnt / 2; // cnt from 0
            if (fullCnt > 1 && fullCnt % tc.moves == 0) {
                timeLeft[sd] += tc.time;
            }
        }
    }

    startMoveTimeClock();
}

void GameTimeController::udateClockAfterMove(Side side, int halfMoveCnt, double moveElapse, int wmstime,
                                             int bmstime)
{
    (void)halfMoveCnt;

    auto sd = static_cast<int>(side);
    TimeController& tc = timeControllers[sd];

    if (tc.mode != TimeControlMode::standard && tc.mode != TimeControlMode::allmoves) {
        return;
    }

    if (wmstime >= 0 && bmstime >= 0) {
        timeLeft[W] = static_cast<double>(wmstime) / 1000;
        timeLeft[B] = static_cast<double>(bmstime) / 1000;
    } else {
        timeLeft[sd] -= moveElapse;
    }

    timeLeft[sd] += increment_extra_after[sd];

    /// The side to move now has its own clock from this moment
    extraTimeConsummed = 0;
    startMoveTimeClock();
}

bool GameTimeController::isValid() const
{
    return timeControllers[0].isValid() && timeControllers[1].isValid() && timeLeft[0] >= 0
           && timeLeft[1] >= 0;
}

void GameTimeController::updateTimeLeft(int wtime, int btime)
{
    timeLeft[W] = wtime;
    timeLeft[B] = btime;
}
