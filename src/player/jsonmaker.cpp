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
#include <assert.h>
#include <fstream>
#include <sstream>

#include "jsonmaker.h"

#include "mng/configmng.h"

using namespace banksia;

static auto& jsonTourString() // built on first use, not at load time (clazy non-pod-global-static)
{
    static const std::string v = "{\n"
          "    \"base\" :\n"
          "    {\n"
          "        \"concurrency\" : 2,\n"
          "        \"concurrencyThreads\" : false,\n"
          "        \"event\" : \"Computer event\",\n"
          "        \"games per pair\" : 2,\n"
          "        \"swap pair sides\" : true,\n"
          "        \"guide\" : \"type: roundrobin, knockout, swiss; event, site for PGN tags; shuffle: "
          "random players for roundrobin or swiss\",\n"
          "        \"ponder\" : false,\n"
          "        \"resumable\" : true,\n"
          "        \"shuffle players\" : false,\n"
          "        \"site\" : \"Somewhere on Earth\",\n"
          "        \"swiss rounds\" : 6,\n"
          "        \"type\" : \"roundrobin\"\n"
          "    },\n"
          "    \"engine configurations\" :\n"
          "    {\n"
          "        \"path\" : \"\",\n"
          "        \"update\" : false\n"
          "    },\n"
          "    \"inclusive players\" :\n"
          "    {\n"
          "        \"guide\" : \"matches are counted with players in this list only; side: white, black, "
          "any\",\n"
          "        \"mode\" : false,\n"
          "        \"players\" : [ ],\n"
          "        \"side\" : \"black\"\n"
          "    },\n"
          "    \"logs\" :\n"
          "    {\n"
          "        \"engine\" :\n"
          "        {\n"
          "            \"game title surfix\" : true,\n"
          "            \"guide\" : \"one file: if false, games are stored in multi files using game indexes "
          "as surfix; game title surfix: use players names, results for file name surfix, affective only "
          "when 'one file' is false; separate by sides: each side has different logs\",\n"
          "            \"mode\" : true,\n"
          "            \"one file\" : false,\n"
          "            \"path\" : \"logengine.txt\",\n"
          "            \"separate by sides\" : false,\n"
          "            \"show time\" : true\n"
          "        },\n"
          "        \"pgn\" :\n"
          "        {\n"
          "            \"game title surfix\" : true,\n"
          "            \"guide\" : \"one file: if false, games are stored in multi files using game indexes "
          "as surfix; game title surfix: use players names, results for file name surfix, affective only "
          "when 'one file' is false; rich info: log more info such as scores, depths, elapses\",\n"
          "            \"mode\" : true,\n"
          "            \"one file\" : true,\n"
          "            \"path\" : \"games.pgn\",\n"
          "            \"rich info\" : true\n"
          "        },\n"
          "        \"result\" :\n"
          "        {\n"
          "            \"mode\" : true,\n"
          "            \"path\" : \"logresult.txt\"\n"
          "        }\n"
          "    },\n"
          "    \"openings\" :\n"
          "    {\n"
          "        \"base\" :\n"
          "        {\n"
          "            \"guide\" : \"seed for random, -1 completely random; select types: samepair: same "
          "opening for a pair, same2gamepair: same opening for 2 swapped-sides games of a pair, allnew: all "
          "games use different openings, allone: all games use one opening, from 'allone fen' or 'allone san "
          "moves' or books\",\n"
          "            \"seed\" : -1,\n"
          "            \"select type\" : \"allnew\"\n"
          "        },\n"
          "        \"books\" :\n"
          "        [\n"
          "            {\n"
          "                \"mode\" : false,\n"
          "                \"path\" : \"\",\n"
          "                \"type\" : \"epd\"\n"
          "            },\n"
          "            {\n"
          "                \"mode\" : false,\n"
          "                \"path\" : \"\",\n"
          "                \"type\" : \"pgn\"\n"
          "            },\n"
          "            {\n"
          "                \"guide\" : \"maxply: ply to play; top100: percents of top moves (for a given "
          "position) to select ranndomly an opening move, 0 is always the best\",\n"
          "                \"maxply\" : 12,\n"
          "                \"mode\" : false,\n"
          "                \"path\" : \"\",\n"
          "                \"top100\" : 20,\n"
          "                \"type\" : \"polyglot\"\n"
          "            }\n"
          "        ]\n"
          "    },\n"
          "    \"endgames\" : {\n"
          "        \"guide\" : \"syzygypath used for both 'override options' and 'game adjudication'\",\n"
          "        \"syzygypath\" : \"\"\n"
          "    },\n"
          "    \"game adjudication\" :\n"
          "    {\n"
          "        \"mode\" : true,\n"
          "        \"guide\" : \"finish and adjudicate result; set game length zero to turn it off; "
          "tablebase path is from endgames\",\n"
          "        \"draw if game length over\" : 500,\n"
          "        \"tablebase max pieces\" : 7,\n"
          "        \"tablebase\" : true\n"
          "    },\n"
          "    \"override options\" :\n"
          "    {\n"
          "        \"base\" :\n"
          "        {\n"
          "            \"guide\" : \"threads (cores), memory (hash), syzygypath (from endgames) will "
          "overwrite for any relative options (both UCI and Winboard), memory in MB, set zero/empty to "
          "disable them; options will relplace engines' options which are same names and types, 'value' is "
          "the most important, others ignored; to avoid some options from specific engines being overridden, "
          "add and set field 'overridable' to false for them\",\n"
          "            \"mode\" : true,\n"
          "            \"threads\" : 1,\n"
          "            \"memory\" : 64\n"
          "        },\n"
          "        \"options\" :\n"
          "        [\n"
          "            {\n"
          "                \"default\" : 2,\n"
          "                \"max\" : 100,\n"
          "                \"min\" : 1,\n"
          "                \"name\" : \"SyzygyProbeDepth\",\n"
          "                \"type\" : \"spin\",\n"
          "                \"value\" : 1\n"
          "            },\n"
          "            {\n"
          "                \"default\" : false,\n"
          "                \"name\" : \"Syzygy50MoveRule\",\n"
          "                \"type\" : \"check\",\n"
          "                \"value\" : true\n"
          "            },\n"
          "            {\n"
          "                \"default\" : 6,\n"
          "                \"max\" : 7,\n"
          "                \"min\" : 0,\n"
          "                \"name\" : \"SyzygyProbeLimit\",\n"
          "                \"type\" : \"spin\",\n"
          "                \"value\" : 7\n"
          "            }\n"
          "        ]\n"
          "    },\n"
          "    \"players\" :\n"
          "    [\n"
          "        \"stockfish\",\n"
          "        \"fruit\",\n"
          "        \"crafty\",\n"
          "        \"gaviota-1.0\"\n"
          "    ],    \n"
          "    \"time control\" :\n"
          "    {\n"
          "        \"guide\" : \"unit's second; time: could be a real number (e.g. 6.5 for 6.5s) or a string "
          "(e.g. '2:10:30' for 2h 20m 30s); mode: standard, infinite, depth, movetime; margin: an extra "
          "delay time before checking if time's over\",\n"
          "        \"increment\" : 0.5,\n"
          "        \"margin\" : 0.8,\n"
          "        \"mode\" : \"standard\",\n"
          "        \"moves\" : 40,\n"
          "        \"time\" : 6.5\n"
          "    }\n"
          "}";
    return v;
}


