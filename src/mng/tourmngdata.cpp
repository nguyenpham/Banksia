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

#include <algorithm>
#include <utility>
#include <iostream>
#include "base/rng.h"
#include "tourmngdata.h"

#include "game/game.h"
#include "mng/gamemng.h"
#include "mng/configmng.h"

using namespace banksia;


/// The tournament's variant (base.variant), applied to the global at once. Called by
/// loadJson() and, before the opening books are read, by TourMng::parseJsonAfterLoading():
/// a book takes the global variant when it is loaded, and the books used to be read first, so
/// in a jieqi tournament every book was filed as xiangqi and never consulted.
void TourMngData::loadVariantJson(const Json::Value& d)
{
    if (d.isMember("base") && d["base"].isMember("variant")) {
        auto s = d["base"]["variant"].asString();
        auto cv = string2ChessVariant(s);

        /// The global is what actually decides the game. Game::createBoard()
        /// reads it, getOriginFen() reads it, the book manager reads it --
        /// and it is initialised to whatever the binary was compiled for.
        /// Setting tourChessVariant alone left `-variant jieqi` accepted by
        /// the command line, written into the tournament json, reported by
        /// -dry-run, and then ignored: every "jieqi" game was played as
        /// ordinary xiangqi, with a PGN that said so.
        ///
        /// standardiseVariant() drops anything this build cannot play, so a
        /// chess binary asked for xiangqi still falls back rather than
        /// building a board it has no code for.
        Game::standardiseVariant(cv);
        tourChessVariant = cv;
        banksia::chessVariant = cv;
    }
}

bool TourMngData::loadJson(const Json::Value& d)
{
    if (d.isMember("base")) {
        auto v = d["base"];

        auto s = v["type"].asString();
        type = string2TourType(s);

        loadVariantJson(d);

        s = "event";
        if (v.isMember(s)) {
            eventName = v[s].asString();
        }
        s = "site";
        if (v.isMember(s)) {
            siteName = v[s].asString();
        }

        s = "games per pair";
        if (v.isMember(s)) {
            gameperpair = std::max(1, v[s].asInt());
        }

        s = "shuffle";
        if (v.isMember(s) && v[s].isString()) {
            shuffleType = string2ShuffleType(v[s].asString());
        }

        s = "swap pair sides";
        swapPairSides = !v.isMember(s) || v[s].asBool();

        s = "swiss rounds";
        if (v.isMember(s)) {
            swissRounds = std::max(1, v[s].asInt());
        }

        s = "knockout tiebreak games";
        if (v.isMember(s) && v[s].isNumeric()) {
            knockoutTiebreakGames = std::max(0, v[s].asInt());
        }

        s = "seeding mode";
        if (v.isMember(s)) {
            auto k = std::min(static_cast<int>(SeedingMode::strong_weak), std::max(0, v[s].asInt()));
            seedingMode = static_cast<SeedingMode>(k);
        }

        s = "seeding 1st round";
        seeding1stRoundOnly = !v.isMember(s) || v[s].asBool();
    }

    tourTimeControllerRecord.load(d);
    if (!tourTimeControllerRecord.isValid()) {
        /// Broken/missing timer data in the file must not abort; fall back to
        /// a sane default
        std::cerr << "Warning: invalid time control in tournament file, using default" << std::endl;
        tourTimeControllerRecord = TimeControllerRecord();
    }

    if (tourTimeControllerRecord.tcType == TcType::multitimers) {
        GameMng::loadJson_playerTimerId(d, tourOddTimerPlayerMap);
    }

    /// Participants
    if (d.isMember("players")) {
        participantList.clear(); /// clear here, for being compative with old version
        std::set<std::string> seen;
        const Json::Value& array = d["players"];
        for (auto i = 0; i < int(array.size()); i++) {
            auto str = array[i].isString() ? array[i].asString() : "";
            if (!str.empty()) {
                /// Duplicates in a hand-edited file broke the pairing code
                /// (which requires unique names) — keep the first occurrence
                if (seen.find(str) != seen.end()) {
                    continue;
                }
                if (verifyName(str)) {
                    seen.insert(str);
                    participantList.push_back(str);
                } else {
                    std::cerr << "Error: player " << str
                              << " (in \"players\") is not in the engine configurations." << std::endl;
                    if (configMng.size() == 0) {
                        std::cerr << "  No engines were loaded at all, so this is very likely the "
                                     "engine-configuration path rather than the name."
                                  << std::endl
                                  << "  The tournament file's \"engine configurations\".\"path\" must point "
                                     "at the engine list; -configpath alone does not locate it."
                                  << std::endl;
                    }
                }
            }
        }
    }

    /// Gauntlet set — must survive save/load or a resumed gauntlet
    /// tournament no longer knows its gauntlet engines
    if (d.isMember("gauntlet players")) {
        gauntletNameSet.clear();
        const Json::Value& array = d["gauntlet players"];
        for (auto&& a : array) {
            if (a.isString() && !a.asString().empty()) {
                gauntletNameSet.insert(a.asString());
            }
        }
    }

    /// Bye history — without it a resumed Swiss/knockout with odd players
    /// could hand the same player a second free win
    if (d.isMember("bye players")) {
        byePlayerMap.clear();
        const Json::Value& v = d["bye players"];
        if (v.isObject()) {
            for (auto it = v.begin(); it != v.end(); ++it) {
                if (it->isNumeric()) {
                    byePlayerMap[it.key().asString()] = it->asInt();
                }
            }
        }
    }

    lockedSidePlayerMap.clear();
    lockedSidePlayerMode = false;
    auto s = "locked side players";
    if (d.isMember(s)) {
        auto v = d[s];
        lockedSidePlayerMode = v.isMember("mode") && v["mode"].asBool();
        s = "players";
        if (v.isMember(s)) {
            const Json::Value& array = v[s];
            for (auto&& a : array) {
                if (!a.isMember("name") || !a.isMember("side")) {
                    continue;
                }

                auto sideString = a["side"].asString();
                auto side = string2Side(sideString);
                if (side == Side::white || side == Side::black) {
                    auto name = a["name"].asString();
                    if (!name.empty()) {
                        lockedSidePlayerMap[name] = side;
                    }
                }
            }
        }
    }

    inclusivePlayerMode = false;
    inclusivePlayers.clear();
    s = "inclusive players";
    if (d.isMember(s)) {
        auto v = d[s];
        inclusivePlayerMode = v.isMember("mode") && v["mode"].asBool();
        if (v.isMember("side")) {
            auto str = v["side"].asString();
            inclusivePlayerSide = string2Side(str);
        }
        if (v.isMember("players")) {
            const Json::Value& array = v["players"];
            for (auto i = 0; i < int(array.size()); i++) {
                auto str = array[i].isString() ? array[i].asString() : "";
                if (!str.empty()) {
                    if (verifyName(str)) {
                        inclusivePlayers.insert(str);
                    } else {
                        std::cerr << "Error: player " << str
                                  << " (in \"inclusive Players\") is not existent in engine configurations."
                                  << std::endl;
                    }
                }
            }
        }

        if (inclusivePlayerMode) {
            if (banksiaVerbose)
                std::cout << "Warning: inclusive mode is on. Matchs are played only if they have players in "
                             "inclusive list"
                          << std::endl;
        }
    }

    if (participantList.empty()) {
        if (banksiaVerbose)
            std::cerr << "Warning: missing parametter \"players\". Will use all players in configure instead."
                      << std::endl;
        for (auto&& name : configMng.nameList(banksia::chessVariant)) {
            participantList.push_back(name);
        }
    }
    return true;
}

