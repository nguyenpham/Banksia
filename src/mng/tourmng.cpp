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
#include <algorithm>
#include <map>
#include <unordered_map>
#include <cctype>
#include "base/rng.h"
#include <thread>
#include <iomanip> // for setprecision
#include <random>
#include <fstream>
#include <sstream>
#include <assert.h>


#include "tourmng.h"
#include "configmng.h"
#include "base/fileutil.h"

#if (defined(_WIN32) || defined(_WIN64))
#include <filesystem>
#endif

#ifdef _CHESS_
#include "chess/chess.h"
#include "chess/chess960.h"
#endif

#include "3rdparty/json/json.h"


extern banksia::TourMng tourMng;
/// The resume file's base name. The xiangqi console binary is not MoonRiver:
/// it needs its own prefix, or running banksia-xq in a MoonRiver folder would
/// claim MoonRiver's resume files.
#ifdef _BANKSIA_XQ_
static const std::string prefixPlayingJson = "banksiaxqplaying";
#else
static const std::string prefixPlayingJson = "banksiaplaying";
#endif

namespace banksia {

    static const char* _tourTypeNames[]
            = { "roundrobin", "knockout", "swiss", "gauntlet", "unknown", nullptr };

    static const char* _shuffleTypeNames[] = { "none", "players", "games", "carousel", nullptr };

    /// "both" shows points and percentages. It was spelled "performant", which
    /// named nothing a user would guess; that spelling is still read.
    static const char* scoreResultTypeNames[] = { "point", "percent", "both", nullptr };

    std::string tourType2String(TourType tourType)
    {
        int t = static_cast<int>(tourType);
        t = std::max(0, std::min(t, static_cast<int>(TourType::none)));
        return _tourTypeNames[t];
    }

    TourType string2TourType(const std::string string)
    {
        for (auto i = 0; i < static_cast<int>(TourType::none); ++i) {
            if (string == _tourTypeNames[i]) {
                return static_cast<TourType>(i);
            }
        }

        return TourType::none;
    }


    std::string shuffleType2String(ShuffleType shuffleType)
    {
        /// Clamp to carousel, not games: clamping to ShuffleType::games meant
        /// carousel could never be written out, and the reader below could never
        /// match it, so the mode was unreachable from a json file in either
        /// direction.
        int t = static_cast<int>(shuffleType);
        t = std::max(0, std::min(t, static_cast<int>(ShuffleType::carousel)));
        return _shuffleTypeNames[t];
    }

    ShuffleType string2ShuffleType(const std::string string)
    {
        for (auto i = 0; i <= static_cast<int>(ShuffleType::carousel); ++i) {
            if (string == _shuffleTypeNames[i]) {
                return static_cast<ShuffleType>(i);
            }
        }

        return ShuffleType::none;
    }

    std::string scoreResultType2String(ScoreResultType scoreResultType)
    {
        int t = static_cast<int>(scoreResultType);
        t = std::max(0, std::min(t, static_cast<int>(ScoreResultType::max) - 1));
        return scoreResultTypeNames[t];
    }

    ScoreResultType string2ScoreResultType(const std::string string)
    {
        for (auto i = 0; i < static_cast<int>(ScoreResultType::max); ++i) {
            if (string == scoreResultTypeNames[i]) {
                return static_cast<ScoreResultType>(i);
            }
        }
        if (string == "performant") {
            return ScoreResultType::both;
        }

        return ScoreResultType::point;
    }


};


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
using namespace banksia;


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
TourMng::TourMng()
{
    isTournament = true;
    gameConfig.adjudicationMode = true;
}

TourMng::~TourMng()
{
    matchRecordList_clear();
}

PentanomialCounts TourMng::collectPentanomialCounts(const std::string& referenceName) const
{
    PentanomialCounts counts;

    /// Group the finished games by the pair they belong to. A pairId collision
    /// would merge two unrelated pairs into one wrong observation.
    std::map<int, std::vector<const MatchRecord*>> pairs;
    {
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);
        for (const auto record : matchRecordList) {
            if (record->state != MatchState::completed || record->result.isNone()) {
                continue;
            }
            pairs[record->pairId].push_back(record);
        }
    }

    for (auto& entry : pairs) {
        /// A Banksia pairId covers ALL `games per pair` games between the two
        /// engines, not a couple - addMatchRecord() assigns one id and then
        /// loops gameperpair times, swapping colours each time. So the couples
        /// pentanomial needs are consecutive pairOrder values: (0,1), (2,3),
        /// and so on, each being the same opening played from both sides.
        auto& records = entry.second;
        std::sort(records.begin(), records.end(),
                  [](const MatchRecord* a, const MatchRecord* b) { return a->pairOrder < b->pairOrder; });

        for (std::size_t base = 0; base + 1 < records.size(); base += 2) {
            const MatchRecord* couple[2] = { records[base], records[base + 1] };

            /// Consecutive pairOrders, or the couple is not a couple - a
            /// half-finished pair still carries the opening's own bias, which
            /// is exactly what pairing exists to cancel.
            if (couple[1]->pairOrder != couple[0]->pairOrder + 1) {
                continue;
            }

            double scores[2] = { 0.0, 0.0 };
            bool usable = true;

            for (auto i = 0; i < 2; ++i) {
                const MatchRecord* r = couple[i];
                const bool referenceIsWhite = r->playernames[W] == referenceName;
                const bool referenceIsBlack = r->playernames[B] == referenceName;
                if (!referenceIsWhite && !referenceIsBlack) {
                    usable = false;
                    break;
                }

                /// result is from White's point of view.
                switch (r->result.result) {
                    case ResultType::win:
                        scores[i] = referenceIsWhite ? 1.0 : 0.0;
                        break;
                    case ResultType::loss:
                        scores[i] = referenceIsWhite ? 0.0 : 1.0;
                        break;
                    case ResultType::draw:
                        scores[i] = 0.5;
                        break;
                    default:
                        usable = false;
                        break;
                }
                if (!usable) {
                    break;
                }
            }

            if (usable) {
                counts.addPair(scores[0], scores[1]);
            }
        }
    }

    return counts;
}

void TourMng::checkSprt()
{
    /// noMoreNewMatches: concurrent games each finish through here, and every
    /// one of them would see the same decided test and announce it again. The
    /// GUI path needs no equivalent -- stopTournament() leaves the state not
    /// playing, which the test above already covers.
    if (!sprtMode || state != TourState::playing || noMoreNewMatches) {
        return;
    }

    /// Two players exactly; anything else is not a hypothesis test.
    if (participantList.size() != 2) {
        return;
    }

    const auto counts = collectPentanomialCounts(participantList.front());
    sprtStatus = computeSprt(counts, sprtParams);

    if (!sprtStatus.finished()) {
        return;
    }

    sprtDecided = true;
    sprtDecision = sprtStatus;
    sprtDecisionCounts = counts;

    std::cout << std::endl << "SPRT reached a conclusion; ending the tournament." << std::endl;

    /// A decided test is a finished run, and it has to end the same way any
    /// other tournament does -- through finishTournament(), which is the only
    /// thing that reports the standings, the Elo ratings and the cross table.
    /// stopTournament() would park the tournament in TourState::none and stop
    /// the tick loop before that.
    ///
    /// So: schedule nothing further, and let the games already in flight play
    /// out. playMatches() then finds an empty game list and no next round, and
    /// calls finishTournament() from the timer thread -- exactly as it does
    /// for a tournament that has played its last round. finishTournament()
    /// prints the SPRT report itself, which is why it is not printed here.
    ///
    /// The GUI keeps stopping: it reports results in its own view as they
    /// arrive and must not take the console's exit path.
    if (consoleMode) {
        noMoreNewMatches = true;
    } else {
        stopTournament();
    }
}

std::string TourMng::createSprtReportString() const
{
    if (!sprtMode || participantList.size() != 2) {
        return "";
    }

    const auto counts = collectPentanomialCounts(participantList.front());
    const auto now = computeSprt(counts, sprtParams);

    if (!sprtDecided) {
        return sprtReport(now, sprtParams, counts);
    }

    auto str = sprtReport(sprtDecision, sprtParams, sprtDecisionCounts);
    const auto extra = counts.total() - sprtDecisionCounts.total();
    if (extra > 0) {
        std::ostringstream os;
        os << std::fixed << std::setprecision(3);
        os << "  The test stopped at that point. " << extra << " more pair" << (extra == 1 ? " was" : "s were")
           << " already being played and finished afterwards;\n"
           << "  counting them too gives " << counts.total() << " pairs, LLR " << now.llr
           << ". They do not change the decision: SPRT is valid where it stops.\n";
        str += os.str();
    }
    return str;
}

std::string TourMng::createReportForResultFile()
{
    const bool working = true;
    calElo = true;
    auto report = createTournamentStatsString(nullptr, &working);
    if (sprtMode && participantList.size() == 2) {
        report += "\n" + createSprtReportString();
    }
    return report;
}

/// logs.result: the report, exactly as printed, in a text file -- rewritten
/// whole each time, so it always holds the latest standings. Generated
/// tour.json files have always named "logresult.txt", but nothing wrote it.
void TourMng::writeResultFile(const std::string& report)
{
    if (!logMode || !logResultMode || logResultPath.empty() || report.empty()) {
        return;
    }
    if (!save2TextFile(logResultPath, report)) {
        reportWriteFailure(logResultPath);
    }
}

std::string TourMng::getPlayingJsonPath() const
{
    return banksia::configFolderPath + banksia::folderSlash + prefixPlayingJson + ".json";
}

void TourMng::initData()
{
    loadMatchRecords(false);
}

bool TourMng::startFromJsonString(const std::string& jsonString, const std::string& jsonPath, bool yesReply,
                                  bool noReply)
{
    /// Set the path first: loadFromJsonString does not touch it, and everything
    /// downstream (pgn, engine logs, the resume file, tourbk) is derived from it.
    setJsonPath(jsonPath);

    if (!loadFromJsonString(jsonString)) {
        return false;
    }

    if ((noReply || !loadMatchRecords(yesReply)) && (startAborted || !createMatchList())) {
        return false;
    }

    startTournament();
    return true;
}

bool TourMng::start(const std::string& mainJsonPath, bool yesReply, bool noReply)
{
    if (!loadFromJsonFile(mainJsonPath)) {
        return false;
    }


    if ((noReply || !loadMatchRecords(yesReply)) && (startAborted || !createMatchList())) {
        return false;
    }

    /// The app will be terminated when all matches completed
    startTournament();
    return true;
}


