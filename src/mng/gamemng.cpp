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
#include <sstream>
#include <fstream>
#include <iomanip> // for setprecision
#include <cmath>
#include <algorithm>
#include <random>
#include <ctime>
#include <chrono>
#include <cmath>

#if (defined(_WIN32) || defined(_WIN64))
#include <filesystem>
#include <mutex>
#include <set>
#endif

#include "gamemng.h"
#include "chess/syzygyguard.h"
#include "configmng.h"
#include "base/fileutil.h"

#ifdef _CHESS_
#include "3rdparty/fathom/tbprobe.h"
#endif

#include "elo/elo.h"

#include "playermng.h"

using namespace banksia;

PlayerMng playerMng;

bool GameMng::egtbMode = true;
bool GameMng::egtbAllInOneMode = true;
bool GameMng::egtbdjudicationMode = true;

/// Chess reads Syzygy, xiangqi Felicity.
#ifdef _CHESS_
EgtbSource GameMng::egtbSource = EgtbSource::syzygy;
#else
EgtbSource GameMng::egtbSource = EgtbSource::felicity;
#endif
std::string GameMng::egtbPath;
std::string GameMng::egtbAdjudicationPath;

Option GameMng::syzygyOption;

extern const std::string jsonGameMngString;

GameMng::GameMng()
{
    srand(time(nullptr));

    gameCallback.logMap[gameMngId]
            = [=, this](const Game* game, const EngineLog& el) { engineLog(game, el); };

    gameCallback.overrideOptionMap[gameMngId] = [=, this](const Engine* engine, Option& option, bool gpu) {
        checkOverrideOption(engine, option, gpu);
    };

    gameCallback.probeFunc
            = [=, this](Game* game, bool forBestMove, std::function<void(Move)> gotMoveCallback) {
                  bookMng.probe(game, forBestMove, gotMoveCallback);
              };

    gameCallback.resignMap[gameMngId] = [=](banksia::Game* game, const banksia::Player* player) {
        if (!game || !player) {
            return;
        }
        Side winner;
        if (game->getPlayer(Side::white) == player) {
            winner = Side::black;
        } else if (game->getPlayer(Side::black) == player) {
            winner = Side::white;
        } else {
            return;
        }

        game->gameOver(winner, ReasonType::resign);
    };
}


bool GameMng::reloadPlayer(Game* game, Side side)
{
    if (!game) return false;

    if (side == Side::none) {
        for (auto sd = 0; sd < 2; sd++) {
            auto nSide = static_cast<Side>(sd);
            auto player = game->getPlayer(nSide);
            if (player->isHuman()) continue;
            side = nSide;
            break;
        }
        if (side == Side::none) {
            return false;
        }
    }
    auto oldPlayer = game->getPlayer(side);
    if (!oldPlayer || oldPlayer->isHuman()) {
        return false;
    }

    auto playerName = oldPlayer->getName();
    return changePlayer(game, playerName, side, false);
}

GameMng::~GameMng()
{
    stopTicking();
}

bool GameMng::changePlayer(Game* game, const std::string& playerName, Side side, bool reuse)
{
    if (!game) return false;
    auto oldPlayer = game->getPlayer(side);
    if (reuse && oldPlayer && oldPlayer->getName() == playerName) {
        return false;
    }

    auto player = playerMng.createPlayer(playerName);
    if (player->isHuman() && oldPlayer->isHuman()) {
        oldPlayer->setName(playerName);
        delete player;
        return false;
    }

    if (game->getState() == GameState::playing) {
        game->flipPause();
    }

    playerMng.returnPlayer(oldPlayer);
    game->changePlayer(player, side);

    player->kickStart();

    return true;
}


bool GameMng::changePlayers(Game* game, const std::string& whiteName, const std::string& blackName)
{
    auto b0 = changePlayer(game, whiteName, Side::white);
    auto b1 = changePlayer(game, blackName, Side::black);
    if (!b0 && !b1) {
        return false;
    }

    game->setState(GameState::reset);
    game->callback.hasEvent(game, GameEvent::stateChanged, MoveFull::illegalMove);
    return true;
}


std::string GameMng::toString() const
{
    std::ostringstream stringStream;
    for (size_t i = 0; i < gameList.size(); ++i) {
        auto game = gameList.at(i);
        stringStream << i << ") " << game->toString() << std::endl;
    }
    stringStream << std::endl;
    return stringStream.str();
}


Game* GameMng::createMatch(ChessVariant variant, int gameIdx, int gameIdNumber, Game::NewGameType newGameType,
                           const std::string& whiteName, const std::string& blackName, int wTimerId,
                           int bTimerId, const std::string& startFen, const std::vector<Hist>& startMoves,
                           const GameCallback* additionalGameCallback, const TimeControllerRecord* _tcr)
{
    try {
        /// Remove player may be changed name
        Player *playerW, *playerB;
        playerW = playerMng.createPlayer(whiteName);
        playerB = playerMng.createPlayer(blackName);
        assert(playerW && playerB);

        /// remote problem with below code
        assert(playerW->getState() == PlayerState::none);
        assert(playerB->getState() == PlayerState::none);

        if (playerW && playerB) {
            GameCallback gc(gameCallback);
            if (additionalGameCallback) {
                gc.addFrom(*additionalGameCallback);
            }

            auto tcr = _tcr ? _tcr : &timeControllerRecord;

            auto game = new Game(variant, gameIdx, gameIdNumber, playerW, playerB, *tcr, wTimerId, bTimerId,
                                 gameConfig, gc);

            assert(game->isValid());
            assert(playerW->getState() == PlayerState::none);
            assert(playerB->getState() == PlayerState::none);

            if (game->isValid()) {
                game->setStartup(startFen, startMoves);
                assert(game->isValid());
                assert(game->gameTimeController.isValid());

                addGame(game);

                reportGameStarting(game);
                game->newGame(newGameType);

                game->callback.hasEvent(game, GameEvent::gameCreated, MoveFull::illegalMove);

                startTicking();

                createGameCnt++;
                return game;
            }

            delete game;
        }

        if (playerW->isHuman()) {
            delete playerW;
        } else {
            playerMng.returnPlayer(playerW);
        }
        if (playerB->isHuman()) {
            delete playerB;
        } else {
            playerMng.returnPlayer(playerB);
        }

    } catch (std::exception& e) {
        std::cerr << "Exception caught in GameMng::createMatch: " << e.what() << std::endl;
    }
    return nullptr;
}

int GameMng::gameList_size() const
{
    return static_cast<int>(gameList.size());
}

