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

#ifndef BANKSIA_PLAYER_UCIENGINE_H
#define BANKSIA_PLAYER_UCIENGINE_H

#include <stdio.h>
#include <atomic>
#include <chrono>
#include <map>

#include "engine.h"

namespace banksia {

    class UciEngine : public Engine
    {
    private:
        enum class UciEngineCmd {
            uciok,
            readyok,
            option,
            info,
            bestmove,
            nobestmove,
            theId,
            copyprotection,
            registration,
            uci
        };

    public:
        UciEngine() : Engine() { protocol = Protocol::uci; }
        UciEngine(const Config& config) : Engine(config) { protocol = Protocol::uci; }
        virtual ~UciEngine() { stopProcess(); delete pendingBoard; }

        virtual const char* className() const override { return "UciEngine"; }

        virtual const std::vector<std::string>& protocolVector() const override;

        virtual void newGame() override;

        virtual bool sendPing() override;
        virtual bool isWaitingReady() const override;
        virtual bool sendPong();

        virtual void updateBoard() override;
        virtual bool goPonder() override;
        virtual bool go() override;

        virtual void takeBack() override;
        virtual bool stop() override;
        /// "stop" sent again while its bestmove is overdue (see stopSentAt)
        virtual void tickPing() override;
        virtual void moveNow() override;

        virtual void prepareToDeattach() override;
        virtual bool sendOption(const std::string& optionName, int val) override;
        virtual bool sendOption(const std::string& optionName, const std::string& valString);

        virtual bool clearHash() override;

        virtual bool isPonderOn() const override;


        Move getPonderingMove() const { return ponderingMove; }
        void setPonderingMove(const Move& move) { ponderingMove = move; }

        virtual bool doSyncTask() override;
        virtual std::string getPositionString(const Move& ponderMove) const;

    private:
        void newGame_straight();
        bool go_straight();

        virtual bool candoSyncTaskNow(SyncTask task) override;

    protected:
        virtual const std::unordered_map<std::string, int>& getEngineCmdMap() const override;
        virtual void parseLine(int, const std::string&, const std::string&) override;

        std::vector<std::string> getGoString(const Move& pondermove);

        virtual bool sendOptions();

        virtual std::string getStartingFen(const MoveFormat&);

    private:
        std::string timeControlString() const;
        std::string timeControlString_uci() const;
        std::string timeControlString_ucci() const;
        bool ucciUsesMillisec() const;
        std::string ucciTime(double seconds) const;
        bool parseOption(const std::string& str);
        bool parseInfo(const std::string& line);
        bool parseUci(const std::string& line);


        void logSpecial(const std::string& name, const std::string& s);

        /// Options sent while a search runs: Stockfish does not read "stop" again until a Hash or Threads change mid-search has finished, which
        /// for "go infinite" is never. They are held here and written once the search has ended
        /// (bestmove), or before the next search. expectingBestmove changes under the same mutex,
        /// and stop() reads it under it.
        void writePendingOptions_locked();
        std::mutex pendingOptionMutex;
        std::vector<std::string> pendingOptions;

        /// The position of a "go" asked for while the engine still searches the last one: it waits here until "bestmove" and is taken by
        /// the queued go (adoptPendingBoard), so the old search's last lines are never read
        /// against the new position and the board is not replaced while the engine's thread reads it.
        /// The last exact line's PV of each multipv of the current search. When the time runs out mid-iteration,
        /// Stockfish's last line is a fail-high/low ("score cp -41 lowerbound") whose PV is cut to
        /// one or two moves: it would replace the whole line the Coach, reviews and PGN comments
        /// read. A bound line keeps the score but takes this PV back when its first move is the
        /// same. Under esMutex; cleared when a search starts.
        std::map<int, std::string> exactPvs;
        static std::string firstPvMove(const std::string& pv);

        BoardCore* pendingBoard = nullptr;
        bool hasPendingBoard = false;
        std::mutex boardSwapMutex;
        void adoptPendingBoard();

        /// A search is being started (go_straight until its "go" is written, under syncMutex): a go
        /// asked for meanwhile is queued like one during a search, so the GUI's go and the
        /// queued go run by the engine's thread cannot both start a search.
        bool goInFlight = false;
        bool busy_locked() const { return expectingBestmove || goInFlight || !syncTasks.empty(); }
        virtual bool newerSearchStarted_locked() const override { return expectingBestmove || goInFlight; }

        bool expectingBestmove = false;
        /// "stop" already sent for the search under way: a position change in an analysis sent
        /// it twice in the same millisecond. Cleared with every new search.
        bool stopSent = false;
        /// when "stop" went out, and how often it was sent again since. Arasan 26.1 loses a
        /// "stop" that comes right after "go infinite" (or "go ponder") and searches on for ever. It is sent
        /// again every 700 ms, at most 8 times, while no bestmove came. Under pendingOptionMutex.
        std::chrono::steady_clock::time_point stopSentAt;
        int stopResends = 0;

        /// "isready" sent and not yet answered; newGameReadyGate is set by
        /// newGame_straight() and holds the game until every pending ping is answered
        /// or newGameReadyDeadline passes.
        std::atomic<int> pendingReadyOk{0};
        std::atomic<bool> newGameReadyGate{false};
        std::chrono::steady_clock::time_point newGameReadyDeadline{};

        Move ponderingMove;
        static const std::unordered_map<std::string, int> uciEngineCmd;
    };

} // namespace banksia

#endif /* BANKSIA_PLAYER_UCIENGINE_H */