void TourMngData::addJson(Json::Value& value)
{
    {
        auto b = value["base"];

        b["type"] = tourType2String(type);
        b["variant"] = chessVariant2String(tourChessVariant);

        b["site"] = siteName;
        b["event"] = eventName;

        b["games per pair"] = gameperpair;
        b["shuffle"] = shuffleType2String(shuffleType);
        b["swap pair sides"] = swapPairSides;
        b["swiss rounds"] = swissRounds;
        b["knockout tiebreak games"] = knockoutTiebreakGames;

        b["seeding mode"] = static_cast<int>(seedingMode);
        b["seeding 1st round"] = seeding1stRoundOnly;

        value["base"] = b;
    }

    tourTimeControllerRecord.saveToJson(value);

    /// players
    if (!participantList.empty()) {
        Json::Value list;
        for (auto&& name : participantList) {
            list.append(name);
        }
        value["players"] = list;
    }

    if (!gauntletNameSet.empty()) {
        Json::Value list;
        for (auto&& name : gauntletNameSet) {
            list.append(name);
        }
        value["gauntlet players"] = list;
    }

    if (!byePlayerMap.empty()) {
        Json::Value obj;
        for (auto&& it : byePlayerMap) {
            obj[it.first] = it.second;
        }
        value["bye players"] = obj;
    }

    if (tourTimeControllerRecord.tcType == TcType::multitimers) {
        GameMng::saveJson_playerTimerId(value, tourOddTimerPlayerMap);
    }

    /// locked side players
    if (!lockedSidePlayerMap.empty()) {
        auto const s = "locked side players";
        Json::Value lockedSidePlayers;
        if (value.isMember(s)) {
            lockedSidePlayers = value[s];
        }

        lockedSidePlayers["mode"] = lockedSidePlayerMode;

        Json::Value list = Json::arrayValue;
        for (auto&& it : lockedSidePlayerMap) {
            if (it.second == Side::none) {
                continue;
            }
            Json::Value o;
            o["name"] = it.first;
            o["side"] = side2String(it.second, false);
            list.append(o);
        }
        lockedSidePlayers["players"] = list;

        value[s] = lockedSidePlayers;
    }

    if (!inclusivePlayers.empty()) {
        auto s = "inclusive players";
        Json::Value inc;
        if (value.isMember(s)) inc = value[s];

        inc["mode"] = inclusivePlayerMode;
        inc["side"] = side2String(inclusivePlayerSide);

        Json::Value list;
        for (auto&& name : inclusivePlayers) {
            list.append(name);
        }

        if (list.empty()) {
            inc["players"] = Json::arrayValue;
        } else {
            inc["players"] = list;
        }

        value[s] = inc;
    }
}


bool TourMngData::verifyName(const std::string& name)
{
    return configMng.isNameExistent(name);
}


