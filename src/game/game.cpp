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

#include <atomic>
#include <iostream>
#include <iomanip>
#include <ctime>

#include "game.h"
#include "base/rng.h"
#include "player/engine.h"

#include "mng/tourmng.h"
#include "mng/playermng.h"

#ifdef _CHESS_
#include "chess/chess.h"
#include "chess/chess960.h"
#endif

#ifdef _XIANGQI_
#include "xq/jieqiboard.h"
#include "xq/xq.h"
#endif


using namespace banksia;

extern PlayerMng playerMng;

Game::Game() : idNumber(nextUniqueId())
{
    state = GameState::none;
    players[0] = players[1] = nullptr;
    board = createBoard(chessVariant);
}

Game::Game(ChessVariant variant, int idx, int idNumber, Player* playerW, Player* playerB,
           const TimeControllerRecord& timeControllerRecord, int timerId0, int timerId1,
           const GameConfig& gameConfig, const GameCallback& _gameCallback)
    : idNumber(idNumber), idx(idx), state(GameState::none), gameConfig(gameConfig)
{
    board = createBoard(variant);

    /// Jieqi: give this game its own generator for drawing revelations, seeded
    /// from the tournament's seed and the game's index.
    ///
    /// Two things follow. A run repeats from its seed at any concurrency, which
    /// the shared generator could not manage -- games drew from it in thread
    /// order. And the two games of a colour-swapped pair are seeded alike, so
    /// both engines meet the same sequence of reveals with the colours
    /// reversed. That is what makes a pair comparable: reveal luck is far and
    /// away the largest source of variance in a jieqi match, and pairing
    /// cancels it rather than averaging it away over hundreds of games.
    ///
    /// idx / 2 is the pair, which holds for the usual two-games-per-pairing
    /// arrangement. With an odd games-per-pair it groups games that are not
    /// colour reverses of each other -- harmless, since they are still
    /// reproducible, but the variance reduction is lost.
#ifdef _XIANGQI_
    if (board && variant == ChessVariant::jieqi && idx >= 0) {
        auto pair = static_cast<uint64_t>(idx / 2);
        static_cast<JieqiBoard*>(board)->seedRevealRng(uint64_t(currentRngSeed()) * 0x9E3779B97F4A7C15ULL + pair);
    }
#endif
    players[0] = players[1] = nullptr;
    setCallback(_gameCallback);

    players[W] = playerW;
    players[B] = playerB;

    playerId2ColorMap[playerW->idNumber] = playerW->getColor();
    playerId2ColorMap[playerB->idNumber] = playerB->getColor();

    set(timeControllerRecord, timerId0, timerId1);
}

Game::~Game()
{
    assert(players[0] == nullptr && players[1] == nullptr);

    if (board) {
        delete board;
        board = nullptr;
    }
}

void Game::standardiseVariant(ChessVariant& variant)
{
    switch (variant) {
#ifdef _XIANGQI_
        case ChessVariant::xq:
#endif

#ifdef _XIANGQI_
        case ChessVariant::jieqi:
            return;
#endif

#ifdef _CHESS_
        case ChessVariant::standard:
        case ChessVariant::chess960:
            return;
#endif
        default:
            break;
    }

#ifdef _CHESS_
    variant = ChessVariant::standard;
#else
    variant = ChessVariant::xq;
#endif
}

BoardCore* Game::createBoard(ChessVariant variant)
{
    switch (variant) {
#ifdef _XIANGQI_
        case ChessVariant::xq:
            return new XqBoard();

        /// Jieqi is xiangqi with covered pieces. It shares the 90-point board and
        /// almost all of the move generation, but not all of it: revealing a
        /// covered piece is a move with a promotion, and XqBoard::gen_addMove()
        /// emits a plain move with no promotion at all. JieqiBoard supplies that,
        /// and the make/take-back bookkeeping the piece counts need with it.
        case ChessVariant::jieqi:
            return new JieqiBoard();
#endif

#ifdef _CHESS_
        case ChessVariant::standard:
            return new ChessBoard();

        default:
        case ChessVariant::chess960:
            return new ChessBoard960();
#endif

#ifndef _CHESS_
        default:
            break;
#endif
    }
    return nullptr;
}

BoardCore* Game::createBoard(const BoardCore* oboard)
{
    switch (oboard->variant) {
#ifdef _XIANGQI_
        case ChessVariant::xq:
            return new XqBoard(*static_cast<const XqBoard*>(oboard));

        /// Cloning from a jieqi board must produce a JieqiBoard, not an
        /// XqBoard: JieqiBoard::_make()/_takeBack()/canLocatePiece()/
        /// gen_addMove() are what let a covered man move and reveal
        /// correctly, and none of that runs on a plain XqBoard even when its
        /// data was copied from one. This case fell into the xq one above
        /// (jieqi shared it) and produced a silently sliced board wherever
        /// this overload was used
        case ChessVariant::jieqi:
            return new JieqiBoard(*static_cast<const JieqiBoard*>(oboard));
#endif

#ifdef _CHESS_
        case ChessVariant::standard:
            return new ChessBoard(*static_cast<const ChessBoard*>(oboard));
        case ChessVariant::chess960:
            return new ChessBoard960(*static_cast<const ChessBoard960*>(oboard));
#endif

        default:
            break;
    }
    return nullptr;
}

BoardCore* Game::cloneBoardFrom(const BoardCore* oboard)
{
    assert(oboard);
    auto board = createBoard(oboard->variant);
    cloneBoardFrom(board, oboard);
    return board;
}

BoardCore* Game::cloneBoardFrom(BoardCore* inboard, const BoardCore* oboard)
{
    assert(oboard);

    if (inboard && inboard->variant != oboard->variant) {
        delete inboard;
        inboard = nullptr;
    }

    if (!inboard) {
        inboard = createBoard(oboard->variant);
    }

    inboard->clone(oboard);

    return inboard;
}