Game* GameMng::gameList_at(int idx)
{
    std::lock_guard<std::mutex> dolock(gameListMutex);
    return idx >= 0 && static_cast<size_t>(idx) < gameList.size() ? gameList.at(idx) : nullptr;
}

Game* GameMng::getGameWithIdNumber(int idNumber)
{
    if (idNumber >= 0) {
        std::lock_guard<std::mutex> dolock(gameListMutex);
        for (auto&& game : gameList) {
            if (game->idNumber == idNumber) {
                return game;
            }
        }
    }
    return nullptr;
}

Game* GameMng::getGameWithIdx(int idx)
{
    if (idx >= 0) {
        std::lock_guard<std::mutex> dolock(gameListMutex);
        for (auto&& game : gameList) {
            if (game->getIdx() == idx) {
                return game;
            }
        }
    }
    return nullptr;
}


bool GameMng::addGame(Game* game)
{
    if (game == nullptr) return false;

    std::lock_guard<std::mutex> dolock(gameListMutex);
    gameList.push_back(game);
    return true;
}

void GameMng::closeAllRemoteGames(bool gameOverOnly)
{
    std::lock_guard<std::mutex> dolock(gameListMutex);

    for (auto&& game : gameList) {
        if (gameOverOnly && !game->isGameOver()) {
            continue;
        }
        auto playerW = game->getPlayer(Side::white);
        auto playerB = game->getPlayer(Side::black);
        if ((playerW && playerW->isRemote()) || (playerB && playerB->isRemote())) {
            returnGame(game);
        }
    }
}

void GameMng::resignAllGames(const std::string& name)
{
    std::lock_guard<std::mutex> dolock(gameListMutex);

    Result result;
    result.reason = ReasonType::resign;
    for (auto&& game : gameList) {
        if (game->isGameOver()) continue;
        for (auto sd = 0; sd < 2; ++sd) {
            auto side = static_cast<Side>(sd);
            auto player = game->getPlayer(side);
            if (player && player->getName() == name) {
                result.result = side == Side::white ? ResultType::loss : ResultType::win;
                game->gameOver(result);
            }
        }
    }
}

bool GameMng::isPlaying(const std::string& name) const
{
    for (auto&& game : gameList) {
        if (game->getState() > GameState::playing) continue;

        auto playerW = game->getPlayer(Side::white);
        if (playerW && playerW->getName() == name) return true;

        auto playerB = game->getPlayer(Side::black);
        if (playerB && playerB->getName() == name) return true;
    }

    return false;
}

bool GameMng::hasMyRemoteGame() const
{
    for (auto&& game : gameList) {
        if (game->getState() > GameState::playing) continue;

        auto playerW = game->getPlayer(Side::white);
        auto playerB = game->getPlayer(Side::black);
        if (playerW && playerB) {
            auto cnt = 0;
            if (playerW->isRemote()) {
                cnt++;
            }
            if (playerB->isRemote()) {
                cnt++;
            }

            if (cnt == 1) return true;
        }
    }

    return false;
}

void GameMng::returnGame(Game* game)
{
    if (game == nullptr) return;
    game->stop();

    // don't delete the game, tickWork will delete it
    game->setState(GameState::ending);
    game->callback.hasEvent(game, GameEvent::gameRemoved, MoveFull::illegalMove);
}

void GameMng::startTicking()
{
    if (mainTimerId != noTimerId) return;

    /// 50 times per second
    if (!timer) {
        timer = std::make_unique<CppTime::Timer>();
    }
    mainTimerId = timer->add(
            std::chrono::milliseconds(20), [=, this](CppTime::timer_id) { tick(); },
            std::chrono::milliseconds(20));
    startTime = time(nullptr);
}

void GameMng::stopTicking()
{
    if (mainTimerId != noTimerId) {
        timer->remove(mainTimerId);
        mainTimerId = noTimerId;
        /// Drop the worker thread with the schedule it was serving.
        timer.reset();
    }
}

/// 20ms -> 50 times per second
void GameMng::tickWork()
{
    playerMng.tick();


    /// Games are looked at every 4th tick, 80ms.
    ///
    /// That interval is what the game state machine advances at: begin -> ready -> playing,
    /// and stopped -> ending -> ended -> removed. Several gated transitions per game, so a
    /// longer interval spends most of a short game's wall clock waiting for the next look.
    /// Below 80ms nothing further is gained, because what remains is engine startup and
    /// actual thinking.
    ///
    /// The work behind this gate is proportional to the games in flight, which
    /// the concurrency bounds, so looking often costs very little. Player ticking
    /// above is unaffected: it runs every tick.
    if (tickCount & 3) {
        return;
    }

    std::vector<Game*> stoppedGameList;
    [[maybe_unused]] auto gameWaitingToRemoveCnt = 0;

    {
        std::lock_guard<std::mutex> dolock(gameListMutex);

        std::vector<Game*> tmpGameList;
        for (auto&& game : gameList) {
            game->tick();
            auto st = game->getState();
            switch (st) {
                case GameState::stopped: {
                    returnGame(game);
                    matchCompleted(game);
                    assert(game->getState() == GameState::ending);
                } break;

                case GameState::ended: {
                    if (isTournament && game->viewAttachedCnt > 0) {
                        gameWaitingToRemoveCnt++;
                        break;
                    }

                    for (auto sd = 0; sd < 2; sd++) {
                        auto side = static_cast<Side>(sd);
                        auto player = game->getPlayer(side);
                        if (player) {
                            player->quit();
                        }
                    }
                    stoppedGameList.push_back(game);
                    continue;
                }
                default:
                    break;
            }

            tmpGameList.push_back(game);
        }

        gameList = tmpGameList;
    }

    {
        for (auto&& game : stoppedGameList) {
            for (auto sd = 0; sd < 2; sd++) {
                auto side = static_cast<Side>(sd);
                auto player = game->getPlayer(side);
                if (player) {
                    auto player2 = game->deattachPlayer(side);
                    assert(player == player2);
                    playerMng.returnPlayer(player2);
                }
            }
        }
    }

    for (auto&& game : stoppedGameList) {
        /// Start the grace period now, when the game joins the queue, rather
        /// than counting passes of a loop whose rate is a tuning constant.
        game->deleteGrace.arm(std::chrono::seconds(13));
        deletingGameList.push_back(game);
    }

    if (!deletingGameList.empty()) {
        std::vector<Game*> tmpList;
        for (auto&& game : deletingGameList) {
            auto keep = !game->deleteGrace.expired();
            if (!keep) {
                /// keep if any important mutex is locked
                if (game->criticalMutex.try_lock()) {
                    game->criticalMutex.unlock();

                    if (game->resetMutex.try_lock()) {
                        game->resetMutex.unlock();
                    } else {
                        keep = true;
                    }
                } else {
                    keep = true;
                }
            }
            if (keep) {
                tmpList.push_back(game);
                continue;
            }

            delete game;
            deleteGameCnt++;
        }

        deletingGameList = tmpList;
    }
}