JsonMaker::JsonMaker() { }

JsonMaker::~JsonMaker()
{
    shutdown();
}

bool JsonMaker::isValid() const
{
    return true;
}

std::string JsonMaker::toString() const
{
    std::ostringstream stringStream;
    return stringStream.str();
}

void JsonMaker::tickWork()
{
    if (state != JsonMakerState::working) {
        return;
    }


    if (idleWatch.longerThan(idle_max)) {
        std::cout << "Error: idle too long. Force to quit!" << std::endl;
        completed();
        return;
    }

    std::vector<JsonEngine*> removingEngineVec;
    for (auto&& e : workingEngineVec) {
        e->tickWork();
        if (e->isFinished()) {
            removingEngineVec.push_back(e);
            progressCnt++;
        }
    }

    if (!removingEngineVec.empty() && progressFunc) {
        (progressFunc)(progressCnt, progressInit);
    }

    for (auto&& e : removingEngineVec) {
        auto it = std::find(workingEngineVec.begin(), workingEngineVec.end(), e);
        if (it == workingEngineVec.end()) {
            std::cout << "Error: cannot delete the engine: " << e->getName() << std::endl;
        } else {
            workingEngineVec.erase(it);
        }
        delete e;
    }

    /// kick start one each time, not all at one
    if (!configVec.empty() && static_cast<int>(workingEngineVec.size()) < concurrency) {
        idleWatch.reset();
        auto config = configVec.back();
        configVec.pop_back();

        auto jsonEngine = new JsonEngine(*config);
        workingEngineVec.push_back(jsonEngine);

        jsonEngine->kickStart([=, this](Config* rConfig) {
            idleWatch.reset();

            if (rConfig) {
                if (rConfig->name.empty() || rConfig->name.find("<<<") != std::string::npos) {
                    if (!rConfig->idName.empty()) {
                        rConfig->name = rConfig->idName;
                    } else {
#if (defined(_WIN32) || defined(_WIN64))
                        rConfig->name = getFileName(rConfig->command);
#else
                        rConfig->name = getFileNameAndExt(rConfig->command);
#endif
                    }
                }

                std::cout << "OK, an engine detected: " << rConfig->name << ", "
                          << nameFromProtocol(rConfig->protocol) << std::endl;
                goodConfigVec.push_back(*rConfig);
            } else {
                std::cout << "  not an engine: " << config->command << std::endl;
            }
        });
    }

    /// Completed
    if (configVec.empty() && workingEngineVec.empty()) {
        completed();
    }
}


