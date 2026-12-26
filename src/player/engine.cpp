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

#include <iostream>

#if (defined _WIN32) && (defined UNICODE)
#include <locale>
#include <codecvt>
#endif

#include <thread>

#if defined(_WIN32) || defined(_WIN64)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/resource.h>
#endif

#include <cstdio>
#include "engine.h"
#include "game/game.h"


using namespace banksia;

int Engine::defaultProcessPriority = -1;

bool Engine::setProcessPriority(TinyProcessLib::Process::id_type pid, int level)
{
    if (!pid || level < 0) {
        return true; /// -1: the parent's priority (a new process inherits it)
    }
#if defined(_WIN32) || defined(_WIN64)
    auto h = OpenProcess(PROCESS_SET_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!h) {
        return false;
    }
    auto ok = SetPriorityClass(h, level == 0 ? NORMAL_PRIORITY_CLASS : level == 1 ? BELOW_NORMAL_PRIORITY_CLASS : IDLE_PRIORITY_CLASS) != 0;
    CloseHandle(h);
    return ok;
#else
    return setpriority(PRIO_PROCESS, static_cast<id_t>(pid), level == 0 ? 0 : level == 1 ? 10 : 19) == 0;
#endif
}

namespace {
    /// How an engine process ended. On Windows a program that cannot run ends with an
    /// NTSTATUS code (a large negative number as int), or CreateProcess refuses it (openError);
    /// both are explained instead of a bare "exit code -1073741515" or "exit code -1".
    std::string exitDescription(int exitStatus, int termSignal, unsigned long openError)
    {
        if (termSignal) {
            return "killed by signal " + std::to_string(termSignal);
        }
#if defined(_WIN32) || defined(_WIN64)
        if (openError) {
            switch (openError) {
            case 2: /// ERROR_FILE_NOT_FOUND
            case 3: /// ERROR_PATH_NOT_FOUND
                return "Windows error " + std::to_string(openError) + ": the program file was not found";
            case 193: /// ERROR_BAD_EXE_FORMAT
                return "Windows error 193: not a Windows program, or a damaged one";
            case 216: /// ERROR_EXE_MACHINE_TYPE_MISMATCH
                return "Windows error 216: a program for another processor (an ARM or 32-bit build?)";
            case 5: /// ERROR_ACCESS_DENIED
                return "Windows error 5: access denied (blocked by the antivirus or by permissions?)";
            default:
                return "Windows error " + std::to_string(openError) + ": the program could not be started";
            }
        }
        char hex[16];
        snprintf(hex, sizeof(hex), "0x%08X", static_cast<unsigned>(exitStatus));
        switch (static_cast<unsigned>(exitStatus)) {
        case 0xC0000135u: /// STATUS_DLL_NOT_FOUND
            return std::string("exit code ") + hex + ": a DLL the program needs is missing";
        case 0xC0000139u: /// STATUS_ENTRYPOINT_NOT_FOUND
        case 0xC0000138u: /// STATUS_ORDINAL_NOT_FOUND
            return std::string("exit code ") + hex
                   + ": a DLL the program uses is another version than it was built with";
        case 0xC000007Bu: /// STATUS_INVALID_IMAGE_FORMAT
            return std::string("exit code ") + hex + ": the program or a DLL it uses is for another processor (32/64-bit)";
        case 0xC000001Du: /// STATUS_ILLEGAL_INSTRUCTION
            return std::string("exit code ") + hex
                   + ": the program uses processor instructions this computer lacks (try a build for an older processor)";
        case 0xC0000005u: /// STATUS_ACCESS_VIOLATION
            return std::string("exit code ") + hex + ": the program crashed (access violation)";
        case 0xC00000FDu: /// STATUS_STACK_OVERFLOW
            return std::string("exit code ") + hex + ": the program crashed (stack overflow)";
        case 0xC0000409u: /// STATUS_STACK_BUFFER_OVERRUN, also abort()/fail-fast
            return std::string("exit code ") + hex + ": the program aborted";
        default:
            break;
        }
        if ((static_cast<unsigned>(exitStatus) & 0xF0000000u) == 0xC0000000u) {
            return std::string("exit code ") + hex;
        }
#else
        (void)openError;
#endif
        return "exit code " + std::to_string(exitStatus);
    }
}

////////////////////////////////////

void Engine::initData()
{
#ifdef _XIANGQI_
    moveFormat = config.moveFormat;
#endif
}


Engine::~Engine()
{
    stopProcess();
}