bool GameMng::parseJsonAfterLoading(Json::Value& d)
{
    /// base
    /// openings
    auto s = "openings";
    if (d.isMember(s) || d.isMember("opening books")) {
        auto obj = d[d.isMember(s) ? s : "opening books"];
        bookMng.load(obj);
    }

    /// endgames, GameMng read 1st, if it has data, ignore TourMng
    s = "endgames";
    if (!isTournament && d.isMember(s)) {
        auto obj = d[s];
        egtbAllInOneMode = obj.isMember("allpurpose") ? obj["allpurpose"].asBool() : true;

        egtbMode = obj.isMember("mode") ? obj["mode"].asBool() : true;
        egtbdjudicationMode = obj.isMember("adjudicationmode") ? obj["adjudicationmode"].asBool() : true;


        auto adjustpath = obj["egtbadjudicationpath"].asString();
        egtbAdjudicationPath = adjustpath;


        auto k = obj.isMember("egtbtype") && obj["egtbtype"].isNumeric() ? obj["egtbtype"].asInt() : 0;
        if (k < 0 || k >= static_cast<int>(EgtbSource::max)) {
            k = 0;
        }
        egtbSource = static_cast<EgtbSource>(k);

        auto thepath = obj["egtbpath"].asString();
        if (thepath.empty()) { /// avoid overwritting empty by Tournament
            thepath = obj["syzygypath"].asString();
        }
        if (!thepath.empty()) { /// avoid overwritting empty by Tournament
            setEgtbPath(thepath);
        }
    }

    loadJson_playerTimerId(d, oddTimerPlayerMap);

    /// time control
    auto ok = timeControllerRecord.load(d);
    /// Say so here, naming the time control, rather than as a missing
    /// "engine configurations" error later.
    if (!ok) {
        std::cerr << "Error: the \"time control\" section is missing or unusable." << std::endl;
    }

    s = "logs";
    if (d.isMember(s)) {
        auto a = d[s];

        s = "mode";
        logMode = !a.isMember(s) || a[s].asBool();

        s = "pgn";
        if (a.isMember(s)) {
            auto v = a[s];
            pgnMode = v["mode"].asBool();
            pgnPath = v["path"].asString();
            logPgnAllInOneMode = !v.isMember("one file") || v["one file"].asBool();
            logPgnGameTitleSurfix = v.isMember("game title surfix") && v["game title surfix"].asBool();
            /// Read at last. It was written into every generated tour.json and
            /// never looked at: the comments were always on.
            logPgnRichInfo = !v.isMember("rich info") || v["rich info"].asBool();
        }

        s = "result";
        if (a.isMember(s)) {
            /// Also never read before: there was no results file at all.
            auto v = a[s];
            logResultMode = v.isMember("mode") && v["mode"].asBool();
            logResultPath = v.isMember("path") ? v["path"].asString() : "";
        }

        s = "engine";
        if (a.isMember(s)) {
            auto v = a[s];
            logEngineMode = v["mode"].asBool();
            logEngineAllInOneMode = v.isMember("one file") && v["one file"].asBool();
            logEngineBySides = v.isMember("separate by sides") && v["separate by sides"].asBool();

            logEngineGameTitleSurfix = v.isMember("game title surfix") && v["game title surfix"].asBool();
            logEngineShowTime = v.isMember("show time") && v["show time"].asBool();
            logEnginePath = v["path"].asString();
        }
    }

    s = "game adjudication";
    if (d.isMember(s)) {
        auto obj = d[s];
        gameConfig.adjudicationMode = obj.isMember("mode") && obj["mode"].asBool();
        gameConfig.adjudicationEgtbMode = obj.isMember("tablebase") && obj["tablebase"].asBool();

        auto ss = "draw if game length over";

        gameConfig.adjudicationMaxGameLength = obj.isMember(ss) ? obj[ss].asInt() : 0;
        gameConfig.adjudicationMaxPieces
                = obj.isMember("tablebase max pieces") ? obj["tablebase max pieces"].asInt() : 10;

        gameConfig.adjudicationDrawMode = obj.isMember("score draw mode") ? obj["score draw mode"].asBool()
                                                                          : gameConfig.adjudicationDrawMode;
        gameConfig.adjudicationDrawFromPly = obj.isMember("score draw from ply")
                                                     ? obj["score draw from ply"].asInt()
                                                     : gameConfig.adjudicationDrawFromPly;
        gameConfig.adjudicationDrawPlyRange = obj.isMember("score draw ply range")
                                                      ? obj["score draw ply range"].asInt()
                                                      : gameConfig.adjudicationDrawPlyRange;
        gameConfig.adjudicationDrawScoreRange = obj.isMember("score draw score range")
                                                        ? obj["score draw score range"].asInt()
                                                        : gameConfig.adjudicationDrawScoreRange;

        gameConfig.adjudicationScore_resign_mode = obj.isMember("score resign mode")
                                                           ? obj["score resign mode"].asBool()
                                                           : gameConfig.adjudicationScore_resign_mode;
        gameConfig.adjudicationScore_resign_score = obj.isMember("score resign score")
                                                            ? obj["score resign score"].asInt()
                                                            : gameConfig.adjudicationScore_resign_score;
        gameConfig.adjudicationScore_resign_ply_range
                = obj.isMember("score resign ply range") ? obj["score resign ply range"].asInt()
                                                         : gameConfig.adjudicationScore_resign_ply_range;
        gameConfig.adjudicationScore_resign_oneSide = obj.isMember("score resign one side")
                                                              ? obj["score resign one side"].asBool()
                                                              : gameConfig.adjudicationScore_resign_oneSide;

        ss = "score resign material";
        gameConfig.adjudicationLostMaterial
                = obj.isMember(ss) ? obj[ss].asInt() : gameConfig.adjudicationLostMaterial;

        ss = "score resign material mode";
        if (obj.isMember(ss)) {
            auto mode = static_cast<AdjudicationLostMaterialMode>(obj[ss].asInt());
            if (mode < AdjudicationLostMaterialMode::max) {
                gameConfig.adjudicationLostMaterialMode = mode;
            }
        }
    }

#ifdef _CHESS_
    if (gameConfig.adjudicationMode) {
        auto path = getEgtbPathForAdjudication();
        if (!path.empty() && consoleMode) {
            if (GameMng::egtbSource == EgtbSource::syzygy) {
                const banksia::SyzygyInitLock initLock(banksia::syzygyInitMutex());
                Tablebase::SyzygyTablebase::tb_init(path);
            }
        }
    }
#endif

    /// overall options
    ///
    /// Accept "override options" as well. JsonMaker's tour.json template has
    /// always written that spelling while this loader only ever looked for
    // "overall options", so every generated tour.json had its whole override
    /// block silently ignored -- threads, memory, syzygy path and the per-option
    /// list. In a console run that left GameMng::threadOption at value 0 and
    /// build, quietly ran engines with no thread/hash override at all).
    ///
    /// Reading both spellings repairs existing files without rewriting them.
    s = "overall options";
    if (!d.isMember(s) && d.isMember("override options")) {
        s = "override options";
    }
    if (d.isMember(s)) {
        auto oo = d[s];
        /// Older files stored the per-option array at the top level; keep
        /// reading it from there so existing configs still load
        if (!oo.isMember("options") && d.isMember("options")) {
            oo["options"] = d["options"];
        }
        loadOverrideOptions(oo);
    }

    /// Engine configurations
    [[maybe_unused]] bool enginConfigUpdate = false;

    /// Engines given on the command line are already in configMng; there is no
    /// file to read and no path to guess.
    if (enginesSuppliedInline) {
        /// This block is the last thing the function does, so returning here
        /// skips only the file load - but it must still report any failure the
        /// earlier sections recorded.
        return ok;
    }

    s = "engine configurations";
    if (d.isMember(s)) {
        auto v = d[s];
        enginConfigUpdate = v["update"].isBool() && v["update"].asBool();

        if (engineConfigJsonPath.empty()) {
            engineConfigJsonPath = v["path"].asString();
        }
    }

    if (engineConfigJsonPath.empty()) {
        /// Candidate names, most preferred first. The console's -u writes
        /// "engines.json"/"xqengines.json" (consolerunner.cpp kDefaultEnginesJson),
        /// so `banksia-xq -u` followed by a command-line tournament finds the file
        /// it has just written. Then the "banksia*" names, so existing setups keep
        /// working.
        std::vector<std::string> names;
#ifdef _BANKSIA_
        names = { "engines.json", "banksiaengines.json" };
#elif defined(_BANKSIA_XQ_)
        names = { "xqengines.json", "banksiaxqengines.json" };
#elif defined(_MOONRIVER_)
        names = { "mrengines.json", "engines.json" };
#else
        names = { "engines.json" };
#endif

        /// Folders to search, most preferred first: -configpath (the console
        /// sets configFolderPath from it), then the folder holding
        /// the tournament json. In command-line mode there is no real tour.json
        /// and the latter is just the working directory.
        std::vector<std::string> folders;
        if (!configFolderPath.empty()) {
            auto f = configFolderPath;
            if (f.back() != '/' && f.back() != '\\') {
                f += folderSlash;
            }
            folders.push_back(f);
        }
        folders.push_back(getFolder(jsonPath) + folderSlash);

        for (auto&& folder : folders) {
            for (auto&& name : names) {
                const auto path = folder + name;
                if (fileExists(path)) {
                    engineConfigJsonPath = path;
                    break;
                }
            }
            if (!engineConfigJsonPath.empty()) {
                break;
            }
        }

        /// Nothing found: keep the first candidate so the error message below
        /// names a sensible path rather than an empty one.
        if (engineConfigJsonPath.empty()) {
            engineConfigJsonPath = folders.front() + names.front();
        }
    }

    assert(!engineConfigJsonPath.empty());

    if (!configMng.loadFromJsonFile(engineConfigJsonPath) || configMng.empty()) {
        if (banksiaVerbose)
            std::cerr << "Error: missing parametter \"" << s << "\" or the file is not existed" << std::endl;
        if (isTournament) ok = false;
    }

    if (!ok) {
        /// Whatever failed has already said so at its own site. Naming
        /// "engine configurations" here blamed whichever section happened to
        /// be last, which was rarely the one at fault.
        if (banksiaVerbose)
            std::cerr << "Error: the tournament file could not be loaded; see the message above."
                      << std::endl;
        return false;
    }

    return true;
}

