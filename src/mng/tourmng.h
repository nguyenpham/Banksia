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

#ifndef BANKSIA_MNG_TOURMNG_H
#define BANKSIA_MNG_TOURMNG_H

#include <atomic>
#include <chrono>
#include "elo/sprt.h"
#include <thread>

#include "game/tourstats.h"
#include "game/matchrecord.h"

#include "gamemng.h"
#include "tourmngdata.h"

namespace banksia {

    /////////////////////////////////////////////////////////////////////////////
    /// The TourMng class


    class TourMng : public TourMngData, public GameMng, public TourStats
    {
    public:
        using GameMng::createMatch;
        TourMng();
        virtual ~TourMng();

        virtual const char* className() const override { return "TourMng"; }

        void initData();
        void generateTestResults();

        int calculateMatchGameNumber();
        int countMaxThreads(const MatchRecord*) const;
        int countMem(const MatchRecord*) const;

        using TourMngData::createMatchList;
        bool createMatchList();
        void playMatch(MatchRecord*);

        using TourMngData::addMatchListForNewEngine;
        int addMatchListForNewEngine(const std::string& engineName);


        bool start(const std::string& mainJsonPath, bool yesReply, bool noReply);

        /// Same as start(), but from a tournament already held in memory.
        ///
        /// The command line resolves its options into the very tree a tour.json
        /// produces; this runs that tree without having to write it to disk
        /// first. `jsonPath` is not read - it is the location the tournament
        /// treats as its own, so logs, resume files and backups land beside it.
        bool startFromJsonString(const std::string& jsonString, const std::string& jsonPath, bool yesReply,
                                 bool noReply);

        void playMatches();

        TourBriefRecord getTourBriefRecord() const;

        std::string createTournamentStatsString(std::function<void(i64, const std::string&)> progressFunc,
                                                const bool* working);

        bool loadMatchRecords(bool autoYesReply);
        bool loadMatchRecords(std::string path, bool autoYesReply);

        static std::vector<MatchRecord*> straightLoadMatchRecords(ChessVariant variant, const Json::Value& d);
        bool loadMatchRecords(const Json::Value& d, bool autoYesReply);

        /// Set when a resume question could not be answered; the start must not go on.
        bool startAborted = false;

        int corruptedMatchRecordCount() const;

        ///
        /// Split out of initData() so a console host can wire the backup paths
        /// without also triggering initData()'s loadMatchRecords(false) --
        /// start() does that itself, with the caller's real yes/no reply.
        /// Without this, start() -> loadMatchRecords() -> getMainJsonPath()
        /// asserts on an empty mainFolder, because nothing outside the GUI's
        /// startup path ever called setupBackup().
        // ---- SPRT ------------------------------------------------------
        //
        // A two-player test: it compares exactly two engines and has no meaning
        // in a round-robin, swiss or knockout.

        SprtParams sprtParams;

        /// Set when the tournament must schedule nothing further but the games
        /// already running should finish -- an SPRT that has reached a bound.
        /// The run then ends through the normal completion path.
        bool noMoreNewMatches = false;
        bool sprtMode = false;
        SprtStatus sprtStatus;

        /// The test exactly as it stood when it crossed a bound. Games still in
        /// flight then finish and can move the numbers back inside the bounds, so
        /// a report computed afterwards could read "continuing" for a run that
        /// ended because it was decided. The stopping decision is this one.
        bool sprtDecided = false;
        SprtStatus sprtDecision;
        PentanomialCounts sprtDecisionCounts;

        /// The SPRT block for the console: the decision when there is one, plus
        /// what the games finished after it add; otherwise the live test.
        std::string createSprtReportString() const;

        /// The full report (standings, cross table, tech, SPRT) and the
        /// logs.result file it is written to.
        std::string createReportForResultFile();
        void writeResultFile(const std::string& report);

        /// Pair up completed games by MatchRecord::pairId and count the five
        /// pair outcomes, from `referenceName`'s point of view. Takes the match
        /// record lock itself, so do not call it while holding it.
        PentanomialCounts collectPentanomialCounts(const std::string& referenceName) const;

        /// Recompute the test and stop the tournament when a bound is crossed.
        /// Safe to call after every game; does nothing unless sprtMode is on.
        void checkSprt();


        void startTournament(TourPurpose = TourPurpose::normal);
        void stopTournament();

        std::map<std::string, int> getBrief() const;

        int uncompletedMatches() const;
        bool isThereUncompletedMatch() const;

