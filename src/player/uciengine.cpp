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

#include <string_view>
#include <iostream>
#include <cmath>
#include <regex>
#include <map>
#include <iomanip> // for setprecision

#include "uciengine.h"
#include "game/game.h"

using namespace banksia;

const std::unordered_map<std::string, int> UciEngine::uciEngineCmd {
    { "uciok", static_cast<int>(UciEngine::UciEngineCmd::uciok) },
    { "ucciok", static_cast<int>(UciEngine::UciEngineCmd::uciok) },
    { "uci", static_cast<int>(UciEngine::UciEngineCmd::uci) },
    { "readyok", static_cast<int>(UciEngine::UciEngineCmd::readyok) },
    { "option", static_cast<int>(UciEngine::UciEngineCmd::option) },
    { "info", static_cast<int>(UciEngine::UciEngineCmd::info) },
    { "bestmove", static_cast<int>(UciEngine::UciEngineCmd::bestmove) },
    { "nobestmove", static_cast<int>(UciEngine::UciEngineCmd::nobestmove) }, // UCCI
    { "id", static_cast<int>(UciEngine::UciEngineCmd::theId) },
    { "copyprotection", static_cast<int>(UciEngine::UciEngineCmd::copyprotection) },
    { "registration", static_cast<int>(UciEngine::UciEngineCmd::registration) }
};

const std::unordered_map<std::string, int>& UciEngine::getEngineCmdMap() const
{
    return uciEngineCmd;
}

static auto& uciProtocolVec() // built on first use, not at load time (clazy non-pod-global-static)
{
    static const std::vector<std::string> v{ "uci" };
    return v;
}

const std::vector<std::string>& UciEngine::protocolVector() const
{
    return uciProtocolVec();
}

bool UciEngine::sendOptions()
{
    for (auto&& option : config.optionList) {
        if (!isWritable()) {
            return false;
        }

        Option option2 = option;

        if (option2.lowerName == "uci_chess960") {
            option2.setValue(variant == ChessVariant::chess960);
        } else if (option2.lowerName == "uci_variant") {
            auto s = chessVariant2String(variant);
            if (std::find(option2.choiceList.begin(), option2.choiceList.end(), s)
                != option2.choiceList.end()) {
                option2.setValue(s);
            }
        } else if (gameCallback) {
            gameCallback->overallCall(this, option2, config.gpu);
        }

        switch (option2.detectSpecific()) {
            case OptionSpecific::cpu:
                break;
            case OptionSpecific::mem:
                break;
            case OptionSpecific::ponder:
                break;
            case OptionSpecific::egtb:
                break;
            default:
                break;
        }

        if (option2.isDefaultValue()) {
            continue;
        }

        auto valString = option2.getValueAsString();
        if (valString.empty() && option2.type == OptionType::string) {
            valString = "<empty>";
        }

        sendOption(option2.name, valString);
    }

    /// UCCI times are in seconds unless the engine offers `usemillisec` and
    /// the GUI turns it on (see ucciUsesMillisec). Turn it on explicitly: the
    /// loop above skips options at their default, and the default is the
    /// engine's to choose.
#ifdef _XIANGQI_
    if (protocol == Protocol::ucci && ucciUsesMillisec()) {
        sendOption("usemillisec", "true");
    }
#endif

    return true;
}

bool UciEngine::sendOption(const std::string& optionName, const std::string& valString)
{
    std::string str;

    if (protocol == Protocol::uci) {
        str = "setoption name " + optionName + " value " + valString;
    } else {
        str = "setoption " + optionName + " " + valString;
    }

    /// never into a running search: Stockfish deadlocks on a Hash / Threads change under
    /// "go infinite" (it answers neither "stop" nor "isready" again;
    std::lock_guard<std::mutex> lock(pendingOptionMutex);
    if (expectingBestmove) {
        pendingOptions.push_back(str);
        return true;
    }
    write(str);
    return true;
}

void UciEngine::writePendingOptions_locked()
{
    if (!pendingOptions.empty()) {
        std::vector<std::string> v;
        v.swap(pendingOptions);
        write(v);
    }
}

bool UciEngine::sendOption(const std::string& optionName, int val)
{
    std::string valString;

    if (val == ScoreNull) {
        valString = "null";
    } else {
        valString = std::to_string(val);
    }

    return sendOption(optionName, valString);
}

bool UciEngine::clearHash()
{
    for (auto&& option : config.optionList) {
        auto s = option.name;
        toLower(s);
        if (s.find("hash") != std::string::npos
            && (s.find("clear") != std::string::npos || s.find("clean") != std::string::npos)) {
            write("setoption name " + option.name);
            if (protocol == Protocol::uci) {
                write("setoption name " + option.name);
            } else {
                write("setoption " + option.name);
            }
            return true;
        }
    }

    return false;
}

void UciEngine::newGame()
{
    Engine::newGame();

    if (!candoSyncTaskNow(SyncTask::newgame)) {
        return;
    }
    newGame_straight();
}

