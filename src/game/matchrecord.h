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

#ifndef BANKSIA_GAME_MATCHRECORD_H
#define BANKSIA_GAME_MATCHRECORD_H

#include <cstddef>
#include <cstdint>
#include <ostream>

#include "game/tourstats.h"

namespace banksia {

    enum class TourType { roundrobin, knockout, swiss, gauntlet, none };

    enum class SeedingMode { none, similar, strong_weak };

    enum ShuffleType { none, players, games, carousel };

    enum class TourPurpose { normal, selected };

    std::string tourType2String(TourType tourType);
    TourType string2TourType(const std::string string);

    std::string shuffleType2String(ShuffleType shuffleType);
    ShuffleType string2ShuffleType(const std::string string);

    enum class MatchState : uint8_t { none, playing, completed, error };

    /// A player's name as a tournament record holds it: a pointer to one shared,
    /// never-freed copy of the string. A record used
    /// to carry two std::strings -- 64 bytes, plus a heap block for any name longer
    /// than 15 characters -- for names that are the same few dozen in every game.
    ///
    /// Reads like a const std::string: it converts to one, compares with one, and
    /// has the handful of string members callers use. Two PlayerNames are equal
    /// exactly when they point at the same copy.
    class PlayerName
    {
    public:
        PlayerName() : p(emptyName()) { }
        PlayerName(const std::string& s) : p(intern(s)) { }
        PlayerName(const char* s) : p(intern(s ? std::string(s) : std::string())) { }
        PlayerName& operator=(const std::string& s)
        {
            p = intern(s);
            return *this;
        }
        PlayerName& operator=(const char* s)
        {
            p = intern(s ? std::string(s) : std::string());
            return *this;
        }

        const std::string& str() const { return *p; }
        operator const std::string&() const { return *p; }

        bool empty() const { return p->empty(); }
        size_t size() const { return p->size(); }
        size_t length() const { return p->size(); }
        const char* c_str() const { return p->c_str(); }
        size_t find(const std::string& s, size_t pos = 0) const { return p->find(s, pos); }

        bool operator==(const PlayerName& o) const { return p == o.p; }
        bool operator!=(const PlayerName& o) const { return p != o.p; }
        bool operator<(const PlayerName& o) const { return *p < *o.p; }
        friend bool operator==(const PlayerName& a, const std::string& b) { return *a.p == b; }
        friend bool operator==(const std::string& a, const PlayerName& b) { return a == *b.p; }
        friend bool operator!=(const PlayerName& a, const std::string& b) { return *a.p != b; }
        friend bool operator!=(const std::string& a, const PlayerName& b) { return a != *b.p; }
        friend bool operator==(const PlayerName& a, const char* b) { return *a.p == b; }
        friend bool operator!=(const PlayerName& a, const char* b) { return *a.p != b; }
        friend std::string operator+(const PlayerName& a, const std::string& b) { return *a.p + b; }
        friend std::string operator+(const std::string& a, const PlayerName& b) { return a + *b.p; }
        friend std::string operator+(const PlayerName& a, const char* b) { return *a.p + b; }
        friend std::string operator+(const char* a, const PlayerName& b) { return a + *b.p; }
        friend std::ostream& operator<<(std::ostream& os, const PlayerName& n) { return os << *n.p; }

    private:
        static const std::string* intern(const std::string& s);
        static const std::string* emptyName();
        const std::string* p;
    };

    /// Every distinct opening of the process, stored once.
    /// A tournament's openings repeat -- a pairing shares one, a narrow book
    /// has a handful for thousands of games -- so a record holds a 4-byte index;
    /// 0 is "no opening". Entries are never removed. Thread-safe.
    class OpeningPool
    {
    public:
        static uint32_t add(const std::string& fen, const std::vector<uint32_t>& packedMoves);
        static void get(uint32_t idx, std::string& fen, std::vector<uint32_t>& packedMoves);
        static std::string getFen(uint32_t idx);
        /// The ECO a book gave with the opening: stored once per opening, not per
        /// game.
        static void setEco(uint32_t idx, const std::string& eco);
        static std::string getEco(uint32_t idx);
        static size_t getMoveCount(uint32_t idx);
        static size_t size(); /// distinct openings held, including the empty one

        static uint32_t packMove(const Move& m);
        static Move unpackMove(uint32_t k);
    };

    class MatchRecord : public Obj /// public Jsonable
    {
    public:
        MatchRecord() { }
        MatchRecord(const std::string& name0, const std::string& name1, bool swap, int timerId0,
                    int timerId1);
        virtual ~MatchRecord() { }
        virtual const char* className() const override { return "MatchRecord"; }
        virtual bool isValid() const override;
        virtual std::string toString() const override;
        bool isCorrupted() const;
        bool isTimeout() const;
        bool isCrashed() const;

        bool load(BoardCore* workingBoard, const Json::Value& obj);
        Json::Value saveToJson() const;