bool TourMngData::isAccepted(const MatchRecord& record) const
{
    if (lockedSidePlayerMode) {
        for (auto sd = 0; sd < 2; sd++) {
            auto name = record.playernames[sd];
            auto it = lockedSidePlayerMap.find(name);
            if (it == lockedSidePlayerMap.end()) {
                continue;
            }
            if ((sd == W && it->second == Side::black) || (sd == B && it->second == Side::white)) {
                return false;
            }
        }
    }
    return true;
}


////////////////////////////////////////////////////////////////


void TourMngData::addMatchRecord(std::vector<MatchRecord*>& matchRecordList, MatchRecord& record)
{
    record.pairId = nextUniqueId();
    for (auto i = 0; i < gameperpair; i++) {
        record.pairOrder = i;

        if (isAccepted(record)) {
            addMatchRecord_simple(matchRecordList, record);
        }
        if (swapPairSides) {
            record.swapPlayers();
        }
    }
}

void TourMngData::addMatchRecord_simple(std::vector<MatchRecord*>& matchRecordList, MatchRecord& record)
{
    if (inclusivePlayerMode) {
        auto ok = inclusivePlayerSide != Side::black
                  && inclusivePlayers.find(record.playernames[W]) != inclusivePlayers.end();
        if (!ok) {
            ok = inclusivePlayerSide != Side::white
                 && inclusivePlayers.find(record.playernames[B]) != inclusivePlayers.end();

            if (!ok) {
                return;
            }
        }
    }
    record.gameIdx = static_cast<int>(matchRecordList.size());
    auto r = new MatchRecord;
    *r = record;
    matchRecordList.push_back(r);
}


int TourMngData::createMatchList(std::vector<MatchRecord*>& matchRecordList, bool createMatches)
{
    auto matchCount = 0;

    /// Get clean list
    std::vector<std::string> pList;
    {
        for (auto&& name : participantList) {
            if (verifyName(name)) {
                pList.push_back(name);
            }
        }
    }

    if (pList.size() < 2) {
        std::cerr << "Error: not enough players (" << pList.size() << ") and/or unknown tournament type"
                  << std::endl;
        return 0;
    }

    /// matchCount is always 0 here: "&& matchCount" made "shuffle players" do nothing
    ///
    if (createMatches && shuffleType == ShuffleType::players) {
        rngShuffle(std::begin(pList), std::end(pList));
    }

    std::string missingName;
    auto err = false;
    switch (type) {
        case TourType::roundrobin: {
            /// Round by round, Berger tables, by the circle method: with m players (one more, a bye, when the count is odd) there are
            /// m - 1 rounds of m / 2 pairings, each player once per round. Rounds are taken in the order
            /// of the FIDE Berger tables (step m / 2), the fixed player changing colour every round and
            /// the others keeping the left place's colour: nobody has the same colour more than twice in
            /// a row and Whites - Blacks is 0 or 1 for everyone (checked for 2-14 players). The games of
            /// a pairing (games per pair) stay together in its round, colours swapped as before
            /// (swapPairSides); shuffle "carousel" plays the first game of every pairing round by round,
            /// then the second ones (a double round robin), below.
            const auto n = static_cast<int>(pList.size());
            matchCount += n * (n - 1) / 2 * gameperpair;
            if (!createMatches) {
                break;
            }

            /// the timer of a player: the lower list place gets timer 0 and the other 1 for armageddon, as before
            auto timerOf = [&](int idx, bool lowerPlace) {
                if (tourTimeControllerRecord.tcType == TcType::normal) {
                    return -1;
                }
                if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                    auto it = tourOddTimerPlayerMap.find(pList.at(idx));
                    return it != tourOddTimerPlayerMap.end() ? it->second : 0;
                }
                return lowerPlace ? 0 : 1;
            };

            const int m = n + (n & 1); /// with a bye
            const int last = m - 1;     /// the fixed place; also the number of rounds
            for (int k = 0; k < last; k++) {
                const int r = (k * (m / 2)) % last;
                for (int i = 0; i < m / 2; i++) {
                    const int a = (r + i) % last;
                    const int b = i == 0 ? last : (r - i + last) % last;
                    int white = a, black = b;
                    if (i == 0 && (k & 1)) {
                        std::swap(white, black);
                    }
                    if (white >= n || black >= n) {
                        continue; /// the bye
                    }
                    const int lower = std::min(white, black), upper = std::max(white, black);
                    /// MatchRecord(name0, name1, swap): swap gives name0 Black
                    MatchRecord record(pList.at(lower), pList.at(upper), lower == black, timerOf(lower, true),
                                       timerOf(upper, false));
                    record.round = k + 1;
                    addMatchRecord(matchRecordList, record);
                }
            }

            if (err) { }
            break;
        }
        case TourType::gauntlet: {
            std::map<int, std::string> idxMap;
            for (auto i = 0; i < static_cast<int>(pList.size()) && !err; i++) {
                auto name = pList.at(i);
                if (gauntletNameSet.find(name) != gauntletNameSet.end() && verifyName(name)) {
                    idxMap[i] = name;
                }
            }

            if (idxMap.empty()) {
                err = true;
                break;
            }

            for (auto&& it : idxMap) {
                auto name0 = it.second;

                auto timerId0 = -1;
                if (tourTimeControllerRecord.tcType != TcType::normal) {
                    timerId0 = 0;
                    if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                        auto it = tourOddTimerPlayerMap.find(name0);
                        if (it != tourOddTimerPlayerMap.end()) {
                            timerId0 = it->second;
                        }
                    }
                }

                /// One round per opponent: the counter advances only for opponents,
                /// not for gauntlet players in the list.
                for (auto j = 0, round = 0; j < static_cast<int>(pList.size()); j++) {
                    if (idxMap.find(j) != idxMap.end()) {
                        continue;
                    }
                    round++;
                    matchCount += gameperpair;
                    if (!createMatches) {
                        continue;
                    }

                    auto name1 = pList.at(j);

                    auto timerId1 = -1;
                    if (tourTimeControllerRecord.tcType != TcType::normal) {
                        if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                            timerId1 = 0;
                            auto it = tourOddTimerPlayerMap.find(name1);
                            if (it != tourOddTimerPlayerMap.end()) {
                                timerId1 = it->second;
                            }
                        } else {
                            timerId1 = 1;
                        }
                    }

                    if (createMatches) {
                        /// random swap to avoid name0 player plays all white side
                        MatchRecord record(name0, name1, rand() & 1, timerId0,
                                           timerId1);
                        record.round = round;
                        addMatchRecord(matchRecordList, record);
                    }
                }
            }

            if (err) { }
            break;
        }
        case TourType::knockout:
        case TourType::swiss: {
            matchCount = pairingMatchList(matchRecordList, pList, createMatches, seedingMode,
                                          seeding1stRoundOnly);
            break;
        }

        default:
            break;
    }

    if (!createMatches) {
        return matchCount;
    }

    if (err) {
        std::cerr << "Error: missing engine configuration for name (case sensitive): " << missingName
                  << std::endl;
        return 0;
    }


    if (shuffleType == ShuffleType::games) {
        _shuffleGame(matchRecordList);

        /// Re-index for having good order
    } else if (shuffleType == ShuffleType::carousel) {
        auto list = matchRecordList;
        matchRecordList.clear();

        if (type == TourType::gauntlet) {
            /// Maybe it can be further improved by making the gauntlet engine play the first round with white, the second with black, etc., repeating.
            assert(!gauntletNameSet.empty());
            for (auto sd = 1; sd >= 0; --sd) {
                for (auto c = 0; matchRecordList.size() < list.size() && c < 1024 * 1024 * 16; c++) {
                    for (auto&& r : list) {
                        if (r->pairOrder == c
                            && gauntletNameSet.find(r->playernames[sd]) != gauntletNameSet.end()) {
                            matchRecordList.push_back(r);
                        }
                    }
                }
            }
        } else {
            for (auto c = 0; matchRecordList.size() < list.size() && c < 1024 * 1024 * 16; c++) {
                for (auto&& r : list) {
                    if (r->pairOrder == c) {
                        matchRecordList.push_back(r);
                    }
                }
            }
            /// a round robin played as cycles: the second cycle's rounds follow the first's
            /// (round = cycle * rounds + Berger round), so the PGN's Round tags go up
            if (type == TourType::roundrobin) {
                const int n = static_cast<int>(pList.size());
                const int rounds = n + (n & 1) - 1;
                for (auto&& r : matchRecordList) {
                    r->round += std::max(0, r->pairOrder) * rounds;
                }
            }
        }
        /// the list order is the playing order: gameIdx follows it
        for (size_t i = 0; i < matchRecordList.size(); ++i) {
            matchRecordList[i]->gameIdx = static_cast<int>(i);
        }
    }

    return matchCount;
}