void UciEngine::newGame_straight()
{
    // WARNING
    Engine::newGame();
    ponderingMove = MoveFull::illegalMove;

    {
        std::lock_guard<std::mutex> lock(syncMutex);
        expectingBestmove = false;
        goInFlight = false;
    }
    computingState = EngineComputingState::idle;

    if (write("ucinewgame")) {
        setState(PlayerState::playing);

        /// UCI: "isready" after "ucinewgame" lets the engine finish its new-game setup
        /// (clearing hash, loading tables) before the clock runs, so that setup does not
        /// come out of the engine's time.
        /// The game waits for "readyok" (Game::checkPlayers()); an engine that
        /// never answers is waited for 10 s, then the game starts anyway.
        newGameReadyDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        newGameReadyGate = true;
        sendPing();
    }

    doSyncTask();
}

void UciEngine::prepareToDeattach()
{
    if (deattachDeadline.armed()) return;
    stop();
    deattachDeadline.arm(period_deattach);
}

void UciEngine::takeBack()
{
    stop();
}

bool UciEngine::stop()
{
    /// under the lock the start of a search holds (go_straight): a "stop" read the flags while
    /// the engine's thread was starting the queued search, was written before its "go infinite"
    /// and stopped nothing, and stopSent kept every later "stop" back: the engine searched the old
    /// position for ever
    std::lock_guard<std::mutex> lock(pendingOptionMutex);
    if (expectingBestmove && !stopSent) {
        stopSent = true;
        stopSentAt = std::chrono::steady_clock::now();
        stopResends = 0;
        std::string str = "stop";
        return write(str);
    }
    return false;
}

void UciEngine::tickPing()
{
    Engine::tickPing();
    std::lock_guard<std::mutex> lock(pendingOptionMutex);
    if (!stopSent || stopResends >= 8) {
        return;
    }
    {
        std::lock_guard<std::mutex> syncLock(syncMutex);
        if (!expectingBestmove) {
            return;
        }
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - stopSentAt > std::chrono::milliseconds(700)) {
        stopSentAt = now;
        stopResends++;
        std::string str = "stop";
        write(str);
    }
}

void UciEngine::moveNow()
{
    stop();
}


bool UciEngine::isPonderOn() const
{
    if (config.ponderable) {
        for (auto&& option : config.optionList) {
            if (option.lowerName != "ponder") {
                continue;
            }

            Option option2 = option;
            if (gameCallback) {
                gameCallback->overallCall(this, option2, config.gpu);
            }

            return option2.checked;
        }
    }
    return false;
}

bool UciEngine::goPonder()
{
    /// something wrong? (mostly when playing on Lichess)
    if (expectingBestmove) {
        return false;
    }

    assert(!expectingBestmove && computingState == EngineComputingState::idle);

    Engine::go(); /// just for setting flags

    {
        /// es is read from the GUI thread via getEs(); every write needs the lock.
        std::lock_guard<std::mutex> dolock(esMutex);
        es.ponderHist.reset();
    }
    auto r = false;
    if (config.ponderable && ponderingMove.isValid() && isPonderOn()) {
        resetScoreList();
        {
            std::lock_guard<std::mutex> dolock(esMutex);
            exactPvs.clear();
        }

        std::lock_guard<std::mutex> lock(pendingOptionMutex);
        writePendingOptions_locked();
        {
            std::lock_guard<std::mutex> syncLock(syncMutex);
            expectingBestmove = true;
            computingState = EngineComputingState::pondering;
        }
        stopSent = false;
        auto vec = getGoString(ponderingMove);
        r = write(vec);

        {
            std::lock_guard<std::mutex> boardLock(boardSwapMutex); // it reads board
            updatePvBoard();
        }
        assert(pvBoard);
        if (pvBoard->checkMake(ponderingMove.from, ponderingMove.dest, ponderingMove.promotion)) {
            /// HistBasic holds std::strings: assigning it frees and reallocates
            /// buffers that a concurrent getEs() copy would otherwise read.
            auto h = pvBoard->getLastHist();
            std::lock_guard<std::mutex> dolock(esMutex);
            es.ponderHist = h;
        }
    }
    logScore(EngineScoreType::special, -1);
    return r;
}


/// Player::updateBoard() is `board = clone(board)`: the pointer is read, a clone is made into it, the
/// pointer is written back. When the engine's thread swapped the waiting board in (adoptPendingBoard)
/// between the two, the old pointer came back and board and pendingBoard were the same object: deleted
/// twice with the engine (heap corruption). Never call it with boardSwapMutex held.
void UciEngine::updateBoard()
{
    std::lock_guard<std::mutex> lock(boardSwapMutex);
    Engine::updateBoard();
}

void UciEngine::adoptPendingBoard()
{
    std::lock_guard<std::mutex> lock(boardSwapMutex);
    if (hasPendingBoard) {
        std::swap(board, pendingBoard);
        hasPendingBoard = false;
    }
}

