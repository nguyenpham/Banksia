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
#include <regex>
#include <thread>

#include "wbengine.h"
#include <cstdlib>
#include "game/game.h"

using namespace banksia;

const std::unordered_map<std::string, int> WbEngine::wbEngineCmd {
    { "feature", static_cast<int>(WbEngine::WbEngineCmd::feature) },
    { "move", static_cast<int>(WbEngine::WbEngineCmd::move) },
    { "resign", static_cast<int>(WbEngine::WbEngineCmd::resign) },
    { "offer", static_cast<int>(WbEngine::WbEngineCmd::offer) },

    { "illegal", static_cast<int>(WbEngine::WbEngineCmd::illegal) },
    { "Illegal", static_cast<int>(WbEngine::WbEngineCmd::illegal) },
    { "Error", static_cast<int>(WbEngine::WbEngineCmd::error) },

    { "ping", static_cast<int>(WbEngine::WbEngineCmd::ping) },
    { "pong", static_cast<int>(WbEngine::WbEngineCmd::pong) },

    { "tellopponent", static_cast<int>(WbEngine::WbEngineCmd::tellopponent) },
    { "tellothers", static_cast<int>(WbEngine::WbEngineCmd::tellothers) },
    { "tellall", static_cast<int>(WbEngine::WbEngineCmd::tellall) },
    { "telluser", static_cast<int>(WbEngine::WbEngineCmd::telluser) },
    { "tellusererror", static_cast<int>(WbEngine::WbEngineCmd::tellusererror) },
    { "tellicsnoalias", static_cast<int>(WbEngine::WbEngineCmd::tellicsnoalias) },
};

const std::unordered_map<std::string, int>& WbEngine::getEngineCmdMap() const
{
    return wbEngineCmd;
}

static auto& wbProtocolVec() // built on first use, not at load time (clazy non-pod-global-static)
{
    static const std::vector<std::string> v{ "xboard", "protover 2" };
    return v;
}

const std::vector<std::string>& WbEngine::protocolVector() const
{
    return wbProtocolVec();
}

bool WbEngine::candoSyncTaskNow(SyncTask task)
{
    if (feature_ping && expectingPongCnt) {
        std::lock_guard<std::mutex> dolock(syncMutex);
        if (expectingPongCnt) {
            syncTasks.push_back(task);
            return false;
        }
    }
    return true;
}

bool WbEngine::doSyncTask()
{
    assert(feature_ping);
    if (expectingPongCnt || syncTasks.empty()) {
        return false;
    }

    std::lock_guard<std::mutex> dolock(syncMutex);

    if (expectingPongCnt || syncTasks.empty()) {
        return false;
    }


    auto task = syncTasks.front();
    syncTasks.erase(syncTasks.begin());
    /// detached meanwhile (the game ended while the task waited for a pong): there is no board to
    /// give it any more -- in Banksia GUI a queued go of a stopped analysis read its released game
    /// and crashed
    if (!gameCallback || !isAttached()) {
        syncTasks.clear();
        return false;
    }
    switch (task) {
        case SyncTask::newgame:
            newGame_straight();
            break;
        case SyncTask::go:
            go_straight();
            break;
        default:
            break;
    }
    return true;
}

/// The engine's board is replaced by the tick thread (every new game) while the reader thread parses
/// thinking lines and moves against it: both under boardMutex. In Banksia GUI, analysis browsing fast
/// with a talkative engine crashed the program this way (access violation in a reader thread).
/// UciEngine has boardSwapMutex
/// for the same reason
void WbEngine::updateBoard()
{
    std::lock_guard<std::mutex> lock(boardMutex);
    Engine::updateBoard();
}

void WbEngine::newGame()
{
    if (!candoSyncTaskNow(SyncTask::newgame)) {
        return;
    }
    newGame_straight();
}

bool WbEngine::isPonderOn() const
{
    if (config.ponderable) {
        Option option(OptionType::check, "ponder");
        option.checked = true;
        if (gameCallback) {
            gameCallback->overallCall(this, option, config.gpu);
        }
        return option.checked;
    }
    return false;
}