int TourMngData::addMatchListForNewEngine(std::vector<MatchRecord*>& matchRecordList,
                                          const std::string& engineName)
{
    if (!verifyName(engineName) || (type != TourType::roundrobin && type != TourType::gauntlet)) {
        return 0;
    }

    std::vector<std::string> pList;
    for (auto&& name : participantList) {
        if (verifyName(name)) {
            pList.push_back(name);
        }
    }

    auto cnt = 0;

    switch (type) {
        case TourType::roundrobin: {
            auto timerId0 = 0;
            if (tourTimeControllerRecord.tcType != TcType::normal) {
                if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                    timerId0 = 0;
                    auto it = tourOddTimerPlayerMap.find(engineName);
                    if (it != tourOddTimerPlayerMap.end()) {
                        timerId0 = it->second;
                    }
                } else {
                    timerId0 = 0;
                }
            }

            for (auto&& name1 : pList) {
                if (name1 == engineName) {
                    continue;
                }

                auto timerId1 = -1;
                if (tourTimeControllerRecord.tcType != TcType::normal) {
                    if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                        timerId1 = 0;
                        auto it = tourOddTimerPlayerMap.find(name1);
                        if (it != tourOddTimerPlayerMap.end()) {
                            timerId1 = it->second;
                        }
                    } else {
                        timerId1 = 1; // WARNING, check this
                    }
                }

                /// random swap to avoid name0 player plays all white side
                auto swap = shouldSwapSides(matchRecordList, engineName, name1);
                MatchRecord record(engineName, name1, swap, timerId0,
                                   timerId1);
                record.round = 1;
                addMatchRecord(matchRecordList, record);
                cnt++;
            }
            break;
        }

        case TourType::gauntlet: {
            assert(!gauntletNameSet.empty());

            std::map<int, std::string> idxMap;
            for (auto i = 0; i < static_cast<int>(pList.size()); i++) {
                auto name = pList.at(i);
                if (name != engineName && gauntletNameSet.find(name) != gauntletNameSet.end()
                    && verifyName(name)) {
                    idxMap[i] = name;
                }
            }

            if (idxMap.empty()) {
                break;
            }

            for (auto&& it : idxMap) {
                auto name0 = it.second;

                auto timerId0 = -1;
                if (tourTimeControllerRecord.tcType != TcType::normal) {
                    timerId0 = 0;
                    if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                        auto it = tourOddTimerPlayerMap.find(name0);
                        if (it != tourOddTimerPlayerMap.end()) {
                            timerId0 = it->second;
                        }
                    }
                }


                auto timerId1 = -1;
                if (tourTimeControllerRecord.tcType != TcType::normal) {
                    if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                        timerId1 = 0;
                        auto it = tourOddTimerPlayerMap.find(engineName);
                        if (it != tourOddTimerPlayerMap.end()) {
                            timerId1 = it->second;
                        }
                    } else {
                        timerId1 = 1;
                    }
                }

                /// random swap to avoid name0 player plays all white side
                MatchRecord record(name0, engineName, rand() & 1, timerId0,
                                   timerId1);
                auto round = pList.size();
                record.round = round;
                addMatchRecord(matchRecordList, record);
            }
            break;
        }

        default:
            break;
    }


    return cnt;
}