bool UciEngine::go()
{
    /// don't use Engine::go() since it may set Player::playing, sometimes we need to wait for initializating
    /// A search still under way, being started or queued keeps its board until the queued go
    /// runs (pendingBoard)
    bool busy;
    {
        std::lock_guard<std::mutex> lock(syncMutex);
        busy = busy_locked();
    }
    /// an engine still starting (its queued ucinewgame makes it busy) has no board yet: nothing
    /// can be reading one, so it takes the position directly
    if (busy && board) {
        assert(gameCallback && gameCallback->cloneBoard);
        /// under the lock: the engine's thread may be swapping this object in as its board
        std::lock_guard<std::mutex> lock(boardSwapMutex);
        pendingBoard = (gameCallback->cloneBoard)(pendingBoard, purpose);
        hasPendingBoard = true;
    } else {
        {
            std::lock_guard<std::mutex> lock(boardSwapMutex);
            hasPendingBoard = false;
        }
        updateBoard();
    }

    assert(board);
    const auto target = hasPendingBoard ? pendingBoard : board;

    auto ponderhit = target->getHistListSize() && target->getLastHist().move == ponderingMove;

    {
        if (ponderhit) {
            ponderhitCnt++;
        }
        computeMoveCnt++;

        if (computeMoveCnt > 1) {
            std::lock_guard<std::mutex> dolock(esMutex);
            es.ponderhitrate = ponderhitCnt * 100 / (computeMoveCnt - 1);
        }
    }

    /// Check for ponderhit
    if (computingState == EngineComputingState::pondering) {
        assert(expectingBestmove);
        if (ponderhit) {
            adoptPendingBoard();
            computingState = EngineComputingState::thinking;
            write("ponderhit");
            return true;
        }
    }

    {
        std::lock_guard<std::mutex> dolock(esMutex);
        es.ponderHist.reset();
    }

    if (!candoSyncTaskNow(SyncTask::go)) {
        /// Stop only if the engine is pondering and "go" is embedded in the waiting list
        if (state >= PlayerState::ready) {
            assert(!syncTasks.empty());
            stop();
        }
        return false;
    }

    adoptPendingBoard(); /// the search ended meanwhile
    return go_straight();
}

bool UciEngine::go_straight()
{
    setState(PlayerState::playing);
    resetScoreList();
    {
        std::lock_guard<std::mutex> dolock(esMutex);
        exactPvs.clear();
    }

    assert(!expectingBestmove);
    {
        std::lock_guard<std::mutex> lock(syncMutex);
        goInFlight = true;
    }

    probe(true, [=, this](Move move) {
        /// if expectingBestmove is set, probe may be returned once already
        if (expectingBestmove) {
            return;
        }

        if (move.isValid()) {
            {
                std::lock_guard<std::mutex> lock(syncMutex);
                goInFlight = false;
            }
            assert(board);
            std::string moveString = board->toString(move, moveFormat);
            computingState = EngineComputingState::idle;
            engineMove_thread(move, moveString, EngineComputingState::thinking);
            return;
        }

        assert(!expectingBestmove && computingState == EngineComputingState::idle);
        std::lock_guard<std::mutex> lock(pendingOptionMutex);
        writePendingOptions_locked();
        auto newer = false;
        {
            std::lock_guard<std::mutex> syncLock(syncMutex);
            expectingBestmove = true;
            goInFlight = false;
            computingState = EngineComputingState::thinking;
            newer = !syncTasks.empty();
        }
        stopSent = false;

        auto vec = getGoString(MoveFull::illegalMove);
        /// a go asked for while this one was being started waits in the queue: this search is
        /// already stale, end it at once so that the newest position follows
        if (newer) {
            vec.push_back("stop");
            stopSent = true;
            stopSentAt = std::chrono::steady_clock::now();
            stopResends = 0;
        }
        write(vec);
    });
    return true;
}

std::string UciEngine::getStartingFen(const MoveFormat& mf)
{
    if (!board) {
        updateBoard();
    }

    assert(board);
    return board->getStartingFen(mf);
}

std::string UciEngine::getPositionString(const Move& pondermove) const
{
    assert(board);
    return board->getUciPositionString(pondermove, this->moveFormat);
}

std::vector<std::string> UciEngine::getGoString(const Move& pondermove)
{
    std::vector<std::string> vec;
    vec.push_back(getPositionString(pondermove));
    std::string str = "go ";
    if (pondermove.isValid()) {
        str += "ponder ";
    }

    str += timeControlString();

    if (!excludedMoveList.empty() && !includedMoveList.empty()) {
        str += " searchmoves";

        for (auto&& moveString : includedMoveList) {
            str += " " + moveString;
        }
    }

    vec.push_back(str);
    return vec;
}

/// A time from the settings (an increment, a move time) in whole milliseconds,
/// rounded to the nearest: a 0.0005 s increment goes out as `winc 1`, not 0.
/// A clock's time left is still rounded down -- telling an engine it has more than it has is the unsafe side.
static int settingMs(double seconds)
{
    return static_cast<int>(std::floor(seconds * 1000.0 + 0.5));
}

