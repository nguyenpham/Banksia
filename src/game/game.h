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

#ifndef BANKSIA_GAME_GAME_H
#define BANKSIA_GAME_GAME_H

#include "base/base.h"
#include "player/compplayer.h"
#include "book/book.h"

#include "gamecallback.h"
#include "gametime.h"

#include "base/pgntag.h"


namespace banksia {

    const int MaxEngineLogLine = 200;

    enum class GameState {
        none,
        begin,
        ready,
        reset,
        pausing,
        playing,
        stopped, // playing
        ending,
        ended // last work to remove
    };

    enum class AdjudicationLostMaterialMode { ignored, and_, or_, max };

    class GameConfig
    {
    public:
        // adjudication
        bool adjudicationMode = false;
        bool adjudicationEgtbMode = true;

        int adjudicationMaxGameLength = 600;
        int adjudicationMaxPieces = 10;

        bool adjudicationDrawMode = true;
        int adjudicationDrawFromPly = 300;
        int adjudicationDrawPlyRange = 20;
        int adjudicationDrawScoreRange = 9;

#if _BANSIA_
        bool adjudicationScore_resign_mode = true;
        bool adjudicationScore_resign_oneSide = true;
        int adjudicationScore_resign_ply_range = 4;
        int adjudicationScore_resign_score = -600;
#else
        bool adjudicationScore_resign_mode = false;
        bool adjudicationScore_resign_oneSide = true;
        int adjudicationScore_resign_ply_range = 10;
        int adjudicationScore_resign_score = -1000;
#endif

        AdjudicationLostMaterialMode adjudicationLostMaterialMode = AdjudicationLostMaterialMode::ignored;
        int adjudicationLostMaterial = 1;
    };

    ////////////////////////////////////////////////////////////////////////
    ////////////////////////////////////////////////////////////////////////

    class Game : public Obj, public Tickable
    {
    public:
        friend class Book;
        Game();
        Game(ChessVariant variant, int idx, int idNumber, Player*, Player*, const TimeControllerRecord&, int,
             int, const GameConfig&, const GameCallback&);

        virtual ~Game() override;


        void set(const TimeControllerRecord&, int, int);
        static void setupGameTimer(GameTimeController& gameTimeController,
                                   const TimeControllerRecord& timeControllerRecord, int multiTimerId_white,
                                   int multiTimerId_black);
        void updatePlayerIds();

        void changePlayer(Player* player, Side side);
        void attachPlayer(Player* player, Side side);
        void _attachPlayer(Player* player, Side side);

        Player* deattachPlayer(Side side);
        Player* getPlayerByIdNumber(int) const;
        Side getPlayerSideByIdNumber(int playerIdNumber) const;

        bool hasPlayer(const Player* player) const;
        int remotePlayerCount() const;

        void setCallback(const GameCallback&);
        void addCallback(const GameCallback&);

        enum class NewGameType { normal, withOpening };


        void newGame(NewGameType newGameType = NewGameType::withOpening);
        void newGameForPlayers();
        void resetGame(std::string startFen = "", std::vector<Hist> startMoves = std::vector<Hist>());

        void kickStart();
        void pause();
        void stop();
        bool make(const Move& move, const std::string& moveString);
        void startThinking();

        virtual const char* className() const override { return "Game"; }
        virtual bool isValid() const override;
        virtual std::string toString() const override;

        void gameOver(const Result& result);
        void gameOver(Side winner, ReasonType reasonType);
        bool isGameOver() const;
        bool canGamePlay() const;

        void moveFromPlayer(bool byEngine, const Move& move, const std::string& moveString, Side side,
                            EngineComputingState oldState, double timeConsumed, int wtime, int btime);

        void updateComputingInfo(Hist& hist, Player* player, double timeConsumed) const;

        virtual void tickWork() override;
        void systemLog(const std::string& msg);
        void logShutdownOnce();

        Player* getPlayer(Side side);
        const Player* getPlayer(Side side) const;

        Player* playerToMove();
        bool isThereRemotePlayer() const;

        GameState getState() const { return state; }
        std::string getStateName() const;

        void setState(GameState st);

        void setStartup(const std::string& startFen, const std::vector<Hist>& startMoves);
        int getIdx() const;