void TourMngData::_shuffleGame(std::vector<MatchRecord*>& matchRecordList)
{
    rngShuffle(std::begin(matchRecordList), std::end(matchRecordList));

    /// Re-index for having good order
    for (size_t i = 0; i < matchRecordList.size(); ++i) {
        matchRecordList[i]->gameIdx = i;
    }
}

bool TourMngData::shouldSwapSides(const std::vector<MatchRecord*>& matchRecordList, const std::string& nameB,
                                  const std::string& nameW)
{
    /// The caller makes MatchRecord(nameB, nameW, swap): true gives the first
    /// name (here 'nameB') Black, false White. An earlier version looked only at the two players'
    /// own games -- in a Swiss almost always none -- and otherwise tossed a coin,
    /// so a 5-round Swiss gave a player 4 more Whites than Blacks; and its
    /// head-to-head test read index 0 as White (it is Black), so a pairing that
    /// met again kept its colours. Now, in order:
    ///   1. their games together: whoever had White more often takes Black;
    ///   2. each one's colours over the tournament (Whites - Blacks): the one
    ///      with more Whites takes Black;
    ///   3. whoever had White in his last game takes Black;
    ///   4. a coin.
    const auto& first = nameB;
    const auto& second = nameW;
    int headToHeadWhite[2] = { 0, 0 }; /// games with White in their meetings: first, second
    int balance[2] = { 0, 0 }; /// Whites - Blacks over every game
    int lastWhite[2] = { -1, -1 }; /// in the last game: 1 White, 0 Black, -1 none
    for (auto&& m : matchRecordList) {
        if (!m->isValid()) {
            continue; /// a bye has no colour
        }
        const auto& w = m->playernames[W];
        const auto& b = m->playernames[B];
        if (w == first && b == second) {
            headToHeadWhite[0]++;
        } else if (w == second && b == first) {
            headToHeadWhite[1]++;
        }
        for (auto k = 0; k < 2; k++) {
            const auto& name = k == 0 ? first : second;
            if (w == name) {
                balance[k]++;
                lastWhite[k] = 1;
            } else if (b == name) {
                balance[k]--;
                lastWhite[k] = 0;
            }
        }
    }

    if (headToHeadWhite[0] != headToHeadWhite[1]) {
        return headToHeadWhite[0] > headToHeadWhite[1];
    }
    if (balance[0] != balance[1]) {
        return balance[0] > balance[1];
    }
    if (lastWhite[0] != lastWhite[1] && (lastWhite[0] == 1 || lastWhite[1] == 1)) {
        return lastWhite[0] == 1;
    }
    return rand() & 1;
}


/// For Swiss & knockout only
int TourMngData::pairingMatchList(std::vector<MatchRecord*>& matchRecordList,
                                  const std::vector<std::string>& pList, bool createMatches,
                                  SeedingMode seedingMode, bool seeding1stRound)
{
    std::vector<TourPlayer> vec;
    for (auto&& name : pList) {
        vec.push_back(TourPlayer(name));
    }

    if (!createMatches) {
        auto matchCount = 0;
        int n = vec.size();
        if (n & 1) { /// odd, bye player
            matchCount++;
        }

        matchCount += (n / 2) * gameperpair;
        return matchCount;
    }

    return pairingMatchList(matchRecordList, vec, 0, createMatches, seedingMode, seeding1stRound);
}