void JsonMaker::completed()
{
    state = JsonMakerState::done;

    if (timer) {
        timer->remove(mainTimerId);
        timer.reset();
    }
    mainTimerId = noTimerId;
    std::cout << "All engines / executable files are checked, finishing! Total engines: "
              << goodConfigVec.size() << std::endl;

    std::sort(goodConfigVec.begin(), goodConfigVec.end(), [](const Config& l, const Config& r) {
        auto lname = l.name, rname = r.name;
        toLower(lname);
        toLower(rname);
        return lname.compare(rname) < 0;
    });

    for (auto&& c : goodConfigVec) {
        auto config = new Config;
        *config = c;
        if (config->fullName.empty()) {
            config->fullName = config->name;
        }
        assert(!config->empty);
        assert(config->isValid());
        configMng.insert(config, true);
    }

    if (completedTask) {
        configMng.save();
        (completedTask)(goodConfigVec);
        return;
    }

    /// update tour json
    {
        Json::Value jsonData;
        JsonSavable::loadFromJsonFile(jsonTourMngPath, jsonData, false);
        if (!jsonData.isObject()) {
            jsonData = Json::Value(Json::objectValue);
        }

        Json::Value sample;
        JsonSavable::loadFromJsonString(jsonTourString(), sample, true);

        /// Log and PGN files go beside the tournament file being written, which is
        /// where -configpath put it.
        auto folder = getFolder(jsonTourMngPath);
        if (folder.empty()) {
            folder = currentWorkingFolder();
        }
        auto curPath = folder + folderSlash;
        auto logs = sample["logs"];
        logs["engine"]["path"] = curPath + logs["engine"]["path"].asString();
        logs["pgn"]["path"] = curPath + logs["pgn"]["path"].asString();
        logs["result"]["path"] = curPath + logs["result"]["path"].asString();
        sample["logs"] = logs;

        Jsonable::merge(jsonData, sample, JsonMerge::fillmissing);

        auto s = "engine configurations";
        Json::Value v;
        if (jsonData.isMember(s)) {
            v = jsonData[s];
        }
        v["path"] = jsonEngineConfigPath;
        if (!v.isMember("update")) {
            v["update"] = false;
        }
        jsonData[s] = v;

        s = "players";
        {
            Json::Value v;
            std::string preName;
            for (auto&& c : goodConfigVec) {
                if (preName == c.name) continue;
                v.append(c.name);
                preName = c.name;
            }
            jsonData[s] = v;
        }

        auto jsonBeautifulMode = true;
        auto bkJsonPath = jsonTourMngPath + ".bk";
        JsonSavable::saveToJsonFile(jsonTourMngPath, bkJsonPath, jsonData, jsonBeautifulMode);
    }


    if (!jsonEngineConfigPath.empty()) {
        configMng.setJsonPath(jsonEngineConfigPath);
    }
    configMng.save();

    if (consoleMode) {
        /// WARNING: exit the app here after completed the maker
        exitConsole(0);
    }
}

void JsonMaker::shutdown()
{
    state = JsonMakerState::done;
    if (mainTimerId != noTimerId) {
        if (timer) {
            timer->remove(mainTimerId);
            timer.reset();
        }
        mainTimerId = noTimerId;
    }
}

void JsonMaker::build(Config* config)
{
    configVec.clear();
    configVec.push_back(config);

    kickStart();
}