/// Stops the engine process and waits for its threads (the worker and, through the Process it
/// deletes, the stdout reader). Every class derived from Engine calls this FIRST in its own
/// destructor: the reader thread calls virtual functions (parseLine, getEngineCmdMap...) for every
/// line, so it must be gone before the derived part is destroyed. Left to ~Engine alone, a busy
/// reader (a program flooding output) reached a pure virtual function of the half-destroyed
/// object and the program aborted. Safe to call more than once.
void Engine::stopProcess()
{
    std::thread* worker = nullptr;
    TinyProcessLib::Process::id_type pid = 0;
    /// before the look at processId: the worker sets processId, then looks at this. Without it a
    /// process made in between was killed neither here nor by the worker
    quitAsked = true;
    {
        std::lock_guard<std::mutex> lock(writeMutex);
        worker = pThread;
        pThread = nullptr;
        pid = processId;
    }

    /// Make sure the engine process is actually gone, otherwise the worker
    /// thread stays blocked inside get_exit_status() and we can never join it.
    if (pid && isRunning(pid)) {
        std::cout << "Warning: a chess engine/program (" << name << ", PID: " << pid
                  << ") refused to stop. Killing it." << std::endl;
        TinyProcessLib::Process::kill(pid, false); // SIGTERM (polite)
        TinyProcessLib::Process::kill(pid, true); // SIGKILL (uncatchable)
    }

    /// Take ownership of the worker thread and wait for it to finish. The join
    /// must happen with writeMutex released, because the worker briefly locks
    /// writeMutex itself when it clears the process pointer on exit.
    if (worker) {
        if (worker->joinable()) {
            /// The worker calls get_exit_status(), which can reach a callback
            /// that destroys this Engine -- so the destructor may be running ON
            /// the worker thread. Joining ourselves is EDEADLK, which
            /// std::thread turns into an exception and terminate() into an
            /// abort.
            if (worker->get_id() == std::this_thread::get_id()) {
                worker->detach();
            } else {
                worker->join();
            }
        }
        delete worker;
    }
}

void Engine::tickWork()
{
    Player::tickWork();

    if (state == PlayerState::starting0) {
        if (initDeadline.expired()) {
            initDeadline.disarm();
            setState(PlayerState::starting);
            write(protocolVector());
        }
        return;
    }

    if (state == PlayerState::stopped || !process) {
        if (state != PlayerState::stopped && state >= PlayerState::stopping) {
            setState(PlayerState::stopped);
        }
        return;
    }

    if (isIdleCrash()) {
        auto str = "Error: " + name + " stalled too long or crashed. Stopped!";
        log(str, LogType::system);
        setState(PlayerState::stopped);
        return;
    }

    if (killDeadline.armed() || state == PlayerState::stopping) {
        if (killDeadline.expired()) {
            kill();

            setState(PlayerState::stopped);
            killDeadline.disarm();
        }
    }
    tickPing();
}

void Engine::tickPing()
{
    if (pingWatch.longerThan(period_ping)) {
        resetPing();
        sendPing();
    }
}

bool Engine::isIdleCrash() const
{
    return idleWatch.longerThan(period_idle_dead);
}

bool Engine::exited() const
{
    return process == nullptr;
}

void Engine::resetPing()
{
    pingWatch.reset();
}

void Engine::resetIdle()
{
    idleWatch.reset();
}

void Engine::engineSentCorrectCmds()
{
    resetIdle();
    resetPing();
    correctCmdCnt++;
}

#ifdef BANKSIA_READ_ENGINE_STDERR
void Engine::read_stderr(const char* bytes, size_t n)
{
    if (!isAttached() || n <= 0 || !gameCallback || state >= PlayerState::stopping) {
        return;
    }
    auto str = std::string(bytes, n);
    log(str, LogType::error);
}
#endif

void Engine::read_stdout(const char* bytes, size_t n)
{
    /// check before use since it may be being deleted
    if (!isAttached() || n <= 0) {
        return;
    }

    std::vector<std::string> vec;
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        if (bytes[i] == '\n') {
            std::string str;
            if (vec.empty()) {
                str += lastIncompletedStdout;
                lastIncompletedStdout = "";
            }

            if (i > k) {
                str += std::string(bytes + k, i + 1 - k);
            }

            std::replace(str.begin(), str.end(), '\t', ' ');
            trim(str);
            if (!str.empty()) {
                vec.push_back(str);
            }

            k = i + 1;
        }
    }

    if (k < n) {
        lastIncompletedStdout += std::string(bytes + k, n - k);
    }

    /// A line longer than the buffer without a newline yet: hand it on as it is
    /// and start afresh. Without the clear, the same text was parsed again on
    /// every later read and then glued in front of the next real line.
    if (vec.empty() && lastIncompletedStdout.length() > process_buffer_size) {
        vec.push_back(lastIncompletedStdout);
        lastIncompletedStdout.clear();
    }

    if (state >= PlayerState::starting) {
        for (auto&& line : vec) {
            parseLine(line);
        }
    }
}