bool TourMngData::pairingMatchListRecusive(std::vector<uint64_t>& matchVec,
                                           std::vector<uint64_t>& workingMatchVec, std::set<int>& usedSet,
                                           int& tryCnt, const std::vector<TourPlayer>& playerVec,
                                           const std::set<uint64_t>& gamePairedSet, SeedingMode seedingMode)
{
    tryCnt++;

    auto n = static_cast<int>(playerVec.size());
    assert((n & 1) == 0); /// must be even

    for (auto i = 0; i < n; ++i) {
        auto& player0 = playerVec.at(i);
        auto idx0 = player0.idx;
        if (usedSet.find(idx0) != usedSet.end()) {
            continue;
        }
        usedSet.insert(idx0);

        int j, d;
        if (seedingMode == SeedingMode::strong_weak) {
            j = n - 1;
            d = -1;
        } else {
            j = i + 1;
            d = 1;
        }

        /// `j != i` alone only terminates the descending (strong_weak) walk,
        /// which starts at n-1 and stops when it reaches i. Ascending starts at
        /// i+1 and never comes back round to i, so it needs the end of the list
        /// as a bound too: an exhausted search (the late-round Swiss case where
        /// everyone has already met) reaches it.
        for (; j >= 0 && j < n && j != i; j += d) {
            auto& player1 = playerVec.at(j);
            auto idx1 = player1.idx;
            if (usedSet.find(idx1) != usedSet.end()) {
                continue;
            }
            usedSet.insert(idx1);

            uint64_t k = static_cast<uint64_t>(idx0) | static_cast<uint64_t>(idx1) << 32ULL;
            if (gamePairedSet.find(k) == gamePairedSet.end()) {
                workingMatchVec.push_back(k);

                if (matchVec.size() < workingMatchVec.size()) {
                    matchVec = workingMatchVec;
                    if (usedSet.size() == static_cast<size_t>(n)) {
                        return true;
                    }
                }
                if (pairingMatchListRecusive(matchVec, workingMatchVec, usedSet, tryCnt, playerVec,
                                             gamePairedSet, seedingMode)) {
                    return true;
                }
                workingMatchVec.pop_back();
            }
            usedSet.erase(idx1);
        }
        usedSet.erase(idx0);
    }

    return false;
}

int TourMngData::pairingMatchList(std::vector<MatchRecord*>& matchRecordList,
                                  std::vector<TourPlayer> playerVec, int round, bool createMatches,
                                  SeedingMode seedingMode, bool seeding1stRound)
{
    if (playerVec.size() < 2) {
        return 0;
    }

    auto matchCnt = 0;

    /// odd/bye players, one won't have opponent and he is lucky to set win
    if (playerVec.size() & 1) {
        auto luckyIdx = -1;

        if (createMatches) {
            for (auto i = 0; i < 10; i++) {
                auto k = rngIndex(playerVec.size());
                auto plr = playerVec.at(k);
                auto it = byePlayerMap.find(plr.name);
                if (it == byePlayerMap.end()) {
                    luckyIdx = int(k);
                    byePlayerMap[plr.name] = 1;
                    break;
                }
            }

            auto smallestIdx = -1;
            if (luckyIdx < 0) {
                for (size_t i = 0, smallest = 0xfffff; i < playerVec.size(); i++) {
                    auto plr = playerVec.at(i);
                    auto it = byePlayerMap.find(plr.name);
                    if (it == byePlayerMap.end()) {
                        luckyIdx = i;
                        byePlayerMap[plr.name] = 1;
                        break;
                    } else if (static_cast<size_t>(it->second) < smallest) {
                        smallest = it->second;
                        smallestIdx = i;
                    }
                }
            }

            if (luckyIdx < 0) {
                if (smallestIdx >= 0) {
                    luckyIdx = smallestIdx;
                } else {
                    luckyIdx = static_cast<int>(rngIndex(playerVec.size()));
                }
                auto plr = playerVec.at(luckyIdx);
                byePlayerMap[plr.name]++;

                std::cerr << "Warning: all players have been bye (odd players who got free wins)."
                          << std::endl;
            }

        } else {
            luckyIdx = 0;
        }

        auto luckPlayer = playerVec.at(luckyIdx);

        {
            auto it = playerVec.begin();
            std::advance(it, luckyIdx);
            playerVec.erase(it);
        }

        matchCnt++;
        if (createMatches) {
            /// the odd player wins all games in the round
            MatchRecord record(luckPlayer.name, "", false, -1, -1);
            record.round = round;
            record.result.result = ResultType::win; // win
            /// Decided when it is made, so completed at once. It was left 'none':
            /// the scheduler then tried to play it, found no opponent, printed
            /// "match record invalid or missing players" and marked it 'error',
            /// and getKnockoutWinnerList() -- which reads completed records only
            /// -- never saw the bye: every knockout bye player was knocked out
            /// without playing, and a 5- or 6-player knockout ended a round early
            /// with two players left and no final.
            record.state = MatchState::completed;
            record.pairId = nextUniqueId();
            addMatchRecord_simple(matchRecordList, record);
        }
    }


    if (createMatches) {
        if (seedingMode == SeedingMode::none || (seeding1stRound && round > 0)) {
            rngShuffle(std::begin(playerVec), std::end(playerVec));

            seedingMode = SeedingMode::none;
        } else {
            std::sort(playerVec.begin(), playerVec.end(),
                      [](const TourPlayer& lhs, const TourPlayer& rhs) { return lhs.elo > rhs.elo; });
        }
    }

    std::map<std::string, int> idxMap;
    auto idx = 0;
    for (auto&& plr : playerVec) {
        /// Duplicated names (possible from an edited file) must not abort;
        /// keep the first index
        if (idxMap.find(plr.name) != idxMap.end()) {
            plr.idx = idxMap[plr.name];
            continue;
        }
        plr.idx = idx++;
        idxMap[plr.name] = plr.idx;
    }

    std::set<uint64_t> gamePairedSet;

    /// Other types are allowed to have same pairs of players
    if (round > 0 && type == TourType::swiss) {
        for (auto&& m : matchRecordList) {
            if (m->playernames[0].empty() || m->playernames[1].empty()) continue;
            /// find, not operator[]: names from earlier rounds may not be in
            /// this round's list; [] would silently insert index 0 and corrupt
            /// the pairing history
            auto it0 = idxMap.find(m->playernames[0]);
            auto it1 = idxMap.find(m->playernames[1]);
            if (it0 == idxMap.end() || it1 == idxMap.end()) {
                continue;
            }
            uint64_t idx0 = it0->second, idx1 = it1->second;
            gamePairedSet.insert(idx0 | idx1 << 32);
            gamePairedSet.insert(idx1 | idx0 << 32);
        }
    }

    std::vector<uint64_t> matchVec, workingMatchVec;
    std::set<int> usedSet;
    int tryCnt = 0;

    /// The recursion returns true when it managed to pair everybody, so this
    /// test was inverted: a Swiss round that paired perfectly well announced
    /// "cannot arrange for some games", and the round that genuinely could not
    /// pair said nothing. A four-player Swiss printed it once per successful
    /// round. Running out of pairings is also normal once a small field has
    /// played every combination, so it is a note rather than an error.
    if (!pairingMatchListRecusive(matchVec, workingMatchVec, usedSet, tryCnt, playerVec, gamePairedSet,
                                  seedingMode)
        && matchVec.size() * 2 < playerVec.size()) {
        printText("Note: could not pair every player this round; "
                  + std::to_string(matchVec.size()) + " of " + std::to_string(playerVec.size() / 2)
                  + " matches arranged.");
    }

    matchCnt += matchVec.size();

    if (createMatches) {
        for (auto&& k : matchVec) {
            uint64_t idx0 = k & 0xffffffffULL, idx1 = k >> 32;
            assert(idx0 >= 0 && idx0 < playerVec.size() && idx1 >= 0 && idx1 < playerVec.size());
            auto name0 = playerVec.at(idx0).name, name1 = playerVec.at(idx1).name;

            auto swap = shouldSwapSides(matchRecordList, name0, name1);

            auto timerId0 = -1, timerId1 = -1;
            if (tourTimeControllerRecord.tcType != TcType::normal) {
                timerId0 = timerId1 = 0;
                if (tourTimeControllerRecord.tcType == TcType::multitimers) {
                    auto it = tourOddTimerPlayerMap.find(name0);
                    if (it != tourOddTimerPlayerMap.end()) {
                        timerId0 = it->second;
                    }

                    it = tourOddTimerPlayerMap.find(name1);
                    if (it != tourOddTimerPlayerMap.end()) {
                        timerId1 = it->second;
                    }
                }
            }

            MatchRecord record(name0, name1, swap, timerId0, timerId1); // swapPairSides && swap);
            record.round = round;
            addMatchRecord(matchRecordList, record);
        }
    }

    return matchCnt;
}

