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
#include "config.h"
#include "player.h"

using namespace banksia;

/////////////////////////////////////
void Config::checkError()
{
    error = false;

    if (protocol != Protocol::none) {
        error = command.empty();
        if (!error) {
            error = getFileSize(command) == 0;
        }
    }
}

bool Config::isHuman() const
{
    return fullName == Human::humanName;
}

Config::Config()
{
    createRandomColor();
}

void Config::createRandomColor()
{
    color = 0xff000000 | (rand() % 255) << 16 | (rand() % 255) << 8 | (rand() % 255); // rgb
}

void Config::cloneFrom(const Config* cfg)
{
    assert(cfg);
    *this = *cfg;
}

/// Reads an array of strings, skipping anything that is not string-convertible.
/// Direct asString() on each element throws when an element is an object/array.
static std::vector<std::string> jsonStringArray(const Json::Value& array)
{
    std::vector<std::string> vec;
    if (!array.isArray()) {
        return vec;
    }
    for (Json::Value::const_iterator it = array.begin(); it != array.end(); ++it) {
        try {
            const auto& v = *it;
            if (!v.isString() && !v.isNumeric() && !v.isBool()) {
                continue;
            }
            auto str = v.asString();
            if (!str.empty()) {
                vec.push_back(str);
            }
        } catch (const std::exception&) {
            /// skip the bad element
        }
    }
    return vec;
}

bool Config::load(const Json::Value& obj)
{
    /// root items: app, comment, options
    /// "app" is used to group important information and show on top of all others

    /// Valid JSON of another shape - a list, a number, "app" that is a text - is refused: isMember()
    /// throws on it (2026-12-30, ported from banksiagui)
    if (!obj.isObject() || !obj.isMember("app") || !obj["app"].isObject()) {
        return false;
    }

    empty = false;

    /// Every field below goes through the jsonGet* helpers: jsoncpp's asX()
    /// throws on a type mismatch, and a single hand-edited or version-shifted
    /// field must not abort the whole engine list.
    const auto& app = obj["app"];

    {
        auto n = jsonGetString(app, "name");
        if (!n.empty()) {
            fullName = name = n;
        }
    }

    author = jsonGetString(app, "author", author);
    idName = jsonGetString(app, "idName", idName);
    engineAbout = jsonGetString(app, "engineAbout", engineAbout);

    if (name.empty()) {
        name = "<<<" + getFileName(command) + ">>>";
    }

    protocol = protocolFromString(jsonGetString(app, "protocol"));

    comment = jsonGetString(obj, "comment", comment);
    logo = jsonGetString(app, "logo", logo);
    countryCode = jsonGetString(app, "country code", countryCode);

    gpu = jsonGetBool(app, "gpu", false);

    elo = jsonGetInt(app, "elo", elo);

    if (app.isMember("color")) {
        color = static_cast<uint32_t>(jsonGetInt64(app, "color", color));

        /// alpha = 0 is not allowed
        if ((color & 0xff000000) == 0) {
            color |= 0xff000000;
        }
    }


    if (!app.isMember("command")) {
        return false;
    }
    command = jsonGetString(app, "command");
    if (command.empty()) {
        return false;
    }

    workingFolder = jsonGetString(app, "working folder");
    if (workingFolder.empty()) {
        workingFolder = getFolder(command);
    }

    ponderable = jsonGetBool(app, "ponderable", ponderable); /// useful for Winboard only

    benchmark = jsonGetString(app, "benchmark", benchmark);

#ifdef _XIANGQI_
    if (protocol == Protocol::ucci) {
        moveFormat = banksia::moveFormat_ucci;
    } else {
        moveFormat.rankFrom1 = jsonGetBool(app, "rankFrom1", moveFormat.rankFrom1);

        if (app.isMember("charSet")) {
            auto k = std::min(static_cast<int>(FENCharactorSet::max) - 1,
                              std::max(0, jsonGetInt(app, "charSet", 0)));
            moveFormat.charSet = static_cast<FENCharactorSet>(k);
        }
    }

#endif

    variantSet.clear();
    if (app.isMember("variants")) {
        for (auto&& str : jsonStringArray(app["variants"])) {
            variantSet.insert(str);
        }
    }

    argumentList.clear();
    if (app.isMember("arguments")) {
        argumentList = jsonStringArray(app["arguments"]);
    }

    initStringList.clear();
    if (app.isMember("initStrings")) {
        initStringList = jsonStringArray(app["initStrings"]);
    }


    optionList.clear();
    if (obj.isMember("options")) {
        const Json::Value& array = obj["options"];
        for (Json::Value::const_iterator it = array.begin(); it != array.end(); ++it) {
            /// Isolate each option: a malformed one should not discard the
            /// engine's whole option list.
            try {
                Option engineOption(*it);
                if (engineOption.isValid()) {
                    appendOption(engineOption);
                }
            } catch (const std::exception& e) {
                std::cerr << "Warning: skipping malformed option in engine '" << name << "' - " << e.what()
                          << std::endl;
            }
        }
    }

    return true;
}

