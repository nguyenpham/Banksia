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

#include <set>

#include "option.h"

namespace banksia {

#ifdef _BANKSIA_
    static const char* protocalNames[] = { "uci", "wb", nullptr };
#else
    static const char* protocalNames[] = { "uci", "ucci", "wb", nullptr };
#endif

    Protocol protocolFromString(const std::string& string)
    {
        for (auto i = 0; protocalNames[i]; i++) {
            if (strcmp(protocalNames[i], string.c_str()) == 0) {
                return static_cast<Protocol>(i);
            }
        }
        return Protocol::none;
    }

    const char* nameFromProtocol(Protocol protocol)
    {
        /// Protocol::none indexes the array's nullptr terminator, so it must be
        /// excluded rather than included: `<= none` handed a null pointer to
        /// every caller, and Config::saveToJson() assigns the result straight
        /// into a Json::Value. An engine read from another product's json with
        /// a protocol this build does not know becomes none, so this is
        /// reachable from an ordinary file, not just from bad code.
        auto k = static_cast<int>(protocol);
        if (k >= 0 && k < static_cast<int>(Protocol::none)) {
            return protocalNames[k];
        }
        return "";
    }

    std::vector<std::string> protocolList()
    {
        std::vector<std::string> list;
        for (auto i = 0; protocalNames[i]; i++) {
            list.push_back(protocalNames[i]);
        }
        return list;
    }
}

using namespace banksia;


static const char* OptionNames[]
        = { "check", "spin", "combo", "button", "reset", "save", "string", "file", "path", nullptr, nullptr };

OptionType Option::stringToOptionType(const std::string& name)
{
    for (auto i = 0; OptionNames[i]; i++) {
        if (std::strcmp(OptionNames[i], name.c_str()) == 0) {
            return static_cast<OptionType>(i);
        }
    }

    return OptionType::none;
}

const char* Option::getName(OptionType type)
{
    return OptionNames[static_cast<int>(type)];
}


//////////////////////////////////////
Option::Option() : type(OptionType::none) { }

Option::Option(const std::string& name) : name(name)
{
    lowerName = name;
    toLower(lowerName);
}

Option::Option(OptionType type, const std::string& name) : type(type), name(name)
{
    lowerName = name;
    toLower(lowerName);
}

Option::Option(const Json::Value& obj)
{
    load(obj);
}

bool Option::load(const Json::Value& obj)
{
    if (!obj.isObject() || !obj.isMember("name") || !obj.isMember("type")) {
        return false;
    }

    /// jsonGet* rather than asX(): engine option files are frequently
    /// hand-edited, and jsoncpp throws on any type mismatch.
    name = jsonGetString(obj, "name");
    lowerName = name;
    toLower(lowerName);

    auto s = jsonGetString(obj, "type");

    overridable = jsonGetBool(obj, "overridable", true);

    type = stringToOptionType(s);

    if (name.empty() || type == OptionType::none) {
        return false;
    }

    if (type == OptionType::button || type == OptionType::reset || type == OptionType::save) {
        return true;
    }

    if (!obj.isMember("value") || !obj.isMember("default")) {
        return false;
    }

    if (type == OptionType::check) {
        checked = jsonGetBool(obj, "value", false);
        defaultChecked = jsonGetBool(obj, "default", false);
    } else if (type == OptionType::spin) {
        value = jsonGetInt(obj, "value", 0);
        defaultValue = jsonGetInt(obj, "default", 0);
        if (obj.isMember("min") && obj.isMember("max")) {
            minValue = jsonGetInt(obj, "min", minValue);
            maxValue = jsonGetInt(obj, "max", maxValue);
            /// A swapped or nonsensical range would make every later clamp
            /// misbehave; normalise it here instead.
            if (minValue > maxValue) {
                std::swap(minValue, maxValue);
            }
        }
    } else {
        string = jsonGetString(obj, "value");
        defaultString = jsonGetString(obj, "default");
        if (type == OptionType::combo) {
            choiceList.clear();
            if (obj.isMember("choices")) {
                const Json::Value& array = obj["choices"];
                if (array.isArray()) {
                    for (Json::Value::const_iterator it = array.begin(); it != array.end(); ++it) {
                        const auto& v = *it;
                        if (!v.isString() && !v.isNumeric() && !v.isBool()) {
                            continue;
                        }
                        try {
                            auto str = v.asString();
                            if (!str.empty()) {
                                choiceList.push_back(str);
                            }
                        } catch (const std::exception&) {
                        }
                    }
                }
            }

            /// correct the value
            if (string.empty() && !defaultString.empty()) {
                string = defaultString;
            }
        }
    }
    return true;
}

bool Option::resetToDefaultValue()
{
    switch (type) {
        case OptionType::check:
            checked = defaultChecked;
            break;

        case OptionType::spin:
            value = defaultValue;
            break;

        case OptionType::string:
        case OptionType::file:
        case OptionType::path:
        case OptionType::combo:
            string = defaultString;
            break;

        default:
            return false;
    }

    return true;
}

Json::Value Option::saveToJson() const
{
    Json::Value obj;
    obj["name"] = name;
    obj["type"] = getName(type);

    if (!overridable) {
        obj["overridable"] = false;
    }

    switch (type) {
        case OptionType::check:
            obj["value"] = checked;
            obj["default"] = defaultChecked;
            break;

        case OptionType::spin:
            obj["value"] = value;
            obj["default"] = defaultValue;
            obj["min"] = minValue;
            obj["max"] = maxValue;
            break;

        case OptionType::string:
        case OptionType::file:
        case OptionType::path:
            obj["value"] = string;
            obj["default"] = defaultString;
            break;

        case OptionType::combo: {
            obj["value"] = string;
            obj["default"] = defaultString;

            Json::Value array;
            for (auto&& s : choiceList) {
                if (s.empty()) continue;
                array.append(s);
            }
            obj["choices"] = array;
            break;
        }
        default:
            break;
    }

    return obj;
}