void Engine::parseLine(const std::string& line)
{
    log(line, LogType::fromEngine);

    /// Null for every normal game; see the note on lineObserver in engine.h.
    if (lineObserver) {
        lineObserver(line);
    }

    auto p = line.find(' ');
    auto cmdString = p == std::string::npos ? line : line.substr(0, p);

    auto engineCmdMap = getEngineCmdMap();
    auto it = engineCmdMap.find(cmdString);
    if (it == engineCmdMap.end()) { /// bad cmd
        parseLine(-1, cmdString, line);
        return;
    }

    engineSentCorrectCmds();
    parseLine(it->second, cmdString, line);
}

bool Engine::kickStart()
{
    resetPing();

    if (process) {
        write(protocolVector());
        return true;
    }

    quitAsked = false;
    setState(PlayerState::none);

    kickStart(config.command, config.workingFolder, config.initStringList);
    return true;
}

void Engine::sendInitStrings()
{
    for (auto&& str : config.initStringList) {
        if (str.empty() || !isWritable()) {
            continue;
        }
        write(str);
    }
}

bool Engine::kickStart(const std::string& cmd, const std::string& folder,
                       const std::vector<std::string>& initStringList)
{
    std::vector<TinyProcessLib::Process::string_type> arguments;

#if (defined _WIN32) && (defined UNICODE)
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    auto command = converter.from_bytes(cmd);
    arguments.push_back(command);

    /// app."arguments" from engines.json. config.cpp has always parsed these
    /// into argumentList and written them back out, but nothing ever put them
    /// on the command line, so the documented field did nothing. An engine that
    /// is launched through an interpreter or wrapper -- "python3 engine.py",
    /// "java -jar engine.jar" -- could not be run at all.
    for (auto&& str : config.argumentList) {
        auto s = converter.from_bytes(str);
        arguments.push_back(s);
    }

    auto workingFolder = converter.from_bytes(folder);

#else

    arguments.push_back(cmd);
    /// See the comment above: app."arguments" was parsed, stored and ignored.
    if (!config.argumentList.empty()) {
        arguments.insert(arguments.end(), config.argumentList.begin(), config.argumentList.end());
    }
    /// initStringList is NOT put here. These are commands for the engine, to
    /// be written to its stdin once the protocol handshake is done -- which is
    /// what the field means everywhere else it exists. Passed as argv, for example:
    ///
    ///     engine.exe "setoption name Threads value 1"
    ///
    /// an engine given an argument it does not recognise commonly runs in
    /// batch mode and exits, or refuses to enter its protocol loop at all.
    /// A Stockfish-derived engine even prints its banner and applies the option
    /// before exiting without answering `uci`, so it can look partly alive.
    /// See sendInitStrings().
    (void)initStringList;

    auto workingFolder = folder;
#endif

    assert(!cmd.empty());
    assert(!arguments.empty());
    setState(PlayerState::none);

    auto worker = new std::thread([=, this]() {
        try {
            TinyProcessLib::Config tcfg;
            tcfg.buffer_size = process_buffer_size;

            /// stdout is always consumed (the engine talks to us through it).
            std::function<void(const char*, size_t)> stdoutCallback
                    = [=, this](const char* bytes, size_t n) { read_stdout(bytes, n); };

            /// stderr is optional. When BANKSIA_READ_ENGINE_STDERR is not
            /// defined we pass a null callback: TinyProcessLib then creates no
            /// stderr pipe and spawns no stderr reader thread at all.
            std::function<void(const char*, size_t)> stderrCallback = nullptr;
#ifdef BANKSIA_READ_ENGINE_STDERR
            stderrCallback = [=](const char* bytes, size_t n) { read_stderr(bytes, n); };
#endif

            TinyProcessLib::Process engineProcess(arguments, workingFolder, stdoutCallback, stderrCallback,
                                                  true, tcfg);

            {
                std::lock_guard<std::mutex> lock(writeMutex);
                processId = engineProcess.get_id();
                /// the engine's own threads inherit it
                setProcessPriority(processId, processPriority >= 0 ? processPriority : defaultProcessPriority);
                process = &engineProcess;
            }

            /// quit() came while the process was being made: it found no process to write "quit"
            /// to and took the engine as stopped, and the program ran on until the idle watchdog
            /// stopped it 35 s later
            if (quitAsked) {
                engineProcess.kill(true);
            } else {
                initDeadline.arm(period_init);
                setState(PlayerState::starting0);
            }

            const int exitStatus = engineProcess.get_exit_status(); // blocks until the engine exits
            const int termSignal = engineProcess.get_term_signal();

            /// engine has just exited. If nobody asked it to stop, say how it died: a signal
            /// (SIGBUS from a thread stack overflow, SIGSEGV, SIGABRT...) or an exit code
            if (consoleMode && state > PlayerState::none && state < PlayerState::stopping) {
                log("Error: " + name + " exited unexpectedly, "
                            + exitDescription(exitStatus, termSignal, engineProcess.get_open_error()),
                    LogType::system);
            }
            {
                std::lock_guard<std::mutex> lock(writeMutex);
                process = nullptr;
                processId = 0;
            }
            setState(PlayerState::stopped);
        } catch (std::exception& e) {
            std::cerr << "Exception caught in Engine::kickStart: " << e.what() << std::endl;
            {
                std::lock_guard<std::mutex> lock(writeMutex);
                process = nullptr;
                processId = 0;
            }
            setState(PlayerState::stopped);
        }
    });

    /// Keep ownership of the thread so the destructor can join it cleanly.
    {
        std::lock_guard<std::mutex> lock(writeMutex);
        pThread = worker;
    }
    return true;
}


