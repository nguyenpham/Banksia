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

#ifndef BANKSIA_MNG_GAMEMNG_H
#define BANKSIA_MNG_GAMEMNG_H

#include "game/game.h"
#include <memory>
#include <limits>
#include "game/gamecallback.h"
#include "game/tourstats.h"

#include "bookmng.h"

#include "3rdparty/cpptime/cpptime.h"

namespace banksia {


    class GameMng : public Obj, public Tickable, public JsonSavable
    {
    public:
        GameMng();
        virtual ~GameMng() override;

        virtual const char* className() const override { return "GameMng"; }

        Game* createMatch(ChessVariant variant, int gameIdx, int gameIdNumber, Game::NewGameType newGameType,
                          const std::string& whiteName, const std::string& blackName, int wTimerId,
                          int bTimerId, const std::string& startFen, const std::vector<Hist>& startMoves,
                          const GameCallback* gc = nullptr, const TimeControllerRecord* tcr = nullptr);

        TimeControllerRecord timeControllerRecord;

        void addHapendedEvent(
                int idNumber,
                std::function<void(const banksia::Game*, banksia::GameEvent, const banksia::MoveFull&)>&);
        void addScoreCallback(int idNumber,
                              std::function<void(const banksia::Game*, int, banksia::EngineScoreType, int)>&);

        void removeHapendedEvent(int idNumber);
        void removeCallbacks(int idNumber);


        static bool append2TextFile(const std::string& path, const std::string& str);

        /// The file a per-game log or PGN goes to. Public so the self-tests can pin its names.
        static std::string createLogPath(std::string opath, bool onefile, bool usesurfix, bool includeGameIdx,
                                         int gameIdx, const std::string& whiteName,
                                         const std::string& blackName, Result result, bool includeGameResult,
                                         Side forSide);
        static void reportWriteFailure(const std::string& path);

        static bool save2TextFile(const std::string& path, const std::string& str);

        virtual void returnGame(Game* game);

        bool reloadPlayer(Game* game, Side side);
        bool changePlayer(Game* game, const std::string& playerName, Side side, bool reuse = true);
        bool changePlayers(Game* game, const std::string& whiteName, const std::string& blackName);

        bool loadDefaultConfigJsonFile();
        bool loadConfigJsonFile(const std::string& gameConfigJsonPath);
        bool loadCreateJsonFile(const std::string& gameConfigJsonPath,
                                const std::string& engineConfigJsonPath);

        static void saveJson_playerTimerId(Json::Value&, const std::map<std::string, int>&);
        static void loadJson_playerTimerId(const Json::Value&, std::map<std::string, int>&);

        void engineLog(const Game* game, const EngineLog&);

        void shutdown();
        void removeAllGames();

        int gameList_size() const;
        Game* gameList_at(int idx);

        Game* getGameWithIdNumber(int idNumber);
        Game* getGameWithIdx(int idx);

        virtual std::string toString() const override;

        void closeAllRemoteGames(bool gameOverOnly);
        void resignAllGames(const std::string&);
        bool isPlaying(const std::string&) const;
        bool hasMyRemoteGame() const;

        virtual void save();

        std::map<std::string, int> oddTimerPlayerMap;

    protected:
        virtual void save2LogFile(const std::string& path, const std::string& str);

        mutable std::mutex gameListMutex, deletingGameListMutex;
        std::vector<Game*> gameList, deletingGameList;
        std::vector<Game*> tourStoppedGameList;

        virtual void tickWork() override;
        void startTicking();
        void stopTicking();

        virtual void matchCompleted(const Game*) { }
        bool addGame(Game* game);

        virtual void reportGameStarting(Game*) { }
        virtual bool parseJsonAfterLoading(Json::Value&) override;

        virtual Json::Value createJsonForSaving() override;

        bool saveToJsonFile(bool) override
        {
            assert(0);
            return false;
        }

        /// Held by pointer, not by value: CppTime::Timer starts its worker
        /// thread in its constructor, so a Timer member costs a thread for the
        /// lifetime of the owner even if it never ticks. The console's global
        /// tourMng is exactly that case.
        std::unique_ptr<CppTime::Timer> timer;
        /// "no timer running". CppTime hands ids out from 0 upwards, so the
        /// largest representable id can never collide with a real one. This was
        /// a bare 12345, and JsonMaker::shutdown() tested against 1234 -- one
        /// digit short, so that guard was always true and it called
        /// timer.remove() on a timer it had already removed.
        static constexpr CppTime::timer_id noTimerId = (std::numeric_limits<CppTime::timer_id>::max)();
        CppTime::timer_id mainTimerId = noTimerId;

