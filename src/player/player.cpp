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

#include "player.h"
#include "game/game.h"

using namespace banksia;

const std::string Human::humanNamePrefix = "hm::";
const std::string Human::humanName = "hm::Human";
const std::string Human::humanDisplayName = "<Human>";


Player::Player() : type(PlayerType::none) { }

Player::Player(const std::string& name, PlayerType type) : name(name), type(type)
{
    setIdNumber(nextUniqueId());
}

Player::~Player()
{
    if (board) {
        delete board;
        board = nullptr;
    }
}

void Player::setIdNumber(int k)
{
    assert(k > 0);
    idNumber = k;
    es.idNumber = idNumber;
}

bool Player::isValid() const
{
    return !name.empty() && (type >= PlayerType::human && type < PlayerType::none)
           && gameTimeController != nullptr;
}

std::string Player::toString() const
{
    std::ostringstream stringStream;
    stringStream << name << ", idNumber: " << idNumber << std::endl;
    return stringStream.str();
}


static const std::string playerStateStrings[]
        = { "none", "starting0", "starting", "ready", "playing", "stopping", "stopped", "max", "", "" };


std::string Player::getStateName() const
{
    auto k = static_cast<int>(state);
    if (state >= PlayerState::max) k = 0;
    return playerStateStrings[k];
}

std::string Player::getName() const
{
    return name;
}

std::string Player::getDisplayName() const
{
    return name;
}

void Player::setName(const std::string& newName)
{
    assert(!newName.empty() && isHuman());
    name = newName;
}

void Player::setState(PlayerState st)
{
    /// A player that is stopping or stopped comes back only through kickStart(), which sets
    /// "none" first. A "go" or "ucinewgame" that raced with the process's end set "playing" over
    /// "stopped", and the engine looked alive with no process
    if (state >= PlayerState::stopping && (st == PlayerState::ready || st == PlayerState::playing)) {
        return;
    }
    stateWatch.reset();

    if (state != st) {
        state = st;
        auto gc = gameCallback; /// read once: another thread may deattach meanwhile
        if (gc) {
            gc->playerChangeState(this, state);
        }
    }
}

void Player::tickWork()
{
    /// Nothing to do at this level. Tickable requires the override, and
    /// Engine::tickWork() calls up to it.
}

void Player::newGame()
{
    excludedMoveList.clear();
    includedMoveList.clear();
}

void Player::attach(
        ChessVariant _variant, const GameTimeController* _gameTimeController,
        std::function<void(bool, const Move&, const std::string&, double, int, int, EngineComputingState)>
                _moveReceiver,
        GameCallback* _gameCallback)
{
    variant = _variant;
    gameTimeController = _gameTimeController;
    gameCallback = _gameCallback;
    moveReceiver = _moveReceiver;

    attached();
}

void Player::updateBoard()
{
    /// read once: the game's thread may deattach this player while an engine thread is here
    auto gc = gameCallback;
    assert(gc && gc->cloneBoard);
    if (!gc || !gc->cloneBoard) {
        return; /// detached: keep the board it has
    }
    board = (gc->cloneBoard)(board, purpose);
    assert(board && board->isHashKeyValid());
    assert(board->variant == variant);
    assert(board->side == Side::white || board->side == Side::black);
}

bool Player::updateVariant(banksia::ChessVariant _variant)
{
    if (board && board->variant == _variant && variant == _variant) {
        return false;
    }

    if (board) {
        delete board;
        board = nullptr;
    }

    variant = _variant;
    updateBoard();
    return true;
}

void Player::deattach()
{
    gameCallback = nullptr;
    moveReceiver = nullptr;
}

bool Player::isAttached() const
{
    return gameTimeController != nullptr && moveReceiver != nullptr;
}

bool Player::isStopped() const
{
    return getState() >= PlayerState::stopped;
}

void Player::updateElapse(int elapsedInMillisecond)
{
    es.elapsedInMillisecond = elapsedInMillisecond;
}


void Player::log(const std::string& line, LogType logType) const
{
    if (line.empty() || getState() >= PlayerState::stopping) return;
    auto gc = gameCallback;
    if (gc) {
        gc->log(gc->game, EngineLog(getName(), line, logType));
    }
}


bool Player::goPonder()
{
    return go();
}

bool Player::go()
{
    updateBoard();
    assert(board);

    setState(PlayerState::playing);
    return true;
}

void Player::onMoveMade(const Move&)
{
    excludedMoveList.clear();
    includedMoveList.clear();
}

bool Player::oppositeMadeMove(const Move& move, const std::string&)
{
    onMoveMade(move);
    return true;
}


// probe anyway even gotMoveCallback is null, just for bubbles
/// gameCallback is read once: an engine's reader thread starts a queued "go" here while the
/// game's thread may deattach the player between the check and the call, and the second read
/// was null
void Player::probe(bool forBestMove, std::function<void(Move)> gotMoveCallback)
{
    auto gc = gameCallback;
    auto game = gc ? gc->game : nullptr;
    if (game) {
        if (forBestMove && (game->isTimeControlInfinite() || isHuman())) {
            forBestMove = false;
        }
        gc->probe(game, forBestMove, gotMoveCallback);
    } else if (gotMoveCallback) {
        gotMoveCallback(Move::illegalMove);
    }
}

bool Player::isGameOver() const
{
    auto gc = gameCallback;
    return !gc || gc->isGameOver();
}

/////////////////////////

bool Human::isHumanName(const std::string& name)
{
    return memcmp(name.c_str(), humanNamePrefix.c_str(), humanNamePrefix.size()) == 0;
}

std::string Human::getDisplayName() const
{
    return getPureHumanName(name);
}

std::string Human::getPureHumanName(const std::string& name)
{
    return isHumanName(name) ? name.substr(humanNamePrefix.size()) : name;
}


std::string Human::createHumanName(const std::string& name)
{
    return isHumanName(name) ? name : (humanNamePrefix + name);
}

bool Human::go()
{
    Player::go();

    /// need to call just for bubbles
    probe(false, nullptr);
    return true;
}
