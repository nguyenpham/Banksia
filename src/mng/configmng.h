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

#ifndef BANKSIA_MNG_CONFIGMNG_H
#define BANKSIA_MNG_CONFIGMNG_H

#include <unordered_map>
#include <mutex>

#include "player/config.h"

namespace banksia {

    enum class ConfigSelection {
        human,
        uci,
        wb,
        net /// ucci is the same as uci
    };


    class ConfigMng : public Obj, public JsonSavable
    {
    public:
        ConfigMng();
        virtual ~ConfigMng();

        virtual const char* className() const override { return "ConfigMng"; }

        bool isValid() const override;
        std::string toString() const override;

        const Config* get(const std::string& name) const;
        Config* get(const std::string& name);
        int getElo(const std::string& name);

        Config* getAt(int idx);

        std::string getFullEngineName(const std::string&) const;

        bool remove(const std::string& name);
        int removeNotExistentInFolder(const std::string& folder);


        bool renameEngine(const std::string& oldName, const std::string& newName);

        bool update(Config*, bool autoDelete);
        bool insert(Config*, bool autoDelete);

        bool empty() const;

        bool isNameExistent(const std::string& name) const;

        size_t size() const;
        void clear();

        std::vector<Config*> configList(ChessVariant variant) const;
        std::vector<Config*> configList(ChessVariant variant,
                                        const std::set<ConfigSelection>& configSelectionSet) const;
        std::vector<std::string> nameList(ChessVariant) const;

        void setEditingMode(bool mode) { editingMode = mode; }

        int getElo(const std::string& name) const
        {
            auto config = get(name);
            return config ? config->elo : 0;
        }

        void save();
        void checkRequestRemote(const Config*) const;
        void checkUpdateback2Remote(const Config* config) const;

        std::function<void(const Config*)> netEngine_changedConfigCallback = nullptr;
        std::function<void(void)> netEngine_changedListCallback = nullptr;
        std::function<void(const std::string&)> netEngine_requestConfig = nullptr;

    protected:
        Json::Value createJsonForSaving() override;

        bool saveToJsonFile(bool /*backup*/) override
        {
            assert(false);
            return false;
        }

    private:
        bool parseJsonAfterLoading(Json::Value&) override;

        std::map<std::string, Config*> configMap;

        /**
         * Guards configMap.
         *
         * This map is genuinely shared across threads: the CppTime timer thread
         * reaches it via TourMng::tickWork() -> playMatches() ->
         * countMaxThreads() -> configMng.get(), while the GUI thread inserts,
         * removes and saves from the engine-management dialogs. Without this,
         * a concurrent find() during an insert's rebalance can follow a
         * dangling node.
         *
         * Recursive because insert()/remove() invoke the netEngine_* callbacks,
         * which can call back into ConfigMng on the same thread.
         *
         * NOTE: this protects the map's structure, not the lifetime of the
         * Config* values handed out by get()/getAt(). Callers still must not
         * hold those pointers across a remove() from another thread.
         */
        mutable std::recursive_mutex configMutex;

        bool editingMode = false;
    };

    extern ConfigMng configMng;

} // namespace banksia

#endif /* configmng_hpp */