std::string GameMng::getEgtbPathForAdjudication()
{
    return egtbAllInOneMode ? egtbPath : egtbAdjudicationPath;
}

void GameMng::setEgtbSource(EgtbSource source)
{
    egtbSource = source;
}

void GameMng::setEgtbPath(const std::string& path)
{
    egtbPath = path;

    syzygyOption.name = "syzygyPath";
    syzygyOption.setValue(egtbPath);
    syzygyOption.type = OptionType::string;
    syzygyOption.setOverrideType(true);
    assert(syzygyOption.isValid());
    assert(path.empty() || syzygyOption.defaultString != syzygyOption.string);
}

void GameMng::setupOverrideOptions(Json::Value& d)
{
    Json::Value oo, base;

    const auto s = "overall options";
    if (d.isMember(s)) {
        oo = d[s];

        if (oo.isMember("base")) {
            base = oo["base"];
        }
    }

    base["mode"] = overrideOptionMode;
    base["threads"] = overrideOptionThreads;
    base["gpu_threads"] = overrideOptionGPUThreads;
    base["memory"] = overrideOptionMemory;
    base["egtb mode"] = overrideOptionEgtbMode;
    base["ponder"] = overrideOptionPonderMode;

    if (!overrideOptions.empty()) {
        Json::Value array;
        for (auto&& option : overrideOptions) {
            if (option.second.isValid()) {
                Json::Value o = option.second.saveToJson();
                array.append(o);
            }
        }
        /// Store inside "overall options", where loadOverrideOptions reads.
        /// The old top-level d["options"] was never read back, so per-option
        /// overrides silently vanished on every load.
        oo["options"] = array;
    }

    oo["base"] = base;
    d[s] = oo;
}