Json::Value TourMng::createJsonForSaving()
{
    auto value = GameMng::createJsonForSaving();

    TourMngData::addJson(value);
    /// The forms' clock goes last: addJson() wrote TourMngData's own record under the same keys, a copy from the
    /// last file loaded
    timeControllerRecord.saveToJson(value);
    if (timeControllerRecord.tcType == TcType::multitimers) {
        GameMng::saveJson_playerTimerId(value, oddTimerPlayerMap);
    }

    {
        auto base = value["base"];
        base["concurrency"] = gameConcurrency;
        base["concurrencyThreads"] = gameConcurrencyByThreads;
        base["crosstableScore"] = static_cast<int>(crosstableDetailMode);
        base["wdlType"] = static_cast<int>(wdlResultType);
        base["eloOffset"] = eloOffset;
        base["eloOffsetName"] = eloOffsetToPlayerName;

        base["resumable"] = resumable;

        value["base"] = base;
    }

    if (sprtMode) {
        Json::Value sprt;
        sprt["mode"] = true;
        sprt["elo0"] = sprtParams.elo0;
        sprt["elo1"] = sprtParams.elo1;
        sprt["alpha"] = sprtParams.alpha;
        sprt["beta"] = sprtParams.beta;
        value["sprt"] = sprt;
    }

    return value;
}


bool TourMng::parseJsonAfterLoading(Json::Value& d)
{
    /// SPRT settings, so a test round-trips through the tournament file the
    /// same way every other setting does.
    if (d.isMember("sprt")) {
        const auto& v = d["sprt"];
        sprtMode = v.isMember("mode") && v["mode"].asBool();
        if (v.isMember("elo0")) sprtParams.elo0 = v["elo0"].asDouble();
        if (v.isMember("elo1")) sprtParams.elo1 = v["elo1"].asDouble();
        if (v.isMember("alpha")) sprtParams.alpha = v["alpha"].asDouble();
        if (v.isMember("beta")) sprtParams.beta = v["beta"].asDouble();

        std::string reason;
        if (sprtMode && !sprtParams.isValid(reason)) {
            std::cerr << "Error: sprt: " << reason << std::endl;
            return false;
        }
    }

    /// the variant first: the opening books below are filed under it as they are read
    loadVariantJson(d);
    bookMng.loadVariant = tourChessVariant;

    if (!GameMng::parseJsonAfterLoading(d)) {
        return false;
    }

    participantList.clear();
    inclusivePlayers.clear();
    TourMngData::loadJson(d);

    if (d.isMember("base")) {
        auto v = d["base"];

        auto s = "crosstableScore";
        {
            auto k = v.isMember(s) ? v[s].asInt() : 0;
            if (k < 0 || k >= static_cast<int>(CrosstableDetailMode::max)) {
                k = 0;
            }
            crosstableDetailMode = static_cast<CrosstableDetailMode>(k);
        }
        s = "wdlType";
        {
            auto k = v.isMember(s) ? v[s].asInt() : 0;
            if (k < 0 || k >= static_cast<int>(ScoreResultType::max)) {
                k = 0;
            }
            wdlResultType = static_cast<ScoreResultType>(k);
        }

        s = "resumable";
        resumable = v.isMember(s) ? v[s].asBool() : true;


        s = "eloOffset";
        eloOffset = v.isMember(s) ? v[s].asInt() : 0;

        s = "eloOffsetName";
        eloOffsetToPlayerName = v.isMember(s) ? v[s].asString() : "";

        s = "scoreType";
        if (v.isMember(s)) {
            auto ss = v.isMember(s) ? v[s].asString() : "";
            scoreResultType = string2ScoreResultType(ss);
        }

        s = "concurrency";
        if (v.isMember(s)) {
            gameConcurrency = std::max(1, v[s].asInt());
        }
        s = "concurrencyThreads";
        if (v.isMember(s)) {
            gameConcurrencyByThreads = v[s].asBool();
        }
    }

    if (participantList.size() < 2) {
        if (banksiaVerbose)
            std::cerr << "Error: number of players in parametter \"players\" is not enough for a tournament!"
                      << std::endl;
        return false;
    }

    if (type == TourType::none && consoleMode) {
        std::cerr << "Error: missing parametter \"type\" or it is incorrect (should be \"roundrobin\", "
                     "\"knockout\")!"
                  << std::endl;
        return false;
    }

    auto basePath = getFolder(getJsonPath()) + folderSlash;
    if (pgnPath.empty()) {
        pgnPath = basePath + "tourgames.pgn";
    }
    if (logEnginePath.empty()) {
        logEnginePath = basePath + "logengine.txt";
    }

    /// Check cores and memory
    {
        /// engine concurrency
        auto n = gameConcurrency * 2;

        auto threads = n * std::max(1, getEngineThreads());
        auto memory = n * getEngineMemory();
        auto cores = getNumberOfCores();
        if (threads >= cores) {
            std::cout << "Warning: concurrent engines (" << n << ") may use from " << threads
                      << " threads, more than the number of computer cores (" << cores << ")" << std::endl;
        }
        auto sysMem = getMemorySize() / (1024ULL * 1024);
        if (static_cast<size_t>(memory) >= static_cast<size_t>(sysMem * 3 / 4)) {
            std::cout << "Warning: concurrent engines (" << n << ") may use from " << memory << " MB memory"
                      << std::endl;
        }
    }

    return true;
}

void TourMng::shuffleGames()
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    _shuffleGame(matchRecordList);
}


void TourMng::tickWork()
{
    GameMng::tickWork();

    if (state == TourState::playing) {
        notPlayingTick = 0;
        playMatches();
    } else {
        notPlayingTick++;
        if (notPlayingTick > 10 && !tourStoppedGameList.empty()) {
            auto list = tourStoppedGameList;
            tourStoppedGameList.clear();
            for (auto&& game : list) {
                delete game;
            }
        }
    }

    if (requestSaveMatchRecordTick > 0) {
        requestSaveMatchRecordTick--;
    } else if (requestSaveMatchRecordTick == 0 && saveMatchRecordsDue()) {
        /// Not due yet: stay at 0 and look again next tick.
        saveMatchRecords();
    }

    if (requestSaveEngineLogTick >= 0) {
        if (requestSaveEngineLogTick == 0) {
            saveAllEngineLogs();
        }
        requestSaveEngineLogTick--;
    }
}


void TourMng::stopTournament()
{
    if (state != TourState::playing) {
        return;
    }

    flushData();

    state = TourState::none;
    removeAllGames();

    {
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);

        for (auto&& match : matchRecordList) {
            if (match->state == MatchState::playing) {
                match->state = MatchState::none;
            }
        }
    }

    if (tourHappenedEvent) {
        (tourHappenedEvent)(TourEvent::ended, -1);
    }
}

void TourMng::startTournament(TourPurpose _purpose)
{
    /// tickWork will start the matches
    purpose = _purpose;
    state = TourState::playing;

    if (tourHappenedEvent) {
        (tourHappenedEvent)(TourEvent::started, -1);
    }

    /// Log
    {
        [[maybe_unused]] auto tm = localtime_xp(std::time(0));

        /// the tournament being started (playingTourMngData), never the forms
        const auto& tourTimeControllerRecord = playingTourMngData.tourTimeControllerRecord;
        std::string timerString;
        if (tourTimeControllerRecord.tcType != TcType::normal) {
            std::set<int> timerIdSet;
            for (auto&& r : matchRecordList) {
                timerIdSet.insert(r->timerIds[0]);
                timerIdSet.insert(r->timerIds[1]);
            }

            if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                for (auto&& idx : timerIdSet) {
                    if (idx < 0 || static_cast<size_t>(idx) >= tourTimeControllerRecord.multiTcVec.size()) {
                        continue;
                    }
                    if (!timerString.empty()) {
                        timerString += ", ";
                    }
                    timerString += tourTimeControllerRecord.multiTcVec.at(idx).toString();
                }
            } else {
                timerString = tourTimeControllerRecord.multiTcVec.at(0).toString() + ", "
                              + tourTimeControllerRecord.multiTcVec.at(1).toString();
            }
        } else {
            timerString = tourTimeControllerRecord.toString();
        }
    }

    startTicking();
}

void TourMng::finishTournament()
{
    /// Idempotent: the end-of-tournament check runs on every tick, and one
    /// more tick can arrive before the process is on its way out.
    if (state == TourState::done) {
        return;
    }

    state = TourState::done;

    /// createTournamentStats() computes the ratings only when this is set, so
    /// this is what makes the console report an Elo table at all.
    if (!matchRecordList.empty()) {
        calElo = true;
    }

    if (tourHappenedEvent) {
        (tourHappenedEvent)(TourEvent::ended, -1);
    }

    flushData();

    if (consoleMode) {
        /// A finished tournament has nothing to resume. flushData() has just
        /// scheduled a save for the next tick, which would write the file below
        /// straight back after it is removed. Cancel that save; engine logs still flush.
        requestSaveMatchRecordTick = -1;
        removeMatchRecordFile();

        /// WARNING: exit the app here after completed the tournament.
        ///
        /// It must NOT happen on this thread. playMatches() runs from the
        /// CppTime timer callback, and that timer is a member of this object.
        /// The console host owns `tourMng` as a global, so exit() destroys it,
        /// ~Timer joins the timer worker -- which is the very thread calling
        /// exit -- and the process dies with
        ///     "thread::join failed: Resource deadlock avoided".
        /// Handing the teardown to a detached thread keeps the join valid.
        std::thread([this]() {
            /// A console tournament reports its standings on the way out: a
            /// scripted or piped run never gets to type "status" at the prompt.
            /// The SPRT block is part of it even when the test did not reach a
            /// bound - "still undecided after N pairs" is a real and useful answer.
            const auto report = createReportForResultFile();
            std::cout << std::endl << report << std::endl;
            writeResultFile(report);

            /// A run in which no game was actually played is a failure (a mistyped
            /// engine path, an unreadable opening book), so it does not exit 0.
            /// Anything scripted has to be able to tell.
            auto exitCode = 0;
            if (!matchRecordList.empty() && gamesWithMovesCnt == 0) {
                std::cerr << "Error: the tournament finished without playing a single move. "
                          << "Every game ended before any move was made -- check the engine "
                          << "commands, the opening book, and the engine logs." << std::endl;
                exitCode = 1;
            }

            shutdown();
            exitConsole(exitCode);
        }).detach();
        return;
    }
}

int TourMng::getMatchRecordListSize() const
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    return static_cast<int>(matchRecordList.size());
}

int TourMng::getMatchRecordListSize(const std::string& playerName) const
{
    auto cnt = 0;
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    for (auto&& r : matchRecordList) {
        if (r->playernames[0] == playerName || r->playernames[1] == playerName) {
            cnt++;
        }
    }
    return cnt;
}


