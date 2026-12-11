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

#include "ucciengine.h"

#include <memory>

#include "game/game.h"

using namespace banksia;

static auto& ucciProtocolVec() // built on first use, not at load time (clazy non-pod-global-static)
{
    static const std::vector<std::string> v{ "ucci" };
    return v;
}


UcciEngine::UcciEngine() : UciEngine()
{
    setupData();
}

UcciEngine::UcciEngine(const Config& config) : UciEngine(config)
{
    setupData();
}

void UcciEngine::setupData()
{
    protocol = Protocol::ucci;
    moveFormat = banksia::moveFormat_ucci;

    /// setup back config
    config.moveFormat = moveFormat;
}

const std::vector<std::string>& UcciEngine::protocolVector() const
{
    return ucciProtocolVec();
}

std::string UcciEngine::getPositionString(const Move& pondermove) const
{
    assert(board);
    /// From the last capture, as UCCI asks (BoardCore::getUcciPositionString). The scratch board is
    /// made here because only the game layer knows which board class a variant needs.
    std::unique_ptr<BoardCore> scratch(Game::createBoard(board->variant));
    return board->getUcciPositionString(pondermove, this->moveFormat, scratch.get());
}