        time_t startTime = 0;

        static std::string createLogPath(std::string opath, bool onefile, bool usesurfix, bool includeGameIdx,
                                         bool includeGameResult, const Game* game, Side forSide = Side::none);


    public:
        GameConfig gameConfig;

        static void setEgtbMode(bool m) { egtbMode = m; }
        static bool getEgtbMode() { return egtbMode; }


        static void setEgtbSource(EgtbSource);
        static void setEgtbPath(const std::string& path);
        static std::string getEgtbPathForAdjudication();
        bool overrideOptionMode = true, overrideOptionEgtbMode = true, overrideOptionPonderMode = true;

        int getEngineThreads() const { return overrideOptionMode ? overrideOptionThreads : 0; }

        int getEngineGPUThreads() const { return overrideOptionMode ? overrideOptionGPUThreads : 0; }

        int getEngineThreads_straight() const { return overrideOptionThreads; }
        int getEngineGPUThreads_straight() const { return overrideOptionGPUThreads; }

        void setEngineThreads(int t)
        {
            if (t >= 0) overrideOptionThreads = t; // 0: each engine keeps its own
        }
        void setEngineGPUThreads(int t)
        {
            if (t >= 0) overrideOptionGPUThreads = t;
        }

        int getEngineMemory() const { return overrideOptionMode ? overrideOptionMemory : 0; }
        int getEngineMemory_straight() const { return overrideOptionMemory; }

        void setEngineMemory(int m)
        {
            if (m >= 0) overrideOptionMemory = m; // 0: each engine keeps its own
        }


        void checkOverrideOption(const Engine* engine, Option& option, bool gpu);
        void updateOverrideOptions();

        static EgtbSource egtbSource;
        static bool egtbMode;
        static bool egtbdjudicationMode;
        static bool egtbAllInOneMode;
        static std::string egtbPath;
        static std::string egtbAdjudicationPath;

    protected:
        void setupOverrideOptions(Json::Value& d);

        bool loadOverrideOptions(const Json::Value&);
        Option getOverrideOption(const std::string& name, bool gpu) const;

        std::map<std::string, Option> overrideOptions;

        /// Engine+option pairs already reported as overridden, so the notice is
        /// printed once rather than once per game.
        mutable std::mutex overrideNoticeMutex;
        std::set<std::string> overrideNoticeSet;
        int overrideOptionThreads = 0, overrideOptionGPUThreads = 0;
        int overrideOptionMemory = 0;

        static Option syzygyOption;

        Option threadOption, gpuThreadOption, memoryOption, ponderOption;

        /// default config path
        std::string engineConfigJsonPath;

        int gameMngId = rand();

    public:
        GameCallback gameCallback;
        BookMng bookMng;

        int gameConcurrency = 1;
        /// Set when the host has already registered the engines with
        /// configMng - the command line's `-engine cmd=...` does this - so a
        /// quick match needs no engines.json and nothing should be loaded from
        /// disk or guessed at.
        bool enginesSuppliedInline = false;

        bool gameConcurrencyByThreads = false;

        /// for logging
        std::mutex matchMutex, logMutex;

        bool isTournament = false;

        bool logMode = false;
        std::string pgnPath;
        bool pgnMode = false, logPgnAllInOneMode = true;
        bool logPgnGameTitleSurfix = false;

        /// logs.pgn."rich info": engine score/depth/time/nodes as move comments.
        bool logPgnRichInfo = true;

        /// logs.result: the final report, as printed, written to a text file.
        bool logResultMode = false;
        std::string logResultPath;


        std::string logEnginePath;
        bool logEngineAllInOneMode = true, logEngineMode = false;
        bool logEngineShowTime = true, logEngineGameTitleSurfix = false;
        bool logEngineBySides = false;

        bool logScreenEngineInOutMode = false;

        int createGameCnt = 0, deleteGameCnt = 0;
    };

} // namespace banksia

#endif /* BANKSIA_MNG_GAMEMNG_H */