bool GameMng::loadOverrideOptions(const Json::Value& oo)
{
    if (oo.isMember("base")) {
        auto v = oo["base"];
        overrideOptionMode = v.isMember("mode") && v["mode"].asBool();
        overrideOptionThreads = v.isMember("threads") ? v["threads"].asInt() : 1;
        overrideOptionGPUThreads = v.isMember("gpu_threads") ? v["gpu_threads"].asInt() : 1;
        overrideOptionMemory = v.isMember("memory") ? v["memory"].asInt() : 0;
        overrideOptionEgtbMode = !v.isMember("egtb mode") || v["egtb mode"].asBool();
        overrideOptionPonderMode = v.isMember("ponder") && v["ponder"].asBool();

        updateOverrideOptions();
    }

    if (!oo.isMember("options")) {
        return false;
    }

    auto array = oo["options"];
    overrideOptions.clear();
    if (array.isArray()) {
        for (Json::Value::const_iterator it = array.begin(); it != array.end(); ++it) {
            Option option(*it);
            if (option.isValid()) {
                option.setOverrideType(true);
                /// Keyed by the lower-cased name because that is what
                /// checkOverrideOption() looks up. Keying by the original
                /// spelling meant an entry only ever matched when its name
                /// happened to be all-lowercase already -- so an override
                /// written the way engines actually spell their options,
                /// "SyzygyProbeDepth" or "MultiPV", was parsed, stored, looked
                /// up on every option and never once found.
                overrideOptions[option.lowerName] = option;
            }
        }
    }
    return true;
}

void GameMng::updateOverrideOptions()
{
    threadOption.name = "threads";
    threadOption.type = OptionType::spin;
    threadOption.setOverrideType(true);

    if (overrideOptionThreads > 0) {
        threadOption.setDefaultValue(overrideOptionThreads, 1, overrideOptionThreads * 2);
        assert(threadOption.isValid());
    }

    gpuThreadOption.name = "threads";
    gpuThreadOption.type = OptionType::spin;
    gpuThreadOption.setOverrideType(true);
    if (overrideOptionGPUThreads > 0) {
        gpuThreadOption.setDefaultValue(overrideOptionGPUThreads, 1, overrideOptionGPUThreads * 2);
        assert(gpuThreadOption.isValid());
    }

    memoryOption.name = "memory";
    memoryOption.type = OptionType::spin;
    memoryOption.setOverrideType(true);
    if (overrideOptionMemory > 0) {
        memoryOption.setDefaultValue(overrideOptionMemory, 1, overrideOptionMemory * 2);
        assert(memoryOption.isValid());
    }

    ponderOption.name = "ponder";
    ponderOption.type = OptionType::check;
    ponderOption.setOverrideType(true);
    ponderOption.setDefaultValue(overrideOptionPonderMode);
    assert(ponderOption.isValid());
}

void GameMng::checkOverrideOption(const Engine* engine, Option& option, bool gpu)
{
    if (!overrideOptionMode || !option.isOverridable()) {
        return;
    }

    /// Remember what the engine was configured with, so an override that
    /// changes it can say so. Setting option.Hash=16 and silently getting the
    /// tournament's 64 is the kind of thing that invalidates a measurement
    /// without ever announcing itself.
    const auto before = option.getValueAsString();

    auto ok = false;
    auto o = getOverrideOption(option.name, gpu);
    if (o.isValid()) {
        option.copyValue(o);
        ok = true;
    } else {
        auto p = overrideOptions.find(option.lowerName);
        if (p != overrideOptions.end() && p->second.type == option.type) {
            option.copyValue(p->second);
            ok = true;
        }
    }

    if (ok) {
        const auto after = option.getValueAsString();
        if (before != after) {
            /// Once per engine and option, not once per game: an engine is
            /// relaunched for every game, and a thousand-game tournament would
            /// otherwise repeat this a thousand times.
            const auto key = engine->getName() + "" + option.lowerName + "" + before + "" + after;
            std::lock_guard<std::mutex> dolock(overrideNoticeMutex);
            if (overrideNoticeSet.insert(key).second) {
                printText("Note: option " + option.name + " for " + engine->getName()
                          + " overridden: " + before + " -> " + after
                          + "  (tournament 'override options'; -set override-options.base.mode=false to keep "
                            "your value)");
            }
        }
    }
    if (ok && option.type == OptionType::spin
        && (option.value < option.minValue || option.value > option.maxValue)) {
        auto str = "Warning: value out of range for option " + option.name + ", engine " + engine->getName()
                   + ", value " + std::to_string(option.value) + ". Will be adjusted!";
        engine->log(str, LogType::system);
    }
}


////Rybka | Max CPUs | | |
////...........................................................................
////Spike | CPUs | | |
////...........................................................................
////SjengDeep | CPUs | | |
////...........................................................................
////Hamsters | - | cmd 'hamsters -threads n' | |
////...........................................................................
////ZCT | - | ini file => mp n | |
////...........................................................................
////Delfi | - | ini file => CPU_Threads=n | |
////...........................................................................
////Pharaon | Number of threads | | |
////...........................................................................
////Viper | Number of threads | | |
////...........................................................................
////PatzerDeep | | ini file => SMPprocess=n | |
////...........................................................................
////Brutus | number_of_processors | | |
////...........................................................................
////LittleThought | NumThreads | | |
////...........................................................................
////Jonny | CPUs | | |
////...........................................................................
////Arminius | NumberOfProcesses | | |
////...........................................................................
////Hermann | NumberOfProcesses | | |
////...........................................................................
////Minko | SMP | | (4) |
////...........................................................................
////Hiarcs | Core Threads | | |
////...........................................................................
////Naum | MaxThreads | | |
////...........................................................................
////Jazz | Cores | | |
////...........................................................................
////Dragontooth | SearchThreads | | |
////...........................................................................
////Firefly | CPUs | | |

extern const std::set<std::string> knownThreadNameSet;

Option GameMng::getOverrideOption(const std::string& name, bool gpu) const
{
    Option option;

    auto str = name;
    toLower(str);

    if (knownThreadNameSet.find(str) != knownThreadNameSet.end()) {
        if (gpu) {
            if (overrideOptionGPUThreads > 0) {
                option = threadOption;
                option.name = name;
                /// reset in case the value changed
                option.setDefaultValue(overrideOptionGPUThreads, 1, overrideOptionGPUThreads * 3);
            }
        } else {
            if (overrideOptionThreads > 0) {
                option = threadOption;
                option.name = name;
                /// reset in case the value changed
                option.setDefaultValue(overrideOptionThreads, 1, overrideOptionThreads * 2);
            }
        }
    } else if (overrideOptionMemory > 0 && (str == "hash" || str == "hashsize" || str == "memory")) {
        option = memoryOption;
        option.name = name;
        option.setDefaultValue(overrideOptionMemory, 1, overrideOptionMemory * 2);
    } else if (str == "ponder") {
        option = ponderOption;
        option.name = name;
    /// overrideOptionEgtbMode is the Syzygy box of the overall options: unticked, engines keep
    /// their own SyzygyPath
    } else if (overrideOptionEgtbMode && egtbMode && !egtbPath.empty() && str.find("syzygy") != std::string::npos
               && str.find("path") != std::string::npos) {
        option = syzygyOption;
        option.name = name;
    }
    return option;
}