void Option::setValue(int val)
{
    value = val;
}

void Option::setDefaultValue(int defaultVal, int minVal, int maxVal)
{
    value = defaultValue = defaultVal;
    minValue = minVal;
    maxValue = maxVal;
}

void Option::setValue(bool val)
{
    checked = val;
}

void Option::setDefaultValue(bool val)
{
    checked = defaultChecked = val;
}

void Option::setValue(const std::string& val)
{
    string = val;
}

void Option::setDefaultValue(const std::string& val)
{
    string = defaultString = val;
}

void Option::setDefaultValue(const std::string& val, const std::vector<std::string> choices)
{
    defaultString = val;
    choiceList = choices;

    if (string.empty()) {
        string = val;
    }
}

bool Option::isDefaultValue() const
{
    if (overrideType) return false;

    switch (type) {
        case OptionType::spin:
            return defaultValue == value;

        case OptionType::combo:
        case OptionType::string:
        case OptionType::file:
        case OptionType::path:
            return string == defaultString;

        case OptionType::check:
            return defaultChecked == checked;

        default:
            break;
    }

    return true;
}

bool Option::operator==(const Option& other) const
{
    if (lowerName != other.lowerName || type != other.type) {
        return false;
    }

    switch (type) {
        case OptionType::spin:
            return minValue == other.minValue && maxValue == other.maxValue
                   && defaultValue == other.defaultValue && value == other.value;

        case OptionType::combo:
            return string == other.string && choiceList == other.choiceList;

        case OptionType::string:
        case OptionType::file:
        case OptionType::path:
            return string == other.string;

        case OptionType::check:
            return defaultChecked == other.defaultChecked && checked == other.checked;

        default:
            break;
    }

    return true;
}

void Option::update(const Option& other)
{
    /// The engine's declaration (other) refreshes type, default and range; what the user configured
    /// stays: the value and whether the tournament's 'override options' may change it.
    auto s = string;
    auto c = checked;
    auto v = value;
    auto o = overridable;
    *this = other;

    string = s;
    checked = c;
    value = v;
    overridable = o;
}

std::string Option::toString() const
{
    std::ostringstream stringStream;
    switch (type) {
        case OptionType::check:
            stringStream << "checked: " << checked;
            break;

        case OptionType::spin:
            stringStream << "spin: " << value << ", default: " << defaultValue << ", minmax: " << minValue
                         << "->" << maxValue;
            break;

        case OptionType::combo:
            stringStream << "combo: ";
            for (auto&& s : choiceList)
                stringStream << s << "; ";
            break;

        case OptionType::button:
            stringStream << "button";
            break;

        case OptionType::string:
        case OptionType::file:
        case OptionType::path:
            stringStream << "string: " << string;
            break;

        default:
            break;
    }
    return stringStream.str();
}


bool Option::isValid() const
{
    if (name.empty()) {
        return false;
    }

    switch (type) {
        case OptionType::spin:
            return minValue < maxValue && defaultValue >= minValue && defaultValue <= maxValue
                   && value >= minValue && value <= maxValue;

        case OptionType::combo:
            if (!choiceList.empty()) {
                if (defaultString.empty()) {
                    return true;
                }
                for (auto&& s : choiceList) {
                    if (s == defaultString) {
                        return true;
                    }
                }
            }
            return false;

        case OptionType::check:
        case OptionType::button:
        case OptionType::string:
        case OptionType::file:
        case OptionType::path:
            return true;

        default:
            return false;
    }
}


std::string Option::getValueAsString() const
{
    switch (type) {
        case OptionType::spin: {
            auto v = std::min(maxValue, std::max(value, minValue));
            return std::to_string(v);
        }
        case OptionType::check:
            return checked ? "true" : "false";
        default: // combo, string
            break;
    }
    return string;
}

std::string Option::getRangeAsString() const
{
    if (type == OptionType::spin) {
        return std::to_string(minValue) + '-' + std::to_string(maxValue);
    }
    return "";
}

extern const std::set<std::string> knownThreadNameSet;

const std::set<std::string> knownThreadNameSet { "threads",
                                                 "cores",
                                                 "core threads",
                                                 "cpus",
                                                 "max cpus",
                                                 "maxcpus",
                                                 "cpu",
                                                 "thread",
                                                 "smp",
                                                 "cpu_threads",
                                                 "number of threads",
                                                 "smpprocess",
                                                 "numthreads",
                                                 "numberofprocesses",
                                                 "maxthreads",
                                                 "searchthreads" };


OptionSpecific Option::detectSpecific(const std::string& name)
{
    auto str = name;
    toLower(str);

    if (knownThreadNameSet.find(str) != knownThreadNameSet.end()) {
        return OptionSpecific::cpu;
    }

    if (str == "hash" || str == "hashsize" || str == "memory") {
        return OptionSpecific::mem;
    }

    if (str == "ponder") {
        return OptionSpecific::ponder;
    }

    if (str.find("syzygy") != std::string::npos && str.find("path") != std::string::npos) {
        return OptionSpecific::egtb;
    }

    return OptionSpecific::none;
}

OptionSpecific Option::detectSpecific() const
{
    return detectSpecific(name);
}

bool Option::isThreadSetup() const
{
    auto str = name;
    toLower(str);

    return knownThreadNameSet.find(str) != knownThreadNameSet.end();
}

bool Option::isHashSetup() const
{
    auto str = name;
    toLower(str);

    return str == "hash" || str == "hashsize" || str == "memory";
}