BoardCore* Game::cloneTheBoard() const
{
    assert(board);
    return cloneBoardFrom(board);
}

BoardCore* Game::cloneTheBoard(BoardCore* inboard) const
{
    assert(board);
    auto newBoard = cloneBoardFrom(inboard, board);
    return newBoard;
}

bool Game::updateVariant(banksia::ChessVariant variant)
{
    if (board->variant == variant) {
        return false;
    }

    delete board;
    board = createBoard(variant);
    assert(board);

    for (auto sd = 0; sd < 2; ++sd) {
        if (players[sd]) {
            players[sd]->updateVariant(variant);
        }
    }

    return true;
}

bool Game::isValid() const
{
    return players[0] && players[0]->isValid() && players[1] && players[1]->isValid();
}

static const std::string gameStateStrings[]
        = { "none",   "begin", "ready", "reset", "pausing", "playing", "stopped", // playing
            "ending", "ended", // last work to remove
            "",       "" };

std::string Game::getStateName() const
{
    auto k = static_cast<int>(getState());
    return gameStateStrings[k];
}

std::string Game::toString() const
{
    std::ostringstream stringStream;
    stringStream << "idNumber: " << idNumber << ", " << getGameTitleString() << ", state: " << getStateName();
    return stringStream.str();
}


void Game::setState(GameState st)
{
    if (state == st) {
        return;
    }
    state = st;

    callback.hasEvent(this, GameEvent::stateChanged, MoveFull::illegalMove);
}

void Game::setStartup(const std::string& _startFen, const std::vector<Hist>& _startMoves)
{
    startFen = _startFen;
    startMoves = _startMoves;
}

int Game::getIdx() const
{
    return idx;
}

void Game::set(const TimeControllerRecord& timeControllerRecord, int multiTimerId_white,
               int multiTimerId_black)
{
    setupGameTimer(gameTimeController, timeControllerRecord, multiTimerId_white, multiTimerId_black);
    attachPlayer(players[W], Side::white);
    attachPlayer(players[B], Side::black);
}

void Game::setupGameTimer(GameTimeController& gameTimeController,
                          const TimeControllerRecord& timeControllerRecord, int multiTimerId_white,
                          int multiTimerId_black)
{
    for (auto sd = 0; sd < 2; ++sd) {
        auto side = static_cast<Side>(sd);
        if (timeControllerRecord.tcType != TcType::normal && !timeControllerRecord.multiTcVec.empty()) {
            int idx;

            if (timeControllerRecord.tcType == TcType::multitimers) {
                idx = sd == W ? multiTimerId_white : multiTimerId_black;
            } else {
                idx = sd == W ? 0 : 1; // armageddon
            }
            if (idx < 0 || idx >= static_cast<int>(timeControllerRecord.multiTcVec.size())) {
                idx = 0;
            }
            gameTimeController.createFrom(timeControllerRecord.multiTcVec.at(idx), side);
            continue;
        }
        gameTimeController.createFrom(timeControllerRecord.tc, side);
    }
}

void Game::addCallback(const GameCallback& _callback)
{
    callback.addFrom(_callback);
}

void Game::setCallback(const GameCallback& _callback)
{
    callback.cloneFrom(_callback);
    callback.game = this;
    callback.cloneBoard = [=, this](BoardCore* theboard, PlayerPurpose /*purpose*/) -> BoardCore* {
        return cloneTheBoard(theboard);
    };
}

void Game::changePlayer(Player* player, Side side)
{
    if (player == nullptr || (side != Side::white && side != Side::black)) return;
    attachPlayer(player, side);
}

void Game::attachPlayer(Player* player, Side side)
{
    if (player == nullptr || (side != Side::white && side != Side::black)) {
        assert(false);
        return;
    }
    auto sd = static_cast<int>(side);

    players[sd] = player;
    _attachPlayer(player, side);
}

void Game::_attachPlayer(Player* player, Side side)
{
    assert(board && player);
    player->attach(
            board->variant, &gameTimeController,
            [=, this](bool isEngine, const Move& move, const std::string& moveString, double timeConsumed,
                      int wtime, int btime, EngineComputingState state) {
                moveFromPlayer(isEngine, move, moveString, side, state, timeConsumed, wtime, btime);
            },
            &callback);

    checkGPUEngines();
    playerId2ColorMap[player->idNumber] = player->getColor();

    /// update idNumber (for colors)
    if (board) {
        updatePlayerIds();
    }
}

void Game::updatePlayerIds()
{
    if (!board) {
        return;
    }
    auto n = board->getHistListSize();
    if (n == 0) {
        return;
    }
    int idPlayers[2] = { -1, -1 };
    if (players[0]) idPlayers[0] = players[0]->idNumber;
    if (players[1]) idPlayers[1] = players[1]->idNumber;

    for (auto i = 0; i < n; ++i) {
        auto hist = board->_getHistPointerAt(i);
        assert(hist);
        if (hist->esVec.empty()) continue;
        auto idNumber = idPlayers[static_cast<int>(hist->move.piece.side)];
        if (idNumber < 0) continue;

        for (auto&& es : hist->esVec) {
            es.idNumber = idNumber;
        }
    }
}

Player* Game::deattachPlayer(Side side)
{
    auto sd = static_cast<int>(side);
    auto player = players[sd];
    players[sd] = nullptr;
    if (player) {
        player->deattach();
    }

    checkGPUEngines();
    return player;
}

void Game::checkGPUEngines()
{
    isGPU = (players[0] && players[0]->isGPUEngine()) || (players[1] && players[1]->isGPUEngine());
}

bool Game::hasPlayer(const Player* player) const
{
    return player && getPlayerByIdNumber(player->idNumber) != nullptr;
}