void WbEngine::newGame_straight()
{
    // TODO: check, sometimes it becomes playing

    Engine::newGame();
    computingState = EngineComputingState::idle;
    {
        std::lock_guard<std::mutex> lock(pendingMutex);
        pendingOppMove.clear(); /// the whole position is sent below
        inPlay = false;
    }
    updateBoard();

    sendOptions();

    write(isPonderOn() ? "hard" : "easy");
    write("post");

    if (isFeatureOn("reuse", true)) {
        write("new");
    }

    assert(board && board->variant == variant);
    if (variant == ChessVariant::chess960) {
        write("variant fischerandom");
    }

    /// reuse=0 (Crafty): it gets no "new" after its first game, so a game from the standard position
    /// is given with setboard too -- an engine used again started its next game in the last one's
    /// position
    const bool noReuse = !isFeatureOn("reuse", true);
    if (!board->fromOriginPosition() || noReuse) {
        if (noReuse) {
            write("force");
        }
        if (!isFeatureOn("setboard", true) && !noSetboardWarned) {
            /// it said setboard=0: it plays from another position (its first move is illegal)
            noSetboardWarned = true;
            log("Warning: " + name + " cannot be given a position (feature setboard=0): a game "
                "that does not start from the standard position goes wrong with it", LogType::system);
        }
        write("setboard " + (board->fromOriginPosition() ? getOriginFen(variant)
                                                         : board->getStartingFen(this->moveFormat)));
    }

    if (board->getHistListSize()) {
        /// TODO: check logic again. No ping here
        /// force to avoid some engines such as Crafty auto computing
        write("force");
        for (auto&& hist : board->getHistList()) {
            std::string str = move2String(hist.move, hist.sanString);
            write(str);
        }
    }

    write(timeControlString());

    if (feature_ping) {
        /// fake ping to avoid other cmd be run
        if (expectingPongCnt == 0) {
            pongWaitWatch.reset();
        }
        expectingPongCnt++;

        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        sendPing();
    } else {
        setState(PlayerState::playing);
    }

    oppositeMadeMove();
}

void WbEngine::prepareToDeattach()
{
    if (deattachDeadline.armed()) return;
    {
        std::lock_guard<std::mutex> dolock(syncMutex);
        syncTasks.clear(); /// nothing waiting may run once it is given up
    }
    stop();
    /// "force" ends a WinBoard search and nothing comes back for it (UCI answers "stop" with a
    /// bestmove): the engine is idle now. Waiting for it to say so kept every engine whose game was
    /// closed while it thought running for the whole 20 s of period_deattach.
    computingState = EngineComputingState::idle;
    deattachDeadline.arm(period_deattach);
}

bool WbEngine::stop()
{
    return writeForce();
}

/// "force" for the engine. An opponent's move held back for it (_oppositeMadeMove) goes right after, so
/// its board stays the game's; it is in force mode afterwards
bool WbEngine::writeForce()
{
    std::string pending;
    {
        std::lock_guard<std::mutex> lock(pendingMutex);
        pending.swap(pendingOppMove);
        inPlay = false;
    }
    auto r = write("force");
    if (!pending.empty()) {
        write(pending);
    }
    return r;
}

void WbEngine::moveNow()
{
    write("?");
}

bool WbEngine::goPonder()
{
    Engine::go(); /// just for setting flags
    return false;
}

bool WbEngine::go()
{
    if (!candoSyncTaskNow(SyncTask::go)) {
        return false;
    }

    return go_straight();
}