std::set<std::string> TourMng::getRealGauntletNameSet()
{
    std::set<std::string> theSet;

    std::map<std::string, int> nameMap;

    auto h = 0;
    for (auto&& r : matchRecordList) {
        for (auto sd = 0; sd < 2; sd++) {
            const auto name = r->playernames[sd];

            auto cnt = 1;
            auto it = nameMap.find(name);
            if (it != nameMap.end()) {
                cnt = it->second + 1;
            }
            nameMap[name] = cnt;

            if (cnt >= h) {
                if (cnt > h) {
                    theSet.clear();
                }
                theSet.insert(name);
                h = cnt;
            }
        }
    }

    return theSet;
}

std::vector<std::string> TourMng::getRealParticipantList() const
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    return getRealParticipantList(matchRecordList);
}


std::vector<std::string> TourMng::getRealParticipantList(const std::vector<MatchRecord*>& recordList)
{
    std::set<std::string> theSet;
    std::vector<std::string> vec;

    for (auto&& r : recordList) {
        for (auto sd = 0; sd < 2; sd++) {
            const auto name = r->playernames[sd];
            if (!name.empty() && theSet.find(name) == theSet.end()) {
                theSet.insert(name);
                vec.push_back(name);
            }
        }
    }

    return vec;
}

MatchRecord* TourMng::getMatchRecord(int row)
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    return row >= 0 && row < static_cast<int>(matchRecordList.size()) ? matchRecordList.at(row) : nullptr;
}

BoardCore* TourMng::getBoardForMatchRecord(int row)
{
    auto r = getMatchRecord(row);
    return getBoardForMatchRecord(r);
}


BoardCore* TourMng::getBoardForMatchRecord(const MatchRecord* r)
{
    if (!r) return nullptr;
    auto board = banksia::Game::createBoard(tourChessVariant);
    board->newGame(r->getStartFen());
    /// The opening is kept as bare moves (MatchRecord::setStartMoves), so only
    /// the game's own moves carry "other params" to copy over: an opening move's
    /// Hist holds nothing else, and copying it would wipe the piece, capture and
    /// hash key the board has just worked out. A book opening never carried
    /// more than the board recomputes here anyway.
    const auto fromOpening = r->gameMoves.empty();
    auto opening = fromOpening ? r->getStartMoves() : std::vector<Hist>();
    auto moves = fromOpening ? &opening : &r->gameMoves;
    for (auto&& h : *moves) {
        if (!board->_checkMake(h.move.from, h.move.dest, h.move.promotion)) {
            break;
        }

        /// update other params
        if (!fromOpening) {
            board->updateLastHist(h);
        }
    }

    board->result = r->result;

    return board;
}

std::string TourMng::getPGNForMatchRecord(int row)
{
    auto r = getMatchRecord(row);
    return getPGNForMatchRecord(r);
}


std::string TourMng::getPGNForMatchRecord(const MatchRecord* r)
{
    /// A bye (one player, no game) has nothing to write
    if (!r || !r->isValid()) {
        return {};
    }
    auto board = getBoardForMatchRecord(r);

    if (!board) {
        return { };
    }

    GameTimeController gameTimeController;
    Game::setupGameTimer(gameTimeController, playingTourMngData.tourTimeControllerRecord, r->timerIds[W],
                         r->timerIds[B]);
    std::vector<PGNTagValue> pgnTagVec = {
        PGNTagValue(PGNTag::event, eventName),
        PGNTagValue(PGNTag::site, siteName),
        PGNTagValue(PGNTag::round, std::to_string(displayRound(r))),
    };

    auto fullMoveCnt = 1;
    const auto startFen = r->getStartFen();
    if (!startFen.empty()) {
        auto vec = splitString(startFen, ' ');
        if (vec.size() > 5) {
            try {
                auto str = vec.at(5);
                auto k = std::stoi(str);
                if (k >= 1 && k <= 2000) {
                    fullMoveCnt = k;
                }
            } catch (const std::exception& e) {
            }
        }
    }

    auto pgnString = Game::toPgnString(r->playernames[W], 0,
                                       r->playernames[B], 0,
                                       r->gameIdx, pgnTagVec, board, gameTimeController, Notation::san,
                                       banksia::moveFormat, true, fullMoveCnt);

    delete board;
    return pgnString;
}

std::string TourMng::getPGNForAllPlayedRecords()
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);

    std::string str;

    for (auto&& r : matchRecordList) {
        if (r->state != MatchState::completed) {
            continue;
        }
        auto s = getPGNForMatchRecord(r);
        if (!s.empty()) {
            str += s + "\n";
        }
    }
    return str;
}


int TourMng::matchRecordList_clear(const std::string& name)
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    std::vector<MatchRecord*> matchRecordList2;

    auto cnt = 0;
    for (auto&& r : matchRecordList) {
        if (!r) {
            continue;
        }
        if (name.empty() || (r->playernames[0] == name || r->playernames[1] == name)) {
            delete r;
            cnt++;
        } else {
            matchRecordList2.push_back(r);
        }
    }

    matchRecordList = matchRecordList2;
    tourMng.resetAllStats();

    return cnt;
}


int TourMng::compare(const MatchRecord* _a, const MatchRecord* _b, MatchSortBy section, bool ascendingOrder)
{
    const MatchRecord *a, *b;
    if (ascendingOrder) {
        a = _a;
        b = _b;
    } else {
        a = _b;
        b = _a;
    }

    switch (section) {
        /// White / Black names had no case and compared equal)
        case MatchSortBy::white:
        case MatchSortBy::black: {
            const auto sd = static_cast<int>(section == MatchSortBy::white ? Side::white : Side::black);
            const auto c = a->playernames[sd].str().compare(b->playernames[sd].str());
            return c == 0 ? 0 : c < 0 ? -1 : 1;
        }
        case MatchSortBy::crash: {
            auto acrash = a->state == banksia::MatchState::completed
                          && (a->result.reason == banksia::ReasonType::crash
                              || a->result.reason == banksia::ReasonType::timeout
                              || a->result.reason == banksia::ReasonType::illegalmove);
            auto bcrash = b->state == banksia::MatchState::completed
                          && (b->result.reason == banksia::ReasonType::crash
                              || b->result.reason == banksia::ReasonType::timeout
                              || b->result.reason == banksia::ReasonType::illegalmove);

            return acrash == bcrash ? 0 : acrash < bcrash ? -1 : 1;
        }

        case MatchSortBy::result: {
            /// unplayed / played first, then the result itself (it compared the states only)
            if (a->state != b->state) return a->state < b->state ? -1 : 1;
            const auto ra = static_cast<int>(a->result.result), rb = static_cast<int>(b->result.result);
            return ra == rb ? 0 : ra < rb ? -1 : 1;
        }
        case MatchSortBy::len: {
            return a->gameLen == b->gameLen ? 0 : a->gameLen < b->gameLen ? -1 : 1;
        }
        case MatchSortBy::pairid: {
            return a->pairId == b->pairId ? 0 : a->pairId < b->pairId ? -1 : 1;
        }
        default:
            break;
    }

    return 0;
}


std::map<std::string, int> TourMng::getBrief() const
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);

    auto unplayCnt = 0, playingCnt = 0, completedCnt = 0, errCnt = 0, failCnt = 0;
    auto winCnt = 0, drawCnt = 0, lossCnt = 0;
    auto threadCnt = 0, memCnt = 0;
    for (auto&& r : matchRecordList) {
        switch (r->state) {
            case MatchState::none:
                unplayCnt++;
                break;
            case MatchState::playing:
                playingCnt++;
                threadCnt += countMaxThreads(r);
                memCnt += countMem(r);
                break;
            case MatchState::completed:
                completedCnt++;
                if (r->result.result == ResultType::win) {
                    winCnt++;
                } else if (r->result.result == ResultType::loss) {
                    lossCnt++;
                } else {
                    drawCnt++;
                }

                if (r->isTimeout() || r->isCorrupted()) {
                    failCnt++;
                }
                break;
            case MatchState::error:
            default:
                errCnt++;
                break;
        }
    }

    std::map<std::string, int> map;
    map["unplay"] = unplayCnt;
    map["playing"] = playingCnt;
    map["completed"] = completedCnt;
    map["error"] = errCnt;
    map["fail"] = failCnt;
    map["win"] = winCnt;
    map["draw"] = drawCnt;
    map["loss"] = lossCnt;

    map["threads"] = threadCnt;
    map["mem"] = memCnt;
    return map;
}

int TourMng::uncompletedMatches() const
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);

    auto cnt = 0;
    for (auto&& r : matchRecordList) {
        if (r->state == MatchState::none || r->state == MatchState::playing) {
            cnt++;
        }
    }
    return cnt;
}

bool TourMng::isThereUncompletedMatch() const
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    for (auto&& r : matchRecordList) {
        if (r->state == MatchState::none) {
            return true;
        }
    }

    return false;
}

int TourMng::countMaxThreads(const MatchRecord* m) const
{
    assert(m);

    int cpu[2] { 0, 0 };
    bool ponder[2] { false, false };


    for (auto sd = 0; sd < 2; sd++) {
        auto name = m->playernames[sd];
        if (banksia::Human::isHumanName(name)) {
            continue;
        }
        auto config = banksia::configMng.get(name);
        if (config) {
            if (overrideOptionMode) {
                if (ponderOption.checked) {
                    ponder[sd] = true;
                }

                if (config->gpu) {
                    cpu[sd] = gpuThreadOption.value;
                } else {
                    cpu[sd] = threadOption.value;
                }
            }
            /// An overall value of 0 means "each engine keeps its own": count the
            /// engine's own threads then. It was asserted > 0 here, which stopped a Debug build
            /// at the start of every tournament made with the fresh default
            if (!overrideOptionMode || cpu[sd] <= 0) {
                for (auto&& o : config->optionList) {
                    if (o.isThreadSetup()) {
                        cpu[sd] = o.value;
                    } else if (!overrideOptionMode) {
                        auto oname = o.name;
                        toLower(oname);
                        if (oname.find("ponder") != std::string::npos) {
                            ponder[sd] = o.checked;
                        }
                    }
                }
            }
        }
    }

    if (ponder[0] || ponder[1]) {
        return std::max(1, cpu[0]) + std::max(1, cpu[1]);
    }
    return std::max(1, std::max(cpu[0], cpu[1]));
}

int TourMng::countMem(const MatchRecord* m) const
{
    assert(m);

    auto mem = 0;

    if (overrideOptionMode) {
        mem = memoryOption.value * 2;
    } else {
        for (auto sd = 0; sd < 2; sd++) {
            auto name = m->playernames[sd];
            auto config = banksia::configMng.get(name);
            if (config && !config->isHuman()) {
                for (auto&& o : config->optionList) {
                    if (o.isHashSetup()) {
                        mem += o.value;
                        break;
                    }
                }
            }
        }
    }

    return std::max(1, mem);
}