Side Game::getPlayerSideByIdNumber(int playerIdNumber) const
{
    for (auto sd = 0; sd < 2; ++sd) {
        if (players[sd] && players[sd]->equalId(playerIdNumber)) {
            return static_cast<Side>(sd);
        }
    }

    return board->side;
}


Player* Game::getPlayerByIdNumber(int playerIdNumber) const
{
    for (auto sd = 0; sd < 2; ++sd) {
        if (players[sd] && players[sd]->equalId(playerIdNumber)) {
            return players[sd];
        }
    }

    return nullptr;
}

int Game::remotePlayerCount() const
{
    auto cnt = 0;

    for (auto sd = 0; sd < 2; sd++) {
        auto player = getPlayer(static_cast<banksia::Side>(sd));
        if (player && player->isRemote()) {
            cnt++;
        }
    }

    return cnt;
}

void Game::kickStart()
{
    {
        for (auto sd = 0; sd < 2; sd++) {
            /// Some engines may crash immediately
            try {
                if (players[sd] && players[sd]->getState() <= PlayerState::playing) {
                    players[sd]->kickStart();
                }
            } catch (std::exception& e) {
                std::cerr << "Exception caught in Game::kickStart: " << e.what() << std::endl;
            }
        }
    }
    setState(GameState::begin);
}

void Game::probeMap_clear()
{
    std::lock_guard<std::mutex> lock(probeMapMutex);
    probeMap.clear();
}

void Game::probeMap_clear(const Book* book)
{
    assert(book);
    std::lock_guard<std::mutex> lock(probeMapMutex);
    auto it = probeMap.find(book);
    if (it != probeMap.end()) {
        it->second.clear();
    }
}

void Game::probeMap_set(Book* book, const std::vector<BookMove>& vec)
{
    assert(book);
    std::lock_guard<std::mutex> lock(probeMapMutex);
    probeMap[book] = vec;
}

std::vector<BookMove> Game::probeMap_get(const Book* book) const
{
    assert(book);
    std::lock_guard<std::mutex> lock(probeMapMutex);
    auto it = probeMap.find(book);
    return it == probeMap.end() ? std::vector<BookMove>() : it->second;
}

void Game::newGame(NewGameType newGameType)
{
    /// An opening position comes from a book, an EPD/PGN file or the command line, so it is user
    /// input. newGame() reports whether the board could take it; an impossible position (a xiangqi
    /// FEN with three Advisors, say) starts from the normal position instead.
    if (!board->newGame(startFen, startMoves, true)) {
        systemLog("Error: the opening position is not valid, starting from the initial position: "
                  + (startFen.empty() ? std::string("(startpos)") : startFen));
        startFen.clear();
        startMoves.clear();
        board->newGame(startFen, startMoves, true);
    }
    startFen = board->getStartingFen();

    /// Jieqi: shuffle the covered men now, rather than drawing each identity at
    /// the moment it is revealed. Equivalent as far as either engine can tell,
    /// and it is what the rules describe -- but it also means the two games of
    /// a seeded pair share the hidden board, not merely a stream of random
    /// numbers. They diverge at the first move, so the stream alone bought
    /// almost nothing.
#ifdef _XIANGQI_
    if (board->variant == ChessVariant::jieqi) {
        static_cast<JieqiBoard*>(board)->assignReveals();
    }
#endif

    if (!startMoves.empty()) {
        if (newGameType == NewGameType::withOpening) {
            board->_getLastHistPointer()->comment = "End of opening";
        }

        updatePlayerIds();
    }
}

void Game::resetGame(std::string _startFen, std::vector<Hist> _startMoves)
{
    startFen = _startFen;
    startMoves = _startMoves;

    std::lock_guard<std::mutex> dolock(resetMutex);
    setState(GameState::reset);

    newGame(NewGameType::normal);

    // An engine still thinking (or pondering) about the old position is told to stop.
    for (auto sd = 0; sd < 2; sd++) {
        auto plr = players[sd];
        if (!plr || !plr->isEngine()) {
            continue;
        }
        auto engine = static_cast<Engine*>(plr);
        if (engine->computingState == EngineComputingState::thinking
            || engine->computingState == EngineComputingState::pondering) {
            engine->stop();
        }
    }
}

void Game::newGameForPlayers()
{
    gameTimeController.setupClocksBeforeThinking(board->side, 0);
    assert(gameTimeController.isValid());

    for (auto i = 0; i < 2; i++) {
        if (players[i]) {
            players[i]->newGame();
            players[i]->updateBoard();
        }
    }
}

bool Game::isTimeControlInfinite() const
{
    return gameTimeController.getTimeController(board->side).mode == TimeControlMode::infinite;
}

void Game::startThinking()
{
    assert(board->isValid());

    gameTimeController.setupClocksBeforeThinking(board->side, int(board->getHistListSize()));


    auto sd = static_cast<int>(board->side);

    players[1 - sd]->goPonder();
    players[sd]->go();
}

void Game::pause()
{
    if (getState() == GameState::playing) {
        gameTimeController.storeCurrentMoveTimeConsumed();
    }
    setState(GameState::pausing);
    stop();
}

void Game::stop()
{
    for (auto sd = 0; sd < 2; sd++) {
        if (!players[sd]) continue;
        players[sd]->stopThinking();
    }
}

bool Game::isPausing() const
{
    return getState() == GameState::pausing;
}

bool Game::isPlaying() const
{
    return getState() == GameState::playing;
}

void Game::flipPause()
{
    auto st = getState();
    if (st < GameState::ready || st > GameState::playing) {
        return;
    }

    auto nst = st == GameState::pausing ? GameState::playing : GameState::pausing;
    setState(nst);

    if (nst == GameState::pausing) {
        if (st == GameState::playing) {
            gameTimeController.storeCurrentMoveTimeConsumed();
        }
    } else {
        gameTimeController.startMoveTimeClock();
    }

    stop();

    if (nst == GameState::playing) {
        startThinking();
    }
}