int TourMngData::getLastRound(std::vector<MatchRecord*>& matchRecordList) const
{
    int lastRound = 0;
    for (auto&& r : matchRecordList) {
        lastRound = std::max(lastRound, r->round);
    }
    return lastRound;
}

std::vector<TourPlayer> TourMngData::getKnockoutWinnerList(std::vector<MatchRecord*>& matchRecordList)
{
    std::vector<TourPlayer> winList;
    auto lastRound = getLastRound(matchRecordList);

    std::set<std::string> lostSet;
    std::vector<std::string> nameList;
    std::map<int, TourPlayerPair> pairMap;

    {
        for (auto&& r : matchRecordList) {
            if (r->round != lastRound) {
                continue;
            }

            /// Records loaded from a file may not all be completed — skip
            /// them instead of asserting
            if (r->state != MatchState::completed) {
                continue;
            }
            TourPlayerPair thePair;
            auto it = pairMap.find(r->pairId);
            if (it != pairMap.end())
                thePair = it->second;
            else {
                thePair.pair[0].name = r->playernames[0];
                thePair.pair[1].name = r->playernames[1];
            }

            if (r->result.result == ResultType::win || r->result.result == ResultType::loss) {
                auto idxW = thePair.pair[W].name == r->playernames[W] ? W : B;
                auto winIdx = r->result.result == ResultType::win ? idxW : (1 - idxW);
                thePair.pair[winIdx].winCnt++;
            }
            auto whiteSd = thePair.pair[W].name == r->playernames[W] ? W : B;
            thePair.pair[whiteSd].whiteCnt++;
            thePair.pair[1 - whiteSd].blackCnt++;
            pairMap[r->pairId] = thePair;
        }
    }

    /// The White player of each pairing's first game (lowest gameIdx)
    std::map<int, std::pair<int, std::string>> firstWhite;
    for (auto&& r : matchRecordList) {
        if (r->round != lastRound || !r->isValid()) {
            continue;
        }
        auto it = firstWhite.find(r->pairId);
        if (it == firstWhite.end() || r->gameIdx < it->second.first) {
            firstWhite[r->pairId] = { r->gameIdx, r->playernames[W].str() };
        }
    }

    for (auto&& p : pairMap) {
        auto thePair = p.second;
        auto winIdx = W;
        if (thePair.pair[B].winCnt != thePair.pair[W].winCnt) {
            winIdx = thePair.pair[B].winCnt > thePair.pair[W].winCnt ? B : W;
        } else {
            /// Level after the tie-breaks: the White player of the pairing's
            /// first game goes through, as the console says and the docs promise.
            /// It used to be whoever had fewer Whites, which differs whenever the
            /// pairing played an odd number of games (1 game + 10 tie-breaks):
            /// "K4 goes through" was printed and K2 played the next round.
            auto it = firstWhite.find(p.first);
            if (it != firstWhite.end() && thePair.pair[B].name == it->second.second) {
                winIdx = B;
            }
        }
        winList.push_back(thePair.pair[winIdx]);
    }

    return winList;
}

