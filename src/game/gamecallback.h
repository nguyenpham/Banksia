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

#ifndef BANKSIA_GAME_GAMECALLBACK_H
#define BANKSIA_GAME_GAMECALLBACK_H

#include <functional>
#include <vector>
#include <unordered_map>

#include "base/base.h"
#include "base/enginescore.h"

#include "player/option.h"


namespace banksia {

    enum class PlayerType { human, engine, online, none };

    enum class PlayerState { none, starting0, starting, ready, playing, stopping, stopped, max };

    enum class EngineComputingState { idle, thinking, pondering };
    enum class PlayerPurpose { normal, analysis };


    enum class GameEvent {
        gameCreated,
        gameRemoved,
        moveMade,
        moveRefused,
        gameOver,
        stateChanged,
        updateWholeBoard,
        analysisInit,
        analysisBestMove,
        analysisOnflyGo,
        analysisFinish,
        probed,
        max
    };


    class Game;
    class Player;
    class Engine;

    class GameCallback
    {
    public:
        GameCallback();
        GameCallback(const GameCallback&);
        void clear();

        void log(const Game*, const EngineLog& engineLog) const;
        void engineScore(const Game*, int, EngineScoreType, int) const;
        void overallCall(const Engine*, Option&, bool) const;
        void hasEvent(const Game*, GameEvent, const MoveFull&) const;
        void playerChangeState(const Player*, PlayerState) const;
        void probe(Game*, bool, std::function<void(Move)> gotMoveCallback) const;
        void resign(Game*, Player*) const;
        bool isGameOver() const;

        void cloneFrom(const GameCallback&);
        void addFrom(const GameCallback&);
        void remove(int);

        void addHapendedEvent(
                int idNumber,
                std::function<void(const banksia::Game*, banksia::GameEvent, const banksia::MoveFull&)>&);
        void addScoreCallback(int idNumber,
                              std::function<void(const banksia::Game*, int, banksia::EngineScoreType, int)>&);

        void removeHapendedEvent(int idNumber);
        void removeScoreCallback(int idNumber);


        std::unordered_map<int, std::function<void(const Game*, const EngineLog&)>> logMap;
        std::unordered_map<int, std::function<void(const Game*, int, EngineScoreType, int)>> engineScoreMap;
        std::unordered_map<int, std::function<void(const Engine*, Option&, bool)>> overrideOptionMap;

        std::function<void(Game*, bool, std::function<void(Move)>)> probeFunc = nullptr;
        std::function<void(BoardCore*, std::function<void(Result)>)> adjudicationFunc = nullptr;
        std::unordered_map<int, std::function<void(const Game*, GameEvent, const MoveFull&)>>
                happenedEventMap;
        std::unordered_map<int, std::function<void(const Player*, PlayerState)>> playerChangedMap;

        std::unordered_map<int, std::function<void(Game*, Player*)>> resignMap;

        Game* game = nullptr;
        std::function<BoardCore*(BoardCore*, PlayerPurpose)> cloneBoard;

    private:
        mutable std::mutex logMutex, esMutex, oMutex, eventMutex, playerChangedMutex, probeMutex,
                resignsMutex;
    };

}

#endif /* BANKSIA_GAME_GAMECALLBACK_H */