bool GameMng::loadDefaultConfigJsonFile()
{
    return loadFromJsonString(jsonGameMngString);
}

bool GameMng::loadConfigJsonFile(const std::string& gameConfigJsonPath)
{
    if (loadFromJsonFile(gameConfigJsonPath)) {
        return true;
    }
    return loadDefaultConfigJsonFile();
}

bool GameMng::loadCreateJsonFile(const std::string& gameConfigJsonPath,
                                 const std::string& _engineConfigJsonPath)
{
    engineConfigJsonPath = _engineConfigJsonPath;

    if (!loadConfigJsonFile(gameConfigJsonPath)) {
        return false;
    }


    if (!engineConfigJsonPath.empty()) {
        configMng.loadFromJsonFile(engineConfigJsonPath, false);
    }

    return false;
}

void GameMng::saveJson_playerTimerId(Json::Value& d, const std::map<std::string, int>& oddTimerPlayerMap)
{
    Json::Value m;
    for (auto&& o : oddTimerPlayerMap) {
        m[o.first] = o.second;
    }
    d["playerTimerId"] = m;
}

void GameMng::loadJson_playerTimerId(const Json::Value& d, std::map<std::string, int>& oddTimerPlayerMap)
{
    auto const s = "playerTimerId";
    oddTimerPlayerMap.clear();
    if (d.isMember(s)) {
        auto m = d[s];
        for (auto it = m.begin(); it != m.end(); ++it) {
            oddTimerPlayerMap[it.key().asString()] = it->asInt();
        }
    }
}

void GameMng::save()
{
    JsonSavable::saveToJsonFile(true);
}

Json::Value GameMng::createJsonForSaving()
{
    Json::Value sample, base;
    JsonSavable::loadFromJsonFile(jsonPath, sample, true);
    if (!sample.isObject()) { /// a file of another shape (a list, a number) is written anew
        sample = Json::Value(Json::objectValue);
    }

    if (!isTournament) {
        Json::Value tmp;
        std::string errorString;
        JsonSavable::loadFromJsonString(jsonGameMngString, tmp, errorString);
        if (!errorString.empty()) {
            std::cerr << "Error: GameMng::createJsonForSaving: " << errorString << std::endl;
        }
        Jsonable::merge(sample, tmp, JsonMerge::fillmissing);
    }

    /// base
    if (sample.isMember("base")) {
        base = sample["base"];
    }

    if (!isTournament) { }

    sample["base"] = base;

    /// openings
    sample["openings"] = bookMng.saveToJson();

    /// endgames
    {
        Json::Value endgames;
        auto s = "endgames";
        if (sample.isMember(s)) {
            endgames = sample[s];
        }

        endgames["mode"] = egtbMode;
        endgames["adjudicationmode"] = egtbdjudicationMode;
        endgames["allpurpose"] = egtbAllInOneMode;

        endgames["egtbtype"] = static_cast<int>(egtbSource);
        endgames["egtbpath"] = egtbPath; // syzygypath
        endgames["egtbadjudicationpath"] = egtbAdjudicationPath; // syzygyadjudicationpath

        sample[s] = endgames;
    }

    /// multi timers players
    saveJson_playerTimerId(sample, oddTimerPlayerMap);

    /// time control
    timeControllerRecord.saveToJson(sample);

    /// logs
    {
        Json::Value logs, logsEngine, logsPgn, logsResult;
        if (sample.isMember("logs")) {
            logs = sample["logs"];
            if (logs.isMember("pgn")) {
                logsPgn = logs["pgn"];
            }
            if (logs.isMember("engine")) {
                logsEngine = logs["engine"];
            }
            if (logs.isMember("result")) {
                logsResult = logs["result"];
            }
        }

        logs["mode"] = logMode;

        logsPgn["mode"] = pgnMode;
        logsPgn["path"] = pgnPath;

        logsPgn["one file"] = logPgnAllInOneMode;
        logsPgn["game title surfix"] = logPgnGameTitleSurfix;
        logsPgn["rich info"] = logPgnRichInfo;
        logs["pgn"] = logsPgn;

        logsResult["mode"] = logResultMode;
        logsResult["path"] = logResultPath;
        logs["result"] = logsResult;

        logsEngine["mode"] = logEngineMode;
        logsEngine["path"] = logEnginePath;
        logsEngine["one file"] = logEngineAllInOneMode;
        logsEngine["separate by sides"] = logEngineBySides;
        logsEngine["game title surfix"] = logEngineGameTitleSurfix;
        logsEngine["show time"] = logEngineShowTime;
        logs["engine"] = logsEngine;


        sample["logs"] = logs;
    }

    /// game adjudication
    {
        Json::Value a;
        a["mode"] = gameConfig.adjudicationMode;
        a["tablebase"] = gameConfig.adjudicationEgtbMode;
        a["draw if game length over"] = gameConfig.adjudicationMaxGameLength;
        a["tablebase max pieces"] = gameConfig.adjudicationMaxPieces;

        a["score draw mode"] = gameConfig.adjudicationDrawMode;
        a["score draw from ply"] = gameConfig.adjudicationDrawFromPly;
        a["score draw ply range"] = gameConfig.adjudicationDrawPlyRange;
        a["score draw score range"] = gameConfig.adjudicationDrawScoreRange;

        a["score resign mode"] = gameConfig.adjudicationScore_resign_mode;
        a["score resign score"] = gameConfig.adjudicationScore_resign_score;
        a["score resign ply range"] = gameConfig.adjudicationScore_resign_ply_range;
        a["score resign one side"] = gameConfig.adjudicationScore_resign_oneSide;

        a["score resign material"] = gameConfig.adjudicationLostMaterial;
        a["score resign material mode"] = static_cast<int>(gameConfig.adjudicationLostMaterialMode);

        sample["game adjudication"] = a;
    }

    /// overall options
    setupOverrideOptions(sample);

    /// Engine configurations
    if (!engineConfigJsonPath.empty()) {
        Json::Value a;
        a["update"] = false;
        a["path"] = engineConfigJsonPath;

        sample["engine configurations"] = a;
    }

    return sample;
}