        static std::string createPgnHeader(const std::map<PGNTag, std::string>& tagMap);

        static std::string toPgnString(const std::string& whiteName, int whiteElo,
                                       const std::string& blackName, int blackElo, int gameIdx,
                                       const std::vector<PGNTagValue>& pgnTagVec, BoardCore* board,
                                       const GameTimeController& gameTimeController, Notation notation,
                                       const MoveFormat& mf, bool withComputingInfo, int fullMoveCnt);

        std::string toPgn(Notation notation, const MoveFormat& mf, bool withComputingInfo = true,
                          int gameIdx = -1) const;
        std::string toEdpString() const;

        static void parsePGNString(BoardCore& board, const std::string& pgnString);
        static bool parsePGNString(const std::string& pgnString, std::map<std::string, std::string>& itemMap,
                                   std::vector<Hist>& moveVec);
        static void parsePGNFile(const std::string& path, std::map<std::string, std::string>& itemMap,
                                 std::vector<Hist>& moveVec);
        static bool parsePGN(const std::vector<std::string>& contentVec,
                             std::map<std::string, std::string>& itemMap, std::vector<Hist>& moveVec,
                             BoardCore* inputBoard = nullptr);

#ifdef _XIANGQI_

#endif


        static void standardiseVariant(ChessVariant& variant);

        static BoardCore* createBoard(ChessVariant variant);
        static BoardCore* createBoard(const BoardCore*);
        static BoardCore* cloneBoardFrom(const BoardCore*);
        static BoardCore* cloneBoardFrom(BoardCore*, const BoardCore* board);

        BoardCore* cloneTheBoard() const;
        BoardCore* cloneTheBoard(BoardCore* board) const;

        std::string getGameTitleString(bool includeResult = false) const;
        static std::string getGameTitleString(const std::string& whiteName, const std::string& blackName,
                                              Result result, bool includeResult = false);

        GameTimeController gameTimeController;

        double getTimeLeft(Side side) const;

        bool isPausing() const;
        bool isPlaying() const;
        void flipPause();
        bool takeBack();

        bool isTimeControlInfinite() const;

        bool updateVariant(banksia::ChessVariant);

    public:
        GameCallback callback;
        std::vector<PGNTagValue> pgnTagVec;

        int viewAttachedCnt = 0;
        bool isGPU = false;

        BoardCore* board = nullptr;
        int idNumber; /// a random number
        int gameTourOrder = 0; /// order in a tournament, for printing titles

        int probeOpeningBookLen = 50;

        /// For internet games where both seats are local Humans: the side the
        /// local user controls. Side::none = a watcher (controls neither) or a
        /// non-internet game. The board GUI uses this to prevent moving the
        /// opponent's pieces.
        Side controlSide = Side::none;

        /// How long a finished game is kept before it is freed, to give anything
        /// still holding it a chance to let go. This was 20 ticks of whatever
        /// GameMng's gated pass happened to run at -- 12.8s at the old 640ms
        /// gate, 1.6s at the current 80ms one -- so the grace period moved
        /// whenever the tick rate did. It is now the duration it says it is.
        Deadline deleteGrace; /// about 5s
        mutable std::mutex criticalMutex, resetMutex; //, boardMutex;

        bool setGameOver(const Result&);


        std::map<int, uint32_t> playerId2ColorMap;

    private:
        bool canRuleTheGame() const;
        bool canAdjudicateTheGame() const;
        bool adjudicateGame(std::function<void(void)> completedWork);
        bool checkTimeOver();


        bool checkPlayers(int& readyCnt, int& stoppedCnt);

        void checkGPUEngines();

    public:
        void probeMap_clear();
        void probeMap_clear(const Book*);
        void probeMap_set(Book*, const std::vector<BookMove>&);
        std::vector<BookMove> probeMap_get(const Book*) const;

    private:
        int idx;
        int additionalTime = 0;


        mutable std::mutex probeMapMutex;
        std::map<const Book*, std::vector<BookMove>> probeMap;

        GameState state;
        GameConfig gameConfig;

        Player* players[2];

        std::string startFen;
        std::vector<Hist> startMoves;
    };

} // namespace banksia

#endif /* BANKSIA_GAME_GAME_H */