std::string UciEngine::timeControlString_uci() const
{
    std::string str, incStr;

    for (auto sd = 1; sd >= 0; --sd) {
        auto side = static_cast<Side>(sd);
        auto tc = gameTimeController->getTimeController(side);

        /// Never below 1 ms: a clock may be a little past zero (inside the margin) when
        /// the next search starts; UCI times are what is left, an engine may read a
        /// negative one in any way
        int timeLeft = std::max(1, static_cast<int>(gameTimeController->getTimeLeft(side) * 1000));
        auto inc = settingMs(tc.increment);
        if (!str.empty()) str += " ";

        str += sd == W ? "wtime " : "btime ";
        str += std::to_string(timeLeft);

        incStr += sd == W ? " winc " : " binc ";
        incStr += std::to_string(inc);
    }

    if (!incStr.empty()) {
        str += incStr;
    }

    return str;
}

/// The UCCI time unit is the **second**. Milliseconds are an opt-in of UCCI 3.0:
/// an engine that can take them declares `option usemillisec`, and the GUI
/// switches it on with `setoption usemillisec true` (sendOptions does).
///
/// Sending milliseconds to an engine without that option tells it it has a
/// thousand times its real clock.
bool UciEngine::ucciUsesMillisec() const
{
    for (auto&& option : config.optionList) {
        if (option.lowerName == "usemillisec") {
            return true;
        }
    }
    return false;
}

/// A UCCI time value in the unit the engine reads. Whole seconds for the
/// classic engines (they parse integers); never 0 while the clock still runs,
/// since several read `time 0` as "no limit".
std::string UciEngine::ucciTime(double seconds) const
{
    seconds = std::max(0.001, seconds); /// a clock past zero (see timeControlString_uci)
    if (ucciUsesMillisec()) {
        return std::to_string(static_cast<int>(seconds * 1000));
    }
    auto s = static_cast<int>(seconds);
    if (s == 0 && seconds > 0) {
        s = 1;
    }
    return std::to_string(s);
}

/// go time 300000 increment 0
std::string UciEngine::timeControlString_ucci() const
{
    auto side = board->side, xside = board->xSide(side);

    auto tc = gameTimeController->getTimeController(side);
    auto xtc = gameTimeController->getTimeController(xside);

    /// An increment below one second is 0 to a seconds engine: that is the
    /// truth as far as it can be told, and better than rounding up to 1 s.
    auto incString = [this](double inc) {
        return ucciUsesMillisec() ? std::to_string(settingMs(inc))
                                  : std::to_string(static_cast<int>(inc));
    };

    std::string str = "time " + ucciTime(gameTimeController->getTimeLeft(side))
                      + " increment " + incString(tc.increment)
                      + " opptime " + ucciTime(gameTimeController->getTimeLeft(xside))
                      + " oppincrement " + incString(xtc.increment);
    return str;
}

std::string UciEngine::timeControlString() const
{
    assert(board && (board->side == Side::white || board->side == Side::black));
    auto timeCtrl = gameTimeController->getTimeController(board->side);

    switch (timeCtrl.mode) {
        case TimeControlMode::infinite:
            return "infinite";

        case TimeControlMode::depth:
            return "depth " + std::to_string(timeCtrl.depth);

        case TimeControlMode::nodes:
            return "nodes " + std::to_string(timeCtrl.nodes);

        case TimeControlMode::movetime: {
            auto t = settingMs(timeCtrl.time);
#ifdef _XIANGQI_
            /// UCCI has no `movetime`. A true UCCI engine ignores it, searches
            /// with no limit at all, and then has to be stopped -- by which
            /// time it is over budget and forfeits. Measured with ElephantEye
            /// 3.31: `go movetime 200` runs past 800 ms and 2500 ms without
            /// answering, while `go time 200 movestogo 1` returns a bestmove in
            /// 132 ms. Before this, ElephantEye lost every game of a movetime
            /// tournament on time, scoring 0 for reasons that had nothing to do
            /// with how it plays.
            ///
            /// Note the UCCI branch below is reached only for standard/allmoves,
            /// which is why this case needed its own.
            if (protocol == Protocol::ucci) {
                return "time " + ucciTime(timeCtrl.time) + " movestogo 1";
            }
#endif
            return "movetime " + std::to_string(t);
        }

        case TimeControlMode::allmoves:
        case TimeControlMode::standard: {
            /// timeController unit: second, here it needs ms
            std::string str;

#ifdef _XIANGQI_
            if (protocol == Protocol::ucci) {
                str = timeControlString_ucci();
            } else {
                str = timeControlString_uci();
            }
#else
            str = timeControlString_uci();


#endif


            if (timeCtrl.mode == TimeControlMode::standard
                && timeCtrl.moves > 0) { /// n == 0 => Fischer's clock
                auto halfCnt = static_cast<int>(board->getHistListSize());
                int fullCnt = halfCnt >> 1;
                int curMoveCnt = fullCnt % timeCtrl.moves;
                auto movestogo = timeCtrl.moves - curMoveCnt;

                if (movestogo > 0) {
                    str += " movestogo " + std::to_string(movestogo);
                }
            }
            return str;
        }
        default:
            break;
    }
    return "";
}

bool UciEngine::sendPing()
{
    pendingReadyOk++;
    if (write("isready")) {
        return true;
    }
    pendingReadyOk--;
    return false;
}

bool UciEngine::isWaitingReady() const
{
    return newGameReadyGate && pendingReadyOk > 0 && std::chrono::steady_clock::now() < newGameReadyDeadline;
}