bool WbEngine::go_straight()
{
    if (!gameCallback || !isAttached()) {
        return false; /// detached: see doSyncTask
    }
    Engine::go();
    resetScoreList();

    probe(true, [=, this](Move move) {
        if (move.isValid()) {
            assert(board);
            auto fullMove = board->createFullMove(move.from, move.dest, move.promotion);
            if (fullMove.isValid()) {
                writeForce();
                auto moveString = board->toString_coordinate(fullMove, moveFormat);
                write(moveString);

                engineMove_thread(move, moveString, EngineComputingState::thinking);
                return;
            }
        }

        computingState = EngineComputingState::thinking;
        std::string pending;
        bool play;
        {
            std::lock_guard<std::mutex> lock(pendingMutex);
            pending.swap(pendingOppMove);
            play = inPlay;
        }
        if (play && !pending.empty()) {
            /// the engine plays its side (it was given "go" this game and no "force" since): the
            /// clocks, then the opponent's move, and it answers by itself, as with xboard
            writeClocks();
            write(pending);
            return;
        }
        if (!pending.empty()) {
            write("force");
            write(pending);
        }
        writeClocks();
        write("go");
        std::lock_guard<std::mutex> lock(pendingMutex);
        inPlay = true;
    });
    return true;
}

/// "time" / "otim", unless the engine said time=0 (Ghost: sent while it pondered in play mode, they
/// stopped it answering)
bool WbEngine::writeClocks()
{
    if (!isFeatureOn("time", true)) {
        return true;
    }
    return write(timeLeftString());
}

std::vector<std::string> WbEngine::timeLeftString() const
{
    assert(board);
    auto timeController = gameTimeController->getTimeController(board->side);

    switch (timeController.mode) {
        case TimeControlMode::movetime: {
            auto centiSeconds = static_cast<int>(timeController.time * 100);
            auto s = std::to_string(centiSeconds);
            return std::vector<std::string> { "time " + s, "otim " + s };
        }

        case TimeControlMode::standard:
        case TimeControlMode::allmoves: {
            /// timeController unit: second -> centi second
            /// at least 1 centisecond: a clock may be a little past zero (inside the margin)
            auto time = std::max(1, int(gameTimeController->getTimeLeft(board->side) * 100));
            auto otime = std::max(1, int(gameTimeController->getTimeLeft(board->xSide(board->side)) * 100));
            return std::vector<std::string> { "time " + std::to_string(time),
                                              "otim " + std::to_string(otime) };
        }
        default:
            break;
    }
    return std::vector<std::string>();
}

std::string WbEngine::timeControlString() const
{
    assert(board);
    auto timeController = gameTimeController->getTimeController(board->side);

    switch (timeController.mode) {
        case TimeControlMode::infinite:
            return "analyze";

        case TimeControlMode::depth:
            return "sd " + std::to_string(timeController.depth);

            /// WARNING: wb has no nodes limit
        case TimeControlMode::nodes:
            return "nodes " + std::to_string(timeController.depth);

        case TimeControlMode::movetime:
            /// whole seconds: "st 0.300000" (std::to_string of a double) was read as "st 0" or not at all
            return "st " + std::to_string(std::max(1, static_cast<int>(std::lround(timeController.time))));

        case TimeControlMode::standard:
        case TimeControlMode::allmoves: {
            /// timeController unit: second
            auto time = int(gameTimeController->getTimeLeft(board->side)), m = time / 60, s = time % 60;
            auto timeString = std::to_string(m) + (s > 0 ? ":" + std::to_string(s) : "");

            int inc = int(timeController.increment);

            auto n = timeController.moves;
            auto halfCnt = int(board->getHistListSize());
            int fullCnt = halfCnt / 2;

            auto movestogo = 0;
            if (n > 0 && timeController.mode == TimeControlMode::standard) { // n == 0 => Fischer's clock
                int curMoveCnt = fullCnt % n;
                movestogo = n - curMoveCnt;
            }

            /// level 40 0:30 0
            std::string str
                    = "level " + std::to_string(movestogo) + " " + timeString + " " + std::to_string(inc);
            return str;
        }
        default:
            break;
    }
    return "";
}

bool WbEngine::sendPing()
{
    assert(feature_ping);
    if (expectingPongCnt == 0) {
        pongWaitWatch.reset();
    }
    expectingPongCnt++;
    return write("ping " + std::to_string(++pingCnt));
}

bool WbEngine::sendPong(const std::string& str)
{
    return write("pong " + str);
}

