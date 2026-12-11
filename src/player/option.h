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

#ifndef BANKSIA_PLAYER_OPTION_H
#define BANKSIA_PLAYER_OPTION_H

#include "base/comm.h"

namespace banksia {

#ifdef _BANKSIA_
    enum class Protocol { uci = 0, wb, none };
#else
    enum class Protocol { uci = 0, ucci, wb, none };
#endif

    const char* nameFromProtocol(Protocol protocol);
    Protocol protocolFromString(const std::string& string);
    std::vector<std::string> protocolList();

    /// reset, save, file, path: for Winboard protocol
    enum class OptionType { check, spin, combo, button, reset, save, string, file, path, none };

    enum class OptionSpecific { cpu, mem, ponder, egtb, none };

    class Option : public Jsonable
    {
    public:
        Option();
        Option(const std::string& name);
        Option(OptionType type, const std::string& name);
        Option(const Json::Value& obj);
        virtual ~Option() { }

        static OptionType stringToOptionType(const std::string& name);
        static const char* getName(OptionType type);

        bool operator==(const Option&) const;
        bool operator!=(const Option& other) const
        {
            auto b = *this == other;
            return !b;
        }
        void update(const Option& other);

        void setValue(int val);
        void setDefaultValue(int defaultVal, int minVal, int maxVal);
        void setValue(bool val);
        void setDefaultValue(bool val);
        void setValue(const std::string& val);
        void setDefaultValue(const std::string& val);

        void setDefaultValue(const std::string& val, const std::vector<std::string> choices);
        void setDefaultValue(const std::vector<std::string> choices)
        {
            std::string val = choices.empty() ? "" : choices.front();
            setDefaultValue(val, choices);
        }
        bool resetToDefaultValue();

        virtual const char* className() const override { return "Option"; }
        virtual std::string toString() const override;
        virtual bool isValid() const override;

        virtual bool load(const Json::Value& obj) override;
        virtual Json::Value saveToJson() const override;

        bool isDefaultValue() const;
        std::string getValueAsString() const;
        std::string getRangeAsString() const;

        bool isOverridable() const { return overridable; }

        void setOverrideType(bool b) { overrideType = b; }

        static OptionSpecific detectSpecific(const std::string& name);
        OptionSpecific detectSpecific() const;
        bool isThreadSetup() const;
        bool isHashSetup() const;

        void copyValue(const Option& o)
        {
            value = o.value;
            string = o.string;
            checked = o.checked;
        }

        OptionType type;
        std::string name, lowerName;
        std::string string, defaultString; /// for string
        bool checked = false, defaultChecked = false; /// for checkbox option
        int value = 0, defaultValue = 0, minValue = 0, maxValue = 0; // for spin
        std::vector<std::string> choiceList; /// for combo

    private:
        bool overridable = true;
        bool overrideType = false; /// true for special ones, use to override others
    };

} // namespace banksia

#endif /* BANKSIA_PLAYER_OPTION_H */