void TourMng::playMatches()
{
    if (static_cast<int>(gameList.size()) >= gameConcurrency) {
        return;
    }

    /// Deliberately not an early return: when nothing further may start, the
    /// end-of-tournament check at the bottom of this function still has to
    /// run. That is what finishes the run once the games in flight are done.
    if (!noMoreNewMatches) {
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);

        auto gameOrder = 0;
        [[maybe_unused]] auto gpuPlayingCnt = 0, gpuLeftCnt = 0, firstGpuIdx = -1, playingCnt = 0;
        [[maybe_unused]] auto humanPlayingCnt = 0, humanLeftCnt = 0, firstHumanIdx = -1;
        auto usingThreadCnt = 0, minThreads = 0xffff;

        /// This loop visits every record each time a game slot is free, so at a
        /// million scheduled games it runs a million times per finished game.
        /// countMaxThreads() -- two engine-config lookups by name -- is needed only
        /// when concurrency counts threads, and it depends only on the two players,
        /// so it is computed only then and once per pairing (names are shared
        /// strings: their addresses are keys).
        std::map<std::pair<const std::string*, const std::string*>, int> pairThreads;
        auto threadsOf = [this, &pairThreads](const MatchRecord* m) {
            const std::pair<const std::string*, const std::string*> key {
                &static_cast<const std::string&>(m->playernames[0]),
                &static_cast<const std::string&>(m->playernames[1]) };
            auto it = pairThreads.find(key);
            if (it != pairThreads.end()) {
                return it->second;
            }
            auto n = countMaxThreads(m);
            pairThreads[key] = n;
            return n;
        };

        for (auto i = 0; i < static_cast<int>(matchRecordList.size()); ++i) {
            auto m = matchRecordList[i];
            m->gameOrder = gameOrder++;

            if (m->state == MatchState::none) {
                if (m->isGPU()) {
                    gpuLeftCnt++;

                    if (firstGpuIdx < 0) {
                        firstGpuIdx = i;
                    }
                } else if (m->isHuman()) {
                    humanLeftCnt++;

                    if (firstHumanIdx < 0) {
                        firstHumanIdx = i;
                    }
                }
                if (gameConcurrencyByThreads) {
                    minThreads = std::min(minThreads, threadsOf(m));
                }
            } else if (m->state == MatchState::playing) {
                playingCnt++;
                usingThreadCnt += countMaxThreads(m);
                if (m->isGPU()) {
                    gpuPlayingCnt++;
                } else if (m->isHuman()) {
                    humanPlayingCnt++;
                }
            }
        }

        assert(minThreads > 0);

        minThreads = std::max(1, minThreads);
        if (playingCnt > 0 && gameConcurrencyByThreads && usingThreadCnt + minThreads > gameConcurrency) {
            return;
        }

        if (gpuPlayingCnt == 0 && firstGpuIdx >= 0) {
            auto m = matchRecordList[firstGpuIdx];
            playMatch(m);
            assert(m->state == MatchState::playing || m->state == MatchState::error);
            gpuPlayingCnt++;
            playingCnt++;
            usingThreadCnt += countMaxThreads(m);
        } else if (humanPlayingCnt == 0 && firstHumanIdx >= 0) {
            auto m = matchRecordList[firstHumanIdx];
            playMatch(m);
            assert(m->state == MatchState::playing || m->state == MatchState::error);
            humanPlayingCnt++;
            playingCnt++;
            usingThreadCnt += countMaxThreads(m);
        }

        if ((!gameConcurrencyByThreads && playingCnt < gameConcurrency)
            || (gameConcurrencyByThreads
                && (playingCnt == 0 || usingThreadCnt + minThreads <= gameConcurrency))) {
            for (auto&& m : matchRecordList) {
                if (m->state != MatchState::none
                    || (purpose == TourPurpose::selected && (m->prop & MatchRecord::prop_selected) == 0)
                    || (gpuPlayingCnt && m->isGPU()) || (humanPlayingCnt && m->isHuman())) {
                    continue;
                }

                if (gameConcurrencyByThreads && !gameList.empty()) {
                    auto threadCnt = countMaxThreads(m);
                    if (usingThreadCnt + threadCnt > gameConcurrency) {
                        continue;
                    }
                }


                playMatch(m);
                assert(m->state == MatchState::playing || m->state == MatchState::error);
                usingThreadCnt += countMaxThreads(m);
                playingCnt++;


                if ((!gameConcurrencyByThreads && playingCnt >= gameConcurrency)
                    || (gameConcurrencyByThreads && usingThreadCnt + minThreads > gameConcurrency)) {
                    break;
                }
            }
        }
    }

    if (gameList.empty() && matchRecordListMutex.try_lock()) {
        /// unique_lock via adopt: every path (next round failed while a game
        /// appeared between the two gameList checks included) unlocks the mutex.
        std::unique_lock<std::mutex> dolock(matchRecordListMutex, std::adopt_lock);

        if (!gameList.empty()) {
            return;
        }

        /// Refresh the standings before pairing the next round. Swiss pairs by
        /// score, and getTourPlayerList() reads tourPlayerMap, which only
        /// collectStats() fills -- and that ran from the reporting path, never
        /// during play. So the pairing was handed an empty player list, failed,
        /// and the tournament ended after round 0: a Swiss played one round's
        /// pairings and stopped, or repeated them if -rounds asked for more.
        /// Knockout was unaffected because it pairs from the bracket, not the
        /// standings.
        if (!noMoreNewMatches) {
            collectStats(false);
        }
        if (!noMoreNewMatches
            && playingTourMngData.createNextRoundMatches(matchRecordList, getTourPlayerList())) {
            createOpenings();
            requestSaveMatchRecords();
            dolock.unlock();
            if (tourHappenedEvent) {
                (tourHappenedEvent)(TourEvent::list_changed, -1);
            }
        } else if (gameList.empty()) {
            dolock.unlock();
            finishTournament();
        }
    }
}

void TourMng::reset()
{
    booksReleased = false;
    noMoreNewMatches = false;
    fileIdx = -1;
    tourChessVariant = chessVariant;

    chessBoard960OpeningIdx = -1;
    previousElapsed = 0;

    {
        /// Free the records: a bare clear() leaked every MatchRecord each time
        /// a new match list was created over an old one
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);
        for (auto&& r : matchRecordList) {
            delete r;
        }
        matchRecordList.clear();
    }
    tourMng.resetAllStats();
}

bool TourMng::checkGauntletName() const
{
    if (!gauntletNameSet.empty()) {
        for (auto&& name : participantList) {
            if (gauntletNameSet.find(name) != gauntletNameSet.end()) {
                return true;
            }
        }
    }
    return false;
}

bool TourMng::createMatchList()
{
    startTime = time(nullptr);
    tourChessVariant = chessVariant;

    reset();
    bookMng.loadData(tourChessVariant);
    bookMng.shuffleBooks();

    /// An SPRT that cannot possibly conclude.
    ///
    /// Deterministic engines searching to a fixed depth from one position play
    /// the same game every time, so every pair of games is identical, the
    /// pentanomial is uniform, its variance is zero and the log-likelihood
    /// ratio is undefined. The test then runs to -rounds exhaustion however
    /// long that is.
    ///
    /// Say so before the games start rather than after the night is gone.
    if (sprtMode && timeControllerRecord.tc.mode == TimeControlMode::depth
        && !bookMng.hasAnyBook(tourChessVariant)) {
        std::cout << "Warning: this SPRT cannot reach a decision." << std::endl
                  << "  A fixed search depth with no opening book makes every game pair identical,"
                     " so the"
                  << std::endl
                  << "  pentanomial has no variance and the LLR is undefined. It will play to"
                     " -rounds and stop."
                  << std::endl
                  << "  Add an opening book, or use a clock-based time control." << std::endl;
    }

    playingTourMngData = *this;
    playingTourMngData.tourTimeControllerRecord.cloneFrom(timeControllerRecord);
    playingTourMngData.tourOddTimerPlayerMap = oddTimerPlayerMap;

    /// made aside and put in place under the lock: the GUI's Tournament panel reads the list (getMatchRecord())
    /// while this runs on a worker thread, and read it while it grew (2026-12-30)
    std::vector<MatchRecord*> newList;
    const auto newCnt = playingTourMngData.createMatchList(newList, true);
    {
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);
        matchRecordList.swap(newList);
    }
    if (newCnt > 0) {
        createOpenings();
        requestSaveMatchRecords();

        if (tourHappenedEvent) {
            (tourHappenedEvent)(TourEvent::list_created, -1);
        }

        return true;
    }

    return false;
}


int TourMng::addMatchListForNewEngine(const std::string& engineName)
{
    if (state == TourState::playing) {
        return 0;
    }

    participantList = getRealParticipantList();

    auto found = false;
    for (auto&& name : participantList) {
        if (name == engineName) {
            found = true;
            break;
        }
    }

    if (type == TourType::gauntlet && gauntletNameSet.empty()) {
        gauntletNameSet = getRealGauntletNameSet();

        if (gauntletNameSet.empty()) {
            return 0;
        }
    }

    if (!found) {
        participantList.push_back(engineName);
    }

    playingTourMngData = *this;
    playingTourMngData.tourTimeControllerRecord.cloneFrom(timeControllerRecord);
    playingTourMngData.tourOddTimerPlayerMap = oddTimerPlayerMap;

    auto sz = matchRecordList.size();
    if (playingTourMngData.addMatchListForNewEngine(matchRecordList, engineName) > 0) {
        createOpenings();
        requestSaveMatchRecords();
    }
    auto n = static_cast<int>(matchRecordList.size() - sz);

    if (n > 0) {
        requestSaveMatchRecords();
    }

    return n;
}

int TourMng::calculateMatchGameNumber()
{
    return createMatchList(matchRecordList, false);
}


void TourMng::playMatch(MatchRecord* record)
{
    if (!record) return;

    std::lock_guard<std::mutex> dolock(createMatchMutex);

    if (record->isValid() && record->state != MatchState::playing) {
        auto game = createMatch(playingTourMngData.tourChessVariant, record->gameIdx, nextUniqueId(),
                                banksia::Game::NewGameType::withOpening, record->playernames[W],
                                record->playernames[B], record->timerIds[W], record->timerIds[B],
                                record->getStartFen(), record->getStartMoves(), nullptr,
                                &playingTourMngData.tourTimeControllerRecord);
        assert(game);
        if (game) {
            game->gameTourOrder = record->gameOrder;

            game->pgnTagVec = {
                PGNTagValue(PGNTag::event, eventName),
                PGNTagValue(PGNTag::site, siteName),
                PGNTagValue(PGNTag::round, std::to_string(displayRound(record))),
            };


            record->state = MatchState::playing;
            game->newGame();

            game->kickStart();

            if (tourHappenedEvent) {
                (tourHappenedEvent)(TourEvent::match_started, game->idNumber);
            }
            return;
        }
    }
    std::cerr << "Error: match record invalid or missing players " << record->toString() << std::endl;
    record->state = MatchState::error;
}