bool TourMngData::createNextKnockoutMatchList(std::vector<MatchRecord*>& matchRecordList)
{
    auto list = getKnockoutWinnerList(matchRecordList);
    return pairingMatchList(matchRecordList, list, getLastRound(matchRecordList) + 1, true, seedingMode,
                            seeding1stRoundOnly);
}

bool TourMngData::createNextSwisstMatchList(std::vector<MatchRecord*>& matchRecordList,
                                            std::vector<TourPlayer>& playerVec)
{
    auto round = getLastRound(matchRecordList) + 1;
    if (round >= swissRounds) {
        return false;
    }

    return pairingMatchList(matchRecordList, playerVec, round, true, seedingMode, seeding1stRoundOnly);
}


bool TourMngData::createNextRoundMatches(std::vector<MatchRecord*>& matchRecordList,
                                         std::vector<TourPlayer> playerVec)
{
    switch (type) {
        case TourType::knockout:
            return createNextKnockoutMatchList(matchRecordList);
        case TourType::swiss:
            return createNextSwisstMatchList(matchRecordList, playerVec);
        default:
            break;
    }
    return false;
}

/// Break the tie between a pair of players in knockout.
/// It is not a tie if one has more win or more white games
void TourMngData::checkToExtendMatches(std::vector<MatchRecord*>& matchRecordList, int gIdx)
{
    if (type != TourType::knockout || gIdx < 0) {
        return;
    }


    for (auto&& r : matchRecordList) {
        if (r->gameIdx == gIdx) {
            TourPlayerPair playerPair;
            playerPair.pair[0].name = r->playernames[0];
            playerPair.pair[1].name = r->playernames[1];
            auto pairId = r->pairId;

            for (auto&& rcd : matchRecordList) {
                if (rcd->pairId != pairId) {
                    continue;
                }

                /// some matches are not completed -> no extend
                if (rcd->state != MatchState::completed) {
                    return;
                }
                if (rcd->result.result != ResultType::win && rcd->result.result != ResultType::loss) {
                    continue;
                }
                auto winnerName = rcd->playernames[(rcd->result.result == ResultType::win ? W : B)];
                playerPair.pair[playerPair.pair[W].name == winnerName ? W : B].winCnt++;

                auto wSd = playerPair.pair[W].name == rcd->playernames[W] ? W : B;
                playerPair.pair[wSd].whiteCnt++;
                playerPair.pair[1 - wSd].blackCnt++;
            }

            /// It is a tie if two players have same wins and same times to play white
            if (playerPair.pair[0].winCnt == playerPair.pair[1].winCnt
                && playerPair.pair[0].whiteCnt == playerPair.pair[1].whiteCnt) {
                auto played = 0;
                const MatchRecord* first = nullptr;
                for (auto&& rcd : matchRecordList) {
                    if (rcd->pairId == pairId) {
                        played++;
                        if (!first || rcd->gameIdx < first->gameIdx) {
                            first = rcd;
                        }
                    }
                }

                if (played >= gameperpair + knockoutTiebreakGames) {
                    /// Settled without more games. getKnockoutWinnerList() breaks
                    /// a level pairing in favour of the White player of its first
                    /// game; name that player so the result is not a mystery.
                    std::cout << "Knockout: " << playerPair.pair[0].name << " and " << playerPair.pair[1].name
                              << " are still level after " << (played - gameperpair) << " tie-break game"
                              << (played - gameperpair == 1 ? "" : "s") << "; "
                              << (first ? first->playernames[W].str() : playerPair.pair[W].name)
                              << " goes through (White in their first game). Set \"knockout tiebreak games\""
                              << " to allow more." << std::endl;
                    break;
                }

                MatchRecord record = *r;

                /// shouldSwapSides(first, second) is true when 'first' should take
                /// Black: ask for the copy's White player (this asked for
                /// its Black player, which worked only while shouldSwapSides read
                /// the colours the wrong way round too)
                if (shouldSwapSides(matchRecordList, record.playernames[W], record.playernames[B])) {
                    record.swapPlayers();
                }
                record.result.result = ResultType::noresult;
                record.state = MatchState::none;

                /// A new opening: with the tied game's opening, engines at a fixed
                /// depth would replay that game move for move.
                record.clearOpening();

                addMatchRecord_simple(matchRecordList, record);
            }
            break;
        }
    }
}