void WbEngine::tickWork()
{
    Engine::tickWork();

    if (getState() == PlayerState::starting) {
        if (readyDelay.armed()) {
            if (readyDelay.expired()) {
                readyDelay.disarm();
                write("force");
                setState(PlayerState::ready);
                sendInitStrings();

                if (feature_ping && !expectingPongCnt) {
                    sendPing();
                }

                if (needUpdateCurrentPosition) {
                    needUpdateCurrentPosition = false;
                    newGame();
                }
            }
        } else if (stateWatch.longerThan(period_silent_start) && correctCmdCnt < 2) {
            /// A WinBoard engine that has said nothing we know since "xboard" / "protover 2" is
            /// taken as not working (a protocol-1 engine, a program that is not an engine). It
            /// had 0.8 s: an engine loading a network or a book, or any engine on a busy computer,
            /// took longer and was called crashed -- every game it played was lost at ply 0. An engine that
            /// exits is seen at once (Engine::kickStart), not after this wait.
            setState(PlayerState::stopped);
        }
        return;
    }

    const auto st = getState();
    if (feature_ping && expectingPongCnt > 0 && st >= PlayerState::ready && st < PlayerState::stopping
        && pongWaitWatch.longerThan(period_pong_wait)) {
        giveUpPing();
    }
}

/// An engine that says ping=1 and never answers: everything waited for its pong, it never searched
/// and lost every game on time at ply 0. It is driven without pings from then on.
void WbEngine::giveUpPing()
{
    std::vector<SyncTask> tasks;
    {
        std::lock_guard<std::mutex> dolock(syncMutex);
        tasks.swap(syncTasks);
        feature_ping = false;
        expectingPongCnt = 0;
    }
    log("Warning: " + name + " does not answer \"ping\" (it announced feature ping=1); it is driven without it",
        LogType::system);
    if (getState() == PlayerState::ready) {
        setState(PlayerState::playing);
    }
    for (auto task : tasks) {
        if (task == SyncTask::newgame) {
            newGame_straight();
        } else if (task == SyncTask::go) {
            go_straight();
        }
    }
}

void WbEngine::tickPing()
{
    if (computingState == EngineComputingState::thinking || !feature_ping) {
        return;
    }

    if (pingWatch.longerThan(period_ping)) {
        resetPing();
        sendPing();
    } else {
        doSyncTask();
    }
}

bool WbEngine::isIdleCrash() const
{
    /// if engine send feature done=0 (feature_done_finished = false), it can wait longer
    return !feature_done_finished && idleWatch.longerThan(period_idle_dead);
}

bool WbEngine::isFeatureOn(const std::string& featureName, bool defaultValue)
{
    auto p = featureMap.find(featureName);
    return p == featureMap.end() ? defaultValue : p->second == "1";
}

bool WbEngine::sendOption(const std::string& optionName, int val)
{
    auto oname = optionName;
    toLower(oname);
    if (oname == "threads" || oname == "core threads" || oname == "cores" || oname == "memory"
        || oname == "hash") {
        std::string str;
        if (oname == "threads" || oname == "core threads" || oname == "cores") {
            str = std::string("cores ") + std::to_string(val);
        } else {
            str = std::string("memory ") + std::to_string(val);
        }
        write(str);
        return true;
    }

    for (auto&& o : config.optionList) {
        if (o.name != optionName) {
            continue;
        }
        if (!isWritable() || o.isDefaultValue() || o.name == "memory" || o.name == "cores") {
            break;
        }
        std::string str = "option " + o.name;

        if (o.type == OptionType::check || o.type == OptionType::spin) {
            o.setValue(val);
            str += "=" + o.getValueAsString();
        }
        write(str);
        break;
    }

    return false;
}

bool WbEngine::sendOptions()
{
    if (!isWritable()) {
        return false;
    }

    sendMemoryAndCoreOptions();

    for (auto&& option : config.optionList) {
        if (option.name == "cores" || option.name == "memory" || option.type == OptionType::button) {
            continue;
        }
        Option option2 = option;

        if (gameCallback) {
            gameCallback->overallCall(this, option2, config.gpu);
        }

        if (option.type != OptionType::combo && option2.isDefaultValue()) {
            continue;
        }

        std::string str = "option " + option2.name + "=" + option2.getValueAsString();
        write(str);
    }
    return true;
}