void TourMng::reportGameStarting(Game* game)
{
    std::string infoString = std::to_string(game->getIdx() + 1) + ". " + game->getGameTitleString();

    if (banksiaVerbose) {
        printText(infoString);
    }

    /// With logs separated by side this title goes to both files.
    engineLog(game, EngineLog(getAppName(), "\n" + infoString + "\n", LogType::system));
}


void TourMng::removeMatchRecordFile()
{
    auto path = getPlayingJsonPath();
    banksia::removeFile(path);
    banksia::removeFile(getPgnJournalPath());
}

/// Playing file
Json::Value TourMng::createMatchRecordsJsonObject()
{
    Json::Value d;

    playingTourMngData.addJson(d);

    auto b = d["base"];
    b["fileIdx"] = fileIdx;
    b["elapsed"] = previousElapsed + static_cast<int>(time(nullptr) - startTime);
    b["startTime"] = static_cast<int>(startTime);
    /// Human-readable stamp — makes it possible to tell resume files apart
    /// when inspecting them by hand
    b["saved at"] = tmTime2String(time(nullptr));
    d["base"] = b;

    Json::Value a;
    for (auto&& r : matchRecordList) {
        a.append(r->saveToJson());
    }
    d["recordList"] = a;

    return d;
}

/*
 * The resume file, written a record at a time.
 *
 * Building the whole file as one Json::Value (createMatchRecordsJsonObject)
 * cost about 3 KB a game in jsoncpp's tree -- 3 GB at a million games, on top
 * of the tournament, and rebuilt at every save. Here only the head (settings,
 * a few KB) is a Json::Value; each game is formatted to one string and written
 * out before the next. The players are written once, as "record players", and
 * each game names them by index -- a game is ~40 bytes instead of ~335.
 *
 * Still one JSON document, still written to a temporary file and renamed into
 * place, so an interrupted save leaves the previous file intact. The old
 * "recordList" form is still read (straightLoadMatchRecords).
 */
bool TourMng::writeMatchRecordsFile(const std::string& path)
{
    if (path.empty()) {
        return false;
    }

    Json::Value d;
    playingTourMngData.addJson(d);

    auto b = d["base"];
    b["fileIdx"] = fileIdx;
    b["elapsed"] = previousElapsed + static_cast<int>(time(nullptr) - startTime);
    b["startTime"] = static_cast<int>(startTime);
    b["saved at"] = tmTime2String(time(nullptr));
    d["base"] = b;

    std::vector<std::string> players;
    std::unordered_map<std::string, int> playerIdx;
    auto idxOf = [&players, &playerIdx](const std::string& name) {
        auto it = playerIdx.find(name);
        if (it != playerIdx.end()) {
            return it->second;
        }
        auto k = static_cast<int>(players.size());
        players.push_back(name);
        playerIdx[name] = k;
        return k;
    };
    for (auto&& r : matchRecordList) {
        idxOf(r->playernames[0].str());
        idxOf(r->playernames[1].str());
    }

    Json::Value list(Json::arrayValue);
    for (auto&& name : players) {
        list.append(name);
    }
    d["record players"] = list;
    d["record format"] = MatchRecord::compactLineFormat();

    /// Each distinct opening once; a game names it as "@k" . The table holds only openings some record still refers to.
    std::unordered_map<uint32_t, int> openingRef;
    Json::Value openingList(Json::arrayValue);
    for (auto&& r : matchRecordList) {
        if (r->openingIdx && openingRef.find(r->openingIdx) == openingRef.end()) {
            openingRef[r->openingIdx] = static_cast<int>(openingList.size());
            openingList.append(r->openingTableEntry());
        }
    }
    d["record openings"] = openingList;

    Json::StreamWriterBuilder builder;
    builder["indentation"] = "  ";
    builder["precision"] = 3;
    builder["precisionType"] = "decimal";
    auto head = Json::writeString(builder, d);

    /// Reopen the object to append "records" after its last member.
    auto k = head.find_last_of('}');
    if (k == std::string::npos) {
        return false;
    }
    head.erase(k);
    while (!head.empty() && std::isspace(static_cast<unsigned char>(head.back()))) {
        head.pop_back();
    }

    const auto tempPath = path + ".writing";
    {
        std::ofstream out(fsPath(tempPath), std::ofstream::trunc | std::ofstream::binary);
        if (!out.is_open()) {
            std::cerr << "Error: cannot open for writing: " << tempPath << std::endl;
            return false;
        }

        /// A line needs JSON escaping only for a quote, a backslash or a control
        /// character (a FEN, a move list and the numbers never have one); the
        /// rest is written as it is. Buffered: one write per ~1 MB.
        auto quote = [](const std::string& line, std::string& buf) {
            for (auto ch : line) {
                if (ch == '"' || ch == '\\' || static_cast<unsigned char>(ch) < 0x20) {
                    buf += Json::valueToQuotedString(line.c_str());
                    return;
                }
            }
            buf += '"';
            buf += line;
            buf += '"';
        };

        std::string buf = head + ",\n  \"records\" : [";
        buf.reserve(1 << 21);
        auto first = true;
        for (auto&& r : matchRecordList) {
            buf += first ? "\n    " : ",\n    ";
            const auto ref = r->openingIdx ? openingRef[r->openingIdx] : -1;
            quote(r->toCompactLine(playerIdx[r->playernames[0]], playerIdx[r->playernames[1]], ref), buf);
            first = false;
            if (buf.size() >= (1 << 20)) {
                out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
                buf.clear();
            }
        }
        buf += "\n  ]\n}\n";
        out.write(buf.data(), static_cast<std::streamsize>(buf.size()));

        out.flush();
        const auto ok = static_cast<bool>(out);
        out.close();
        if (!ok || out.fail()) {
            std::cerr << "Error: failed writing " << tempPath << std::endl;
            safeRemoveFile(tempPath);
            return false;
        }
    }

    if (getFileSize(tempPath) <= 0 || !safeRenameFile(tempPath, path)) {
        std::cerr << "Error: cannot move " << tempPath << " into place at " << path << std::endl;
        safeRemoveFile(tempPath);
        return false;
    }
    return true;
}

void TourMng::flushData()
{
    forceSaveMatchRecords = true;
    if (requestSaveMatchRecordTick > 1) {
        requestSaveMatchRecordTick = 1;
    }
    if (requestSaveEngineLogTick > 1) {
        requestSaveEngineLogTick = 1;
    }
}

void TourMng::requestSaveMatchRecords()
{
    if (requestSaveMatchRecordTick < 0) {
        requestSaveMatchRecordTick = 4;
    }
}

/*
 * The resume file holds every record of the tournament, so a save costs time in
 * proportion to the whole tournament, not to what changed.
 *
 * Games finished between two saves are already safe in the PGN journal
 * (appendGamePgn()), so a later save loses nothing. The wait after a save is 20x
 * the time that save took: a small tournament (a save of a few ms) still saves
 * almost at once; a million-game one (~0.3 s) saves every few seconds; whatever
 * the size, saving takes at most ~5% of the time. flushData() bypasses the wait.
 * There is no ceiling on the wait: the save runs on the tick thread, which
 * starts games, and the journal makes a ceiling unnecessary.
 *
 * The wait is also at least the file's size at kResumeFileWriteRate, so a fast
 * disk is not written without pause: 42 MB waits 84 s, ~1.8 GB an hour at any
 * size. A small tournament is not affected (a 100 KB file: 0.2 s).
 */
static constexpr double kResumeFileWriteRate = 512.0 * 1024; /// bytes per second, on average

bool TourMng::saveMatchRecordsDue() const
{
    if (forceSaveMatchRecords || lastMatchRecordSaveSeconds <= 0) {
        return true;
    }
    const auto wait = std::max(20.0 * lastMatchRecordSaveSeconds,
                               static_cast<double>(lastMatchRecordSaveBytes) / kResumeFileWriteRate);
    const std::chrono::duration<double> since = std::chrono::steady_clock::now() - lastMatchRecordSaveEnd;
    return since.count() >= wait;
}

void TourMng::saveMatchRecords()
{
    std::lock_guard<std::mutex> journalLock(pgnJournalMutex);
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    /// Timed from here, once the locks are held: the throttle scales with what a
    /// save costs, not with how long it waited for the record list. Timed before
    /// the locks, a save at the start of a run (games being set up) measured
    /// 0.57 s for 60 records instead of ~5 ms, and the next save waited 11 s.
    const auto saveStart = std::chrono::steady_clock::now();

    requestSaveMatchRecordTick = -1;
    const auto path = getPlayingJsonPath();
    banksia::safeCreateFolder(banksia::configFolderPath);
    if (writeMatchRecordsFile(path)) {
        /// Every finished game is in the resume file now, and each one's PGN was
        /// appended under the same lock before it could get here.
        banksia::removeFile(getPgnJournalPath());

        std::error_code ec;
        const auto bytes = std::filesystem::file_size(fsPath(path), ec);
        lastMatchRecordSaveBytes = ec ? 0 : static_cast<uint64_t>(bytes);
    }
    requestSaveMatchRecordTick = -1;
    forceSaveMatchRecords = false;
    lastMatchRecordSaveEnd = std::chrono::steady_clock::now();
    lastMatchRecordSaveSeconds = std::chrono::duration<double>(lastMatchRecordSaveEnd - saveStart).count();
}

/*
 * A finished game reaches two files: the PGN, at once, and the resume file,
 * batched a few ticks later. A crash between the two left the game in the PGN
 * but not in the resume file, so -r played it again and the PGN held it twice.
 *
 * The journal closes that gap. Before a game is appended to the PGN, one line
 * holding its result and its exact PGN text is appended to the journal; saving
 * the resume file clears the journal. Both happen under pgnJournalMutex. On
 * resume, applyPgnJournal() gives each journalled game its result back and
 * appends its PGN only if that exact text is not already at the end of the file.
 * Whatever instant the process dies at, the game ends up in both files once:
 *
 *   before the journal line     neither file has it; it is played again
 *   journal line, no PGN        result restored, PGN appended on resume
 *   PGN written, not yet saved  result restored, PGN found and not repeated
 *   resume file saved           journal cleared; nothing to do
 *
 * A journal line cut short by the crash does not parse and is ignored; its PGN
 * had not been started, so the game is simply played again.
 */
std::string TourMng::getPgnJournalPath() const
{
    return getPlayingJsonPath() + ".journal";
}

