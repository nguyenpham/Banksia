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
#include <algorithm>
#include "configmng.h"
#include "player/player.h"


/////////////////////////////////
namespace banksia {
    ConfigMng configMng;
};

using namespace banksia;


/////////////////////////////////////////////
ConfigMng::ConfigMng() { }

ConfigMng::~ConfigMng()
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    for (auto&& it : configMap) {
        delete it.second;
    }
    configMap.clear();
}


void ConfigMng::save()
{
    JsonSavable::saveToJsonFile(true);
}

bool ConfigMng::isValid() const
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    for (auto&& p : configMap) {
        if (p.first.empty() || !p.second->isValid() || p.first != p.second->name) {
            return false;
        }
    }
    return true;
}

std::string ConfigMng::toString() const
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    std::ostringstream stringStream;
    for (auto&& p : configMap) {
        stringStream << p.second->toString() << std::endl;
    }
    stringStream << std::endl;
    return stringStream.str();
}

bool ConfigMng::empty() const
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    return configMap.empty();
}

bool ConfigMng::isNameExistent(const std::string& name) const
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    auto str = name;
    toLower(str);
    return configMap.find(str) != configMap.end();
}

int ConfigMng::removeNotExistentInFolder(const std::string& _folder)
{
    if (_folder.empty()) return 0;
    auto folder = _folder;
    auto lastChar = folder.at(folder.size() - 1);
    if (lastChar != '\\' && lastChar != '/') {
        folder += folderSlash;
    }
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    auto cnt = 0;
    for (auto it = configMap.begin(); it != configMap.end();) {
        if (startsWith(it->second->command, folder) && banksia::getFileSize(it->second->command) == 0) {
            ++cnt;
            std::cout << "WARNING: ConfigMng::removeNotExistentInFolder, remove not existern engine "
                      << it->second->command << std::endl;
            it = configMap.erase(it);
        } else {
            ++it;
        }
    }
    return cnt;
}

size_t ConfigMng::size() const
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    return configMap.size();
}

void ConfigMng::clear()
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    configMap.clear();
}

/// Name an entry that could not be loaded, and say what is wrong with it where
/// that is knowable. Banksia GUI and MoonRiver write engines this build has no
/// player for -- `mix` engines, and humans -- so an unusable entry is an
/// ordinary thing to meet in a shared configuration, not a corrupt file.
static std::string describeSkippedEntry(const Json::Value& entry)
{
    std::string name, protocol;
    if (entry.isObject() && entry.isMember("app")) {
        const auto& app = entry["app"];
        if (app.isObject()) {
            if (app.isMember("name") && app["name"].isString()) {
                name = app["name"].asString();
            }
            if (app.isMember("protocol") && app["protocol"].isString()) {
                protocol = app["protocol"].asString();
            }
        }
    }

    std::string str = name.empty() ? std::string("<unnamed>") : ("\"" + name + "\"");

    if (!protocol.empty() && protocolFromString(protocol) == Protocol::none) {
        str += " - protocol \"" + protocol + "\" is not supported by this build";
    } else if (Human::isHumanName(name)) {
        str += " - a human player; this build plays engines only";
    }
    return str;
}

bool ConfigMng::parseJsonAfterLoading(Json::Value& jsonData)
{
    auto humanConfig = new Config();
    humanConfig->fullName = Human::humanName;
    humanConfig->name = Human::humanName; // Human::humanDisplayName;
    humanConfig->empty = false;
    assert(humanConfig->isHuman());
    insert(humanConfig, true);

    /// An empty engine list was saved as `null` (a default Json::Value with nothing appended)
    if (jsonData.isNull()) {
        return true;
    }
    if (!jsonData.isArray() && !jsonData.isObject()) {
        std::cerr << "Error: engine config json is neither an array nor an object" << std::endl;
        return false;
    }

    auto skipped = 0;
    for (Json::Value::const_iterator it = jsonData.begin(); it != jsonData.end(); ++it) {
        // Each entry is isolated: a single malformed engine (wrong value type,
        // truncated record) is skipped and the rest survive.
        try {
            /// unique_ptr so a throw inside load() cannot leak the Config.
            auto config = std::make_unique<Config>();
            if (!config->load(*it)) {
                skipped++;
                std::cerr << "Warning: skipping engine config entry " << describeSkippedEntry(*it)
                          << std::endl;
                continue;
            }
            /// insert() takes ownership on this path (autoDelete = true) and
            /// frees the object itself if it rejects it.
            if (!insert(config.release(), true)) {
                skipped++;
                std::cerr << "Warning: skipping engine config entry " << describeSkippedEntry(*it)
                          << " - a config of that name is already loaded" << std::endl;
            }
        } catch (const std::exception& e) {
            skipped++;
            std::cerr << "Warning: skipping a malformed engine config entry - " << e.what() << std::endl;
        }
    }

    if (skipped > 0) {
        std::cerr << "Warning: " << skipped << " engine config entry(ies) were skipped as invalid"
                  << std::endl;
    }

    return true;
}

Json::Value ConfigMng::createJsonForSaving()
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    Json::Value jsonData(Json::arrayValue); /// [] when there is no engine, never null
    for (auto&& s : configMap) {
        if (s.second->isHuman() || s.second->remote || s.second->empty) continue;
        auto obj = s.second->saveToJson();
        jsonData.append(obj);
    }

    return jsonData;
}