bool UciEngine::sendPong()
{
    return write("readyok");
}

void UciEngine::parseLine(int cmdInt, const std::string& /*cmdString*/, const std::string& line)
{
    if (cmdInt < 0) return;

    try { /// catch exception for std::stoi

        auto cmd = static_cast<UciEngineCmd>(cmdInt);
        switch (cmd) {
            case UciEngineCmd::option:
                if (!parseOption(line) && line.find(" UCI_") == std::string::npos) {
                    write("Unknown option " + line);
                }
                break;

            case UciEngineCmd::info:
                parseInfo(line);
                break;

            case UciEngineCmd::readyok:
                if (pendingReadyOk > 0 && --pendingReadyOk == 0) {
                    newGameReadyGate = false;
                }
                break;

            case UciEngineCmd::uci:
                parseUci(line);
                break;

            case UciEngineCmd::nobestmove:
            case UciEngineCmd::bestmove: {
                auto moveRecv = moveReceiver;
                if (gameTimeController == nullptr || moveRecv == nullptr) {
                    return;
                }

                /// A bestmove nobody asked for (a second one for the same go, or one
                /// arriving after the search was already answered) is dropped: taken
                /// as the answer to the next go it was ruled an illegal move
                if (!expectingBestmove || computingState == EngineComputingState::idle) {
                    log("Unexpected bestmove ignored: " + line, LogType::error);
                    return;
                }

                auto oldComputingState = computingState;
                {
                    std::lock_guard<std::mutex> lock(pendingOptionMutex);
                    {
                        /// under syncMutex, as candoSyncTaskNow() checks it and queues a go: cleared
                        /// outside it, a go queued between this line and doSyncTask() below was
                        /// never run and the engine fell silent for good.
                        /// computingState with it: set idle a few lines later, it overwrote the
                        /// "thinking" of a search the GUI had started meanwhile, whose bestmove was
                        /// then ignored as unexpected and the engine looked busy for ever
                        std::lock_guard<std::mutex> syncLock(syncMutex);
                        expectingBestmove = false;
                        computingState = EngineComputingState::idle;
                    }
                    writePendingOptions_locked();
                }

                /// re-use engine and it needed to wait for stopping
                if (state == PlayerState::starting) {
                    setState(PlayerState::ready);
                    return;
                }

                /// analysingOnFly, pondering may have sysn task waiting
                if (doSyncTask() || !gameCallback) {
                    return;
                }

                ponderingMove = Move::illegalMove;
                std::string moveString, ponderMoveString;


                if (cmd != UciEngineCmd::nobestmove) {
                    auto vec = splitString(line, ' ');
                    if (vec.size() < 2) {
                        return;
                    }
                    moveString = vec.at(1);

                    if (vec.size() >= 4 && vec.at(2) == "ponder") {
                        ponderMoveString = vec.at(3);
                    }
                } else {
                    moveString = "0000";
                }

                if (!moveString.empty() && moveReceiver != nullptr) {
                    assert(board);

                    /// Something wrong, try to correct anyway
                    if (moveString == "0000") {
                        updateBoard();
                        if (board && board->result.isNone() && oldComputingState == EngineComputingState::thinking) {
                            /// A null move while the side to move has moves and the
                            /// game is on is not a move: rule it an illegal move at
                            /// once instead of sending the same "go" again until the
                            /// clock runs out.
                            log("Null move while the game is on: " + line + ". Ruled an illegal move.",
                                LogType::error);
                            engineMove(Move::illegalMove, "(no move)", oldComputingState);
                        } else if (board && board->result.isNone()) {
                            log("Not expected null move: " + line + ". Trying to continue by sending go...",
                                LogType::error);
                            go();
                        } else {
                            log("Gameover, accepted null move: " + line, LogType::error);
                        }
                        break;
                    }

                    ponderingMove = board->moveFromString_coordinate(ponderMoveString, moveFormat);

                    auto move = board->moveFromString_coordinate(moveString, moveFormat);
                    if (!engineMove(move, moveString, oldComputingState)) {
                        stop();
                        std::string str = "Illegal move detected: " + moveString;
                        std::cerr << str << ", stopped the engine " << getName() << std::endl;
                        if (auto gc = gameCallback) {
                            gc->log(gc->game, EngineLog(getAppName(), str, LogType::error));
                        }
                    }
                }

                break;
            }

            case UciEngineCmd::uciok: {
                setState(PlayerState::ready);
                expectingBestmove = false;
                computingState = EngineComputingState::idle;
                sendOptions();
                sendInitStrings();
                sendPing();
                period_ping = std::chrono::seconds(60);
                period_idle_dead = std::chrono::seconds(75);

                if (doSyncTask()) {
                    return;
                }
                break;
            }

            case UciEngineCmd::theId: {
                auto vec = splitString(line, ' ');
                if (vec.size() <= 2) {
                    return;
                }

                std::string str;
                for (size_t i = 2; i < vec.size(); i++) {
                    if (!str.empty()) str += " ";
                    str += vec.at(i);
                }

                /// name or author
                auto s1 = vec.at(1);
                if (s1 == "name") {
                    config.idName = str;
                } else if (s1 == "author") {
                    config.author = str;
                }

                addString(line.substr(3)); /// 3 is length of "id "
                logScore(EngineScoreType::string, -1);
                break;
            }

            default:
                break;
        }

    } catch (const std::exception& e) {
    }
}