bool Game::takeBack()
{
    if (board->getHistListSize() == 0) {
        return false;
    }

    auto st = getState();
    if (st == GameState::ready || st == GameState::playing) {
        flipPause();
    } else {
        setState(GameState::playing);
    }

    board->takeBack();
    players[0]->takeBack();
    players[1]->takeBack();
    board->result.reset();
    return true;
}

void Game::updateComputingInfo(Hist& hist, Player* player, double timeConsumed) const
{
    auto elapsedInMillisecond = std::max(0, static_cast<int>(timeConsumed * 1000));

    hist.esVec.clear();

    auto es = player->getEs();
    assert(es.idNumber >= 0 && es.idNumber == player->idNumber);
    es.elapsedInMillisecond = elapsedInMillisecond;
    hist.esVec.push_back(es);
}

/// wtime, btime in milli second (1/1000s)
void Game::moveFromPlayer(bool byEngine, const Move& move, const std::string& moveString, Side playerSide,
                          EngineComputingState oldState, double timeConsumed, int wtime, int btime)
{
    if (state >= GameState::stopped) {
        return;
    }

    if (byEngine) {
        if (state == GameState::pausing) {
            return;
        }

        if (isTimeControlInfinite()) {
            if (isGameOver()) {
                return;
            }

            setState(GameState::playing);

            auto ok = true;
            /// tricky here, in analyse mode player can in any side, don't re-computing old position
            if (move.isValid() && board->isPositionValid(move.from)) {
                auto movePiece = board->getPiece(move.from);
                ok = movePiece.isEmpty() || board->side != movePiece.side;
            }

            if (ok) {
                startThinking();
            }
            return;
        }

        if (board->side != playerSide) {
            return;
        }

    } else {
        if (state != GameState::playing && (state < GameState::playing || !isGameOver())) {
            setState(GameState::playing);
        }
    }

    /// avoid conflicting between this function and one called by tickWork
    if (state != GameState::playing || board->side != playerSide || (canRuleTheGame() && checkTimeOver())) {
        systemLog("TimeOver for " + board->toString(move));
        return;
    }

    criticalMutex.lock();

    assert(board->side == playerSide);
    auto makingSd = static_cast<int>(board->side);

    if (!byEngine || oldState == EngineComputingState::thinking) {
        if (make(move, moveString)) {
            /// Moves null, none still comes here, just return, do nothing
            if (!move.isValid()) {
                criticalMutex.unlock();
                return;
            }
            assert(board->side != playerSide);
            assert(board->isHashKeyValid());

            auto lastHist = board->_getLastHistPointer();
            assert(lastHist);

            auto player = players[makingSd];
            updateComputingInfo(*lastHist, player, timeConsumed);

            assert(board->isEngineScoreValid());

            probeMap_clear();

            gameTimeController.udateClockAfterMove(lastHist->move.piece.side, int(board->getHistListSize()),
                                                   timeConsumed, wtime, btime);

            criticalMutex.unlock();

            /// Rule the game
            if (!isGameOver() && canRuleTheGame()) {
                auto result = board->rule();
                if (!result.isNone()) {
                    gameOver(result);
                } else
                    // adjudicate
                    if (gameConfig.adjudicationMode && canAdjudicateTheGame()) {
                        adjudicateGame([=, this]() {
                            callback.hasEvent(this, GameEvent::moveMade, lastHist->move);

                            if (!isGameOver()) {
                                /// For next move
                                startThinking();
                            }
                        });

                        return;
                    }
            }

            callback.hasEvent(this, GameEvent::moveMade, lastHist->move);

            if (!isGameOver()) {
                /// For next move
                startThinking();
            }
            return;
        }

        /// Illegal move
        if (!isGameOver()) {
            /// Illegal move, ruled as a loss
            Result result;
            result.result = playerSide == Side::white ? ResultType::loss : ResultType::win;
            result.reason = ReasonType::illegalmove;
            gameOver(result);
        }
    } else if (oldState == EngineComputingState::pondering) { /// missed ponderhit, stop called
        criticalMutex.unlock();
        players[makingSd]->go();
        return;
    }

    criticalMutex.unlock();
}

bool Game::canRuleTheGame() const
{
    return canAdjudicateTheGame();
}

bool Game::canAdjudicateTheGame() const
{
    return true;
}

bool Game::adjudicateGame(std::function<void(void)> completedWork)
{
    assert(gameConfig.adjudicationMode);

    additionalTime = 0;
    Result result;

    if (gameConfig.adjudicationMaxGameLength > 0
        && static_cast<int>(board->getHistListSize()) >= gameConfig.adjudicationMaxGameLength) {
        result = Result(ResultType::draw, ReasonType::adjudication_length);
    } else if (gameConfig.adjudicationEgtbMode && GameMng::egtbdjudicationMode) {
        bool tberror;
        result = board->probeEgtb(gameConfig.adjudicationMaxPieces, tberror);
        if (result.isNone() && tberror
            && !board->getLastHist().cap.isEmpty()) { /// make message only for capture moves to avoid too many
            systemLog("Error: unable to probe tablebase, position invalid, illegal or not in the tablebase");
        }
    }

    if (result.isNone()) {
        if (gameConfig.adjudicationDrawMode && result.isNone() && gameConfig.adjudicationDrawPlyRange > 0) {
            result = board->adjudicationDraw(false, // oneSide only
                                             gameConfig.adjudicationDrawFromPly,
                                             gameConfig.adjudicationDrawPlyRange,
                                             gameConfig.adjudicationDrawScoreRange);
        }

        if (gameConfig.adjudicationScore_resign_mode && result.isNone()) {
            auto resign = gameConfig.adjudicationScore_resign_ply_range > 0
                          && gameConfig.adjudicationScore_resign_score < 0;
            if (gameConfig.adjudicationLostMaterialMode == AdjudicationLostMaterialMode::and_
                || gameConfig.adjudicationLostMaterialMode == AdjudicationLostMaterialMode::or_) {
                auto ok = -board->getRawMaterialScore() >= gameConfig.adjudicationLostMaterial;
                if (gameConfig.adjudicationLostMaterialMode == AdjudicationLostMaterialMode::and_) {
                    resign = resign && ok;
                } else {
                    resign = resign || ok;
                }
            }
            if (resign) {
                result = board->adjudicationScoreResign(gameConfig.adjudicationScore_resign_oneSide,
                                                        gameConfig.adjudicationScore_resign_ply_range,
                                                        gameConfig.adjudicationScore_resign_score);
            }
        }
    }

    /// An online tablebase lookup. The host supplies adjudicationFunc; a
    /// console run never does.
    if (gameConfig.adjudicationEgtbMode && result.isNone() && completedWork && callback.adjudicationFunc) {
        additionalTime = 1000 * 10; /// 10s
        callback.adjudicationFunc(board, [=, this](Result result) {
            if (!result.isNone()) {
                gameOver(result);
            }
            completedWork();
            additionalTime = 0;
        });
        return true;
    }

    auto r = false;
    if (!result.isNone()) {
        gameOver(result);
        r = true;
    }

    if (completedWork) {
        completedWork();
    }
    return r;
}