void TourMng::appendGamePgn(MatchRecord* record, const std::string& pgnPath, const std::string& pgnString)
{
    if (resumable) {
        Json::Value v;
        v["gameIdx"] = record->gameIdx;
        /// the players: a journal line is applied only to the record of the same game (a GUI that switches tournaments keeps a journal too)
        v["white"] = record->playernames[W].str();
        v["black"] = record->playernames[B].str();
        v["result"] = resultType2String(record->result.result);
        v["reason"] = reasonType2String(record->result.reason);
        if (!record->result.comment.empty()) {
            v["reason comment"] = record->result.comment;
        }
        v["path"] = pgnPath;
        v["pgn"] = pgnString;
        append2TextFile(getPgnJournalPath(), Jsonable::json2String(v, false));
    }
    append2TextFile(pgnPath, pgnString);
}

int TourMng::applyPgnJournal(std::vector<MatchRecord*>& recordList)
{
    const auto journalPath = getPgnJournalPath();
    if (!banksia::fileExists(journalPath)) {
        return 0;
    }

    std::map<int, MatchRecord*> byIdx;
    for (auto&& r : recordList) {
        byIdx[r->gameIdx] = r;
    }

    auto restored = 0, appended = 0;
    for (auto&& line : readTextFileToArray(journalPath)) {
        Json::Value v;
        if (line.empty() || !JsonSavable::loadFromJsonString(line, v, false) || !v.isObject()
            || !v.isMember("gameIdx") || !v.isMember("pgn") || !v.isMember("path")) {
            continue;
        }

        auto it = byIdx.find(v["gameIdx"].asInt());
        if (it == byIdx.end()) {
            continue;
        }
        auto record = it->second;
        /// older lines may have no names
        if ((v.isMember("white") && v["white"].asString() != record->playernames[W].str())
            || (v.isMember("black") && v["black"].asString() != record->playernames[B].str())) {
            continue;
        }

        if (record->result.isNone()) {
            record->result.result = string2ResultType(v["result"].asString());
            record->result.reason = string2ReasonType(v["reason"].asString());
            if (v.isMember("reason comment")) {
                record->result.comment = v["reason comment"].asString();
            }
            if (!record->result.isNone()) {
                record->state = MatchState::completed;
                restored++;
            }
        }

        /// Only the tail can hold it: the journal is cleared at every save, so
        /// the games written after this one are the few that finished since.
        const auto path = v["path"].asString();
        const auto pgn = v["pgn"].asString();
        const auto size = std::max<int64_t>(0, getFileSize(path));
        const int64_t window = std::min<int64_t>(size, static_cast<int64_t>(pgn.size()) + 8 * 1024 * 1024);
        std::string tail;
        if (window > 0) {
            std::ifstream ifs(path, std::ios::binary);
            ifs.seekg(size - window);
            tail.resize(static_cast<size_t>(window));
            ifs.read(&tail[0], window);
            tail.resize(static_cast<size_t>(ifs.gcount()));
        }
        /// append2TextFile writes in text mode, so on Windows the file holds
        /// "\r\n" where the string had "\n". Comparing the "\n" text alone never
        /// matched there: every game finished since the last save was written
        /// to the PGN a second time on resume
        auto found = tail.find(pgn) != std::string::npos;
        if (!found && pgn.find('\n') != std::string::npos) {
            std::string crlf;
            crlf.reserve(pgn.size() + pgn.size() / 16);
            for (auto ch : pgn) {
                if (ch == '\n') {
                    crlf += '\r';
                }
                crlf += ch;
            }
            found = tail.find(crlf) != std::string::npos;
        }
        if (!found) {
            append2TextFile(path, pgn);
            appended++;
        }
    }

    if (restored || appended) {
        std::cout << "Recovered from the interruption: " << restored << " finished game(s) restored to the "
                  << "tournament, " << appended << " written to the PGN." << std::endl;
    }
    banksia::removeFile(journalPath);
    return restored;
}

void TourMng::saveMatchRecords2Path(const std::string& path)
{
    std::lock_guard<std::mutex> dolock(matchRecordListMutex);
    writeMatchRecordsFile(path);
}

bool TourMng::loadMatchRecords(bool autoYesReply)
{
    auto path = getPlayingJsonPath();
    return loadMatchRecords(path, autoYesReply);
}

bool TourMng::loadMatchRecords(std::string path, bool autoYesReply)
{
    assert(!path.empty());

    Json::Value d;
    if (!resumable || !loadFromJsonFile(path, d, false)) {
        return false;
    }

    return loadMatchRecords(d, autoYesReply);
}

std::vector<MatchRecord*> TourMng::straightLoadMatchRecords(ChessVariant variant, const Json::Value& d)
{
    std::vector<MatchRecord*> recordList;

    /// Two forms: "records", one compact string per game naming its players by
    /// index into "record players"
    if (!d.isObject() || (!d.isMember("recordList") && !d.isMember("records"))) {
        return recordList;
    }

    const auto compact = d.isMember("records");
    std::vector<std::string> players, openings;
    std::vector<uint32_t> resolvedOpenings;
    if (compact) {
        const Json::Value& list = d["record players"];
        if (!list.isArray()) {
            std::cerr << "Error: 'record players' is not an array" << std::endl;
            return recordList;
        }
        for (Json::ArrayIndex i = 0; i < list.size(); i++) {
            players.push_back(list[i].isString() ? list[i].asString() : "");
        }
        const Json::Value& ol = d["record openings"];
        if (ol.isArray()) {
            for (Json::ArrayIndex i = 0; i < ol.size(); i++) {
                openings.push_back(ol[i].isString() ? ol[i].asString() : "");
            }
        }
    }

    /// By reference: no copy of the entire record array.
    const Json::Value& array = d[compact ? "records" : "recordList"];
    if (!array.isArray()) {
        std::cerr << "Error: '" << (compact ? "records" : "recordList") << "' is not an array" << std::endl;
        return recordList;
    }

    auto dupIdx = 0;
    auto skipped = 0;
    std::set<int> idxSet;
    auto n = array.size();
    recordList.reserve(std::max<size_t>(10, n));

    /// unique_ptr: tmpBoard (and every record allocated so far) is freed if
    /// any record.load() throws.
    std::unique_ptr<BoardCore> tmpBoard(Game::createBoard(variant));
    if (!tmpBoard) {
        return recordList;
    }

    for (auto i = 0; i < static_cast<int>(n); i++) {
        /// Isolate each record: one corrupted entry must not abort the load
        /// and lose every match record in the tournament.
        try {
            const Json::Value& v = array[i];
            MatchRecord record;
            auto ok = compact ? v.isString()
                                        && record.loadCompactLine(tmpBoard.get(), v.asString(), players, &openings,
                                                                  &resolvedOpenings)
                              : record.load(tmpBoard.get(), v);
            if (!ok) {
                skipped++;
                continue;
            }

            recordList.push_back(new MatchRecord(record));

            if (idxSet.find(record.gameIdx) != idxSet.end()) {
                dupIdx++;
                std::cerr << "Error: Duplicated gameIdx in tour records" << std::endl;
            } else {
                idxSet.insert(record.gameIdx);
            }
        } catch (const std::exception& e) {
            skipped++;
            std::cerr << "Warning: skipping a corrupted match record - " << e.what() << std::endl;
        }
    }

    if (skipped > 0) {
        std::cerr << "Warning: " << skipped << " match record(s) skipped as invalid" << std::endl;
    }

    if (dupIdx) { //
        auto gameIdx = 0;
        for (auto&& r : recordList) {
            r->gameIdx = gameIdx++;
        }
    }

    std::map<int, std::vector<MatchRecord*>> unordered;
    for (auto&& r : recordList) {
        if (r->pairOrder < 0) {
            unordered[r->pairId].push_back(r);
        }
    }
    for (auto& entry : unordered) {
        auto& v = entry.second;
        std::sort(v.begin(), v.end(), [](const MatchRecord* a, const MatchRecord* b) { return a->gameIdx < b->gameIdx; });
        for (size_t k = 0; k < v.size(); k++) {
            v[k]->pairOrder = static_cast<int>(k);
        }
    }

    return recordList;
}

int TourMng::corruptedMatchRecordCount() const
{
    auto cnt = 0;

    for (auto&& r : matchRecordList) {
        if (r->isCorrupted()) {
            cnt++;
        }
    }

    return cnt;
}

