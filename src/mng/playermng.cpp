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

#include "playermng.h"

#include "player/wbengine.h"
#include "player/uciengine.h"

#include "mng/configmng.h"


#ifdef _BANKSIA_
#else
#include "player/ucciengine.h"
#endif

using namespace banksia;


PlayerMng::PlayerMng() { }

PlayerMng::~PlayerMng() { }

void PlayerMng::tickWork()
{
    std::vector<Player*> removingList;

    {
        std::lock_guard<std::mutex> dolock(playerListMutex);

        for (auto&& player : playerList) {
            if (player->getState() == PlayerState::stopped) {
                if (!player->isAttached()) {
                    removingList.push_back(player);
                    continue;
                }
            }
            player->tick();
        }

        /// Taken off the lists while still holding the lock: from here on no
        /// other thread can find them, so nobody else deletes them.
        std::erase_if(removingList, [this](Player* player) { return !takeOut_locked(player); });
    }

    for (auto&& player : removingList) {
        destroyPlayer(player);
    }

    maintenance();
}

bool PlayerMng::isValid() const
{
    for (auto&& player : playerList) {
        assert(playereMap.find(player->idNumber) != playereMap.end());
        if (!player->isValid()) {
            return false;
        }
    }

    return true;
}

std::string PlayerMng::toString() const
{
    std::ostringstream stringStream;
    for (auto&& player : playerList) {
        stringStream << player->toString() << std::endl;
    }
    return stringStream.str();
}

bool PlayerMng::add(Player* player)
{
    if (player) {
        std::lock_guard<std::mutex> dolock(playerListMutex);
        assert(playereMap.find(player->idNumber) == playereMap.end());

        playerList.push_back(player);
        playereMap[player->idNumber] = player;
        assert(playerList.size() == playereMap.size());
        return true;
    }
    return false;
}

bool PlayerMng::returnPlayer(Player* player)
{
    if (player == nullptr) return false;
    return returnPlayer_straight(player);
}

bool PlayerMng::returnPlayer_straight(Player* player)
{
    returnPlayerCnt++;

    /// need lock to avoid being deleted when checking
    {
        std::lock_guard<std::mutex> dolock(playerListMutex);
        if (player->getState() < PlayerState::stopping) {
            player->quit();
            return true;
        }

        if (player->getState() == PlayerState::stopping) {
            return true;
        }
    }

    return removePlayer(player);
}


bool PlayerMng::removePlayer(Player* player)
{
    if (player == nullptr) return false;

    {
        std::lock_guard<std::mutex> dolock(playerListMutex);
        if (!takeOut_locked(player)) {
            return false; /// another thread has taken it (and deletes it)
        }
    }

    destroyPlayer(player);
    return true;
}

/// Takes a player off both lists; playerListMutex must be held. False when it
/// is not there: another thread took it first and owns it. The player is found
/// by its address, without reading it, since it may already be deleted.
bool PlayerMng::takeOut_locked(Player* player)
{
    assert(playerList.size() == playereMap.size());
    auto it2 = std::find(playerList.begin(), playerList.end(), player);
    if (it2 == playerList.end()) {
        return false;
    }
    playerList.erase(it2);

    auto it = playereMap.find(player->idNumber);
    if (it != playereMap.end() && it->second == player) {
        playereMap.erase(it);
    }
    assert(playerList.size() == playereMap.size());
    return true;
}

/// Deletes a player taken off the lists, or keeps one that could not be shut
/// down cleanly for maintenance()
void PlayerMng::destroyPlayer(Player* player)
{
    auto engine = dynamic_cast<Engine*>(player);
    if (!engine || (engine && engine->isSafeToDelete())) {
        delete player;
        deletePlayerCnt++;
    } else {
        player->quit();
        player->kill();
        std::lock_guard<std::mutex> dolock(problemPlayerListMutex);
        problemPlayerList.push_back(player);
    }
}

/// Retire players that could not be shut down cleanly. Runs on every tick; the
/// list is nearly always empty.
void PlayerMng::maintenance()
{
    if (problemPlayerList.empty()) return;

    std::lock_guard<std::mutex> dolock(problemPlayerListMutex);

    auto vec = problemPlayerList;
    problemPlayerList.clear();

    for (auto&& player : vec) {
        player->tick();
        auto engine = dynamic_cast<Engine*>(player);
        assert(engine);
        if (engine) {
            if (engine->isSafeToDelete()) {
                delete engine;
                deletePlayerCnt++;

                if (banksiaVerbose) {
                    std::cout << "PlayerMng::maintenance, removed a hard player, remain: "
                              << problemPlayerList.size() << std::endl;
                }
            } else {
                problemPlayerList.push_back(player);
            }
        }
    }
}


Player* PlayerMng::createPlayer(const std::string& s)
{
    auto name = configMng.getFullEngineName(s);
    Player* player = createEngine(name);
    if (!player) player = new Human(name);
    createPlayerCnt++;

    return player;
}


Engine* PlayerMng::createEngine(const std::string& name)
{
    auto config = configMng.get(name);
    return config && !config->isHuman() ? createEngine(*config) : nullptr;
}

Engine* PlayerMng::createEngine(const Config& config)
{
    if (!config.isValid()) {
        return nullptr;
    }

    if (config.remote) { }

    Engine* ePlayer = nullptr;

    switch (config.protocol) {
        case Protocol::uci:
            ePlayer = new UciEngine(config);
            break;

#ifdef _BANKSIA_
#else
        case Protocol::ucci:
            ePlayer = new UcciEngine(config);
            break;
#endif

        case Protocol::wb:
            ePlayer = new WbEngine(config);
            break;


        default:
            break;
    }

    if (ePlayer) {
        add(ePlayer);
        assert(ePlayer->getState() == PlayerState::none);
    }
    return ePlayer;
}

void PlayerMng::shutdown()
{
    for (auto&& player : playerList) {
        player->quit();
        player->kill();
    }
}

Player* PlayerMng::getPlayer(int idNumber)
{
    std::lock_guard<std::mutex> dolock(playerListMutex);
    return _getPlayer(idNumber);
}

Player* PlayerMng::_getPlayer(int idNumber)
{
    auto it = playereMap.find(idNumber);
    return it != playereMap.end() ? it->second : nullptr;
}

const Player* PlayerMng::_getPlayer(int idNumber) const
{
    auto it = playereMap.find(idNumber);
    return it != playereMap.end() ? it->second : nullptr;
}

Player* PlayerMng::getPlayer(const std::string& name)
{
    std::lock_guard<std::mutex> dolock(playerListMutex);
    for (auto&& player : playerList) {
        if (player->getName() == name) {
            return player;
        }
    }

    return nullptr;
}

//////////////////