        int getMatchRecordListSize() const;
        int getMatchRecordListSize(const std::string& playerName) const;
        MatchRecord* getMatchRecord(int row);
        BoardCore* getBoardForMatchRecord(int row);
        BoardCore* getBoardForMatchRecord(const MatchRecord*);
        std::string getPGNForMatchRecord(int row);
        std::string getPGNForMatchRecord(const MatchRecord*);
        std::string getPGNForAllPlayedRecords();

        std::set<std::string> getRealGauntletNameSet();

        std::vector<std::string> getRealParticipantList() const;
        static std::vector<std::string> getRealParticipantList(const std::vector<MatchRecord*>&);

        int matchRecordList_clear(const std::string& name = "");

        enum class TourResetType { all, timeout, crashed };


        enum class MatchSortBy { white, black, result, crash, len, pairid, none };

        static int compare(const MatchRecord* a, const MatchRecord* b, MatchSortBy section,
                           bool ascendingOrder);


        void collectStats(bool calElo);

        void createCrossScoreTable();


        void addEngineStats(const MatchRecord* record);
        void addEngineStats(const std::vector<Hist>& histList, const std::string& wName,
                            const std::string& bName);


        void shuffleGames();

    protected:
        void reset();

        bool parseJsonAfterLoading(Json::Value&) override;
        void finishTournament();

        void createOpenings();
        void createOpenings_();
        /// Console runs of formats that never add games (round robin, gauntlet):
        /// once every game has its opening, free the books' data
        void releaseBooksIfDone();
        bool booksReleased = false;
        /// Whether a finished game's opening must stay: see releaseFinishedGameData().
        bool keepFinishedOpenings() const;

        virtual void matchCompleted(const Game* game) override;
        virtual void tickWork() override;
        virtual void reportGameStarting(Game* game) override;
        virtual Json::Value createJsonForSaving() override;


    public:
        TourState state = TourState::none;
        TourPurpose purpose = TourPurpose::normal;

        int notPlayingTick = 0;

        int requestSaveMatchRecordTick = -1, requestSaveEngineLogTick = -1;

        /// Resume-file save throttle (see saveMatchRecordsDue() in tourmng.cpp).
        /// flushData() sets forceSaveMatchRecords so stopping or finishing never waits.
        std::chrono::steady_clock::time_point lastMatchRecordSaveEnd{};
        double lastMatchRecordSaveSeconds = 0;
        uint64_t lastMatchRecordSaveBytes = 0;
        bool forceSaveMatchRecords = false;
        bool saveMatchRecordsDue() const;

        void requestSaveMatchRecords();
        void saveMatchRecords();
        void saveMatchRecords2Path(const std::string&);
        void flushData();


        Json::Value createMatchRecordsJsonObject();
        /// Write the resume file record by record, in the compact form (see
        /// MatchRecord::toCompactLine()), without building it as one Json::Value
        /// first -- that tree was 3 KB a game, 3 GB at a million games.
        bool writeMatchRecordsFile(const std::string& path);

        void removeMatchRecordFile();

        /// The PGN journal: see the comment on appendGamePgn() in tourmng.cpp.
        std::string getPgnJournalPath() const;
        void appendGamePgn(MatchRecord* record, const std::string& pgnPath, const std::string& pgnString);
        int applyPgnJournal(std::vector<MatchRecord*>& recordList);


    private:
        mutable std::mutex matchRecordListMutex, createMatchMutex, saveMatchRecorMutex;

        /// Held across "journal a game, append it to the PGN" and across "save the
        /// resume file, clear the journal", so neither pair can interleave with the other.
        std::mutex pgnJournalMutex;
        std::vector<MatchRecord*> matchRecordList;


    public:
        /// Where the resume file lives. The file is written atomically (temp
        /// file, then rename), so no backup copies are kept.
        std::string getPlayingJsonPath() const;

        /// Games that actually made at least one move. Zero at the end of a run
        /// means nothing was played, however completed the standings look.
        std::atomic<int> gamesWithMovesCnt { 0 };

        int fileIdx = -1;
        std::function<void(TourEvent, int)> tourHappenedEvent = nullptr;
        int chessBoard960OpeningIdx = 0;

        /// It contains data of playing tournament,
        /// differs from one in TournMng
        TourMngData playingTourMngData;

        bool checkGauntletName() const;


    private:
        void saveAllEngineLogs();
        virtual void save2LogFile(const std::string& path, const std::string& str) override;

        std::mutex logContentMapMutex;

        std::unordered_map<std::string, std::vector<std::string>> logContentMap;

        int previousElapsed = 0;
    };

} // namespace banksia

#endif /* BANKSIA_MNG_TOURMNG_H */