/// Playing file
bool TourMng::loadMatchRecords(const Json::Value& d, bool autoYesReply)
{
    tourChessVariant = banksia::chessVariant;

    /// A hand-edited or damaged file may hold wrongly-typed values; jsoncpp
    /// throws on those conversions and that must never escape as a crash
    std::vector<MatchRecord*> recordList;
    try {
        TourMngData::loadJson(d);
        playingTourMngData = *this;

        recordList = straightLoadMatchRecords(tourChessVariant, d);

        /// Games that finished after the last save; see appendGamePgn().
        if (consoleMode) {
            applyPgnJournal(recordList);
        }

        /// Rebuild, not accumulate: adding on top of a previous tournament's
        /// stats double-counted every game
        engineStatsMap.clear();
        for (auto&& r : recordList) {
            if (!r->result.isNone()) {
                addEngineStats(r);
                /// As when a game finishes in this run: a console resume must
                /// not bring back what the run released (an older file may still
                /// hold the moves and openings of every finished game).
                if (consoleMode) {
                    r->releaseFinishedGameData(keepFinishedOpenings());
                }
            }
        }

        if (d.isMember("base")) {
            auto b = d["base"];
            if (b.isMember("fileIdx") && b["fileIdx"].isNumeric()) {
                fileIdx = b["fileIdx"].asInt();
            }
            previousElapsed = b.isMember("elapsed") && b["elapsed"].isNumeric() ? b["elapsed"].asInt() : 0;

            auto s = "startTime";
            startTime = b.isMember(s) && b[s].isNumeric() ? b[s].asInt() : 0;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: corrupted tournament file - " << e.what() << std::endl;
        for (auto&& r : recordList) {
            delete r;
        }
        return false;
    }

    /// Check and update participant list. Keep the order of the file's "players"
    /// (loaded above by TourMngData::loadJson): the SPRT scores the first one.
    /// The list built from the records starts with the Black player of the first
    /// game, so a resumed SPRT scored the other engine and flipped its verdict.
    {
        auto realList = getRealParticipantList(recordList);
        std::vector<std::string> ordered;
        for (auto&& name : participantList) {
            if (std::find(realList.begin(), realList.end(), name) != realList.end()
                && std::find(ordered.begin(), ordered.end(), name) == ordered.end()) {
                ordered.push_back(name);
            }
        }
        for (auto&& name : realList) {
            if (std::find(ordered.begin(), ordered.end(), name) == ordered.end()) {
                ordered.push_back(name);
            }
        }
        participantList = ordered;
    }

    if (!consoleMode) {
        {
            /// Free the previous list (switching tournaments leaked it) and
            /// swap under the lock other threads use for this list
            std::lock_guard<std::mutex> dolock(matchRecordListMutex);
            for (auto&& r : matchRecordList) {
                delete r;
            }
            matchRecordList = recordList;
        }

        if (tourHappenedEvent) {
            (tourHappenedEvent)(TourEvent::list_created, -1);
        }

        return true;
    }

    auto hasNotPlayedGame = false;
    for (auto&& r : recordList) {
        if (r->state == MatchState::none) {
            hasNotPlayedGame = true;
            break;
        }
    }

    if (!hasNotPlayedGame) {
        for (auto&& r : recordList) {
            delete r;
        }
        removeMatchRecordFile();
        return false;
    }

    if (!autoYesReply) {
        /// Ask, and say how not to be asked.
        auto played = 0;
        for (auto&& r : recordList) {
            if (!r->result.isNone()) played++;
        }
        std::cout << "A saved, unfinished tournament was found: " << played << " of " << recordList.size()
                  << " games played (" << getPlayingJsonPath() << ")." << std::endl
                  << "Resume it? [y/n]  (-r or -yes resumes without asking; -no starts afresh)" << std::endl;
    }

    while (!autoYesReply) {
        std::string line;
        if (!std::getline(std::cin, line)) {
            /// stdin is closed: nobody can answer. Guessing either way is wrong --
            /// "yes" replays settings the user may have changed, "no" discards
            /// finished games -- so stop and say what to pass.
            for (auto&& r : recordList) {
                delete r;
            }
            std::cerr << "Error: a saved tournament needs an answer, but there is no input to read it from."
                      << std::endl
                      << "  Run again with -r to resume it, or -no to discard it and start afresh." << std::endl;
            startAborted = true;
            return false;
        }
        banksia::trim(line);
        if (line.empty()) {
            continue;
        }

        if (line == "n" || line == "no") {
            for (auto&& r : recordList) {
                delete r;
            }
            removeMatchRecordFile();
            std::cout << "Discarded last tournament!" << std::endl;
            return false;
        }
        if (line == "y" || line == "yes") {
            break;
        }
    }

    {
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);
        for (auto&& r : matchRecordList) {
            delete r;
        }
        matchRecordList = recordList;
    }

    /// A resumed tournament replays the players, timing and event of
    /// the saved run, not of the file just edited -- and silence about that
    /// costs a run to notice: the only visible sign is a stale [Event] tag in
    /// the pgn.
    {
        auto played = 0, total = 0;
        for (auto&& r : matchRecordList) {
            total++;
            if (!r->result.isNone()) played++;
        }
        std::cout << "Resuming the saved tournament \"" << eventName << "\": " << played << " of " << total
                  << " games already played." << std::endl
                  << "  Its own settings are used; changes made to the tournament file "
                     "since it started are ignored."
                  << std::endl
                  << "  Delete " << getPlayingJsonPath() << " to start afresh." << std::endl;
    }

    removeMatchRecordFile();

    startTournament();

    return true;
}

void TourMng::addEngineStats(const MatchRecord* record)
{
    addEngineStats(record->gameMoves, record->playernames[W], record->playernames[B]);
}

void TourMng::addEngineStats(const std::vector<Hist>& histList, const std::string& wName,
                             const std::string& bName)
{
    EngineStats engineStats[2];
    auto cnt = 0;
    for (auto&& hist : histList) {
        if (hist.esVec.empty()) {
            continue;
        }
        auto es = hist.esVec.front();

        /// not for uncomputing moves
        if (es.nodes == 0) {
            continue;
        }
        cnt++;
        auto sd = static_cast<int>(hist.move.piece.side);
        engineStats[sd].nodes += es.nodes;
        engineStats[sd].depths += es.depth;
        engineStats[sd].elapsed += static_cast<double>(es.elapsedInMillisecond) / 1000.0;
        engineStats[sd].moves++;
    }

    if (!cnt) {
        return;
    }

    for (auto sd = 0; sd < 2; sd++) {
        engineStats[sd].games++;
        auto name = sd == 1 ? wName : bName;
        auto it = engineStatsMap.find(name);
        if (it != engineStatsMap.end()) {
            engineStats[sd].add(it->second);
        }
        engineStatsMap[name] = engineStats[sd];
    }
}


/// Carefully to be deadlock by gameListMutex
void TourMng::matchCompleted(const Game* game)
{
    assert(game->getState() == GameState::ending);

    if (!game || state != TourState::playing) {
        return;
    }

    auto gIdx = game->getIdx();

    {
        /// Journal before records: the same order saveMatchRecords() takes them.
        std::lock_guard<std::mutex> journalLock(pgnJournalMutex);
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);

        /// Stats accumulate; they are NOT rebuilt here (a rebuild after every
        /// game would be O(n^2) over a tournament). loadMatchRecords() and the
        /// player-list change below still rebuild from scratch, which is where
        /// a rebuild actually belongs.
        ///
        /// A record's gameIdx is its index in the list (addMatchRecord_simple(),
        /// _shuffleGame(), loadMatchRecords() number them so), so look there
        /// first. The search stays as the fallback for a list that was edited out of order.
        std::vector<MatchRecord*> finished;
        if (gIdx >= 0 && gIdx < static_cast<int>(matchRecordList.size())
            && matchRecordList[gIdx]->gameIdx == gIdx) {
            finished.push_back(matchRecordList[gIdx]);
        } else {
            for (auto&& record : matchRecordList) {
                if (record->gameIdx == gIdx) {
                    finished.push_back(record);
                }
            }
        }
        for (auto&& record : finished) {
            {
                assert(record->state == MatchState::playing);
                record->state = MatchState::completed;
                record->result = game->board->result;
                game->board->copyHistListTo(record->gameMoves);
                record->invalidateJsonString();

                if (logMode) {
                    if (pgnMode && !pgnPath.empty()) {
                        auto pgnString
                                = game->toPgn(Notation::san, banksia::moveFormat, logPgnRichInfo, record->gameIdx);
                        auto path = createLogPath(pgnPath, logPgnAllInOneMode, logPgnGameTitleSurfix,
                                                  isTournament, true, game);
                        if (!path.empty()) {
                            appendGamePgn(record, path, pgnString);
                        }
                    }
                }

                if (!record->result.isNone()) {
                    addEngineStats(record);

                    /// Counted here because the moves are about to be freed
                    /// below. A game that made no move at all is how a bad
                    /// engine command, an unreadable book and a mis-sent
                    /// initString each present themselves.
                    if (!record->gameMoves.empty()) {
                        gamesWithMovesCnt++;
                    }

                    /// With the stats taken and the pgn written, nothing in a
                    /// console run reads this game's moves again -- there is no
                    /// game viewer to show them, and the pgn already has them.
                    /// The GUI does show finished games, so it keeps them.
                    if (consoleMode) {
                        record->releaseFinishedGameData(keepFinishedOpenings());
                    }
                }
            }
        }
    }

    assert(game->getState() == GameState::ending);

    /// OK, next games, next rounds
    {
        /// checkToExtendMatches iterates and can append to the record list —
        /// it must not run unlocked while other games complete concurrently
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);
        /// the playing tournament's format and games per pair (a GUI's forms write
        /// theirs into this object while a tournament plays)
        playingTourMngData.checkToExtendMatches(matchRecordList, gIdx);
    }

    createOpenings();
    requestSaveMatchRecords();

    assert(game->getState() == GameState::ending);
    if (tourHappenedEvent) {
        (tourHappenedEvent)(TourEvent::match_ended, game->idNumber);
    }
    assert(game->getState() == GameState::ending);

    /// After the record list is settled: an SPRT can end the tournament here.
    checkSprt();
}

void TourMng::collectStats(bool calElo)
{
    std::unordered_map<std::string, TourPlayer> tpMap;
    std::set<std::string> tpPlayerNameSet;

#ifdef _XIANGQI_
    /// Rebuilt, not accumulated. This walks every record from scratch and is
    /// called more than once per tournament -- tpMap is local for exactly that
    /// reason -- so a counter that merely added would report each violation
    /// once per call.
    {
        std::lock_guard<std::mutex> lock(violationMapMutex);
        violationMap.clear();
    }
#endif

    for (auto&& m : matchRecordList) {
        updateTourStats(m->playernames[W], m->playernames[B], m->result, playingTourMngData.tourTimeControllerRecord, tpMap,
                        tpPlayerNameSet);
    }

    /// copy back elo
    if (!calElo) {
        for (auto&& it : tpMap) {
            auto it2 = tourPlayerMap.find(it.first);
            if (it2 == tourPlayerMap.end()) continue;
            it.second.copyElo(it2->second);
        }
    }

    tourPlayerMap = tpMap;
    playerNameSet = tpPlayerNameSet;
}


TourBriefRecord TourMng::getTourBriefRecord() const
{
    TourBriefRecord gc;
    gc.gameCnt = matchRecordList.size();

    for (auto&& m : matchRecordList) {
        if (m->isCrashed()) {
            gc.crashCnt++;
        }
        if (m->isTimeout()) {
            gc.timeoutCnt++;
        }

        switch (m->result.result) {
            case banksia::ResultType::win:
                gc.winCnt++;
                break;
            case banksia::ResultType::draw:
                gc.drawCnt++;
                break;
            case banksia::ResultType::loss:
                gc.lossCnt++;
                break;
            default:
                break;
        }
    }

    if (startTime > 0) {
        gc.created = tmTime2String(startTime);
    }

    gc.event = eventName;
    gc.site = siteName;
    gc.timer = playingTourMngData.tourTimeControllerRecord.toString();

    if (overrideOptionMode) {
        /// The same condition overrideOption() uses to hand engines the path
        /// (syzygyOption.checked is never set, so testing it always said "no").
        [[maybe_unused]] auto egtb = (egtbMode && !egtbPath.empty()) ? "yes" : "no";
        gc.options = "Threads: " + std::to_string(overrideOptionThreads)
                     + "; Hash: " + std::to_string(overrideOptionMemory)
                     + "; Ponder: " + (ponderOption.checked ? "yes" : "no")
#ifdef _CHESS_
                     + "; Syzygy: " + egtb
#endif
                ;
    }

#ifdef _CHESS_
    /// Adjudication by the tables is a separate setting from handing engines
    /// the path; say so, or a run adjudicated by Syzygy reads "Syzygy: no".
    if (gameConfig.adjudicationMode && gameConfig.adjudicationEgtbMode && egtbdjudicationMode
        && !getEgtbPathForAdjudication().empty()) {
        gc.options += std::string(gc.options.empty() ? "" : "; ") + "Syzygy adjudication: yes";
    }
#endif

    gc.books = bookMng.getAllBookFileNames(tourChessVariant);

    return gc;
}