void Engine::attached()
{
    deattachDeadline.disarm();
    idleWatch.reset();
}

void Engine::updatePvBoard()
{
    /// without a board (no game attached) pvBoard keeps what it has; callers check it
    if (board) {
        pvBoard = Game::cloneBoardFrom(pvBoard, board);
    }
}

bool Engine::isSafeToDeattach() const
{
    return computingState == EngineComputingState::idle || exited() || !isAttached()
           || deattachDeadline.expired();
}

bool Engine::isSafeToDelete() const
{
    return process == nullptr;
}

bool Engine::stopThinking()
{
    return stop();
}

bool Engine::isWritable() const
{
    return state > PlayerState::starting && state < PlayerState::stopped;
}

bool Engine::write(const std::string& str)
{
    const std::vector<std::string> v { str };
    return write(v);
}

bool Engine::write(const std::vector<std::string>& v)
{
    if (state > PlayerState::none && state < PlayerState::stopped && process) {
        std::lock_guard<std::mutex> lock(writeMutex);
        if (process) {
            for (auto&& str : v) {
                log(str, LogType::toEngine);
                process->write(str + "\n");
            }
            return true;
        }
    }
    return false;
}

bool Engine::sendQuit()
{
    return write("quit");
}

bool Engine::quit()
{
    quitAsked = true;
    if (sendQuit()) {
        setState(PlayerState::stopping);
        killDeadline.arm(period_being_killed);
    } else {
        setState(PlayerState::stopped);
    }
    return true;
}

bool Engine::kill()
{
    std::lock_guard<std::mutex> lock(writeMutex);
    if (process) {
        process->kill(false); /// SIGTERM: ask politely first
        process->kill(true); /// SIGKILL: guaranteed, cannot be ignored
    }
    if (processId) {
        /// Belt-and-suspenders: signal the whole process group by id in case
        /// the engine spawned helper processes (e.g. NN backends).
        TinyProcessLib::Process::kill(processId, true);
    }
    return true;
}


void Engine::newGame()
{
    ponderhitCnt = computeMoveCnt = 0;
    evalRecord.specialValueMap.clear();
}

void Engine::engineMove_thread(const Move& move, const std::string& moveString,
                               EngineComputingState oldComputingState)
{
    std::thread engineMoveThread([=, this]() {
        try {
            engineMove(move, moveString, oldComputingState);
        } catch (std::exception& e) {
            std::cerr << "Exception caught in Engine::engineMove_thread: " << e.what() << std::endl;
        }
    });
    engineMoveThread.detach();
}

bool Engine::engineMove(const Move& move, const std::string& moveString,
                        EngineComputingState oldComputingState)
{
    auto moveRecv = moveReceiver;
    if (gameTimeController == nullptr || moveRecv == nullptr || moveString.empty()) { // !move.isValid() ||
        return false;
    }

    auto period = gameTimeController->moveTimeConsumed();

    /// not over a search started meanwhile (UCI: the GUI may start the next search as soon as
    /// "bestmove" has cleared the flags, while this thread still hands the old answer on). That
    /// overwrote the new search's "thinking": its own bestmove was then ignored as unexpected and
    /// the engine looked busy for ever
    {
        std::lock_guard<std::mutex> lock(syncMutex);
        if (!newerSearchStarted_locked()) {
            computingState = EngineComputingState::idle;
        }
    }
    compMove = move;
    compMoveString = moveString;

    (moveRecv)(true, move, moveString, period, -1, -1, oldComputingState);
    return true;
}