bool WbEngine::sendMemoryAndCoreOptions()
{
    if (!gameCallback) {
        return false;
    }
    // cores N, memory N
    std::string str;

    if (isFeatureOn("memory")) {
        Option option;
        option.name = "memory";
        assert(!option.isValid());
        assert(gameCallback);
        gameCallback->overallCall(this, option, config.gpu);
        if (!option.isValid()) {
            for (auto&& o : config.optionList) {
                if (o.name == "memory") {
                    option = o;
                    break;
                }
            }
        }
        if (option.isValid()) {
            str += option.name + " " + option.getValueAsString();
        }
    }
    if (isFeatureOn("smp")) {
        Option option;
        option.name = "cores";
        assert(!option.isValid());
        assert(gameCallback);
        gameCallback->overallCall(this, option, config.gpu);

        if (!option.isValid()) {
            for (auto&& o : config.optionList) {
                if (o.name == "cores") {
                    option = o;
                    break;
                }
            }
        }

        if (option.isValid()) {
            if (!str.empty()) {
                write(str);
            }
            str = option.name + " " + option.getValueAsString();
        }
    }

    return !str.empty() && write(str);
}


bool WbEngine::parseFeature(const std::string& name, const std::string& content, bool /*quote*/)
{
    if (name.empty() || content.empty()) {
        return false;
    }

    if (name == "option") {
        /// "NAME -TYPE ...": the name may hold spaces ("Clear Hash -button", "Book File -file
        /// book.bin"), so it ends at the first " -type" known. Taking the first word as the name lost
        /// every such option
        static const char* const optionTypes[] = { "-button", "-save", "-reset", "-check", "-string",
                                                   "-file",   "-path", "-spin",  "-slider", "-combo" };
        auto typePos = std::string::npos;
        for (auto t : optionTypes) {
            const std::string token = std::string(" ") + t;
            for (auto p = content.find(token); p != std::string::npos; p = content.find(token, p + 1)) {
                const auto after = p + token.size();
                if (after == content.size() || content[after] == ' ') {
                    typePos = std::min(typePos, p);
                    break;
                }
            }
        }
        if (typePos == std::string::npos) return true;
        auto optionName = content.substr(0, typePos);
        banksia::trim(optionName);
        if (optionName.empty()) return true;
        const auto rest = content.substr(typePos + 1); /// "-TYPE ..."
        std::vector<std::string> vec { optionName };
        for (auto&& s : splitString(rest, ' ')) {
            if (!s.empty()) vec.push_back(s);
        }
        if (vec.size() < 2) return true;
        auto optionType = vec.at(1);

        Option option(optionName);
        if (optionType == "-button" || optionType == "-save" || optionType == "-reset") {
            option.type = OptionType::button;
        } else if (optionType == "-check") {
            option.type = OptionType::check;
            auto b = false;
            if (vec.size() > 2) {
                auto s = vec.at(2);
                b = s == "true" || s == "1";
            }
            option.setDefaultValue(b);
        } else if (optionType == "-string" || optionType == "-file" || optionType == "-path") {
            option.type = OptionType::string;

            if (vec.size() > 2) {
                auto s = rest.substr(optionType.length());
                banksia::trim(s);
                option.setDefaultValue(s);
            }
        } else if (optionType == "-spin" || optionType == "-slider") {
            if (vec.size() > 4) {
                try {
                    auto dInt = std::stoi(vec.at(2));
                    auto minInt = std::stoi(vec.at(3));
                    auto maxInt = std::stoi(vec.at(4));
                    option.type = OptionType::spin;
                    option.setDefaultValue(dInt, minInt, maxInt);
                } catch (const std::exception&) {
                }
            }
        } else if (optionType == "-combo") {
            if (vec.size() > 2) {
                auto s = rest.substr(optionType.length());
                auto comboVec = splitString(s, "///");
                if (!comboVec.empty()) {
                    /// the protocol marks the default choice with '*' ("Style -combo Solid /// *Normal"):
                    /// it is the default, without its star; none marked, the first
                    std::vector<std::string> varVec;
                    std::string defaultChoice;
                    for (auto&& str : comboVec) {
                        banksia::trim(str);
                        if (!str.empty() && str.front() == '*') {
                            str.erase(0, 1);
                            if (defaultChoice.empty()) defaultChoice = str;
                        }
                        if (!str.empty()) varVec.push_back(str);
                    }

                    if (!varVec.empty()) {
                        option.type = OptionType::combo;
                        option.setDefaultValue(defaultChoice.empty() ? varVec.front() : defaultChoice, varVec);
                    }
                }
            }
        }

        if (option.isValid()) {
            config.updateOption(option);
        }

        return true;
    }

    if (name == "san") {
        feature_san = content == "1";
    } else if (name == "usermove") {
        feature_usermove = content == "1";
    } else if (name == "ping") {
        feature_ping = content == "1";
    } else if (name == "variants") {
        config.variantSet.clear();
        auto varList = splitString(content, ',');
        for (auto&& s : varList) {
            trim(s);
            if (!s.empty()) {
                config.variantSet.insert(s);
            }
        }
    } else if (name == "done") {
        if (content == "0") {
            /// 7200 ticks at 20ms is 144 seconds, not the hour the old comment
            /// claimed. Kept at 144s: the number is what the behaviour was.
            readyDelay.arm(std::chrono::seconds(144));
            feature_done_finished = false;
        } else {
            setState(PlayerState::ready);
            sendInitStrings();
            feature_done_finished = true;
            if (feature_ping && !expectingPongCnt) {
                sendPing();
            }
        }
        return true;
    } else if (name == "smp" || name == "memory") { /// changed into option
        if (content == "1") {
            int dInt = name == "smp" ? 1 : 16, minInt = 1, maxInt = 2 * 1024;
            Option option;
            option.name = name == "smp" ? "cores" : "memory";
            option.type = OptionType::spin;
            option.setDefaultValue(dInt, minInt, maxInt);
            config.updateOption(option);
        }
    } else if (name == "myname") {
        config.idName = content;
        addString(name + " " + content);
        logScore(EngineScoreType::string, -1);
    }

    write("accepted " + name);

    featureMap[name] = content;

    return true;
}