/// if UCI_LimitStrength is not checked, the engine will play full strength. If UCI_LimitStrength is checked, the target strength is set to UCI_Elo.

static auto& knownUCIOptionNameSet() // built on first use, not at load time (clazy non-pod-global-static)
{
    static const std::set<std::string> v{
    "uci_infojson", "uci_showwdl", "uci_wdlinfo",       "uci_limitstrength", "uci_elo",
    "uci_chess960", "uci_variant", "uci_showmovesleft", "uci_engineabout",   "uci_showcurrline"
};
    return v;
}

bool UciEngine::parseOption(const std::string& s)
{
    assert(!s.empty() && s.find("option ") != std::string::npos);

    static const std::set<std::string> keywordSet { "name", "default", "var", "type", "min", "max" };

    std::map<std::string, std::string> themap;
    std::vector<std::string> varVec;

    /// UCI : option name Threads type spin default 5 min 1 max 36
    /// UCCI: option      Threads type spin default 1 min 1 max 512
    auto vec = splitString(s, ' ');
    for (size_t i = 1; i + 1 < vec.size(); ++i) {
        std::string ss;
        auto name = vec.at(i);
        toLower(name);
        if (keywordSet.find(name) == keywordSet.end()) {
#ifdef _XIANGQI_
            if (i == 1 && protocol == Protocol::ucci) {
                name = "name";
                ss = vec.at(i);
            } else {
                continue;
            }
#else
            continue;
#endif
        } else {
            ss = vec.at(++i);
        }

        if (name == "name" || name == "default" || name == "var") {
            auto quote = ss.find('"') != std::string::npos;
            while (i + 1 < vec.size()) {
                auto sss = vec.at(i + 1);
                if (!quote && keywordSet.find(sss) != keywordSet.end()) {
                    break;
                }
                ++i;
                ss += " " + sss;
                if (quote && sss.find('"') != std::string::npos) {
                    break;
                }
            }
        }

        themap[name] = ss;

        if (name == "var") {
            varVec.push_back(ss);
        }
    }

    /// Name
    auto pName = themap.find("name");

    if (pName == themap.end()) {
        return false;
    }

    auto oName = pName->second;
    Option option(oName);

    if (memcmp(option.lowerName.c_str(), "uci_", 4) == 0) {
        // ignore if that is an unknown UCI_ option
        if (knownUCIOptionNameSet().find(option.lowerName) == knownUCIOptionNameSet().end()) {
            return false;
        }
    }

    /// Type & values
    auto pType = themap.find("type");
    if (pType == themap.end()) {
        return false;
    }

    auto typeString = pType->second;
    toLower(typeString);

    if (typeString == "button") {
        option.type = OptionType::button;
    } else if (typeString == "spin") {
        option.type = OptionType::spin;

        auto minP = themap.find("min");
        auto maxP = themap.find("max");
        auto dP = themap.find("default");

        if (minP == themap.end() && maxP == themap.end() && dP == themap.end()) {
            return false;
        }

        auto dInt = dP != themap.end() ? std::stoi(dP->second) : 0;
        auto minInt = minP != themap.end() ? std::stoi(minP->second) : 0;
        auto maxInt = maxP != themap.end() ? std::stoi(maxP->second) : 100;

        option.type = OptionType::spin;
        option.setDefaultValue(dInt, minInt, maxInt);

    } else if (typeString == "check") {
        option.type = OptionType::check;
        auto dP = themap.find("default");
        bool b = dP != themap.end() && (dP->second == "true" || dP->second == "1");
        option.setDefaultValue(b);
    } else if (typeString == "string") {
        option.type = OptionType::string;
        auto dP = themap.find("default");
        std::string str;

        if (dP != themap.end()) {
            str = dP->second;
        }
        option.setDefaultValue(str);
    } else if (typeString == "combo") {
        if (varVec.empty()) {
            return false;
        }
        option.type = OptionType::combo;

        auto dP = themap.find("default");
        std::string str;

        if (dP != themap.end()) {
            str = dP->second;
        }
        option.setDefaultValue(str, varVec);
    }

    if (option.isValid()) {
        if (option.lowerName == "uci_engineabout") {
            option.string = option.defaultString;
            config.engineAbout = option.defaultString;
            addString("EngineAbout: " + option.defaultString);
        }

        config.updateOption(option);
        return true;
    }

    return false;
}

/// info string c8g4 (67 ) N: 2 (+ 0) (P: 1.61%) (WL: -0.21189) (D: 0.165) (M: 0.5) (Q: -0.21189) (U: 0.20238) (S: -0.00951) (V: -0.1794)

static constexpr std::string_view prefix_info_string = "info string ";

std::string UciEngine::firstPvMove(const std::string& pv)
{
    auto b = pv.find_first_not_of(' ');
    if (b == std::string::npos) {
        return std::string();
    }
    auto e = pv.find(' ', b);
    return pv.substr(b, e == std::string::npos ? std::string::npos : e - b);
}