        /// The resume file's compact form: one string per game, the players as
        /// indexes into a list written once.
        static const char* compactLineFormat();
        ///
        /// The opening is written in the line itself, or -- with openingRef >= 0 --
        /// as "@openingRef" in the startMoves field, naming an entry of the file's
        /// "record openings" table
        std::string toCompactLine(int blackIdx, int whiteIdx, int openingRef = -1) const;
        bool loadCompactLine(BoardCore* workingBoard, const std::string& line,
                             const std::vector<std::string>& players,
                             const std::vector<std::string>* openings = nullptr,
                             std::vector<uint32_t>* resolved = nullptr);
        /// An entry of "record openings": "fen|moves", the two opening fields of
        /// a line.
        std::string openingTableEntry() const;

        /// The opening, as the tournament keeps it between creating the game and
        /// playing it: an index into OpeningPool, whose moves are 4 bytes each
        /// (from, dest, promotion) instead of a whole Hist (248 bytes). A 1M-game
        /// tournament held 4 GB of openings as Hists.
        void setOpening(const std::string& fen, const std::vector<Hist>& moves);
        void setOpening(const std::string& fen, const std::vector<uint32_t>& packedMoves);
        void copyOpening(const MatchRecord& other) { openingIdx = other.openingIdx; }
        bool hasOpening() const { return openingIdx != 0; }
        std::string getStartFen() const;
        std::vector<Hist> getStartMoves() const;
        size_t getStartMoveCount() const;
        std::string startMovesString() const;

        /// ECO of the opening, set when the book gives one. Kept with the opening
        /// in OpeningPool; the GUI builds also keep their own member.
        std::string getEcoString() const;
        void setEcoString(const std::string& s);

        /// Records are many and all the same size: they come from chunks of
        /// 4,096 instead of one heap block each
        static void* operator new(std::size_t size);
        static void operator delete(void* ptr, std::size_t size);

        void swapPlayers()
        {
            std::swap(playernames[0], playernames[1]);
            std::swap(timerIds[0], timerIds[1]);
        }

        void reset4Reuse();

        /// Drop the per-move analysis payload, keeping the moves themselves.
        ///
        /// Every Hist in gameMoves carries a FEN string and an esVec of
        /// EngineScores, each with its own pv string AND a fully parsed pvhist of
        /// HistBasic (two more strings per PV move). Retaining that for every game
        /// of a tournament costs roughly 400 KB per game -- measured at ~7 MB per
        /// minute of play, growing without limit.
        ///
        /// None of it is needed once the game has been scored and written out: the
        /// resume file stores gameMoves as a move-list STRING and rebuilds plain
        /// moves on load, and the PGN already holds the analysis.
        void compactGameMoves();

        /// Release everything a FINISHED game no longer needs, for hosts that will
        /// never replay it from memory.
        ///
        /// compactGameMoves() strips the analysis payload but keeps the moves,
        /// which still costs: sizeof(Hist) is large in its own right -- two
        /// std::strings for SAN, and TWO whole EngineScore members
        /// (esBlunderHuman/esBlunderComp), each with three more strings and a
        /// vector. Measured at roughly 87 KB per completed game even after
        /// compaction.
        ///
        /// gameLen is zeroed with them: isCorrupted() compares gameLen against
        /// gameMoves.size(), so leaving the length behind would mark every
        /// completed game corrupt. A resumed tournament then has the results but
        /// not the moves of finished games, which is what the PGN is for -- and is
        /// what cutechess-cli and fastchess do, since neither retains them at all.
        ///
        /// The opening goes too, unless keepOpening: with every game sharing one
        /// opening (BookSelectType::allone) a completed record is still the
        /// source a later game copies it from. Released, the record is marked
        /// openingReleased so TourMng::createOpenings() never copies its (now
        /// empty) opening to anyone.
        void releaseFinishedGameData(bool keepOpening);

        std::string getJsonString();
        void updateJsonString();
        void invalidateJsonString();

        void checkGPUHuman();

        bool isGPU() const { return gpu; }
        bool isHuman() const { return human; }


        void clearOpening()
        {
            needOpening = true;
            openingIdx = 0;
        }

#ifdef BANKSIA_SLIM_RECORD
        /// The console build keeps the rarely used strings out of line: the JSON
        /// text is a cache written only when something asks for it, and the ECO
        /// lives with the opening in OpeningPool. 8 bytes instead of 64
        struct RareFields
        {
            std::string jsonString;
        };
        Lazy<RareFields> rare;
#else
        std::string jsonString, ecoString;
#endif

        PlayerName playernames[2];
        std::vector<Hist> gameMoves;
        Result result;

        /// Index into OpeningPool; 0 for none. See setOpening().
        uint32_t openingIdx = 0;

        static const int prop_selected = 1 << 0;

        int timerIds[2];
        int prop = 0, gameIdx = 0, gameOrder = 0, gameLen = 0, round = 0, pairId = 0, pairOrder = 0;
        MatchState state = MatchState::none;
        bool gpu = false, human = false;
        bool needOpening = true, openingReleased = false;
    };


    enum class TourEvent { started, ended, match_started, match_ended, list_changed, list_created, max };

    enum class TourState { none, playing, done };

    class TourPlayerPair
    {
    public:
        TourPlayer pair[2];
    };


};

#endif // BANKSIA_GAME_MATCHRECORD_H