/// "feature NAME=VALUE NAME="VALUE WITH SPACES" ...". A quoted value runs to its closing quote and may
/// hold anything, '=' included: the old character loop took every '=' as the start of a new feature,
/// so myname="Foo x=1" lost the name and answered "accepted Foo x", and an option whose text held '='
/// was cut. A word without '=' is skipped; an
/// unterminated quote runs to the end of the line.
void WbEngine::parseFeatures(const std::string& line)
{
    const auto n = line.size();
    size_t i = std::min<size_t>(8, n); // "feature " length = 8
    while (i < n) {
        while (i < n && line[i] == ' ') i++;
        const auto nameStart = i;
        while (i < n && line[i] != '=' && line[i] != ' ') i++;
        if (i >= n || line[i] != '=') {
            continue; // a word without a value
        }
        const auto featureName = line.substr(nameStart, i - nameStart);
        i++; // '='
        std::string content;
        bool quoted = false;
        if (i < n && line[i] == '"') {
            quoted = true;
            auto end = line.find('"', i + 1);
            if (end == std::string::npos) end = n;
            content = line.substr(i + 1, end - i - 1);
            i = end + 1;
        } else {
            auto end = line.find(' ', i);
            if (end == std::string::npos) end = n;
            content = line.substr(i, end - i);
            i = end;
        }
        if (!featureName.empty()) {
            parseFeature(featureName, content, quoted);
        }
    }
}

std::string WbEngine::move2String(const Move& move, const std::string& sanMoveString) const
{
    assert(board);

    std::string str;
    if (feature_usermove) {
        str += "usermove ";
    }

    if (feature_san) {
        str += sanMoveString;
    } else {
        str += board->toString(move, moveFormat);
    }
    return str;
}