const Config* ConfigMng::get(const std::string& name) const
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    auto str = name;
    toLower(str);
    auto it = configMap.find(str);
    auto config = it != configMap.end() ? it->second : nullptr;
    checkRequestRemote(config);
    return config;
}

Config* ConfigMng::get(const std::string& name)
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    auto str = name;
    toLower(str);
    auto it = configMap.find(str);
    auto config = it != configMap.end() ? it->second : nullptr;
    checkRequestRemote(config);
    return config;
}

Config* ConfigMng::getAt(int idx)
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    if (idx >= 0 && idx < static_cast<int>(configMap.size())) {
        auto it = configMap.begin();
        std::advance(it, idx);
        return it->second;
    }
    return nullptr;
}

std::string ConfigMng::getFullEngineName(const std::string& str) const
{
    /// check and get remote name
    if (str.find(':') != std::string::npos) {
        auto config = banksia::configMng.get(str);
        if (config) {
            return config->fullName;
        }
    }
    return str;
}

int ConfigMng::getElo(const std::string& name)
{
    auto config = get(name);
    return config ? config->elo : 0;
}

bool ConfigMng::remove(const std::string& name)
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    if (!name.empty()) {
        auto str = name;
        toLower(str);
        auto it = configMap.find(str);
        if (it != configMap.end()) {
            configMap.erase(it);
            return true;
        }
    }

    return false;
}

bool ConfigMng::renameEngine(const std::string& oldName, const std::string& newName)
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    auto r = false;
    if (!oldName.empty() && !newName.empty() && oldName != newName) {
        auto str = oldName;
        toLower(str);
        auto it = configMap.find(str);
        if (it != configMap.end()) {
            auto newConfig = it->second;
            configMap.erase(it);

            newConfig->fullName = newConfig->name = newName;
            r = insert(newConfig, true);
        }
    }
    return r;
}

bool ConfigMng::update(Config* config, bool autoDelete)
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    return insert(config, autoDelete);
}

bool ConfigMng::insert(Config* config, bool autoDelete)
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    if (config->isValid() || (editingMode && !config->command.empty())) {
        auto str = config->name;
        toLower(str);

        auto it = configMap.find(str);
        if (it != configMap.end()) {
            it->second->cloneFrom(config);
            if (autoDelete) {
                delete config;
            }
        } else {
            configMap[str] = config;
        }

        if (netEngine_changedListCallback) {
            netEngine_changedListCallback();
        }
        return true;
    }

    if (autoDelete) {
        delete config;
    }
    return false;
}

/// update back to original source if user changed options
void ConfigMng::checkUpdateback2Remote(const Config* config) const
{
    if (config->remote && !config->empty && netEngine_changedConfigCallback) {
        netEngine_changedConfigCallback(config);
    }
}

void ConfigMng::checkRequestRemote(const Config* config) const
{
    if (config && config->empty && netEngine_requestConfig) {
        assert(config->remote);
        netEngine_requestConfig(config->fullName);
    }
}


std::vector<Config*> ConfigMng::configList(ChessVariant variant,
                                           const std::set<ConfigSelection>& configSelectionSet) const
{
    std::lock_guard<std::recursive_mutex> lock(configMutex);
    std::vector<Config*> list;

    std::set<Protocol> protocolSet;
    if (configSelectionSet.find(ConfigSelection::uci) != configSelectionSet.end()) {
        protocolSet.insert(Protocol::uci);
#ifdef _XIANGQI_
        protocolSet.insert(Protocol::ucci);
#endif
    }
    if (configSelectionSet.find(ConfigSelection::wb) != configSelectionSet.end()) {
        protocolSet.insert(Protocol::wb);
    }

    for (auto&& c : configMap) {
        if (c.second->isHuman()) {
            if (configSelectionSet.find(ConfigSelection::human) != configSelectionSet.end()) {
                list.push_back(c.second);
            }
            continue;
        }

        if (c.second->remote) {
            if (configSelectionSet.find(ConfigSelection::net) == configSelectionSet.end()) {
                continue;
            }
        } else if ((variant != banksia::ChessVariant::none && !c.second->supportVariant(variant))
                   || protocolSet.find(c.second->protocol) == protocolSet.end()) {
            continue;
        }
        list.push_back(c.second);
    }

    return list;
}

/// all but human
std::vector<Config*> ConfigMng::configList(ChessVariant variant) const
{
    return configList(variant, std::set<ConfigSelection> { ConfigSelection::uci, ConfigSelection::wb,
                                                           ConfigSelection::net });
}

std::vector<std::string> ConfigMng::nameList(ChessVariant variant) const
{
    auto list = configList(variant, std::set<ConfigSelection> { ConfigSelection::uci, ConfigSelection::wb,
                                                                ConfigSelection::net });

    std::vector<std::string> vec;
    for (auto&& cfg : list) {
        vec.push_back(cfg->name);
    }

    std::sort(vec.begin(), vec.end(), [](const std::string& _a, const std::string& _b) -> bool {
        auto a = _a, b = _b;
        banksia::toLower(a);
        banksia::toLower(b);
        return a < b;
    });
    return vec;
}
