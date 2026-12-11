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

#ifndef BANKSIA_GAME_TOURSTATS_H
#define BANKSIA_GAME_TOURSTATS_H

#include <cmath>
#include <map>
#include <mutex>

#include "game/game.h"

namespace banksia {

    enum class CrosstableDetailMode { point, detail, detailplus, wdl, max };

    class EngineStats
    {
    public:
        i64 nodes = 0, depths = 0, moves = 0, games = 0;
        double elapsed = 0.0;

        void add(const EngineStats& o)
        {
            nodes += o.nodes;
            depths += o.depths;
            moves += o.moves;
            games += o.games;
            elapsed += o.elapsed;
        }
    };

#define UNDEFINE_ELO -10000

    class EloRec
    {
    public:
        int elo = UNDEFINE_ELO, plus = 0, minute = 0, addelo = 0;

        int getDisplayElo() const { return elo != UNDEFINE_ELO ? elo + addelo : 0; }

        void setup(int _elo, int _plus, int _minute)
        {
            elo = _elo;
            plus = _plus;
            minute = _minute;
            addelo = 0;
        }

        void setup(double _elo, double _plus, double _minute)
        {
            elo = std::round(_elo);
            plus = std::round(_plus);
            minute = std::round(_minute);
            addelo = 0;
        }
    };


    class TourPlayer : public Obj
    {
    public:
        TourPlayer() { }
        TourPlayer(const std::string& name) : name(name) { }
        TourPlayer(const std::string& name, int elo) : name(name), elo(elo) { }
        virtual ~TourPlayer() { }

        int idx = -1; /// temporary for generating tour games
        std::string name, scoreString = "0";
        int gameCnt = 0, winCnt = 0, drawCnt = 0, lossCnt = 0, abnormalCnt = 0, elo = 0, flag = 0;
        int byeCnt = 0, whiteCnt = 0, blackCnt = 0; // for swiss and knockdown

        virtual const char* className() const override { return "TourPlayer"; }

        virtual bool isValid() const override;
        virtual std::string toString() const override;

        std::string getScoreString() const;
        int getCompareScore() const;

        bool smaller(const TourPlayer& other) const;

        void updateEloRect() { eloRec.setup(elo_value, elo_plus, elo_minute); }

        void copyElo(const TourPlayer& _player)
        {
            elo = _player.elo;
            eloRec = _player.eloRec;
        }

        EloRec eloRec;

        /// The rating the solver computed, and the two halves of its confidence
        /// interval. Default-initialised: a TourPlayer read before the Elo
        /// pipeline ran, or added to the map outside it, carries zeros.
        double elo_value = UNDEFINE_ELO, elo_plus = 0, elo_minute = 0;
    };


    /// Key into crossScoreMap and crossDetailMap.
    ///
    /// The separator is a control character rather than '-', because a player
    /// name may itself contain '-' ("Vachier-Lagrave, Maxime") and the rating
    /// code has to split a key back into its two names. With '-' that split is
    /// ambiguous -- "A-B-C" is both ("A", "B-C") and ("A-B", "C") -- and it is
    /// not merely theoretical: 23 names in a 284,000-player database are
    /// themselves a valid pair of two other names in the same database. The old
    /// parser tried each '-' in turn and took the first split whose halves were
    /// both known names, which is a guess. A separator that cannot occur in a
    /// name makes the split exact and costs one find() instead of a scan.
    ///
    /// Nothing persists these keys -- both maps are rebuilt from the match
    /// records -- so the separator is free to change.
    constexpr char CrossKeySeparator = '\x01';

    inline std::string crossKey(const std::string& a, const std::string& b)
    {
        return a + CrossKeySeparator + b;
    }

    class MatchDetail
    {
    public:
        int w_ij = 0, d_ij = 0, l_ij = 0, w_ji = 0, d_ji = 0, l_ji = 0;
        int trueGames = 0;
        double priod_d_ij = 0, priod_d_ji = 0;

        void reset()
        {
            w_ij = d_ij = l_ij = w_ji = d_ji = l_ji = 0;
            trueGames = 0;
            priod_d_ij = priod_d_ji = 0;
        }

        bool isEmpty() const
        {
            return trueGames == 0; // w_ij + d_ij + l_ij + w_ji + d_ji + l_ji == 0;
        }