void WbEngine::takeBack()
{
    writeForce();
    write("undo");
}

void WbEngine::requestUpdateCurrentPosition()
{
    needUpdateCurrentPosition = true;
}

bool WbEngine::oppositeMadeMove()
{
    if (oppositeMadeMove_move == Move::illegalMove || getState() < PlayerState::ready) {
        return false;
    }

    return _oppositeMadeMove(oppositeMadeMove_move, oppositeMadeMove_sanMoveString);
}

bool WbEngine::oppositeMadeMove(const Move& move, const std::string& sanMoveString)
{
    if (getState() < PlayerState::ready) {
        oppositeMadeMove_move = move;
        oppositeMadeMove_sanMoveString = sanMoveString;
        return true;
    }
    return _oppositeMadeMove(move, sanMoveString);
}

bool WbEngine::_oppositeMadeMove(const Move& move, const std::string& sanMoveString)
{
    Engine::oppositeMadeMove(move, sanMoveString);

    std::string str = move2String(move, sanMoveString);
    /// The engine plays its side: the move is held until it is asked to move (go_straight), then
    /// sent after the clocks with no "force" and no "go" -- the engine answers by itself, as xboard
    /// and cutechess drive it. "force", the move, "go" for every move made Kiwi, Pulsar and Jumbo
    /// play moves of the wrong side (their pondering, their "go")
    {
        std::lock_guard<std::mutex> lock(pendingMutex);
        if (inPlay && pendingOppMove.empty()) {
            pendingOppMove = str;
            return true;
        }
    }

    writeForce(); /// we don't want this engine starts calculating after this move
    return write(str);
}

bool WbEngine::engineMove(const std::string& moveString)
{
    if (moveString.length() < 2
        || !isalpha(moveString.at(
                0))) { /// some engines don't orbey 'force' and create moves too fast -> ignore some cases
        return false;
    }

    Move move;
    {
        std::lock_guard<std::mutex> boardLock(boardMutex);
        if (!board) {
            return false;
        }
        move = board->moveFromString_coordinate(moveString, moveFormat);

        if (!move.isValid()) {
            updatePvBoard();
            assert(pvBoard);
            move = pvBoard->moveFromString_san(moveString, moveFormat);
        }
    }
    return engineMove(move, moveString, EngineComputingState::thinking);
}

