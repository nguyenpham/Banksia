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

#ifndef BANKSIA_PLAYER_CONFIG_H
#define BANKSIA_PLAYER_CONFIG_H

#include <vector>
#include <set>

#include "base/comm.h"
#include "player/option.h"

namespace banksia {

    class MoveFormat;
    class Config : public Jsonable
    {
    public:
        Config();
        virtual ~Config() override { }

        virtual bool load(const Json::Value& obj) override;
        virtual Json::Value saveToJson() const override;

        void createRandomColor();
        Option* getOption(const std::string& name);
        const Option* getOption(const std::string& name) const;
        void updateOption(const Option&);
        void appendOption(const Option&);

        bool updateOptionValue(const std::string& name, int val);
        bool updateOptionValue(const std::string& name, bool val);
        bool updateOptionValue(const std::string& name, const std::string& val);

        virtual const char* className() const override { return "Config"; }
        virtual bool isValid() const override;
        virtual std::string toString() const override;

        int getElo() const { return elo; }

        bool isHuman() const;
        bool supportVariant(ChessVariant) const;
        bool isOnLc0VerboseMoveStats() const;

        void cloneFrom(const Config*);

        std::map<std::string, std::string> getChangedOptionMap() const;

        void checkError();

        Protocol protocol = Protocol::none;
        bool gpu = false;
        int elo = 0;
        uint32_t color = 0;
        std::string name, command, benchmark, workingFolder, comment, logo, countryCode;
        std::string idName, author, engineAbout;

        std::vector<std::string> argumentList, initStringList;
        std::set<std::string> variantSet;
        std::vector<Option> optionList;
        std::set<std::string> optionNameSet;


        bool ponderable = true;

        /// For Xiangqi only
        MoveFormat moveFormat;

        /// not for being stored
        bool empty = true, remote = false, selected = false; // selected used for EngineSelectorModel
        std::string fullName;
        int concurrency = 0;

        bool error = false;
    };


};

#endif // BANKSIA_PLAYER_CONFIG_H