bool Game::make(const Move& move, const std::string& moveString)
{
    [[maybe_unused]] auto theSide = board->side;

    /// Jieqi: a covered man's identity was fixed by the shuffle, so revealing
    /// it is a discovery and not a choice. An engine may name a type in its
    /// bestmove -- the notation carries one, "b9c7c" -- but it has no standing
    /// to decide, and an engine that always claimed "chariot" would otherwise
    /// get chariots. Drop the claim and let the board draw from the bag.
    auto promotion = move.promotion;
    if (board->variant == ChessVariant::jieqi) {
        /// The reveal is the arbiter's to draw, not the mover's -- so an engine's
        /// claimed type is dropped and the bag is consulted in _checkMake(). The
        /// one exception is a human who deliberately picked the identity in a
        /// GUI's reveal dialog: that choice is honoured, provided it is a valid
        /// bag type and the mover really is a human. Engines (and so every
        /// tournament game run here) always fall through to the draw, unchanged.
        auto sd = static_cast<int>(theSide);
        const bool humanChoice = players[sd] && players[sd]->isHuman()
                                 && promotion > KING && promotion < COVERXQ;
        if (!humanChoice) {
            promotion = EMPTY;
        }
    }

    bool r;
    {
        assert(board->isHashKeyValid());
        r = board->checkMake(move.from, move.dest, promotion);
        assert(board->isHashKeyValid());
    }
    if (r) {
        assert(Move::isValidPromotion(move.promotion));
        assert(theSide != board->side);
        assert(board->isValid());

        auto sanMoveString = board->getLastHist().sanString;
        auto sd = static_cast<int>(board->side);
        players[1 - sd]->onMoveMade(move);
        players[sd]->oppositeMadeMove(move, sanMoveString);

        return true;
    }

    /// illegal moves
    /// null/none
    if (moveString.find("null") != std::string::npos || moveString.find("0000") != std::string::npos
        || moveString.find("none") != std::string::npos) {
        return true;
    }

    auto playerName = players[static_cast<int>(board->side)]->getName();
    std::string msg = "Illegal move " + moveString + " from " + playerName;

#ifdef _XIANGQI_
    /// A xiangqi engine whose ranks are numbered the other way round loses
    /// every game exactly here, and "Illegal move b1c3" on its own says
    /// nothing about why. Fairy-Stockfish is the live example: it answers to
    /// both UCI and UCCI and names squares a1-i10 in the first, a0-i9 in the
    /// second, so the same binary needs a different rankfrom1 depending on
    /// which protocol it was told to speak. Whichever numbering we just used,
    /// if the other one reads this move as legal then that is the problem --
    /// so say it, instead of leaving a scoreline of illegal-move losses.
    for (auto rankFrom1 : { false, true }) {
        MoveFormat mf;
        mf.rankFrom1 = rankFrom1;
        const auto m = board->moveFromString_coordinate(moveString, mf);
        if (m.isValid() && board->isLegalMove(m.from, m.dest, m.promotion)) {
            msg += "\n  That move is legal when ranks are numbered "
                   + std::string(rankFrom1 ? "1-10" : "0-9")
                   + ": the engine is being read with the wrong notation."
                     "\n  Give it rankfrom1="
                   + std::string(rankFrom1 ? "true" : "false")
                   + ", or re-run -u so the notation is detected against the"
                     " protocol it will actually play.";
            break;
        }
    }
#endif

    /// One line on stderr says what happened and where.
    std::cerr << "Game " << (getIdx() + 1) << ": " << msg << " (position " << board->getFen() << ")"
              << std::endl;

    systemLog(msg);

    gameOver(BoardCore::xSide(board->side), ReasonType::illegalmove);
    return false;
}


void Game::gameOver(Side winner, ReasonType reasonType)
{
    Result result(winner == Side::white ? ResultType::win : ResultType::loss, reasonType);
    gameOver(result);
}


void Game::gameOver(const Result& result)
{
    for (auto sd = 0; sd < 2; sd++) {
        if (players[sd]) {
            players[sd]->stopThinking();
        }
    }

    if (board->result.isNone()) {
        board->result = result;
    }

    if (getState() < GameState::stopped) {
        setState(GameState::stopped);
    }

    callback.hasEvent(this, GameEvent::gameOver, MoveFull::illegalMove);
}

bool Game::canGamePlay() const
{
    return board && state <= GameState::playing;
}

bool Game::isGameOver() const
{
    return board && !board->result.isNone();
}

Player* Game::getPlayer(Side side)
{
    /// the side maybe queried when the board is being changed
    auto sd = std::max(0, std::min(1, static_cast<int>(side)));
    return players[sd];
}

