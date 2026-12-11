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
#include <iomanip> // for setprecision
#include <sstream>

#include "tourstats.h"

#include "elo/elo.h"
#include "mng/configmng.h"

using namespace banksia;


bool TourPlayer::isValid() const
{
    return !name.empty() && gameCnt >= 0 && winCnt >= 0 && drawCnt >= 0 && lossCnt >= 0
           && gameCnt == winCnt + drawCnt + lossCnt;
}

std::string TourPlayer::toString() const
{
    std::ostringstream stringStream;
    stringStream << name << "#games: " << gameCnt << ", wdl: " << winCnt << ", " << drawCnt << ", "
                 << lossCnt;
    return stringStream.str();
}

bool TourPlayer::smaller(const TourPlayer& other) const
{
    if (eloRec.elo != other.eloRec.elo) {
        return eloRec.elo < other.eloRec.elo;
    }

    auto score = winCnt * 2 + drawCnt;
    auto oScore = other.winCnt * 2 + other.drawCnt;

    return score != oScore ? score < oScore : lossCnt > other.lossCnt;
}


int TourPlayer::getCompareScore() const
{
    return winCnt * 2 + drawCnt;
}

std::string TourPlayer::getScoreString() const
{
    return scoreString;
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

void TourStats::resetAllStats()
{
    engineStatsMap.clear();
    tourPlayerMap.clear();
    playerNameSet.clear();
    eloMap.clear();
    crossScoreMap.clear();
    crossDetailMap.clear();
#ifdef _XIANGQI_
    {
        std::lock_guard<std::mutex> lock(violationMapMutex);
        violationMap.clear();
    }
#endif
}

void TourStats::updateTourStats(const Game* game, const TimeControllerRecord& tourTimeControllerRecord)
{
    updateTourStats(game->getPlayer(Side::white)->getName(), game->getPlayer(Side::black)->getName(),
                    game->board->result, tourTimeControllerRecord, tourPlayerMap, playerNameSet);
}

#ifdef _XIANGQI_
std::string TourStats::ruleViolationReason(const Result& result)
{
    /// Only a decisive game can be charged to one player. The drawn verdicts --
    /// "one check one idle", both sides checking, both sides chasing -- are
    /// rules working as intended, not a violation by either engine.
    if (result.result != ResultType::win && result.result != ResultType::loss) {
        return "";
    }

    switch (result.reason) {
        case ReasonType::perpetualchase:
            return "perpetual chase";

        case ReasonType::illegalmove:
            /// Not a repetition rule, but a rule all the same, and the loser
            /// broke it. Worth the same column.
            return "illegal move";

        case ReasonType::extracomment:
            /// XqChaseJudge reports its verdicts as free text; "perpetual
            /// check" is the decisive one.
            return result.comment.find("perpetual check") != std::string::npos ? result.comment : "";

        default:
            return "";
    }
}
#endif

void TourStats::updateTourStats(const std::string& nameW, const std::string& nameB, const Result& result,
                                const TimeControllerRecord& tourTimeControllerRecord,
                                std::unordered_map<std::string, TourPlayer>& tpMap,
                                std::set<std::string>& tpPlayerNameSet)
{
    std::string playernames[2] = { nameB, nameW };

#ifdef _XIANGQI_
    {
        /// Charge a rule loss to whoever lost. `result` is from White's side,
        /// so a win means Black broke it. Read from playernames, which by here
        /// has had any remote-name prefix stripped, so the name matches the
        /// one the other tables use.
        const auto why = ruleViolationReason(result);
        const auto& loser = playernames[result.result == ResultType::win ? B : W];
        if (!why.empty() && !loser.empty()) {
            std::lock_guard<std::mutex> lock(violationMapMutex);
            violationMap[loser][why]++;
        }
    }
#endif

    if (result.result == ResultType::noresult) { // hm ?
        for (auto sd = 0; sd < 2; sd++) {
            auto name = playernames[sd];
            if (name.empty()) { /// bye players (in knockout) won without opponents
                continue;
            }
            tpPlayerNameSet.insert(name);
        }
    } else {
        for (auto sd = 0; sd < 2; sd++) {
            auto name = playernames[sd];
            if (name.empty()) { /// bye players (in knockout) won without opponents
                continue;
            }
            tpPlayerNameSet.insert(name);

            auto it = tpMap.find(name);
            if (it == tpMap.end()) {
                tpMap[name] = TourPlayer(name);
                it = tpMap.find(name);
                assert(it != tpMap.end());
            }
            assert(it->second.name == name);

            if (sd == W)
                it->second.whiteCnt++;
            else
                it->second.blackCnt++;

            if (playernames[1 - sd].empty()) { // bye player
                it->second.byeCnt++;
            }

            auto lossCnt = it->second.lossCnt;
            it->second.gameCnt++;
            switch (result.result) {
                case ResultType::win:
                    if (sd == W)
                        it->second.winCnt++;
                    else
                        it->second.lossCnt++;
                    break;
                case ResultType::draw:
                    if (tourTimeControllerRecord.tcType == TcType::armageddon
                        && tourTimeControllerRecord.armageddonResultType != ArmageddonResultType::off) {
                        if (tourTimeControllerRecord.armageddonResultType
                            != ArmageddonResultType::white_must_win) {
                            if (sd == B)
                                it->second.winCnt++;
                            else
                                it->second.lossCnt++;
                        } else {
                            if (sd == W)
                                it->second.winCnt++;
                            else
                                it->second.lossCnt++;
                        }
                    } else {
                        it->second.drawCnt++;
                    }
                    break;
                case ResultType::loss:
                    if (sd == B)
                        it->second.winCnt++;
                    else
                        it->second.lossCnt++;
                    break;
                default:
                    assert(false);
                    break;
            }


            if (lossCnt < it->second.lossCnt) {
                if (result.reason == ReasonType::illegalmove || result.reason == ReasonType::crash
                    || result.reason == ReasonType::timeout) {
                    it->second.abnormalCnt++;
                }
            }
        }
    }
}

int TourStats::getElo(const std::string& name) const
{
    auto it = eloMap.find(name);
    if (it != eloMap.end()) {
        return it->second;
    }

    return configMng.getElo(name);
}

void TourStats::setupAllElos()
{
    for (auto& it : tourPlayerMap) {
        it.second.elo = getElo(it.first);
    }
}

std::vector<TourPlayer> TourStats::getTourPlayerList()
{
    std::vector<TourPlayer> list;
    for (auto&& s : tourPlayerMap) {
        list.push_back(s.second);
    }
    return list;
}

void TourStats::addCrossScoreTable(const Game* game)
{
    addCrossScoreTable(game->getPlayer(Side::white)->getName(), game->getPlayer(Side::black)->getName(),
                       game->board->result.result, crossScoreMap, crossDetailMap);
}

void TourStats::addCrossScoreTable(const std::string& nameW, const std::string& nameB, ResultType resultType,
                                   std::unordered_map<std::string, ScoreDetail>& crossScoreMap,
                                   std::unordered_map<std::string, MatchDetail>& crossDetailMap)
{
    auto s0 = crossKey(nameW, nameB);
    auto s1 = crossKey(nameB, nameW);

    // Mutate the stored entries in place: ScoreDetail holds two std::strings that grow
    // by one character per game, and copying them out and back after every game would
    // make the cross-table build O(games^2).
    ScoreDetail& p0 = crossScoreMap[s0];
    ScoreDetail& p1 = crossScoreMap[s1];
    MatchDetail& md0 = crossDetailMap[s0];
    MatchDetail& md1 = crossDetailMap[s1];

    switch (resultType) {
        case ResultType::draw:
            p0.draw++;
            p0.s[0] += "=";
            p0.s[1] += "=";
            p1.draw++;
            p1.s[0] += "=";
            p1.s[1] += "=";
            md0.d_ij++;
            md1.d_ji++;
            break;

        case ResultType::win:
            p0.win++;
            p0.s[0] += "1";
            p0.s[1] += "1";
            p1.loss++;
            p1.s[0] += "0";
            p1.s[1] += "0";
            md0.w_ij++;
            md1.w_ji++;
            break;

        case ResultType::loss:
            p1.win++;
            p1.s[0] += "1";
            p1.s[1] += "1";
            p0.loss++;
            p0.s[0] += "0";
            p0.s[1] += "0";
            md0.l_ij++;
            md1.l_ji++;
            break;

        case ResultType::noresult:
            p1.s[0] += "-";
            p0.s[0] += "-";
            break;

        default:
            break;
    }

    /// p0/p1/md0/md1 are references into the maps; nothing to write back.
    if (resultType != ResultType::noresult) {
        md0.trueGames++;
        md1.trueGames++;
    }
}

#ifdef _XIANGQI_
std::string TourStats::createViolationTable(const std::vector<TourPlayer>& resultList, size_t maxNameLen)
{
    std::unordered_map<std::string, std::map<std::string, int>> snapshot;
    {
        std::lock_guard<std::mutex> lock(violationMapMutex);
        snapshot = violationMap;
    }
    if (snapshot.empty()) {
        return "";
    }

    /// Columns are the reasons this tournament actually produced, so the table
    /// stays narrow and says exactly what went wrong rather than listing every
    /// rule that exists.
    std::vector<std::string> reasons;
    for (auto&& p : snapshot) {
        for (auto&& r : p.second) {
            if (std::find(reasons.begin(), reasons.end(), r.first) == reasons.end()) {
                reasons.push_back(r.first);
            }
        }
    }
    std::sort(reasons.begin(), reasons.end());

    std::vector<size_t> widths;
    for (auto&& r : reasons) {
        widths.push_back(std::max<size_t>(r.size(), 5) + 2);
    }

    std::ostringstream ss;
    ss << "\nRule violations (games lost by breaking a rule; drawn verdicts such as\n"
          "\"one check one idle\" belong to neither side and are not counted):\n";

    ss << std::right << "  #  " << std::left << std::setw(static_cast<int>(maxNameLen) + 2) << "name"
       << std::right << std::setw(8) << "lost";
    for (size_t i = 0; i < reasons.size(); i++) {
        ss << std::right << std::setw(static_cast<int>(widths.at(i))) << reasons.at(i);
    }
    ss << std::endl;

    /// Same order as the standings, so the two tables read together.
    int rank = 0, grandTotal = 0;
    std::vector<int> columnTotals(reasons.size(), 0);
    for (auto&& player : resultList) {
        auto it = snapshot.find(player.name);
        if (it == snapshot.end()) {
            continue;
        }
        int total = 0;
        for (auto&& r : it->second) {
            total += r.second;
        }
        grandTotal += total;

        ss << std::right << std::setw(3) << ++rank << ". " << std::left
           << std::setw(static_cast<int>(maxNameLen) + 2) << player.name << std::right << std::setw(8)
           << total;
        for (size_t i = 0; i < reasons.size(); i++) {
            auto rit = it->second.find(reasons.at(i));
            const int n = rit == it->second.end() ? 0 : rit->second;
            columnTotals[i] += n;
            ss << std::right << std::setw(static_cast<int>(widths.at(i))) << n;
        }
        ss << std::endl;
    }

    ss << std::right << std::setw(3) << " " << "  " << std::left
       << std::setw(static_cast<int>(maxNameLen) + 2) << "all ---" << std::right << std::setw(8)
       << grandTotal;
    for (size_t i = 0; i < reasons.size(); i++) {
        ss << std::right << std::setw(static_cast<int>(widths.at(i))) << columnTotals.at(i);
    }
    ss << std::endl;
    return ss.str();
}
#endif

std::string TourStats::createTournamentStats(const TourBriefRecord& gc,
                                             std::function<void(i64, const std::string&)> progressFunc,
                                             const bool* calculating)
{
    assert(calculating);
    i64 cnt = 0;

    /// The crosstable and the tech table are N-by-N; past this many players
    /// they are not worth building for anyone to read. The rating fit below
    /// has no such limit -- it is cheap and it is what people actually want.
    const auto smallEnoughForCrosstable
            = tourPlayerMap.size() < static_cast<std::size_t>(LimitPlayerForCrosstable);

    /// No player-count gate. The solver converges in about 25 iterations on a
    /// dense field of any size (a 1000-player round robin fits in ~2.3 s) and
    /// runs once, when the tournament ends. `calculating` cancels it.
    if (calElo) {
        if (progressFunc) {
            progressFunc(cnt++, "Calculating Elo for players (take time if the list is large)...");
        }
        Elo(this, calculating);
        if (!*calculating) {
            return "";
        }
    }

    if (progressFunc) {
        progressFunc(cnt++, "Calculating results...");
    }
    auto hasOddDrawNum = false;
    for (auto&& s : tourPlayerMap) {
        if (s.second.drawCnt & 1) {
            hasOddDrawNum = true;
            break;
        }
    }

    for (auto&& s : tourPlayerMap) {
        auto t = s.second.winCnt * 2 + s.second.drawCnt;
        if (!t) continue;
        auto str = std::to_string(t >> 1);
        if (hasOddDrawNum) {
            str += (s.second.drawCnt & 1) ? ".5" : ".0";
        }
        s.second.scoreString = str;

        if (!*calculating) {
            return "";
        }
    }


    // Elo offset
    if (calElo) {
        auto addelo = eloOffset;
        for (auto&& s : tourPlayerMap) {
            if (s.second.name == eloOffsetToPlayerName) {
                addelo -= s.second.eloRec.elo;
                break;
            }
            if (!*calculating) {
                return "";
            }
        }

        for (auto&& s : tourPlayerMap) {
            s.second.eloRec.addelo = addelo;
        }
    }

    std::vector<TourPlayer> resultList;
    for (auto&& s : tourPlayerMap) {
        resultList.push_back(s.second);
    }

    auto maxNameLen = 0, abnormalCnt = 0;
    for (auto&& r : resultList) {
        maxNameLen = std::max(maxNameLen, int(r.name.length()));
        abnormalCnt += r.abnormalCnt;

        if (!*calculating) {
            return "";
        }
    }
    /// The name column is padded to the longest name. With names shorter than
    /// "name" itself the header ran into the next column ("namegames"), and the
    /// Tech table's "all ---" row pushed its numbers out of line.
    maxNameLen = std::max(maxNameLen, 7);


    if (progressFunc) {
        progressFunc(cnt++, "Sorting...");
    }

    /// Sort by scores
    std::sort(resultList.begin(), resultList.end(), [](const TourPlayer& lhs, const TourPlayer& rhs) {
        return rhs.smaller(lhs);
    });

    if (progressFunc) {
        progressFunc(cnt++, "Sorted");
    }

    std::stringstream stringStream;

    stringStream.precision(1);
    stringStream << std::fixed;

    /// Brief
    if (gc.gameCnt) {
        auto playedCnt = gc.winCnt + gc.drawCnt + gc.lossCnt;
        auto d = std::max(1, playedCnt);
        char buf[128];
        double percent = double(gc.winCnt * 100) / d;
        std::snprintf(buf, sizeof(buf), "%.1f", percent);
        auto winPercent = std::string(buf);

        percent = double(gc.drawCnt * 100) / d;
        std::snprintf(buf, sizeof(buf), "%.1f", percent);
        auto drawPercent = std::string(buf);

        percent = double(gc.lossCnt * 100) / d;
        std::snprintf(buf, sizeof(buf), "%.1f", percent);
        auto lossPercent = std::string(buf);

        stringStream << "Brief:\n"
                     << "   Total games  : " << gc.gameCnt << "\n"
                     << "   Played games : " << playedCnt << (playedCnt == gc.gameCnt ? " (completed)" : "")
                     << "\n"
                     << "   Win/Draw/Loss: " << gc.winCnt << " (" << winPercent << "%) / " << gc.drawCnt
                     << " (" << drawPercent << "%) / " << gc.lossCnt << " (" << lossPercent << "%)\n"
                     << "   Total timeout: " << gc.timeoutCnt << "\n"
                     << "   Total crashes: " << gc.crashCnt << "\n";

        if (!gc.created.empty()) {
            stringStream << "   Created      : " << gc.created << "\n";
        }

        if (!gc.timer.empty()) {
            stringStream << "   Timer        : " << gc.timer << "\n";
        }

        if (!gc.options.empty()) {
            stringStream << "   Settings     : " << gc.options << "\n";
        }

        if (!gc.event.empty()) {
            stringStream << "   Event        : " << gc.event << "\n";
        }
        if (!gc.site.empty()) {
            stringStream << "   Site         : " << gc.site << "\n";
        }

        if (!gc.books.empty()) {
            stringStream << "   Books        : " << gc.books << "\n";
        }

        stringStream << "\n";
    }

    /// Result table
    stringStream << "Result:\n";

    auto separateLineSz = maxNameLen + 62;
    for (auto i = 0; i < separateLineSz; i++) {
        stringStream << "-";
    }
    stringStream << std::endl;

    int w = 8, npsw = 12, pw = 7;

    std::string pStr = wdlResultType == banksia::ScoreResultType::percent ? "%" : "";
    std::string scoreStr = scoreResultType == banksia::ScoreResultType::percent ? "score%" : "score";

    stringStream << "  #  " << std::left << std::setw(maxNameLen + 2) << "name" << "games";

    auto ww = wdlResultType == banksia::ScoreResultType::both ? 2 * w : w;
    auto sw = scoreResultType == banksia::ScoreResultType::both ? 2 * w : w;
    stringStream << std::right << std::setw(ww) << "wins" + pStr << std::right << std::setw(ww)
                 << "draws" + pStr << std::right << std::setw(ww) << "losses" + pStr << std::right
                 << std::setw(sw) << scoreStr << "    elo    +    -" << std::endl;

    for (size_t i = 0; i < resultList.size(); i++) {
        auto r = resultList.at(i);

        stringStream << std::right << std::setw(3) << (i + 1) << ". " << std::left
                     << std::setw(maxNameLen + 2) << r.name << std::right << std::setw(5) << r.gameCnt;

        std::vector<int> vec { r.winCnt, r.drawCnt, r.lossCnt };

        for (auto&& cnt : vec) {
            std::string s;
            if (wdlResultType != banksia::ScoreResultType::percent) {
                s = std::to_string(cnt);
                if (wdlResultType == banksia::ScoreResultType::both) {
                    s += ' ';
                }
            }

            if (wdlResultType == banksia::ScoreResultType::percent
                || wdlResultType == banksia::ScoreResultType::both) {
                auto d = double(std::max(1, cnt));
                double percent = double(cnt * 100) / d;
                char buf[128];
                std::snprintf(buf, sizeof(buf), "%.1f", percent);
                s += std::string(buf);

                if (wdlResultType == banksia::ScoreResultType::both) {
                    s += '%';
                }
            }

            stringStream << std::right << std::setw(ww) << s;
        }


        {
            std::string s;
            if (scoreResultType != banksia::ScoreResultType::percent) {
                s = r.getScoreString();
                if (scoreResultType == banksia::ScoreResultType::both) {
                    s += ' ';
                }
            }

            if (scoreResultType == banksia::ScoreResultType::percent
                || scoreResultType == banksia::ScoreResultType::both) {
                double score = double(r.winCnt * 2 + r.drawCnt) * 0.5 * 100
                               / std::max(1, r.winCnt + r.drawCnt + r.lossCnt);
                char buf[128];
                std::snprintf(buf, sizeof(buf), "%.1f", score);
                s += std::string(buf);

                if (scoreResultType == banksia::ScoreResultType::both) {
                    s += '%';
                }
            }

            stringStream << std::right << std::setw(sw) << s;
        }

        if (r.eloRec.elo > UNDEFINE_ELO) {
            stringStream << std::right << std::setw(7) << r.eloRec.getDisplayElo() //.elo
                         << std::right << std::setw(5) << r.eloRec.plus << std::right << std::setw(5)
                         << r.eloRec.minute;
        }

        stringStream << std::left << std::setw(0) << std::endl;
        if (!*calculating) {
            return "";
        }
    }


    /// Cross table

    if (smallEnoughForCrosstable) {
        if (progressFunc) {
            progressFunc(cnt++, "Create crosstable...");
        }
        stringStream << "\nCross table:\n";

        for (auto i = 0; i < separateLineSz; i++) {
            stringStream << "-";
        }
        stringStream << std::endl;

        stringStream << "  #  " << std::left << std::setw(maxNameLen + 2) << "name";

        stringStream << std::right << std::setw(sw) << scoreStr << std::right << std::setw(w) << "games";

        auto crossw = 10;
        switch (crosstableDetailMode) {
            case CrosstableDetailMode::wdl:
                crossw = 12;
                break;
            case CrosstableDetailMode::detail:
                for (auto&& it : crossScoreMap) {
                    crossw = std::max<int>(crossw, it.second.s[1].length() + 1);
                }
                break;
            case CrosstableDetailMode::detailplus:
                for (auto&& it : crossScoreMap) {
                    crossw = std::max<int>(crossw, it.second.s[0].length() + 1);
                }
                break;
            default:
                break;
        }


        for (size_t i = 0; i < resultList.size(); i++) {
            stringStream << std::right << std::setw(crossw) << (i + 1);
        }
        stringStream << std::endl;

        for (size_t i = 0; i < resultList.size(); i++) {
            auto r = resultList.at(i);

            stringStream << std::right << std::setw(3) << (i + 1) << ". " << std::left
                         << std::setw(maxNameLen + 2) << r.name;


            {
                std::string s;
                if (scoreResultType != banksia::ScoreResultType::percent) {
                    s = r.getScoreString();
                    if (scoreResultType == banksia::ScoreResultType::both) {
                        s += ' ';
                    }
                }

                if (scoreResultType == banksia::ScoreResultType::percent
                    || scoreResultType == banksia::ScoreResultType::both) {
                    double score = double(r.winCnt * 2 + r.drawCnt) * 0.5 * 100
                                   / std::max(1, r.winCnt + r.drawCnt + r.lossCnt);
                    char buf[128];
                    std::snprintf(buf, sizeof(buf), "%.1f", score);
                    s += std::string(buf);

                    if (scoreResultType == banksia::ScoreResultType::both) {
                        s += '%';
                    }
                }

                stringStream << std::right << std::setw(sw) << s;
            }


            stringStream << std::right << std::setw(w) << r.gameCnt;

            for (size_t j = 0; j < resultList.size(); j++) {
                if (!*calculating) {
                    return "";
                }

                /// Build the cell as one string and write it once, so a pair that
                /// never met still fills its width and the row stays aligned.
                std::string cell;

                if (i == j) {
                    cell = "x";
                } else {
                    auto r2 = resultList.at(j);
                    auto thePair = scoreBetweenPlayers(r.name, r2.name);

                    switch (crosstableDetailMode) {
                        case CrosstableDetailMode::wdl:
                            if (!thePair.s[1].empty()) {
                                cell = std::to_string(thePair.win) + "/" + std::to_string(thePair.draw) + "/"
                                       + std::to_string(thePair.loss);
                            }
                            break;
                        case CrosstableDetailMode::point:
                            if (!thePair.s[1].empty()) {
                                char buf[32];
                                std::snprintf(buf, sizeof(buf), "%.1f", double(thePair.getScoreInt()) * 0.5);
                                cell = buf;
                            }
                            break;
                        default: {
                            auto k = crosstableDetailMode == CrosstableDetailMode::detail ? 1 : 0;
                            cell = thePair.s[k];
                            break;
                        }
                    }
                }

                stringStream << std::right << std::setw(crossw) << cell;
            }
            stringStream << std::left << std::setw(0) << std::endl;
        }
    }

    /////////////
    /// Tech table

    if (smallEnoughForCrosstable) {
        if (progressFunc) {
            progressFunc(cnt++, "Create Tech Table...");
        }

        w = 9;
        stringStream << "\nTech:\n";
        for (auto i = 0; i < separateLineSz; i++) {
            stringStream << "-";
        }
        stringStream << std::endl;


        stringStream << "\nTech (average nodes, depths, time/m per move, others per game), counted for "
                        "computing moves only, ignored moves with zero nodes:\n";

        EngineStats allStats;
        for (auto&& s : engineStatsMap) {
            allStats.add(s.second);
        }

        stringStream << std::right << "  #  " << std::left << std::setw(maxNameLen + 2) << "name"
                     << std::right << std::setw(w) << "nodes/m" << std::right << std::setw(npsw) << "NPS"
                     << std::right << std::setw(w) << "depth/m" << std::right << std::setw(w) << "time/m"
                     << std::right << std::setw(w) << "moves" << std::right << std::setw(w) << "time";

        if (abnormalCnt) {
            stringStream << std::right << std::setw(w) << "#fails";
        }

        if (profileMode) {
            stringStream << std::right << std::setw(pw) << "cpu" << std::right << std::setw(pw) << "think"
                         << std::right << std::setw(pw) << "mem" << std::right << std::setw(pw) << "max"
                         << std::right << std::setw(pw + 1) << "threads" << std::right << std::setw(pw - 1)
                         << "max";
        }

        stringStream << std::endl;

        if (progressFunc) {
            progressFunc(cnt++, "Create Engine Table...");
        }
        for (size_t i = 0; i < resultList.size(); i++) {
            auto r = resultList.at(i);
            auto stats = engineStatsMap[r.name];

            auto games = std::max<i64>(1, stats.games);
            auto moves = std::max<i64>(1, stats.moves);
            auto nodeStr = std::to_string(i64(((stats.nodes / moves) + 500) / 1000)) + "K";
            auto nps = static_cast<i64>(stats.nodes / std::max<double>(0.1, stats.elapsed));

            stringStream << std::right << std::setw(3) << (i + 1) << ". " << std::left
                         << std::setw(maxNameLen + 2) << r.name << std::right << std::setw(w) << nodeStr

                         << std::right << std::setw(npsw) << nps

                         << std::right << std::setw(w)
                         << double(stats.depths) / moves

                         /// time/m, to the millisecond: one decimal printed 0.0 at any
                         /// control faster than 0.05 s a move
                         << std::right << std::setw(w) << std::setprecision(3)
                         << stats.elapsed / double(std::max<i64>(1, stats.moves)) << std::setprecision(1)

                         << std::right << std::setw(w) << double(stats.moves) / games << std::right
                         << std::setw(w) << stats.elapsed / games;

            if (abnormalCnt) {
                stringStream << std::right << std::setw(w);
                if (r.abnormalCnt)
                    stringStream << r.abnormalCnt;
                else
                    stringStream << "";
            }

            stringStream << std::endl;
            if (!*calculating) {
                return "";
            }
        }

        auto games = std::max<i64>(1, allStats.games);
        auto moves = std::max<i64>(1, allStats.moves);
        /// Same rounding as the player rows above, so the total agrees with its rows.
        auto nodeStr = std::to_string(i64(((allStats.nodes / moves) + 500) / 1000)) + "K";
        auto nps = static_cast<i64>(allStats.nodes / std::max<double>(0.1, allStats.elapsed));

        stringStream << "     " << std::left << std::setw(maxNameLen + 2) << "all ---" << std::right
                     << std::setw(w) << nodeStr << std::right << std::setw(npsw) << nps << std::right
                     << std::setw(w)
                     << double(allStats.depths) / moves

                     /// time/m
                     << std::right << std::setw(w) << std::setprecision(3)
                     << allStats.elapsed / double(std::max<i64>(1, allStats.moves)) << std::setprecision(1)

                     << std::right << std::setw(w) << double(allStats.moves) / games << std::right
                     << std::setw(w) << allStats.elapsed / games;

        if (abnormalCnt) {
            stringStream << std::right << std::setw(w) << abnormalCnt;
        }
    }

    stringStream << std::endl;

#ifdef _XIANGQI_
    /// After the tech table, because it is the same shape of question: not who
    /// won, but how the engines behaved.
    stringStream << createViolationTable(resultList, maxNameLen);
#endif

    if (!smallEnoughForCrosstable) {
        engineStatsMap.clear();
        crossScoreMap.clear();
        crossDetailMap.clear();
    }

    if (progressFunc) {
        progressFunc(cnt++, "All done! Prepair for showing...");
    }

    return stringStream.str();
}

ScoreDetail TourStats::scoreBetweenPlayers(const std::string name0, const std::string name1)
{
    std::lock_guard<std::mutex> dolock(crossScoreMapMutex);

    auto s = crossKey(name0, name1);
    auto it = crossScoreMap.find(s);
    if (it != crossScoreMap.end()) {
        return it->second;
    }
    return ScoreDetail();
}


EngineStats* TourStats::getStats(const std::string& name)
{
    auto it = engineStatsMap.find(name);
    return it != engineStatsMap.end() ? &it->second : nullptr;
}
