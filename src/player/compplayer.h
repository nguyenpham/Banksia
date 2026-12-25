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

#ifndef BANKSIA_PLAYER_COMPPLAYER_H
#define BANKSIA_PLAYER_COMPPLAYER_H

#include "player.h"
#include "base/enginescore.h"

namespace banksia {

    class EvalRecord
    {
    public:
        bool hasTbhits() const;
        bool hasWDL() const;
        bool hasMultiPV() const;
        bool hasNNUE() const;
        bool hasMovesLeft() const;

        /// statusLine: the engine's line had no score and no PV; es then still holds those of the line
        /// before, which must not become a new row (2026-12-25)
        void addScore(const EngineScore& es, bool statusLine = false);
        bool addString(const std::string& str);
        void clear();

        std::vector<EngineScore> engineScoreList;

        std::map<std::string, std::string> specialValueMap;
        std::vector<std::string> engineStringList;
    };

    class CompPlayer : public Player
    {
    public:
        CompPlayer() : Player() { }
        CompPlayer(const std::string& name, PlayerType type) : Player(name, type) { }
        virtual ~CompPlayer() override;

        virtual const char* className() const override { return "CompPlayer"; }


        virtual std::string getSpecialString(Notation notation, const MoveFormat&) const;

        virtual int getEngineScoreListSize(int idNum = -1) const;
        virtual std::vector<EngineScore> getEngineScoreList(int idNum = -1) const;
        virtual EngineScore getEngineScore(int idx, int idNum = -1) const;

        std::map<std::string, std::string> getSpecialValueMap() const;
        std::vector<std::string> getStringList() const;
        int getStringListSize() const;
        bool addString(const std::string& str);


        virtual void resetScoreList();

        virtual int playerCount() const { return 1; }
        virtual CompPlayer* getPlayerAt(int) { return this; }

        void addScore(EngineScore& es, bool doLog = true, bool statusLine = false);

        EvalRecord evalRecord;

        void cloneEvalRecordTo(EvalRecord& evalRecord) const;

    protected:
        void logScore(EngineScoreType, int idx);


        mutable std::mutex evalRecordMutex, pvBoardMutex;

        BoardCore* pvBoard = nullptr;
    };

}

#endif // BANKSIA_PLAYER_COMPPLAYER_H