const Player* Game::getPlayer(Side side) const
{
    /// the side maybe queried when the board is being changed
    assert(side == Side::white || side == Side::black);
    auto sd = std::max(0, std::min(1, static_cast<int>(side)));
    return players[sd];
}

Player* Game::playerToMove()
{
    return getPlayer(board->side);
}

bool Game::isThereRemotePlayer() const
{
    for (auto sd = 0; sd < 2; ++sd) {
        if (players[sd] && players[sd]->isRemote()) {
            return true;
        }
    }

    return false;
}

std::string Game::getGameTitleString(bool includeResult) const
{
    std::string names[2] = { "*", "*" };
    for (auto sd = 0; sd < 2; ++sd) {
        if (players[sd]) {
            auto s = players[sd]->getName();
            if (players[sd]->isHuman()) {
                s = Human::getPureHumanName(s);
            }
            names[sd] = s;
        }
    }

    Result result;
    if (board) {
        result = board->result;
    }
    return getGameTitleString(names[W], names[B], result, includeResult);
}

std::string Game::getGameTitleString(const std::string& whiteName, const std::string& blackName,
                                     Result result, bool includeResult)
{
    std::string str;

    str += whiteName;

    if (includeResult && !result.isNone()) {
        str += " (" + result.toShortString() + ") ";
    } else {
        str += " vs ";
    }

    str += blackName;

    return str;
}

bool Game::checkTimeOver()
{
    if (isTimeControlInfinite() || !gameTimeController.isTimeOver(board->side, additionalTime)) {
        return false;
    }

    /// Game now is over by time

    /// Report more detail
    if (!callback.logMap.empty()) {
        std::ostringstream stringStream;
        stringStream << std::fixed << std::setprecision(2) << "Timeleft for ";

        for (auto sd = 1; sd >= 0; sd--) {
            auto side = static_cast<Side>(sd);
            stringStream << players[sd]->getName() << ": " << gameTimeController.getTimeLeft(side);
            if (board->side == side) {
                stringStream << ", used: " << gameTimeController.lastQueryConsumed;
            }
            if (sd == 1) {
                stringStream << ", ";
            }
        }

        auto msg = stringStream.str();
        systemLog(msg);
    }

    gameOver(BoardCore::xSide(board->side), ReasonType::timeout);
    return true;
}

/// For manually adjudicating
bool Game::setGameOver(const Result& result)
{
    if (state != GameState::playing) {
        return false;
    }

    std::lock_guard<std::mutex> dolock(criticalMutex);
    if (state != GameState::playing) {
        return false;
    }

    gameOver(result);

    if (!callback.logMap.empty()) {
        systemLog("Game over, manually adjudicated!");
    }
    return true;
}

double Game::getTimeLeft(Side side) const
{
    auto timeLeft = gameTimeController.getTimeLeft(side);
    /// a finished game's clocks stand still (analysed on the fly, the side to move's clock ran below zero)
    if (side == board->side && !isGameOver()) {
        timeLeft -= isPlaying() ? gameTimeController.moveTimeConsumed()
                                : gameTimeController.getExtraTimeConsummed();
    }
    return timeLeft;
}

bool Game::checkPlayers(int& readyCnt, int& stoppedCnt)
{
    readyCnt = stoppedCnt = 0;

    for (auto sd = 0; sd < 2; sd++) {
        if (!players[sd]) {
            continue;
        }

        if (!players[sd]->isEngine()) {
            readyCnt++;
        } else {
            auto st = players[sd]->getState();
            if (((state == GameState::begin || state == GameState::reset)
                 && (st == PlayerState::ready || st == PlayerState::playing))
                || ((state == GameState::ready || state == GameState::reset)
                    && !players[sd]->isWaitingReady()
                    && (st == PlayerState::playing
                        || (st == PlayerState::ready
                            && players[sd]->inStateFor(std::chrono::milliseconds(300)))))) {
                readyCnt++;
            } else if (st == PlayerState::stopped) {
                stoppedCnt++;
            }
        }
    }

    if (!stoppedCnt) return false;

    /// An engine stopped because the system is shutting down: not a crash. Leave the game as it is (true:
    /// the caller does nothing more this tick); a resumed tournament replays it. See isSystemShuttingDown().
    if (isSystemShuttingDown()) {
        logShutdownOnce();
        return true;
    }

    /// engines crashed
    Result result;
    result.reason = ReasonType::crash;
    setState(GameState::stopped);

    if (stoppedCnt == 2) { /// both crash
        result.result = ResultType::draw;
    } else {
        result.result = players[W]->getState() == PlayerState::stopped ? ResultType::loss : ResultType::win;
    }

    gameOver(result);
    return true;
}

void Game::logShutdownOnce()
{
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true)) {
        systemLog("the system is shutting down: engines that stop now are not scored, unfinished games stay unplayed");
    }
}

void Game::systemLog(const std::string& msg)
{
    callback.log(this, EngineLog(getAppName(), msg, LogType::system));
}

