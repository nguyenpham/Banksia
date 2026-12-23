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

#ifndef BANKSIA_PLAYER_ENGINE_H
#define BANKSIA_PLAYER_ENGINE_H

#include <atomic>
#include <functional>
#include <vector>
#include <set>
#include <unordered_map>

#include "3rdparty/process/process.hpp"

#include "config.h"

#include "compplayer.h"

/// ---------------------------------------------------------------------------
/// Optional engine stderr capture.
///
/// A chess engine's stderr usually only carries banner text or debug noise.
/// Capturing it costs one extra OS pipe + one extra reader thread per running
/// engine (on Windows a dedicated stderr thread; on Unix an extra polled fd),
/// for output that is normally discarded. It is therefore OFF by default.
/// ---------------------------------------------------------------------------

namespace banksia {

    /////////////////////////////////////////////
    class Engine : public CompPlayer
    {
    public:
        /// Operating-system priority of the engine processes: -1 the parent's (inherited, the default), 0 normal, 1 below normal (POSIX nice 10), 2 idle
        /// (nice 19; raising back to 0 may need rights on POSIX). A long book run should not slow
        /// the desktop, and a match should not be starved by it. defaultProcessPriority is for every engine
        /// (banksia's -priority); processPriority >= 0 overrides it for one engine.
        static int defaultProcessPriority;
        int processPriority = -1;
        static bool setProcessPriority(TinyProcessLib::Process::id_type pid, int level);

    protected:
        /// Stops the process and joins its threads; derived destructors call it first (engine.cpp)
        void stopProcess();

        static constexpr std::chrono::milliseconds period_being_killed { 6000 };
        static constexpr std::chrono::milliseconds period_deattach { 20000 };
        static constexpr std::chrono::milliseconds period_init { 500 };

        /// changable: an engine that announces a long think can ask for more
        std::chrono::milliseconds period_ping { 15000 };
        std::chrono::milliseconds period_idle_dead { 35000 };

        Deadline initDeadline;

    public:
        Engine() : CompPlayer("", PlayerType::engine) { initData(); }
        Engine(const Config& config) : CompPlayer(config.name, PlayerType::engine), config(config)
        {
            initData();
        }
        Engine(const std::string& name) : CompPlayer(name, PlayerType::engine) { initData(); }
        virtual ~Engine() override;

        virtual const char* className() const override { return "Engine"; }

        bool isWritable() const;

        virtual void tickWork() override;
        void initData();

        virtual bool kickStart() override;
        virtual bool kickStart(const std::string& cmd, const std::string& folder,
                               const std::vector<std::string>& initStringList);

        /// The engine's `initStrings`, written to it verbatim once its protocol
        /// handshake has completed. Sent after the configured options, so a
        /// user's own line wins where the two overlap.
        void sendInitStrings();

        virtual bool stopThinking() override;
        /// quit() was asked for since the last kickStart(): a process made after it is ended at
        /// once (kickStart's worker)
        std::atomic<bool> quitAsked { false };

        virtual bool stop() = 0;

        virtual bool quit() override;
        virtual bool kill() override;

        virtual void attached() override;

        virtual bool isSafeToDeattach() const override;
        virtual bool isSafeToDelete() const;

        virtual const std::vector<std::string>& protocolVector() const = 0;

        virtual void parseLine(int, const std::string&, const std::string&) { }
        virtual const std::unordered_map<std::string, int>& getEngineCmdMap() const = 0;

        virtual bool sendOption(const std::string& optionName, int val) = 0;
        virtual void moveNow() = 0;

        virtual void engineMove_thread(const Move& move, const std::string& moveString, EngineComputingState);
        virtual bool engineMove(const Move& move, const std::string& moveString, EngineComputingState);

        virtual bool sendPing() = 0;
        virtual bool clearHash() { return false; }

        virtual bool isPonderOn() const { return false; }

        virtual bool isComputing() const { return computingState != EngineComputingState::idle; }
        /// A newer search has been started (or is being started) since the answer being handed
        /// on; the caller holds syncMutex. Engine::engineMove then leaves computingState alone
        virtual bool newerSearchStarted_locked() const { return false; }

        virtual bool sendQuit();
        virtual void parseLine(const std::string&);

        virtual bool isGPUEngine() const override { return config.gpu; }

        virtual void setColor(uint32_t color) override
        {
            CompPlayer::setColor(color);
            config.color = color;
        }

        virtual uint32_t getColor() const override { return config.color; }

    protected:
        virtual void resetPing();
        virtual void resetIdle();
        virtual void engineSentCorrectCmds();

        virtual void read_stdout(const char* bytes, size_t n);
#ifdef BANKSIA_READ_ENGINE_STDERR
        virtual void read_stderr(const char* bytes, size_t n);
#endif

        bool exited() const;

        virtual bool isIdleCrash() const;

        virtual void tickPing();

        void updatePvBoard();

    public:
        virtual bool write(const std::string&);
        virtual bool write(const std::vector<std::string>&);
        virtual void newGame() override;

        /// Optional observer for every raw line the engine writes, called from
        /// parseLine() -- which runs on the process reader thread, not on the
        /// thread that owns this object.
        ///
        /// SET IT BEFORE kickStart() AND NEVER AFTERWARDS. Assigning a
        /// std::function while another thread may be invoking it is a race on
        /// the function object itself, not merely on what it captures, and it
        /// would be rare and timing-dependent. Installing it before the process
        /// exists means the reader thread has not been created yet. Anything
        /// that needs to start and stop observing should flip its own flag from
        /// inside the callback instead of reassigning this.
        ///
        /// parseLine is a hot path; keep the callback cheap.
        std::function<void(const std::string&)> lineObserver = nullptr;

        /// Computing info
        EngineComputingState computingState = EngineComputingState::idle;
        Config config;

        Protocol protocol = Protocol::none;

        Move compMove;
        std::string compMoveString;

        int ponderhitCnt = 0, computeMoveCnt = 0;

        enum class SyncTask { newgame, go };

        virtual bool candoSyncTaskNow(SyncTask task) = 0;
        virtual bool doSyncTask() = 0;

        int arrowDelta = 0;
        Deadline killDeadline;
        int correctCmdCnt = 0;


    protected:
        std::mutex syncMutex;
        std::vector<SyncTask> syncTasks;

        Deadline deattachDeadline;
        Stopwatch pingWatch, idleWatch;

        TinyProcessLib::Process::id_type processId = 0;


    private:
        const size_t process_buffer_size = 16 * 1024;
        std::string lastIncompletedStdout;
        std::mutex writeMutex;

        TinyProcessLib::Process* process = nullptr;
        std::thread* pThread = nullptr;
    };


} // namespace banksia

#endif /* BANKSIA_PLAYER_ENGINE_H */
