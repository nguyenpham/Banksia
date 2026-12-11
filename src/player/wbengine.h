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

#ifndef BANKSIA_PLAYER_WBENGINE_H
#define BANKSIA_PLAYER_WBENGINE_H

#include <stdio.h>

#include "engine.h"

namespace banksia {

    class WbEngine : public Engine
    {
    private:
        enum class WbEngineCmd {
            feature,
            move,
            resign,
            offer,
            illegal,
            error,
            ping,
            pong,
            tellopponent,
            tellothers,
            tellall,
            telluser,
            tellusererror,
            tellicsnoalias,
        };

    public:
        WbEngine() : Engine() { protocol = Protocol::wb; }
        WbEngine(const Config& config) : Engine(config) { protocol = Protocol::wb; }
        virtual ~WbEngine() { stopProcess(); }

        virtual const char* className() const override { return "WbEngine"; }
        virtual const std::vector<std::string>& protocolVector() const override;

        virtual void newGame() override;
        virtual void updateBoard() override;

        virtual void prepareToDeattach() override;

        virtual bool sendPing() override;
        virtual bool sendPong(const std::string&);

        virtual bool goPonder() override;
        virtual bool go() override;
        virtual void moveNow() override;

        virtual bool stop() override;
        virtual void tickWork() override;

        virtual bool oppositeMadeMove(const Move& move, const std::string& sanMoveString) override;

        bool _oppositeMadeMove(const Move& move, const std::string& sanMoveString);
        bool oppositeMadeMove();

        virtual bool sendOption(const std::string& optionName, int val) override;

        void parseThinking(const std::string& line);

        void parseFeatures(const std::string& line);

        virtual void takeBack() override;
        virtual void requestUpdateCurrentPosition() override;
        virtual bool isPonderOn() const override;

    private:
        void setupBoard();

        bool go_straight();
        void newGame_straight();

        bool sendOptions();
        const std::unordered_map<std::string, int>& getEngineCmdMap() const override;
        void parseLine(int, const std::string&, const std::string&) override;

        bool parseFeature(const std::string& featureName, const std::string& content, bool quote);

        using Engine::engineMove;
        bool engineMove(const std::string& moveString);

        bool isFeatureOn(const std::string& featureName, bool defaultValue = false);
        bool sendMemoryAndCoreOptions();

        bool isIdleCrash() const override;
        void tickPing() override;

        std::string move2String(const Move& move, const std::string& sanMoveString) const;

        std::string timeControlString() const;
        std::vector<std::string> timeLeftString() const;
        virtual bool candoSyncTaskNow(SyncTask task) override;
        virtual bool doSyncTask() override;

        Move oppositeMadeMove_move = Move::illegalMove;
        std::string oppositeMadeMove_sanMoveString;

        bool needUpdateCurrentPosition = false;
        std::map<std::string, std::string> featureMap;

        int pingCnt = 0, expectingPongCnt = 0, pongCnt = 0;
        static const std::unordered_map<std::string, int> wbEngineCmd;
        Deadline readyDelay;

        /// how long an engine may stay silent after "protover 2" before it is taken as not working
        static constexpr std::chrono::milliseconds period_silent_start { 5000 };
        /// no "pong" this long after a "ping": the engine is driven without pings (giveUpPing)
        static constexpr std::chrono::milliseconds period_pong_wait { 5000 };
        Stopwatch pongWaitWatch;
        void giveUpPing();

        /// Play: the engine was given "go" this game and no "force" since -- it plays its side, the
        /// opponent's move (held in pendingOppMove until it is asked to move) is all it needs
        bool writeForce();
        bool writeClocks();
        std::mutex pendingMutex;
        bool inPlay = false;
        std::string pendingOppMove;
        std::mutex boardMutex; ///< board / pvBoard: replaced by the tick thread, read by the reader thread
        bool noSetboardWarned = false;

        bool feature_san = false, feature_usermove = false, feature_ping = false;
        bool feature_done_finished = true;
    };

} // namespace banksia

#endif /* WbEngineplayer_hpp */