bool UciEngine::parseInfo(const std::string& line)
{
    assert(!line.empty());
    if (!board) {
        /// No game attached (a lent engine's last lines arriving after the borrower's game ended,
        /// or a dishonest owner's lines to a copy with no game): there is no position to read the
        /// line against. updateBoard() asserted, and in Release dereferenced a null game callback
        if (!gameCallback || !gameCallback->cloneBoard) {
            return false;
        }
        updateBoard();
    }

    auto cnt = 0;
    auto str = line;

    /// info string
    if (strncmp(str.c_str(), prefix_info_string.data(), prefix_info_string.size()) == 0) {
        if (addString(str.substr(prefix_info_string.length()))) {
            logScore(EngineScoreType::string, -1);
        }
        return true;
    }


    str = str.substr(5);

    auto p = str.find(" pv ");
    if (p != std::string::npos) {
        std::lock_guard<std::mutex> dolock(esMutex);
        std::string s = str.substr(p + 4);
        es.pv = s;
        str = str.substr(0, p);
        cnt++;
    }

    auto vec = splitString(str, ' ');

    if (vec.empty()) {
        return false;
    }

    /// info depth 4 seldepth 8 nodes 4595 nps 2297500 score cp 67 time 2 hashfull 0 pv c1e3 e7c5 b1c3 e8g8

    auto boundLine = false;
    /// "info depth 30 currmove e2e4 currmovenumber 1": neither a score nor a PV (2026-12-25)
    auto statusLine = p == std::string::npos;
    for (size_t i = 0, lastUnknown = 100000, n = vec.size(); i < n; i++) {
        auto name = vec.at(i);
        /// "score cp -41 lowerbound": the score is only a bound and the PV is cut (exactPvs)
        if (name == "lowerbound" || name == "upperbound") {
            boundLine = true;
            continue;
        }
        if (i + 1 >= n) {
            break; /// every other name takes a value
        }
        if (name == "depth") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.depth = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "multipv") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.multipv = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "seldepth") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.selectiveDepth = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "nodes") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.nodes = std::stoll(s);
            cnt++;
            continue;
        }

        if (name == "nps") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.nps = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "score") {
            statusLine = false;
            ++i;
            std::lock_guard<std::mutex> dolock(esMutex);
            es.mating = false;
            auto s = vec.at(i);

            auto iscpscore = false;
            if (s == "cp") {
                iscpscore = true;
                ++i;
                if (i >= n) {
                    return false;
                }
                s = vec.at(i);
            }

            if (s == "mate") {
                es.mating = true;
                ++i;
                if (i >= n) {
                    return false;
                }
                s = vec.at(i);
            }
            es.score = std::stoi(s);
            if (!iscpscore && !es.mating && protocol == Protocol::uci // ucci always centipawn
            ) {
                es.score *= 100;
            }

            cnt++;
            continue;
        }

        /// NewGG may send "mate" without "score"
        if (name == "mate") {
            statusLine = false;
            ++i;
            std::lock_guard<std::mutex> dolock(esMutex);
            es.mating = true;
            auto s = vec.at(i);
            es.score = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "time") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.elapsedInMillisecond = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "movesleft") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.movesleft = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "currmove") {
            ++i;
            auto s = vec.at(i);
            if (s.empty()) {
                continue;
            }
            std::lock_guard<std::mutex> dolock(esMutex);
            es.currMove = s;

            /// Turning currmove into a HistBasic means cloning the board and
            /// parsing a move, per info line. Its only reader is
            /// CompPlayer::getSpecialString(), which falls back to printing the
            /// raw coordinate move when the parsed form is absent -- so when
            /// nothing wants a PV, skipping this costs a status string its SAN
            /// and nothing else. See banksia::pvHistoryWanted().
            if (pvHistoryWanted()) {
                updatePvBoard();
                assert(pvBoard);
                auto pvhist = pvBoard->_parsePv(s, true, moveFormat);
                if (!pvhist.empty()) {
                    es.currMoveHist = pvhist.front();
                }
            }

            cnt++;
            continue;
        }

        if (name == "nnuehits") {
            ++i;
            auto s = vec.at(i);
            std::lock_guard<std::mutex> dolock(esMutex);
            es.nnuehits = std::stoi(s);
            cnt++;
            continue;
        }

        if (name == "wdl") {
            if (i + 4 < n) { /// including wdl
                ++i;
                std::lock_guard<std::mutex> dolock(esMutex);
                auto s = vec.at(i);
                es.wdl = s + " ";
                es.stats_win = std::stoi(s);

                ++i;
                s = vec.at(i);
                es.wdl += s + " ";
                es.stats_draw = std::stoi(s);

                ++i;
                s = vec.at(i);
                es.wdl += s;
                es.stats_loss = std::stoi(s);

                cnt++;
            }
            continue;
        }

        if (name == "hashfull") {
            ++i;
            auto s = vec.at(i);
            {
                std::lock_guard<std::mutex> dolock(esMutex);
                es.hashusage = std::stoi(s);
            }
            cnt++;
            logScore(EngineScoreType::special, -1);
            continue;
        }

        if (name == "tbhits") {
            ++i;
            auto s = vec.at(i);
            {
                std::lock_guard<std::mutex> dolock(esMutex);
                es.tbhits = std::stoi(s);
            }
            cnt++;
            logScore(EngineScoreType::special, -1);
            continue;
        }

        if (name == "cpuload") {
            ++i;
            auto s = vec.at(i);
            logSpecial(name, s);
            continue;
        }

        if (lastUnknown == i - 1) {
            lastUnknown = 100000;
            auto oname = vec.at(i - 1);
            logSpecial(oname, name);
            continue;
        } else {
            lastUnknown = i;
        }
    }

    if (cnt && !es.pv.empty()) {
        std::lock_guard<std::mutex> dolock(esMutex);
        auto mpv = std::max(1, es.multipv);
        auto it = exactPvs.find(mpv);
        if (!boundLine) {
            exactPvs[mpv] = es.pv;
        } else if (it != exactPvs.end() && it->second.size() > es.pv.size()
                   && firstPvMove(it->second) == firstPvMove(es.pv)) {
            es.pv = it->second;
        }
    }

    if (cnt) {
        /// The expensive half of parseInfo(), and usually wasted: a board clone
        /// (the board carries its move history, so it grows with the game), a
        /// full Zobrist recompute, a FEN build, and a replay of the entire
        /// principal variation in which _checkMake() generates every legal move
        /// per PV move -- all per info line, per engine. Nothing reads the
        /// result in a console tournament unless the comment format prints a
        /// PV. es.pv, the raw string the engine sent, is kept either way.
        if (pvHistoryWanted() && !es.pv.empty()
            && (computingState != EngineComputingState::pondering || ponderingMove.isValid())) {
            {
                std::lock_guard<std::mutex> lock(boardSwapMutex);
                updatePvBoard();
            }
            assert(pvBoard);
            if (pvBoard->isHashKeyValid()) {
                /// Pondering
                std::lock_guard<std::mutex> dolock(esMutex);
                if (computingState == EngineComputingState::pondering
                    && !pvBoard->checkMake(ponderingMove.from, ponderingMove.dest, ponderingMove.promotion)) {
                    es.pvhist.clear();
                } else {
                    std::lock_guard<std::mutex> dolock(pvBoardMutex);
                    es.fen = pvBoard->getFen();
                    es.hashKey = pvBoard->key();
                    auto pvhist = pvBoard->_parsePv(es.pv, true, moveFormat);
                    if (!pvhist.empty()) {
                        es.pvhist = pvhist;
                    }
                }
            }
        }
        assert(es.idNumber == idNumber);
        /// a copy taken under esMutex: the GUI thread resets es when a search starts
        /// (resetScoreList, e.g. GroupEngine::go for every member) while this line is read
        EngineScore copy;
        {
            std::lock_guard<std::mutex> dolock(esMutex);
            copy = es;
        }
        addScore(copy, true, statusLine);
    }

    return false;
}


