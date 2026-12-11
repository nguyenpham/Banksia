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

#ifndef BANKSIA_MNG_TOURMNGDATA_H
#define BANKSIA_MNG_TOURMNGDATA_H

#include "game/tourstats.h"
#include "game/matchrecord.h"


namespace banksia {

    class TourMngData
    {
    public:
        ChessVariant tourChessVariant;

        std::set<std::string> gauntletNameSet;

        TourType type = TourType::none;

        std::string eventName = "Chess Tournament", siteName;

        ShuffleType shuffleType = ShuffleType::none;
        int gameperpair = 1, swissRounds = 6;

        /// Extra games a tied knockout pairing may play before it is settled
        /// without them. Unlimited tie-breaks never ended between deterministic
        /// engines: the same draw, over and over.
        int knockoutTiebreakGames = 10;
        bool swapPairSides = true;

        SeedingMode seedingMode = SeedingMode::none;
        bool seeding1stRoundOnly = true;

        std::vector<std::string> participantList;

        std::map<std::string, int> byePlayerMap;

        bool lockedSidePlayerMode = false;
        std::map<std::string, Side> lockedSidePlayerMap;

        /// inclusive players
        bool inclusivePlayerMode = false;
        std::set<std::string> inclusivePlayers;
        Side inclusivePlayerSide = Side::none;


        /// Data for computing, not store directly
        std::map<std::string, int> tourOddTimerPlayerMap;
        TimeControllerRecord tourTimeControllerRecord;

        bool loadJson(const Json::Value& d);
        void loadVariantJson(const Json::Value& d);
        void addJson(Json::Value& value);

        static bool verifyName(const std::string&);

        int createMatchList(std::vector<MatchRecord*>&, bool createMatches);
        bool createNextRoundMatches(std::vector<MatchRecord*>&, std::vector<TourPlayer>);
        /// public: TourMng calls it on playingTourMngData (the playing tournament's settings)
        void checkToExtendMatches(std::vector<MatchRecord*>&, int gIdx);

        int addMatchListForNewEngine(std::vector<MatchRecord*>&, const std::string&);

    protected:
        void _shuffleGame(std::vector<MatchRecord*>&);
        static bool shouldSwapSides(const std::vector<MatchRecord*>& matchRecordList,
                                    const std::string& nameB, const std::string& nameW);

        bool isAccepted(const MatchRecord& record) const;

        void addMatchRecord(std::vector<MatchRecord*>&, MatchRecord&);
        void addMatchRecord_simple(std::vector<MatchRecord*>&, MatchRecord&);

        int getLastRound(std::vector<MatchRecord*>&) const;

        /// The round as a person counts it, for the PGN [Round] tag. Swiss and
        /// knockout number rounds from 0 internally (and in the resume file);
        /// round robin and gauntlet already count from 1.
        int displayRound(const MatchRecord* record) const
        {
            return record->round + ((type == TourType::swiss || type == TourType::knockout) ? 1 : 0);
        }

        /// Knockout
        std::vector<TourPlayer> getKnockoutWinnerList(std::vector<MatchRecord*>&);
        bool createNextKnockoutMatchList(std::vector<MatchRecord*>&);

        /// Swiss
        bool createNextSwisstMatchList(std::vector<MatchRecord*>&, std::vector<TourPlayer>&);

        int pairingMatchList(std::vector<MatchRecord*>&, const std::vector<std::string>& pList,
                             bool createMatches, SeedingMode, bool);
        int pairingMatchList(std::vector<MatchRecord*>&, std::vector<TourPlayer> playerVec, int round,
                             bool createMatches, SeedingMode, bool);

        bool pairingMatchListRecusive(std::vector<uint64_t>& matchVec, std::vector<uint64_t>& workingMatchVec,
                                      std::set<int>& usedSet, int& tryCnt,
                                      const std::vector<TourPlayer>& playerVec,
                                      const std::set<uint64_t>& gamePairedSet, SeedingMode);

    };

};

#endif // BANKSIA_MNG_TOURMNGDATA_H