Json::Value Config::saveToJson() const
{
    assert(!isHuman());

    Json::Value app, obj;
    app["name"] = name;
    app["idName"] = idName;
    app["author"] = author;
    app["protocol"] = nameFromProtocol(protocol);
    obj["comment"] = comment;

    if (!logo.empty()) {
        app["logo"] = logo;
    }

    if (!countryCode.empty()) {
        app["country code"] = countryCode;
    }

    app["gpu"] = gpu;
    app["elo"] = elo;
    app["color"] = color;

    app["command"] = command;
    app["working folder"] = workingFolder;

    if (protocol == Protocol::wb) { /// useful for Winboard only
        app["ponderable"] = ponderable;
    }


    if (!benchmark.empty()) {
        app["benchmark"] = benchmark;
    }

#ifdef _XIANGQI_
    app["rankFrom1"] = moveFormat.rankFrom1;
    app["charSet"] = static_cast<int>(moveFormat.charSet);
#endif

    if (!variantSet.empty()) {
        Json::Value array;
        for (auto&& s : variantSet) {
            if (!s.empty()) {
                array.append(s);
            }
        }
        app["variants"] = array;
    }

    if (argumentList.empty()) {
        app["arguments"] = Json::arrayValue;
    } else {
        Json::Value array;
        for (auto&& s : argumentList) {
            if (!s.empty()) {
                array.append(s);
            }
        }
        app["arguments"] = array;
    }

    if (initStringList.empty()) {
        app["initStrings"] = Json::arrayValue;
    } else {
        Json::Value array;
        for (auto&& s : initStringList) {
            if (!s.empty()) {
                array.append(s);
            }
        }
        app["initStrings"] = array;
    }

    obj["app"] = app;

    if (optionList.empty()) {
        obj["options"] = Json::arrayValue;
    } else {
        Json::Value array;
        for (auto&& option : optionList) {
            auto o = option.saveToJson();
            array.append(o);
        }
        obj["options"] = array;
    }

    return obj;
}

std::map<std::string, std::string> Config::getChangedOptionMap() const
{
    std::map<std::string, std::string> theMap;

    for (auto&& o : optionList) {
        switch (o.type) {
            case OptionType::file:
            case OptionType::path:
            case OptionType::string:
                if (!o.string.empty() && o.string != o.defaultString) {
                    theMap[o.name] = o.string;
                }
                break;
            case OptionType::spin:
                if (o.value != o.defaultValue) {
                    theMap[o.name] = std::to_string(o.value);
                }
                break;
            case OptionType::check:
                if (o.checked != o.defaultChecked) {
                    theMap[o.name] = std::to_string(o.checked);
                }
                break;

            default:
                break;
        }
    }

    return theMap;
}