void JsonMaker::build(const std::string& mainEnginesPath, int _concurrency)
{
    motherEngineFolder = mainEnginesPath; // "/Users/nguyenpham/workspace/BanksiaMatch";
    concurrency = _concurrency;

    /// Both of these must end the job with a message: in console mode the main
    /// thread parks waiting for the worker to end the process, so `-u` with no
    /// -d, or against a folder with no engines in it, would hang forever.
    if (motherEngineFolder.empty()) {
        std::cerr << "Error: -u needs an engine folder: -d PATH" << std::endl;
        completed();
        return;
    }

    startTime = time(nullptr);
    auto allPaths = listExcecutablePaths(motherEngineFolder);

    if (allPaths.empty()) {
        std::cerr << "Error: no runnable engine found in " << motherEngineFolder << "." << std::endl;
        completed();
        return;
    }
    configVec.clear();

    /// Scan engines
    configMng.setEditingMode(true);

    /// Verify
    std::set<std::string> pathSet;
    for (auto&& config :
         configMng.configList(ChessVariant::none,
                              std::set<ConfigSelection> { ConfigSelection::uci, ConfigSelection::wb })) {
        if (config->command.empty() || pathSet.find(config->command) != pathSet.end()) {
            continue;
        }
        pathSet.insert(config->command);
    }

    for (auto&& path : allPaths) {
        if (path.empty() || pathSet.find(path) != pathSet.end()) continue;
        auto config = new Config;
        config->command = path;
        config->workingFolder = getFolder(path);
        config->createRandomColor();
        config->empty = false;
        configVec.push_back(config);
    }

    std::cout << "JsonMaker::build, configVec.size: " << configVec.size() << std::endl;
    if (!configVec.empty()) {
        kickStart();
        return;
    }

    /// Executables were found but none of them are usable engines.
    std::cerr << "Error: nothing runnable in " << motherEngineFolder << "." << std::endl;
    completed();
}


void JsonMaker::setOutputPaths(const std::string& tourJsonPath, const std::string& engineConfigPath)
{
    jsonTourMngPath = tourJsonPath;
    jsonEngineConfigPath = engineConfigPath;
}


void JsonMaker::updateConfigs(int _concurrency)
{
    startTime = time(nullptr);

    concurrency = _concurrency;

    /// Scan engines
    configMng.setEditingMode(true);
    configVec = configMng.configList(ChessVariant::none,
                                     std::set<ConfigSelection> { ConfigSelection::uci, ConfigSelection::wb });
    kickStart();
}


void JsonMaker::kickStart()
{
    std::cout << " executable file number: " << configVec.size() << ", concurrency: " << concurrency
              << std::endl
              << std::endl;

    progressCnt = 0;
    progressInit = configVec.size();
    state = JsonMakerState::working;

    if (!timer) {
        timer = std::make_unique<CppTime::Timer>();
    }
    mainTimerId = timer->add(
            std::chrono::milliseconds(20), [=, this](CppTime::timer_id) { tick(); },
            std::chrono::milliseconds(20));
}

#if (defined(_WIN32) || defined(_WIN64))

bool JsonMaker::isRunable(const std::string& path)
{
    return isExecutable(path);
}

#else

static auto& extSet() // built on first use, not at load time (clazy non-pod-global-static)
{
    static const std::set<std::string> v{
    "txt",  "pdf", "ini",  "db",   "mak", "def",  "prj",  "sln", "dat", "htm",  "html", "xml",
    "json", "doc", "docx", "rtf",  "md",  "md5",  "log",  "bk",  "jpg", "jpeg", "gif",  "png",
    "bmp",  "ico", "rc",   "rb",   "zip", "7z",   "rar",  "arj", "gz",  "tgz",  "bok",  "pgn",
    "lrn",  "epd", "rtbw", "rtbz", "cp4", "atbw", "atbz", "emd", "cmp", "h",    "hpp",  "c",
    "cpp",  "cc",  "java", "bas",  "o",   "obj",  "bat",  "bin", "exe", "dll"
};
    return v;
}

static auto& exclusiveFileNameSet() // built on first use, not at load time (clazy non-pod-global-static)
{
    static const std::set<std::string> v{
    "makefile",
    "readme",
    "license",
};
    return v;
}

bool JsonMaker::isRunable(const std::string& path)
{
    if (!isExecutable(path)) return false;

    auto p = path.rfind(".");
    if (p != std::string::npos && path.size() - p <= 5) {
        auto extString = path.substr(p + 1);
        toLower(extString);
        if (extSet().find(extString) != extSet().end()) {
            return false;
        }
    }

    auto fileName = getFileName(path);
    toLower(fileName);
    return exclusiveFileNameSet().find(fileName) == exclusiveFileNameSet().end();
}

#endif

std::vector<std::string> JsonMaker::listExcecutablePaths(const std::string& dirname)
{
    auto fullpath = getFullPath(dirname.c_str());
    auto vec = listdir(fullpath);

    std::vector<std::string> v;
    for (auto&& path : vec) {
        if (isRunable(path)) {
            v.push_back(path);
        }
    }
    return v;
}