/// for some purpose such as localnet game to analyse
void GameMng::addHapendedEvent(int idNumber,
                               std::function<void(const banksia::Game*, banksia::GameEvent,
                                                  const banksia::MoveFull&)>& happenedEventCallback)
{
    std::lock_guard<std::mutex> dolock(gameListMutex);

    for (auto&& game : gameList) {
        game->callback.addHapendedEvent(idNumber, happenedEventCallback);
    }
}

void GameMng::addScoreCallback(
        int idNumber,
        std::function<void(const banksia::Game*, int, banksia::EngineScoreType, int)>& engineScoreCallback)
{
    std::lock_guard<std::mutex> dolock(gameListMutex);

    for (auto&& game : gameList) {
        game->callback.addScoreCallback(idNumber, engineScoreCallback);
    }
}

void GameMng::removeHapendedEvent(int idNumber)
{
    std::lock_guard<std::mutex> dolock(gameListMutex);

    for (auto&& game : gameList) {
        game->callback.removeHapendedEvent(idNumber);
    }
}

void GameMng::removeCallbacks(int idNumber)
{
    std::lock_guard<std::mutex> dolock(gameListMutex);

    for (auto&& game : gameList) {
        game->callback.remove(idNumber);
    }
}

void GameMng::engineLog(const Game* game, const EngineLog& engineLog)
{
    if (!game || engineLog.line.empty() || !logMode || !logEngineMode || logEnginePath.empty()) {
        return;
    }

    std::ostringstream stringStream;

    auto gameIdx = game && isTournament ? game->getIdx() : -1;
    if (logEngineAllInOneMode && gameIdx >= 0) { // && gameConcurrency > 1) {
        stringStream << (gameIdx + 1) << ".";
    }

    if (logEngineShowTime) {
        /// HH:MM:SS.mmm: whole seconds could not show how long a move took (the
        /// time between "go" and "bestmove"), which is what a time loss turns on
        auto now = std::chrono::system_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
        auto tm = localtime_xp(std::chrono::system_clock::to_time_t(now));
        stringStream << std::put_time(&tm, "%H:%M:%S") << "." << std::setw(3) << std::setfill('0') << ms
                     << std::setfill(' ') << " ";
    }


    stringStream << engineLog.name;

    stringStream << (engineLog.logType == LogType::toEngine ? "< " : "> ") << engineLog.line;

    auto str = stringStream.str();

    if (logScreenEngineInOutMode) {
        printText(str);
    }

    /// "separate by sides": one log per side of the board. A line to or
    /// from an engine goes to that engine's side; Banksia's own lines go to both.
    std::vector<Side> sides { Side::none };
    if (logEngineBySides) {
        sides.clear();
        for (auto side : { Side::white, Side::black }) {
            const auto player = game->getPlayer(side);
            if (engineLog.logType == LogType::system || (player && player->getName() == engineLog.name)) {
                sides.push_back(side);
            }
        }
        if (sides.empty()) {
            sides = { Side::white, Side::black };
        }
    }

    for (auto forSide : sides) {
        auto path = createLogPath(logEnginePath, logEngineAllInOneMode, logEngineGameTitleSurfix, isTournament,
                                  false, game, forSide);

        if (!path.empty()) {
            std::lock_guard<std::mutex> dolock(logMutex);
            save2LogFile(path, str);
        }
    }
}


void GameMng::save2LogFile(const std::string& path, const std::string& str)
{
    append2TextFile(path, str);
}


std::string GameMng::createLogPath(std::string opath, bool onefile, bool usesurfix, bool includeGameIdx,
                                   bool includeGameResult, const Game* game, Side forSide)
{
    if (game == nullptr) return opath;
    if (onefile) {
        if (forSide == Side::none) return opath;
        /// One file per side: "logengine, white.txt".
        const auto slash = opath.find_last_of("/\\");
        const auto p = opath.rfind('.');
        const std::string s = ", " + side2String(forSide, false);
        return (p == std::string::npos || (slash != std::string::npos && p < slash))
                       ? opath + s
                       : opath.substr(0, p) + s + opath.substr(p);
    }

    std::string names[2] = { "*", "*" };
    for (auto sd = 0; sd < 2; ++sd) {
        auto side = static_cast<Side>(sd);
        auto player = game->getPlayer(side);
        if (player) {
            auto s = player->getName();
            if (player->isHuman()) {
                s = Human::getPureHumanName(s);
            }
            names[sd] = s;
        }
    }

    Result result;
    if (game->board) {
        result = game->board->result;
    }

    return createLogPath(opath, onefile, usesurfix, includeGameIdx, game->getIdx(), names[W], names[B],
                         result, includeGameResult, forSide);
}


/// Make a string safe to use inside a file name.
///
/// The per-game suffix is built from the players' names and the result, and a
/// drawn game's result is "1/2-1/2". Its slash turned the suffix into a
/// directory that does not exist, so the file could not be opened and the game
/// was silently not written: with per-game PGN files named by result, every draw
/// was lost. Engine names can carry the same characters ("Engine 1.0/NNUE").
static std::string fileNameSafe(std::string s)
{
    const std::string draw = "1/2-1/2";
    for (auto p = s.find(draw); p != std::string::npos; p = s.find(draw, p)) {
        s.replace(p, draw.size(), "draw");
    }
    for (auto&& ch : s) {
        switch (ch) {
            case '/':
            case '\\':
            case ':':
            case '*':
            case '?':
            case '"':
            case '<':
            case '>':
            case '|':
                ch = '_';
                break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20) {
                    ch = '_';
                }
                break;
        }
    }
    return s;
}

std::string GameMng::createLogPath(std::string opath, [[maybe_unused]] bool onefile, bool usesurfix,
                                   bool includeGameIdx, int gameIdx, const std::string& whiteName,
                                   const std::string& blackName, Result result, bool includeGameResult,
                                   Side forSide)
{
    std::string s = (usesurfix ? ", " : "-");

    if (includeGameIdx) {
        s += std::to_string(gameIdx + 1) + ")";
        if (usesurfix) {
            s += " ";
        }
    }

    if (usesurfix) {
        s += Game::getGameTitleString(whiteName, blackName, result, includeGameResult);
    }

    if (forSide != Side::none) {
        s += ", " + side2String(forSide, false);
    }

    s = fileNameSafe(s);

    /// The extension is the last dot of the file name, not of the whole path: a
    /// dot in a folder name ("~/runs/v1.2/games") must not receive the suffix.
    const auto slash = opath.find_last_of("/\\");
    const auto p = opath.rfind('.');
    if (p == std::string::npos || (slash != std::string::npos && p < slash)) {
        opath += s;
    } else {
        opath = opath.substr(0, p) + s + opath.substr(p);
    }
    return opath;
}


