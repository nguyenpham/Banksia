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

#ifndef BANKSIA_PLAYER_PLAYER_H
#define BANKSIA_PLAYER_PLAYER_H

#include <stdio.h>

#include "base/base.h"
#include "game/gametime.h"
#include "option.h"
#include "game/gamecallback.h"

namespace banksia {
    /////////////////////////////////////////////
    class GameCallback;

    class Player : public Obj, public Tickable
    {
    public:
        Player();
        Player(const std::string& name, PlayerType type);
        virtual ~Player();

        void setIdNumber(int k);
        virtual bool isValid() const override;
        virtual std::string toString() const override;
        virtual const char* className() const override { return "Player"; }

        virtual std::string getName() const;
        void setName(const std::string& newName);
        virtual std::string getDisplayName() const;

        virtual PlayerState getState() const { return state; }
        std::string getStateName() const;

        virtual void setState(PlayerState st);
        /// How long this player has been in its current state. Used to tell a
        /// player that has settled from one that has only just arrived.
        bool inStateFor(std::chrono::milliseconds d) const { return stateWatch.longerThan(d); }

        virtual bool kickStart() { return false; }
        virtual bool stopThinking() { return false; }
        virtual bool quit() { return false; }
        virtual bool kill() { return false; }

        virtual void newGame();

        virtual void attach(ChessVariant, const GameTimeController*,
                            std::function<void(bool, const Move&, const std::string&, double, int, int,
                                               EngineComputingState)>,
                            GameCallback*);

        virtual void updateBoard();
        virtual bool updateVariant(banksia::ChessVariant variant);

        virtual void deattach();
        virtual bool isAttached() const;
        virtual bool isSafeToDeattach() const = 0;
        virtual void prepareToDeattach() = 0;

        /// True while the player is still setting up a new game off the clock (a UCI
        /// engine between "ucinewgame"+"isready" and "readyok"): the game waits for it
        /// before starting the clock. See UciEngine::newGame_straight().
        virtual bool isWaitingReady() const { return false; }

        virtual bool goPonder();
        virtual bool go();
        virtual void probe(bool forBestMove, std::function<void(Move)> gotMoveCallback);

        virtual void onMoveMade(const Move& move);
        virtual bool oppositeMadeMove(const Move& move, const std::string& sanMoveString);

        bool isEngine() const { return type == PlayerType::engine; }

        bool isHuman() const { return type == PlayerType::human; }

        bool isRemote() const { return type == PlayerType::online; }

        bool isStopped() const;

        virtual bool equalId(int anIdNumber) const { return idNumber == anIdNumber; }

        virtual bool equalId(const Player* aPlayer) const { return aPlayer && idNumber == aPlayer->idNumber; }

        virtual const BoardCore* getBoard() const
        {
            /// remote player may have not board ?
            return board;
        }

        virtual void setBoard(BoardCore* b)
        {
            assert(b);
            board = b;
        }

        bool isGameOver() const;

        virtual void takeBack() { }
        virtual void requestUpdateCurrentPosition() { }

        ChessVariant variant;
        PlayerPurpose purpose = PlayerPurpose::normal;
        MoveFormat moveFormat;

        virtual void setPurpose(PlayerPurpose _purpose) { purpose = _purpose; }

        virtual bool isGPUEngine() const { return false; }

        virtual void tickWork() override;

        virtual uint32_t getColor() const { return color; }
        virtual void setColor(uint32_t c) { color = c; }

        int idNumber; /// a random number, for multi purposes
        std::vector<MoveFull> excludedMoveList;
        std::vector<std::string> includedMoveList;

        EngineScore getEs() const
        {
            std::lock_guard<std::mutex> dolock(esMutex);
            return es;
        }

        void setEs_elapsedInMillisecond(int elapsedInMillisecond)
        {
            std::lock_guard<std::mutex> dolock(esMutex);
            es.elapsedInMillisecond = elapsedInMillisecond;
        }

        virtual void updateElapse(int elapsedInMillisecond);
        GameCallback* gameCallback = nullptr;

        virtual void log(const std::string& line, LogType engineLog) const;

    protected:
        mutable std::mutex esMutex;
        EngineScore es;

        uint32_t color = 0xff00ff00;


        virtual void attached() { }

        std::string name;

        PlayerType type;
        PlayerState state = PlayerState::none;
        Stopwatch stateWatch;

        std::function<void(bool, const Move&, const std::string&, double, int, int, EngineComputingState)>
                moveReceiver = nullptr;

        BoardCore* board = nullptr;
        const GameTimeController* gameTimeController = nullptr;


        std::mutex waitingMoveMutex;
        Move waitingMove = Move::illegalMove;
        std::string waitingMoveString;
        int waitingPeriod, waitingWTime, waitingBTime;
    };


    class Human : public Player
    {
    public:
        static const std::string humanDisplayName;
        static const std::string humanName;
        static const std::string humanNamePrefix;
        static bool isHumanName(const std::string& name);
        static std::string getPureHumanName(const std::string& name);
        static std::string createHumanName(const std::string& name);

        Human() : Player(humanName, PlayerType::human) { }
        Human(const std::string& name) : Player(createHumanName(name), PlayerType::human) { }
        virtual ~Human() { }

        virtual std::string getDisplayName() const override;

        bool kickStart() override
        {
            setState(PlayerState::ready);
            return true;
        }
        bool stopThinking() override { return true; }
        bool quit() override { return true; }
        bool kill() override { return true; }
        bool isSafeToDeattach() const override { return true; }
        void prepareToDeattach() override { }

        virtual bool go() override;
    };


} // namespace banksia


#endif /* BANKSIA_PLAYER_PLAYER_H */
