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

#include <assert.h>

#include "gamecallback.h"
#include "game.h"
#include "mng/bookmng.h"

using namespace banksia;

GameCallback::GameCallback() { }

GameCallback::GameCallback(const GameCallback& other)
{
    cloneFrom(other);
}

void GameCallback::clear()
{
    {
        std::lock_guard<std::mutex> dolock(logMutex);
        logMap.clear();
    }
    {
        std::lock_guard<std::mutex> dolock(esMutex);
        engineScoreMap.clear();
    }
    {
        std::lock_guard<std::mutex> dolock(oMutex);
        overrideOptionMap.clear();
    }
    {
        std::lock_guard<std::mutex> dolock(probeMutex);
        probeFunc = nullptr;
        adjudicationFunc = nullptr;
    }

    {
        std::lock_guard<std::mutex> dolock(eventMutex);
        happenedEventMap.clear();
    }
    {
        std::lock_guard<std::mutex> dolock(resignsMutex);
        resignMap.clear();
    }

    {
        std::lock_guard<std::mutex> dolock(playerChangedMutex);
        playerChangedMap.clear();
    }
}

void GameCallback::log(const Game* game, const EngineLog& engineLog) const
{
    if (!game || !game->board || logMap.empty()) return;

    std::lock_guard<std::mutex> dolock(logMutex);

    assert(game);
    for (auto&& l : logMap) {
        (l.second)(game, engineLog);
    }
}

void GameCallback::engineScore(const Game* game, int playerIdNumber, EngineScoreType est, int idx) const
{
    std::lock_guard<std::mutex> dolock(esMutex);
    for (auto&& e : engineScoreMap) {
        (e.second)(game, playerIdNumber, est, idx);
    }
}

// implemented by gameMng
void GameCallback::overallCall(const Engine* engine, Option& option, bool gpu) const
{
    std::lock_guard<std::mutex> dolock(oMutex);
    for (auto&& oo : overrideOptionMap) {
        (oo.second)(engine, option, gpu);
    }
}


void GameCallback::probe(Game* game, bool forBestMove, std::function<void(Move)> gotMoveCallback) const
{
    (void)game;
    (void)forBestMove;

    /// Probing the book mid-game is a display feature: a GUI shows the book
    /// moves available in the current position. A tournament game gets its
    /// opening from the match record, so there is nothing to probe for.
    if (gotMoveCallback) {
        gotMoveCallback(Move::illegalMove);
    }
}

void GameCallback::hasEvent(const banksia::Game* theGame, GameEvent ge, const MoveFull& m) const
{
    std::lock_guard<std::mutex> dolock(eventMutex);
    for (auto&& h : happenedEventMap) {
        (h.second)(theGame, ge, m);
    }
}

void GameCallback::playerChangeState(const Player* player, PlayerState state) const
{
    std::lock_guard<std::mutex> dolock(playerChangedMutex);
    for (auto&& h : playerChangedMap) {
        (h.second)(player, state);
    }
}

void GameCallback::resign(Game* game, Player* player) const
{
    std::lock_guard<std::mutex> dolock(resignsMutex);
    assert(player);
    for (auto&& r : resignMap) {
        (r.second)(game, player);
    }
}

bool GameCallback::isGameOver() const
{
    return !game || game->getState() > GameState::playing;
}

void GameCallback::cloneFrom(const GameCallback& other)
{
    logMap = other.logMap;
    engineScoreMap = other.engineScoreMap;
    overrideOptionMap = other.overrideOptionMap;
    probeFunc = other.probeFunc;
    adjudicationFunc = other.adjudicationFunc;
    happenedEventMap = other.happenedEventMap;
    resignMap = other.resignMap;
}

void GameCallback::addFrom(const GameCallback& other)
{
    {
        std::lock_guard<std::mutex> dolock(logMutex);
        if (!other.logMap.empty()) {
            logMap.insert(other.logMap.begin(), other.logMap.end());
        }
    }

    {
        std::lock_guard<std::mutex> dolock(esMutex);
        if (!other.engineScoreMap.empty()) {
            engineScoreMap.insert(other.engineScoreMap.begin(), other.engineScoreMap.end());
        }
    }
    {
        std::lock_guard<std::mutex> dolock(oMutex);
        if (!other.overrideOptionMap.empty()) {
            overrideOptionMap.insert(other.overrideOptionMap.begin(), other.overrideOptionMap.end());
        }
    }

    {
        std::lock_guard<std::mutex> dolock(probeMutex);

        if (!probeFunc && other.probeFunc) {
            probeFunc = other.probeFunc;
        }
        if (!adjudicationFunc && other.adjudicationFunc) {
            adjudicationFunc = other.adjudicationFunc;
        }
    }

    {
        std::lock_guard<std::mutex> dolock(eventMutex);
        if (!other.happenedEventMap.empty()) {
            happenedEventMap.insert(other.happenedEventMap.begin(), other.happenedEventMap.end());
        }
    }
    {
        std::lock_guard<std::mutex> dolock(resignsMutex);
        if (!other.resignMap.empty()) {
            resignMap.insert(other.resignMap.begin(), other.resignMap.end());
        }
    }
}

void GameCallback::addHapendedEvent(int idNumber,
                                    std::function<void(const banksia::Game*, banksia::GameEvent,
                                                       const banksia::MoveFull&)>& happenedEventCallback)
{
    std::lock_guard<std::mutex> dolock(eventMutex);
    happenedEventMap[idNumber] = happenedEventCallback;
}

void GameCallback::addScoreCallback(
        int idNumber,
        std::function<void(const banksia::Game*, int, banksia::EngineScoreType, int)>& engineScoreCallback)
{
    std::lock_guard<std::mutex> dolock(esMutex);
    engineScoreMap[idNumber] = engineScoreCallback;
}

void GameCallback::removeHapendedEvent(int idNumber)
{
    std::lock_guard<std::mutex> dolock(eventMutex);
    auto it = happenedEventMap.find(idNumber);
    if (it != happenedEventMap.end()) {
        happenedEventMap.erase(it);
    }
}

void GameCallback::removeScoreCallback(int idNumber)
{
    std::lock_guard<std::mutex> dolock(esMutex);
    auto it = engineScoreMap.find(idNumber);
    if (it != engineScoreMap.end()) {
        engineScoreMap.erase(it);
    }
}

void GameCallback::remove(int idNumber)
{
    {
        std::lock_guard<std::mutex> dolock(logMutex);
        auto it = logMap.find(idNumber);
        if (it != logMap.end()) {
            logMap.erase(it);
        }
    }

    removeScoreCallback(idNumber);

    {
        std::lock_guard<std::mutex> dolock(oMutex);
        auto it = overrideOptionMap.find(idNumber);
        if (it != overrideOptionMap.end()) {
            overrideOptionMap.erase(it);
        }
    }

    removeHapendedEvent(idNumber);

    {
        std::lock_guard<std::mutex> dolock(resignsMutex);
        auto it = resignMap.find(idNumber);
        if (it != resignMap.end()) {
            resignMap.erase(it);
        }
    }
}