std::string TourMng::createTournamentStatsString(std::function<void(i64, const std::string&)> progressFunc,
                                                 const bool* working)


{
    assert(working);
    collectStats(calElo);
    createCrossScoreTable();

    auto gc = getTourBriefRecord();

    auto str = TourStats::createTournamentStats(gc, progressFunc, working);

    setupAllElos();

    return str;
}

void TourMng::createCrossScoreTable()
{
    std::unordered_map<std::string, banksia::ScoreDetail> crossMap;
    std::unordered_map<std::string, MatchDetail> detailMap;

    for (const auto m : matchRecordList) {
        auto nameW = m->playernames[W];
        auto nameB = m->playernames[B];
        addCrossScoreTable(nameW, nameB, m->result.result, crossMap, detailMap);
    }

    {
        std::lock_guard<std::mutex> dolock(crossScoreMapMutex);
        crossScoreMap = crossMap;
        crossDetailMap = detailMap;
    }
}

void TourMng::save2LogFile(const std::string& path, const std::string& str)
{
    std::lock_guard<std::mutex> dolock(logContentMapMutex);

    auto it = logContentMap.find(path);
    if (it == logContentMap.end()) {
        logContentMap[path] = std::vector<std::string>();
        it = logContentMap.find(path);
        assert(it != logContentMap.end());
    }
    it->second.push_back(str);

    if (requestSaveEngineLogTick < 0) {
        requestSaveEngineLogTick = 4;
    }
}

void TourMng::saveAllEngineLogs()
{
    requestSaveEngineLogTick = -1;
    if (logContentMap.empty()) {
        return;
    }

    std::unordered_map<std::string, std::vector<std::string>> logMap;

    {
        std::lock_guard<std::mutex> dolock(logContentMapMutex);
        logMap = logContentMap;
        logContentMap.clear();
    }

    for (auto&& it : logMap) {
        ensureParentDirExists(it.first);
#if (defined(_WIN32) || defined(_WIN64))
        std::ofstream ofs(fsPath(it.first), std::ios_base::out | std::ios_base::app);
#else
        std::ofstream ofs(it.first, std::ios_base::out | std::ios_base::app);
#endif

        for (auto&& str : it.second) {
            ofs << str << std::endl;
        }
        ofs.close();

        if (!ofs) {
            reportWriteFailure(it.first);
        }
    }

    /// Nothing printed on success.
    requestSaveEngineLogTick = -1;
}


bool TourMng::keepFinishedOpenings() const
{
    return bookMng.bookSelectType == BookSelectType::allone;
}

void TourMng::createOpenings()
{
    createOpenings_();
    releaseBooksIfDone();
}

void TourMng::releaseBooksIfDone()
{
    if (!consoleMode || booksReleased || type == TourType::knockout || type == TourType::swiss) {
        return;
    }
    for (auto&& r : matchRecordList) {
        if (r->needOpening) {
            return;
        }
    }
    booksReleased = true;
    const auto cnt = bookMng.releaseBookData();
    if (cnt > 0) {
        std::cout << "Opening book" << (cnt == 1 ? "" : "s")
                  << " released from memory: every game has its opening." << std::endl;
    }
}

void TourMng::createOpenings_()
{
    if (!bookMng.mode) {
        return;
    }

    /// Called after every finished game: the copy below must not scan every
    /// record against every record (n^2 per game).
    auto anyNeedOpening = false;
    for (auto&& r : matchRecordList) {
        if (r->needOpening) {
            anyNeedOpening = true;
            break;
        }
    }
    if (!anyNeedOpening) {
        return;
    }

    /// Copy old ones if could. A record whose opening was released when it
    /// finished is not a source: its opening is empty now, not "no opening".
    const MatchRecord* alloneSource = nullptr;
    if (bookMng.bookSelectType == BookSelectType::allone
        || bookMng.bookPairSelectType == BookPairSelectType::one) {
        std::unordered_map<int, const MatchRecord*> sourceByPair;
        for (auto&& r : matchRecordList) {
            if (r->needOpening || r->openingReleased) {
                continue;
            }
            if (!alloneSource) {
                alloneSource = r;
            }
            sourceByPair.emplace(r->pairId, r); /// the first one wins, as before
        }

        for (auto&& r2 : matchRecordList) {
            if (!r2->needOpening) {
                continue;
            }

            const MatchRecord* r = nullptr;
            if (bookMng.bookSelectType == BookSelectType::allone) {
                r = alloneSource;
            } else {
                auto it = sourceByPair.find(r2->pairId);
                if (it != sourceByPair.end()) {
                    r = it->second;
                }
            }
            if (r) {
                r2->needOpening = false;
                r2->copyOpening(*r);
            }
        }
    }

    auto needOpeningCnt = 0, haveOpeningCnt = 0;
    for (auto&& r : matchRecordList) {
        if (r->needOpening) {
            needOpeningCnt++;
        } else if (r->openingReleased || r->hasOpening()) {
            /// Released openings were handed out too: the book must still step
            /// past them, or later rounds repeat them.
            haveOpeningCnt++;
        }
    }

    if (!needOpeningCnt) {
        return;
    }

    auto needInit = true, hasFenMove = false;

    auto it = tourMng.bookMng.fenMoveMap.find(tourChessVariant);
    if (it != tourMng.bookMng.fenMoveMap.end()) {
        hasFenMove = !it->second.isEmpty();
    }

    std::unordered_map<int, std::vector<size_t>> needOpeningByPair;
    if (bookMng.bookSelectType < BookSelectType::allone && bookMng.bookPairSelectType != BookPairSelectType::none) {
        for (size_t i = 0, n = matchRecordList.size(); i < n; ++i) {
            if (matchRecordList[i]->needOpening) {
                needOpeningByPair[matchRecordList[i]->pairId].push_back(i);
            }
        }
    }

    for (size_t i = 0, n = matchRecordList.size(); i < n; ++i) {
        auto r = matchRecordList.at(i);
        if (!r->needOpening) {
            continue;
        }

        r->needOpening = false;

        /// allone: one opening for every game. When the tournament starts no
        /// record has one to copy, so the first generated below becomes the
        /// source of the rest; before, the loop generated a new opening for
        /// each game
        if (bookMng.bookSelectType == BookSelectType::allone && alloneSource) {
            r->copyOpening(*alloneSource);
            continue;
        }

        if (hasFenMove) {
            std::string fen;
            std::vector<Hist> moves;
            it->second.generateOpenings(fen, moves);
            r->setOpening(fen, moves);
            if (bookMng.bookSelectType == BookSelectType::allone) {
                alloneSource = r;
            }
            continue;
        }

        if (needInit) {
            needInit = false;
            bookMng.generateOpenings_init(tourChessVariant, needOpeningCnt, haveOpeningCnt);
        }
        {
            std::string fen, eco;
            std::vector<Hist> moves;
            bookMng.generateOpenings_next(tourChessVariant, fen, moves, eco);
            r->setOpening(fen, moves);
            r->setEcoString(eco);
        }

#ifdef _CHESS_
        if (r->getStartFen().empty() && tourChessVariant == ChessVariant::chess960) {
            int idx;

            switch (bookMng.bookSelectType) {
                case BookSelectType::allnew: {
                    idx = rand();
                    break;
                }
                case BookSelectType::allone: {
                    if (chessBoard960OpeningIdx < 0) chessBoard960OpeningIdx = rand();
                    idx = chessBoard960OpeningIdx;
                    break;
                }
                default:
                    if (chessBoard960OpeningIdx < 0) chessBoard960OpeningIdx = 0;
                    idx = chessBoard960OpeningIdx++;
                    break;
            }

            r->setOpening(ChessBoard960::index2Fen(idx % 960), std::vector<uint32_t>());
        }
#endif
        if (bookMng.bookSelectType == BookSelectType::allone) {
            alloneSource = r;
        }
        if (bookMng.bookSelectType >= BookSelectType::allone
            || bookMng.bookPairSelectType == BookPairSelectType::none) {
            continue;
        }

        /// one2games: the two games of an opening are the couple (pairOrder 2k,
        /// 2k+1), which is also how the SPRT pairs them (collectPentanomialCounts).
        /// An odd pairOrder here is a game whose couple-mate already finished
        /// before a resume and released its opening: it plays this opening alone.
        /// Before, it took the next waiting game as its mate, so a run resumed
        /// after an odd number of games played every later opening across two
        /// SPRT couples: the SPRT then paired games of different openings.
        const bool coupleByOrder = bookMng.bookPairSelectType == BookPairSelectType::one2games && r->pairOrder >= 0;
        if (coupleByOrder && (r->pairOrder & 1)) {
            continue;
        }

        /// Only this pair's records, in list order: scanning the rest of the list
        /// for each game was n^2 at the start of a pair-opening tournament.
        for (auto j : needOpeningByPair[r->pairId]) {
            if (j <= i) {
                continue;
            }
            auto r2 = matchRecordList.at(j);
            if (r2->needOpening) {
                if (coupleByOrder && r2->pairOrder != r->pairOrder + 1) {
                    continue;
                }
                if (bookMng.bookPairSelectType == BookPairSelectType::one2games
                    && r->playernames[0] == r2->playernames[0]) {
                    continue;
                }
                r2->needOpening = false;
                r2->copyOpening(*r);

                if (bookMng.bookPairSelectType == BookPairSelectType::one2games) {
                    break;
                }
            }
        }
    }

    if (!needInit) {
        bookMng.generateOpenings_release();
    }
}


void TourMng::generateTestResults()
{
    auto cnt = 0, lastIdNumber = -1;
    {
        std::lock_guard<std::mutex> dolock(matchRecordListMutex);

        while (true) {
            auto changedCnt = 0;
            for (auto&& record : matchRecordList) {
                if (record->result.isNone()) {
                    auto k = 1 + static_cast<int>(rngIndex(3));
                    record->result.result = static_cast<ResultType>(k);
                    record->state = MatchState::completed;
                    playingTourMngData.checkToExtendMatches(matchRecordList, record->gameIdx);
                    lastIdNumber = record->gameIdx;
                    cnt++;
                    changedCnt++;
                }
            }

            if (changedCnt == 0) {
                break;
            }
        }
    }

    if (cnt) {
        engineStatsMap.clear();
        for (auto&& record : matchRecordList) {
            if (!record->result.isNone()) {
                addEngineStats(record);
            }
        }

        collectStats(true);

        if (tourHappenedEvent) {
            (tourHappenedEvent)(TourEvent::match_ended, lastIdNumber);
        }
    } else {
        collectStats(false);
        if (createNextRoundMatches(matchRecordList, getTourPlayerList())) {
            if (tourHappenedEvent) {
                (tourHappenedEvent)(TourEvent::list_changed, -1);
            }
        }
    }
}