void Game::tickWork()
{
    switch (state) {
        case GameState::begin:
        case GameState::ready: {
            int readyCnt, stoppedCnt;
            if (checkPlayers(readyCnt, stoppedCnt) || readyCnt != 2) {
                break;
            }

            if (state == GameState::begin) {
                setState(GameState::ready);
                newGameForPlayers();
            } else {
                setState(GameState::playing);
                startThinking();
            }
            break;
        }

        case GameState::reset: {
            std::lock_guard<std::mutex> dolock(resetMutex);

            int readyCnt, stoppedCnt;
            if (checkPlayers(readyCnt, stoppedCnt) || readyCnt != 2) {
                break;
            }

            setState(GameState::ready);
            newGameForPlayers();
            break;
        }

        case GameState::playing: {
            if (!canRuleTheGame() || !players[static_cast<int>(board->side)]) {
                break;
            }

            /// check time over
            if (criticalMutex.try_lock()) {
                if (state == GameState::playing) {
                    /// The system is shutting down (engines being killed): neither a time loss nor a crash, see
                    /// isSystemShuttingDown(); the game stays unfinished and a resumed tournament replays it.
                    if (isSystemShuttingDown()) {
                        logShutdownOnce();
                        criticalMutex.unlock();
                        break;
                    }
                    checkTimeOver();

                    /// Check engine crash, illegal move
                    if (!isGameOver()) {
                        for (auto sd = 0; sd < 2; ++sd) {
                            auto player = players[sd];
                            if (player && player->isStopped() && player->isEngine()) {
                                auto winnerSide = static_cast<Side>(1 - sd);
                                gameOver(winnerSide, ReasonType::crash);
                                break;
                            }
                        }
                    }
                }
                criticalMutex.unlock();
            }
            break;
        }

        case GameState::ending: /// state set by GameMng AFTER getting stats
        {
            auto cnt = 0;
            for (auto sd = 0; sd < 2; sd++) {
                if (players[sd] && !players[sd]->isSafeToDeattach()) {
                    cnt++;
                    players[sd]->prepareToDeattach();
                }
            }

            if (!cnt) {
                setState(GameState::ended); /// ok for deleting
            }

            break;
        }

        default:
            break;
    }
}

std::string Game::toEdpString() const
{
    if (!board) return "";
    auto tmpBoard = Game::createBoard(board->variant);
    tmpBoard->newGame(board->getStartingFen());

    std::string str = tmpBoard->getFen(false) + "\n";
    for (auto&& h : board->getHistList()) {
        if (!tmpBoard->checkMake(h.move.from, h.move.dest, h.move.promotion)) {
            break;
        }
        str += tmpBoard->getFen(false) + "\n";
    }
    return str;
}

std::string Game::toPgn(Notation notation, const MoveFormat& mf, bool withComputingInfo, int gameIdx) const
{
    int elo[2] = { 0, 0 };
    std::string names[2] = { "Black", "White" };
    for (auto sd = 0; sd < 2; sd++) {
        if (players[sd]) {
            names[sd] = players[sd]->getName();
            if (players[sd]->isEngine()) {
                auto e = dynamic_cast<Engine*>(players[sd]);
                if (e) {
                    elo[sd] = e->config.elo;
                }
            }
        }
    }

    return toPgnString(names[W], elo[W], names[B], elo[B], gameIdx, pgnTagVec, board, gameTimeController,
                       notation, mf, withComputingInfo, board->fen_fullMoveCnt);
}


std::string Game::createPgnHeader(const std::map<PGNTag, std::string>& tagMap)
{
    std::set<PGNTag> usedSet;

    std::string str;

    for (auto&& r : pgnTagRecordVec) {
        auto p = tagMap.find(r.tag);
        std::string s;
        if (p == tagMap.end()) {
            if (!(r.prop & TagFlag_basic)) {
                continue;
            }
        } else {
            s = p->second;
        }

        if (s.empty()) {
            s = "*";
        }
        if (s == "*" && !(r.prop & TagFlag_basic)) {
            continue;
        }

        str += "[" + r.name + " \"" + s + "\"]\n";
    }

    return str;
}

std::string Game::toPgnString(const std::string& whiteName, int whiteElo, const std::string& blackName,
                              int blackElo, int gameIdx, const std::vector<PGNTagValue>& pgnTagVec,
                              BoardCore* board, const GameTimeController& gameTimeController,
                              Notation notation, const MoveFormat& mf, bool withComputingInfo,
                              int fullMoveCnt)
{
    std::map<PGNTag, std::string> tagMap;
    for (auto&& r : pgnTagVec) {
        tagMap[r.tag] = r.string;
    }

    /// players
    {
        tagMap[PGNTag::white] = whiteName;

        if (whiteElo > 0) {
            tagMap[PGNTag::white_elo] = std::to_string(whiteElo);
        }

        tagMap[PGNTag::black] = blackName;

        if (blackElo > 0) {
            tagMap[PGNTag::black_elo] = std::to_string(blackElo);
        }
    }

    /// timer
    {
        auto s = gameTimeController.getTimeController(Side::white).toString();
        if (gameTimeController.isMultMode()) {
            s += ";" + gameTimeController.getTimeController(Side::black).toString();
        }
        tagMap[PGNTag::timecontrol] = s;
    }

    /// date, time
    {
        auto tm = localtime_xp(std::time(0));
        std::string datetime(100, 0);

        datetime.resize(std::strftime(&datetime[0], datetime.size(), "%Y.%m.%d", &tm));
        tagMap[PGNTag::date] = datetime;

        datetime.resize(std::strftime(&datetime[0], datetime.size(), "%H:%M:%S", &tm));
        tagMap[PGNTag::time] = datetime; //std::put_time(&tm, "%H:%M:%S");
    }

    /// result
    {
        tagMap[PGNTag::result] = board->result.toShortString();

        auto str = board->result.reasonString();
        if (!str.empty()) {
            tagMap[PGNTag::termination] = str;
        }
    }

    if (gameIdx >= 0) {
        tagMap[PGNTag::board] = std::to_string(gameIdx + 1);
    }

    /// plycount
    {
        tagMap[PGNTag::plycount] = std::to_string(board->getHistListSize());
    }

    /// variant
    if (board->variant != ChessVariant::standard) {
        tagMap[PGNTag::variant] = chessVariant2String(board->variant);
    }

    /// opening
    {
        auto lastEco = board->commentEco();
        if (!lastEco.isEmpty()) {
            tagMap[PGNTag::eco] = lastEco.ecoString;
            tagMap[PGNTag::opening] = lastEco.openingString;
        }
    }

    std::ostringstream stringStream;

    stringStream << createPgnHeader(tagMap);

    if (board->variant == ChessVariant::chess960 || !board->fromOriginPosition()) {
        stringStream << "[FEN \"" << board->getStartingFen() << "\"]" << std::endl;
        stringStream << "[SetUp \"1\"]" << std::endl;
    }

    /// Move text, after the comment before the first move: the reader takes it as the game's first
    /// comment, but it was never written, so it was lost on writing
    stringStream << "\n";
    if (auto first = board->getFirstComment(); !first.empty()) {
        for (auto&& ch : first) {
            if (ch == '{') ch = '(';
            else if (ch == '}') ch = ')';
        }
        stringStream << "{" << first << "}\n";
    }
    stringStream << board->toMoveListString(notation, mf, withComputingInfo ? 4 : 8, fullMoveCnt,
                                            withComputingInfo, true);

    if (board->result.result != ResultType::noresult) {
        if (board->getHistListSize() % 8 != 0) stringStream << " ";

        if (board->result.reason == ReasonType::timeout
            && (board->result.result == ResultType::win || board->result.result == ResultType::loss)) {
            stringStream << "{" << (board->result.result == ResultType::win ? "Black" : "White")
                         << " forfeits on time} ";
        }
        stringStream << board->result.toShortString() << std::endl;
    }
    stringStream << std::endl;

    return stringStream.str();
}

