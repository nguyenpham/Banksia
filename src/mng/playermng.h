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

#ifndef BANKSIA_MNG_PLAYERMNG_H
#define BANKSIA_MNG_PLAYERMNG_H

#include "player/engine.h"

namespace banksia {

    class PlayerMng : public Obj, public Tickable
    {
    public:
        PlayerMng();
        virtual ~PlayerMng();

        virtual const char* className() const override { return "PlayerMng"; }
        virtual bool isValid() const override;
        virtual std::string toString() const override;

        virtual void tickWork() override;

        Player* createPlayer(const std::string& name);
        Engine* createEngine(const std::string& name);
        Engine* createEngine(const Config& config);

        bool add(Player* player);
        bool returnPlayer(Player* player);

        void shutdown();

        Player* getPlayer(int idNumber);
        Player* _getPlayer(int idNumber);
        const Player* _getPlayer(int idNumber) const;
        Player* getPlayer(const std::string& name);


        int returnPlayerCnt = 0, createPlayerCnt = 0, deletePlayerCnt = 0;

    private:
        bool returnPlayer_straight(Player* player);

        bool removePlayer(Player* player);
        bool takeOut_locked(Player* player);
        void destroyPlayer(Player* player);
        void maintenance();

        mutable std::mutex playerListMutex, problemPlayerListMutex; // netMutex,
        std::vector<Player*> playerList;
        std::map<int, Player*> playereMap;
        std::vector<Player*> problemPlayerList;
    };

} // namespace banksia

#endif /* BANKSIA_MNG_PLAYERMNG_H */