bool GameMng::append2TextFile(const std::string& path, const std::string& str)
{
    ensureParentDirExists(path);
#if (defined(_WIN32) || defined(_WIN64))
    std::ofstream ofs(fsPath(path), std::ios_base::out | std::ios_base::app);
#else
    std::ofstream ofs(path, std::ios_base::out | std::ios_base::app);
#endif

    ofs << str << std::endl;
    ofs.close();

    /// A game that cannot be written must not vanish without a word -- that is
    /// how the lost draws above went unnoticed. Say so once per path.
    if (!ofs) {
        reportWriteFailure(path);
        return false;
    }
    return true;
}

void GameMng::reportWriteFailure(const std::string& path)
{
    static std::mutex mutex;
    static std::set<std::string> reported;
    std::lock_guard<std::mutex> dolock(mutex);
    if (reported.insert(path).second) {
        std::cerr << "Error: cannot write to '" << path << "'" << std::endl;
    }
}

bool GameMng::save2TextFile(const std::string& path, const std::string& str)
{
    ensureParentDirExists(path);
#if (defined(_WIN32) || defined(_WIN64))
    std::ofstream ofs(fsPath(path));
#else
    std::ofstream ofs(path);
#endif

    ofs << str << std::endl;
    ofs.close();
    return static_cast<bool>(ofs);
}


void GameMng::shutdown()
{
    stopTicking();
    playerMng.shutdown();
}

void GameMng::removeAllGames()
{
    std::lock_guard<std::mutex> dolock(gameListMutex);
    for (auto&& game : gameList) {
        if (game->getState() < GameState::stopped) {
            game->setState(GameState::stopped);
        }
    }
}


const std::string jsonGameMngString
        = "{\n"
          "    \"base\" :\n"
          "    {\n"
          "        \"concurrency\" : 2,\n"
          "        \"event\" : \"Computer event\",\n"
          "        \"games per pair\" : 2,\n"
          "        \"swap pair sides\" : true,\n"
          "        \"guide\" : \"type: roundrobin, knockout, swiss; event, site for PGN tags; shuffle: "
          "random players for roundrobin or swiss\",\n"
          "        \"ponder\" : false,\n"
          "        \"resumable\" : true,\n"
          "        \"shuffle players\" : false,\n"
          "        \"site\" : \"Somewhere on Earth\",\n"
          "        \"swiss rounds\" : 6,\n"
          "        \"type\" : \"roundrobin\"\n"
          "    },\n"
          "    \"engine configurations\" :\n"
          "    {\n"
          "        \"path\" : \"\",\n"
          "        \"update\" : false\n"
          "    },\n"
          "    \"game adjudication\" :\n"
          "    {\n"
          "        \"mode\" : false,\n"
          "        \"tablebase\" : true,\n"
          "        \"draw if game length over\" : 0,\n"
          "        \"resign score\" : 0\n"
          "    },\n"
          "    \"logs\" :\n"
          "    {\n"
          "        \"engine\" :\n"
          "        {\n"
          "            \"game title surfix\" : true,\n"
          "            \"guide\" : \"one file: if false, games are stored in multi files using game indexes "
          "as surfix; game title surfix: use players names, results for file name surfix, affective only "
          "when 'one file' is false; separate by sides: each side has different logs\",\n"
          "            \"mode\" : true,\n"
          "            \"one file\" : true,\n"
          "            \"path\" : \"\",\n"
          "            \"separate by sides\" : false,\n"
          "            \"show time\" : true\n"
          "        }\n"
          "    },\n"
          "    \"openings\" :\n"
          "    {\n"
          "        \"base\" :\n"
          "        {\n"
          "            \"guide\" : \"seed for random, -1 completely random; select types: samepair: same "
          "opening for a pair, same2gamepair: same opening for 2 swapped-sides games of a pair, allnew: all "
          "games use different openings, allone: all games use one opening, from 'allone fen' or 'allone san "
          "moves' or books\",\n"
          "            \"seed\" : -1,\n"
          "            \"select type\" : \"allnew\"\n"
          "        },\n"
          "        \"books\" :\n"
          "        [\n"
          "            {\n"
          "                \"guide\" : \"maxply: ply to play; top100: percents of top moves (for a given "
          "position) to select ranndomly an opening move, 0 is always the best\",\n"
          "                \"maxply\" : 12,\n"
          "                \"mode\" : false,\n"
          "                \"path\" : \"\",\n"
          "                \"top100\" : 20,\n"
          "                \"type\" : \"polyglot\"\n"
          "            }\n"
          "        ]\n"
          "    },\n"
          "    \"endgames\" : {\n"
          "        \"guide\" : \"egtbpath used for both 'overall options' and 'game adjudication'\",\n"
          "        \"mode\" : true,\n"
          "        \"bubble\" : true,\n"
          "        \"egtbpath\" : \"\"\n"
          "    },\n"
          "    \"overall options\" :\n"
          "    {\n"
          "        \"base\" :\n"
          "        {\n"
          "            \"guide\" : \"threads (cores), memory (hash), egtbpath (from endgames) will overwrite "
          "for any relative options (both UCI and Winboard), memory in MB, set zero/empty to disable them; "
          "options will relplace engines' options which are same names and types, 'value' is the most "
          "important, others ignored; to avoid some options from specific engines being overridden, add and "
          "set field 'overridable' to false for them\",\n"
          "            \"mode\" : true,\n"
          "            \"threads\" : 1,\n"
          "            \"memory\" : 64,\n"
          "            \"egtb mode\" : true\n"
          "        }\n"
          "    },\n"
          "    \"time control\" :\n"
          "    {\n"
          "        \"guide\" : \"unit's second; time: could be a real number (e.g. 6.5 for 6.5s) or a string "
          "(e.g. '2:10:30' for 2h 20m 30s); mode: standard, infinite, depth, movetime; margin: an extra "
          "delay time before checking if time's over\",\n"
          "        \"increment\" : 1.0,\n"
          "        \"margin\" : 5.0,\n"
          "        \"mode\" : \"standard\",\n"
          "        \"moves\" : 40,\n"
          "        \"time\" : 300\n"
          "    }\n"
          "}";