void WbEngine::parseThinking(const std::string& line)
{
    if (!board) { // thinking output with no game attached: nothing to read it against
        return;
    }
    /// time    Current search time in centiseconds (ex: 1028 = 10.28 seconds).
    /// 9 156 1084 48000 Nf3 Nc6 Nc3 Nf6
    ///    crafty253 >
    /// 16 5 61 2015814 1. ... Nf6 2. Nc3 d5 3. e3 e6 4. d4 Bd6 5. Bd3 Nc6 6. Nb5 Nb4 7. Nxd6+ Qxd6 8. O-O Nxd3 9. Qxd3 O-O
    /// ply score time nodes pv
    auto vec = splitString(line, ' ');
    if (vec.size() < 4) {
        return;
    }
    {
        std::lock_guard<std::mutex> dolock(esMutex);
        try {
            es.mating = false;
            es.depth = std::stoi(vec[0]);
            es.score = std::stoi(vec[1]);
            /// WinBoard protocol: a mate in N moves is +/-(100000 + N); it was read as pawns, "-1000.07" where a
            /// UCI engine said mate in 7
            if (std::abs(es.score) > 100000 && std::abs(es.score) < 101000) {
                es.mating = true;
                es.score = es.score > 0 ? es.score - 100000 : es.score + 100000;
            }
            es.nodes = std::stoi(vec[3]);
            auto time = std::stoi(vec[2]);
            es.elapsedInMillisecond = time * 10; /// centiseconds => milisecond

            /// time and nodes may be 0: an engine that does not count nodes, or the first depths in
            /// under a centisecond (Amundsen 0.65: "2 50 0 0 f1c4"; all its lines were dropped and it
            /// showed no analysis)
            if (es.depth <= 0 || es.nodes < 0 || time < 0) {
                return;
            }
        } catch (const std::exception& e) {
            return;
        }
    }

    engineSentCorrectCmds();


    std::vector<std::string> moveStringVec;
    {
        std::lock_guard<std::mutex> dolock(esMutex);

        /// this line's PV only: it was appended to the previous lines' text, which grew with every
        /// line of a search
        es.pv.clear();
        es.pvhist.clear();
        for (size_t i = 4; i < vec.size(); i++) {
            if (!es.pv.empty()) es.pv += " ";
            auto s = vec.at(i);
            es.pv += s;
            moveStringVec.push_back(s);
        }
    }

    {
        std::lock_guard<std::mutex> boardLock(boardMutex);
        if (!board) {
            return;
        }
        if (!es.pv.empty()) {
            es.pvhist.clear();
            updatePvBoard();
            assert(pvBoard);
            pvBoard->histListClear();

            for (auto s : moveStringVec) {
                /// "(b7b5)": OliThink puts its first move in brackets
                if (s.size() > 2 && s.front() == '(' && s.back() == ')') {
                    s = s.substr(1, s.size() - 2);
                }
                /// "11. Qf2, b5 12. a3, Rc8": Exacto puts a comma after White's move
                if (s.size() > 1 && s.back() == ',') {
                    s.pop_back();
                }
                if (s.empty()) {
                    continue;
                }
                auto ch = s.at(0);
                if (ch == '.' || isdigit(ch)) {
                    continue;
                }

                auto move = pvBoard->moveFromString_coordinate(s, moveFormat);
                if (!move.isValid() || !pvBoard->checkMake(move.from, move.dest, move.promotion)) {
                    move = pvBoard->moveFromString_san(s, moveFormat);
                    if (!move.isValid() || !pvBoard->checkMake(move.from, move.dest, move.promotion)) {
                        break;
                    }
                }
            }

            std::lock_guard<std::mutex> dolock(esMutex);
            for (auto&& h : pvBoard->getHistList()) {
                es.pvhist.push_back(h);
            }
        }

        assert(es.idNumber == idNumber);
        {
            std::lock_guard<std::mutex> dolock(esMutex);
            es.hashKey = board->key();
            es.fen = board->getFen();
        }
    }
    addScore(es);
    logScore(EngineScoreType::standard, -1);
}

void WbEngine::parseLine(int cmdInt, const std::string& /*cmdString*/, const std::string& line)
{
    if (cmdInt < 0) {
        if (state != PlayerState::playing) {
            return;
        }

        if (computingState != EngineComputingState::thinking) {
            return;
        }
        auto ch = line.front();
        if (isdigit(ch)) { /// it may be thinking output -> ignore
            parseThinking(line);
        }
        return;
    }

    if (!readyDelay.armed()) readyDelay.arm(std::chrono::milliseconds(60));

    auto cmd = static_cast<WbEngineCmd>(cmdInt);
    switch (cmd) {
        case WbEngineCmd::move: {
            if (isGameOver()) {
                return;
            }
            auto vec = splitString(line, ' ');
            if (vec.size() < 2) { /// something wrong
                return;
            }

            engineMove(vec.at(1));
            break;
        }

        case WbEngineCmd::feature: {
            readyDelay.armAtLeast(std::chrono::milliseconds(60)); /// extend init time a bit
            parseFeatures(line);
            break;
        }

        case WbEngineCmd::ping: {
            auto vec = splitString(line, ' ');
            sendPong(vec.size() >= 2 ? vec.at(1) : "");
            break;
        }

        case WbEngineCmd::pong: {
            expectingPongCnt = 0;
            pongCnt++;

            if (getState() == PlayerState::ready) {
                setState(PlayerState::playing);
            }
            doSyncTask();
            break;
        }

        case WbEngineCmd::resign: {
            if (gameCallback) {
                gameCallback->resign(gameCallback->game, this);
            }
            break;
        }

        default:
            break;
    }
}