        std::string toString() const
        {
            std::string str = "w_ij:" + std::to_string(w_ij) + ", d_ij:" + std::to_string(d_ij)
                              + ", l_ij:" + std::to_string(l_ij) + ", w_ji:" + std::to_string(w_ji)
                              + ", d_ji:" + std::to_string(d_ji) + ", l_ji:" + std::to_string(l_ji);

            return str;
        }
    };

    class ScoreDetail
    {
    public:
        int win = 0, draw = 0, loss = 0;
        std::string s[2];

        int getScoreInt() const { return win * 2 + draw; }

        bool areThereGames() const { return win + draw + loss > 0; }
    };

    class TourBriefRecord
    {
    public:
        int gameCnt = 0, winCnt = 0, drawCnt = 0, lossCnt = 0, crashCnt = 0, timeoutCnt = 0;
        std::string created, event, site, timer, options, books;
    };


    /// The crosstable is an N-by-N table, so a large field is a display problem
    /// long before it is a computation problem: 1000 players is a million cells.
    /// This caps the crosstable, not the rating fit 
    const int LimitPlayerForCrosstable = 1000;

    class TourStats
    {
    public:
        TourStats() { }
        virtual ~TourStats() { }

        std::unordered_map<std::string, EngineStats> engineStatsMap;
        std::unordered_map<std::string, TourPlayer> tourPlayerMap;
        std::set<std::string> playerNameSet; /// all names, including engines without any match
        std::unordered_map<std::string, int> eloMap;

#ifdef _XIANGQI_
        /// Games an engine LOST by breaking a rule, by exact reason.
        ///
        /// Xiangqi's repetition rules -- perpetual check, perpetual chase --
        /// are the part engines most often leave out or get wrong, and a game
        /// lost to one looks in the standings exactly like a game lost to being
        /// outplayed. Counting them separately is the only way to see that an
        /// opponent is losing points to a rule it does not implement rather
        /// than to weakness.
        ///
        /// Only decisive violations are counted: "one check one idle" and the
        /// both-sides cases are draws and belong to neither player.
        std::unordered_map<std::string, std::map<std::string, int>> violationMap;
        std::mutex violationMapMutex;

        /// The reason a game was lost to a rule, or "" if it was not.
        static std::string ruleViolationReason(const Result&);
#endif

        std::mutex crossScoreMapMutex;
        std::unordered_map<std::string, ScoreDetail> crossScoreMap;
        std::unordered_map<std::string, MatchDetail> crossDetailMap;

        bool calElo = true;
        int eloOffset = 0;
        std::string eloOffsetToPlayerName;
        CrosstableDetailMode crosstableDetailMode = CrosstableDetailMode::point;
        ScoreResultType scoreResultType = ScoreResultType::point;
        ScoreResultType wdlResultType = ScoreResultType::point;
        bool resumable = true;
        bool distinguishNetPlayer = true;

    public:
        std::vector<TourPlayer> getTourPlayerList();

        void updateTourStats(const Game*, const TimeControllerRecord&);

        void updateTourStats(const std::string& nameW, const std::string& nameB, const Result&,
                             const TimeControllerRecord&, std::unordered_map<std::string, TourPlayer>&,
                             std::set<std::string>&);

        int getElo(const std::string& name) const;

        virtual std::string createTournamentStats(const TourBriefRecord&,
                                                  std::function<void(i64, const std::string&)> progressFunc,
                                                  const bool* calculating);

        ScoreDetail scoreBetweenPlayers(const std::string name0, const std::string name1);

#ifdef _XIANGQI_
        /// The rule-violation table, or "" when nobody broke a rule.
        std::string createViolationTable(const std::vector<TourPlayer>& resultList, size_t maxNameLen);
#endif

        void addCrossScoreTable(const Game* game);
        void addCrossScoreTable(const std::string& nameW, const std::string& nameB, ResultType resultType,
                                std::unordered_map<std::string, ScoreDetail>& crossScoreMap,
                                std::unordered_map<std::string, MatchDetail>& crossDetailMap);

        void setupAllElos();
        void resetAllStats();
        void createCrossScoreTable();


        EngineStats* getStats(const std::string&);
    };


} // namespace banksia

#endif // BANKSIA_GAME_TOURSTATS_H