void UciEngine::logSpecial(const std::string& name, const std::string& s)
{
    {
        std::lock_guard<std::mutex> dolock(evalRecordMutex);
        evalRecord.specialValueMap[name] = s;
    }

    logScore(EngineScoreType::special, -1);
}

bool UciEngine::parseUci(const std::string&)
{
    return false;
}

bool UciEngine::candoSyncTaskNow(SyncTask task)
{
    if (state < PlayerState::ready) {
        assert(!expectingBestmove);
        assert(computingState == EngineComputingState::idle);
        syncTasks.push_back(task);

        return false;
    }

    {
        std::lock_guard<std::mutex> dolock(syncMutex);
        if (busy_locked()) {
            if (task == SyncTask::newgame) {
                syncTasks.clear();
            }
            if (syncTasks.empty() || syncTasks.back() != task) {
                syncTasks.push_back(task);
            }

            return false;
        }

        /// the search is claimed under the same lock that found the engine free: claimed later
        /// (go_straight), the engine's thread could run a queued go in between and both started
        /// a search
        if (task == SyncTask::go) {
            goInFlight = true;
        }
    }

    assert(!expectingBestmove && computingState == EngineComputingState::idle);
    return true;
}

bool UciEngine::doSyncTask()
{
    if (expectingBestmove || syncTasks.empty()) {
        return false;
    }

    SyncTask task;

    {
        std::lock_guard<std::mutex> dolock(syncMutex);

        if (expectingBestmove || syncTasks.empty()) {
            return false;
        }

        task = syncTasks.front();
        syncTasks.erase(syncTasks.begin());

        /// detached meanwhile (the game ended while the task waited for readyok or a bestmove):
        /// there is no game to start a search for
        if (!gameCallback || !isAttached()) {
            syncTasks.clear();
            return false;
        }

        /// claimed with the task, under the lock: see candoSyncTaskNow()
        if (task == SyncTask::go) {
            goInFlight = true;
        }
    }

    switch (task) {
        case SyncTask::newgame:
            newGame_straight();
            break;
        case SyncTask::go:
            adoptPendingBoard();
            go_straight();
            break;
        default:
            return false;
    }

    return true;
}