bool Game::parsePGNString(const std::string& pgnString, std::map<std::string, std::string>& itemMap,
                          std::vector<Hist>& moveVec)
{
    auto vec = splitString(pgnString, '\n');
    return parsePGN(vec, itemMap, moveVec);
}

void Game::parsePGNString(BoardCore& board, const std::string& pgnString)
{
    auto vec = splitString(pgnString, '\n');
    std::map<std::string, std::string> itemMap;
    std::vector<Hist> moveVec;
    parsePGN(vec, itemMap, moveVec, &board);
}


void Game::parsePGNFile(const std::string& path, std::map<std::string, std::string>& itemMap,
                        std::vector<Hist>& moveVec)
{
    auto vec = readTextFileToArray(path);
    parsePGN(vec, itemMap, moveVec);
}

bool Game::parsePGN(const std::vector<std::string>& contentVec, std::map<std::string, std::string>& itemMap,
                    std::vector<Hist>& moveVec, BoardCore* inputBoard)
{
    itemMap.clear();
    moveVec.clear();

    std::string moveText;
    for (auto&& s : contentVec) {
        if (moveText.length() < 5) {
            auto p = s.find("[");
            if (p == 0) {
                p++;
                if (p < s.length() && isalpha(static_cast<unsigned char>(s[p]))) { /// a line "[" alone threw out_of_range
                    std::string key;
                    for (auto q = p + 1; q < s.length(); q++) {
                        if (s.at(q) <= ' ') {
                            key = s.substr(p, q - p);
                            break;
                        }
                    }
                    if (key.empty()) continue;
                    p = s.find("\"");
                    if (p == std::string::npos) continue;
                    p++;
                    /// to the last quote of the line, and the escapes \" and \\ undone (PGN
                    /// standard 8.1.1): a value with an escaped quote was cut at it
                    auto q = s.rfind("\"");
                    if (q == std::string::npos || q < p) continue;
                    std::string str;
                    for (auto i = p; i < q; i++) {
                        if (s[i] == '\\' && i + 1 < q && (s[i + 1] == '"' || s[i + 1] == '\\')) {
                            i++;
                        }
                        str += s[i];
                    }
                    if (str.empty()) continue;

                    toLower(key);
                    itemMap[key] = str;
                    continue;
                }
            }
        }
        moveText += " " + s;
    }

    std::string fen;
    if (itemMap.find("fen") != itemMap.end()) {
        fen = itemMap["fen"];
    }

    /// no [Variant] tag: the board given decides, else the program's variant (a jieqi board with an
    /// untagged game was refused as "incorrect on variant")
    auto variant = inputBoard ? inputBoard->variant : chessVariant;
    auto p = itemMap.find("variant");
    if (p != itemMap.end()) {
        variant = string2ChessVariant(p->second);
    }

    /// Some Chinese PGN use Red/Black instead of White/Black
#ifdef _XIANGQI_
    if (banksia::isXqFamily(variant) && itemMap.find("white") == itemMap.end()) {
        auto it = itemMap.find("red");
        if (it != itemMap.end()) {
            itemMap["white"] = it->second;
            itemMap.erase("red");
        }
    }
#endif

    if (inputBoard && inputBoard->variant != variant) {
        std::cerr << "Input board is incorrect on variant";
        return false;
    }
    auto board = inputBoard ? inputBoard : Game::createBoard(variant);

    /// a chess program's createBoard gives a chess960 board, wrong for xiangqi
    if (board && !inputBoard && isChessFamily(board->variant) != isChessFamily(variant)) {
        delete board;
        board = nullptr;
    }
    if (!board) {
        std::cerr << "Variant is not supported" << std::endl;
        return false;
    }

    if (!board->newGame(fen)) {
        if (!inputBoard) {
            delete board;
        }
        return false;
    }
    PgnRecord pgnRecord;
    pgnRecord.moveString = moveText;
    pgnRecord.fenText = fen;

    board->fromMoveList(pgnRecord, Notation::san, moveFormat);
    for (const auto& hist : board->getHistList()) {
        moveVec.push_back(hist);
    }

    if (!board->getFirstComment().empty()) {
        itemMap["comment"] = board->getFirstComment();
    }

    /// add white, black if missing
    if (!itemMap.empty()) {
        if (itemMap.find("white") == itemMap.end()) {
            itemMap["white"] = "White";
        }
        if (itemMap.find("black") == itemMap.end()) {
            itemMap["black"] = "Black";
        }
    }
    if (!inputBoard) {
        delete board;
    }
    return true;
}