bool Config::isValid() const
{
    if (isHuman()) {
        return true;
    }

    if (name.empty() || fullName.empty()) {
        return false;
    }

    if (remote && empty) {
        assert(fullName.size() > name.size());
        return true;
    }

    if (empty || protocol >= Protocol::none) {
        return false;
    }

    if (command.empty()) {
        return false;
    }
    for (auto&& option : optionList) {
        if (!option.isValid()) {
            return false;
        }
    }
    return true;
}


std::string Config::toString() const
{
    std::ostringstream stringStream;
    stringStream << "Config: " << name << ", " << idName << ", " << nameFromProtocol(protocol) << ", "
                 << command << ", " << workingFolder << std::endl;

    stringStream << "variantSet sz: " << variantSet.size() << ": ";
    for (auto&& v : variantSet) {
        stringStream << v << "; ";
    }
    stringStream << std::endl;

    stringStream << "optionList sz: " << optionList.size() << ": ";
    for (auto&& v : optionList) {
        stringStream << v.toString() << "; ";
    }
    stringStream << std::endl;

    return stringStream.str();
}

Option* Config::getOption(const std::string& name)
{
    auto lowerName = name;
    toLower(lowerName);
    for (auto&& option : optionList) {
        if (option.lowerName == lowerName) {
            return &option;
        }
    }
    return nullptr;
}

const Option* Config::getOption(const std::string& name) const
{
    auto lowerName = name;
    toLower(lowerName);
    for (auto&& option : optionList) {
        if (option.lowerName == lowerName) {
            return &option;
        }
    }
    return nullptr;
}

void Config::updateOption(const Option& o)
{
    for (auto&& option : optionList) {
        if (option.name == o.name) {
            if (option != o) {
                option.update(o);
            }
            return;
        }
    }

    appendOption(o);
}

void Config::appendOption(const Option& option)
{
    if (option.lowerName == "ponder") {
        ponderable = true;
    }

    if (option.lowerName == "uci_variant") {
        for (auto&& s : option.choiceList) {
            variantSet.insert(s);
        }
    }

    optionList.push_back(option);
    optionNameSet.insert(option.lowerName);
}

bool Config::updateOptionValue(const std::string& name, int val)
{
    auto option = getOption(name);
    if (option == nullptr) return false;
    option->value = val;
    assert(option->type == OptionType::spin);
    return true;
}

bool Config::updateOptionValue(const std::string& name, bool val)
{
    auto option = getOption(name);
    if (option == nullptr) return false;
    option->checked = val;
    assert(option->type == OptionType::check);

    return true;
}

bool Config::updateOptionValue(const std::string& name, const std::string& val)
{
    auto option = getOption(name);
    if (option == nullptr) return false;
    option->string = val;
    assert(option->type == OptionType::string);
    return true;
}


bool Config::supportVariant(ChessVariant variant) const
{
#ifdef _BANKSIA_
    if (variant == ChessVariant::none || (variant == ChessVariant::standard && variantSet.empty())) {
        return true;
    }

    if (variant == ChessVariant::chess960) {
        return getOption("uci_chess960") || variantSet.find("chess960") != variantSet.end()
               || variantSet.find("fischerandom") != variantSet.end();
    }
#else
    if (variant == ChessVariant::none || (variant == ChessVariant::xq && variantSet.empty())) {
        return true;
    }

#endif

    auto variantName = chessVariant2String(variant);
    auto r = variantSet.find(variantName) != variantSet.end();

    if (!r && variant == ChessVariant::standard) {
        r = variantSet.find("normal") != variantSet.end() || variantSet.find("ordinary") != variantSet.end()
            || variantSet.find("chess") != variantSet.end();
    }

    return r;
}


bool Config::isOnLc0VerboseMoveStats() const
{
    const static std::string s0 = "verbosemovestats";
    const static std::string s1 = "loglivestats";
    if (optionNameSet.find(s0) != optionNameSet.end() && optionNameSet.find(s1) != optionNameSet.end()) {
        auto option0 = getOption(s0);
        auto option1 = getOption(s1);
        return option0 && option0->checked && option1 && option1->checked;
    }

    return false;
}
