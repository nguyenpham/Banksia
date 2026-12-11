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

#include "time.h"

using namespace banksia;

TimeController::TimeController() { }

void TimeController::setup(TimeControlMode _mode, int val, double t0, double t1, double t2)
{
    mode = _mode;

    switch (mode) {
        case TimeControlMode::infinite:
            break;
        case TimeControlMode::depth:
            depth = val;
            break;
        case TimeControlMode::movetime:
            time = t0;
            break;
        case TimeControlMode::allmoves:
        case TimeControlMode::standard:
            moves = val;
            time = t0;
            increment = t1;
            margin = t2;
            break;
        case TimeControlMode::nodes:
            nodes = val;
            break;
        default:
            break;
    }
}

TimeController::~TimeController() { }

bool TimeController::equal(const TimeController& o) const
{
    if (mode != o.mode) {
        return false;
    }

    switch (mode) {
        case TimeControlMode::depth:
            return depth == o.depth;
        case TimeControlMode::movetime:
            return static_cast<int>(time * 10) == static_cast<int>(o.time * 10);
        case TimeControlMode::standard:
            if (moves != o.moves) {
                return false;
            }
            // throught
        case TimeControlMode::allmoves:
            return static_cast<int>(time * 10) == static_cast<int>(o.time * 10)
                   && static_cast<int>(increment * 1000) == static_cast<int>(o.increment * 1000)
                   && static_cast<int>(margin * 1000) == static_cast<int>(o.margin * 1000);
        case TimeControlMode::nodes:
            return nodes == o.nodes;
        default:
            break;
    }

    return true;
}

static const char* multiTypeNames[] = { "single", "multi", "armageddon", nullptr };


static const char* armageddonResultTypeNames[] = { "off", "whitemustwin", "blackmustwin", nullptr };

TcType TimeController::string2MultiType(const std::string& name)
{
    for (auto i = 0; multiTypeNames[i]; i++) {
        if (name == multiTypeNames[i]) {
            return static_cast<TcType>(i);
        }
    }
    return TcType::normal;
}

ArmageddonResultType TimeController::string2ArmageddonResultType(const std::string& name)
{
    for (auto i = 0; armageddonResultTypeNames[i]; i++) {
        if (name == armageddonResultTypeNames[i]) {
            return static_cast<ArmageddonResultType>(i);
        }
    }
    return ArmageddonResultType::white_must_win;
}

static const char* timeControllerNams[]
        = { "depth", "nodes", "movetime", "standard", "allmoves", "infinite", "none", nullptr };

TimeControlMode TimeController::string2TimeControlMode(const std::string& name)
{
    for (auto i = 0; timeControllerNams[i]; i++) {
        if (name == timeControllerNams[i]) {
            return static_cast<TimeControlMode>(i);
        }
    }
    return TimeControlMode::none;
}

std::string TimeController::toString() const
{
    std::ostringstream stringStream;

    auto t = static_cast<int>(mode);
    switch (mode) {
        case TimeControlMode::infinite:
            stringStream << timeControllerNams[t];
            break;
        case TimeControlMode::depth:
            stringStream << timeControllerNams[t] << ": " << depth;
            break;
        case TimeControlMode::movetime:
            stringStream << timeControllerNams[t] << ": " << time;
            break;
        case TimeControlMode::standard:
            stringStream << moves << "/" << time << "+" << increment;
            break;
        case TimeControlMode::allmoves:
            stringStream << time << "+" << increment;
            break;
        case TimeControlMode::nodes:
            stringStream << timeControllerNams[t] << ": " << nodes;
            break;

        default:
            break;
    }
    return stringStream.str();
}

bool TimeController::isValid() const
{
    if (static_cast<int>(mode) >= 0 && mode < TimeControlMode::none) {
        switch (mode) {
            case TimeControlMode::infinite:
                return true;
            case TimeControlMode::depth:
                return depth > 0;
            case TimeControlMode::movetime:
                return time > 0;
            case TimeControlMode::standard:
                return moves >= 0 && time > 0 && increment >= 0 && margin >= 0;
            case TimeControlMode::allmoves:
                return time > 0 && increment >= 0 && margin >= 0;
            case TimeControlMode::nodes:
                return nodes > 0;

            default:
                break;
        }
    }
    return false;
}


bool TimeController::parseTime(const Json::Value& obj)
{
    if (!obj.isMember("time")) return false;
    if (obj["time"].isString()) {
        auto s = obj["time"].asString();
        auto vec = splitString(s, ':');
        time = 0;
        for (auto&& v : vec) {
            if (v.empty()) break;
            time *= 60;
            try {
                time += std::stof(v);
            } catch (const std::exception& e) {
            }
        }
    } else {
        time = obj["time"].asDouble();
    }
    return time > 0;
}


bool TimeController::load(const Json::Value& obj)
{
    if (!obj.isMember("mode")) {
        return false;
    }
    auto str = obj["mode"].asString();
    mode = string2TimeControlMode(str);

    switch (mode) {
        case TimeControlMode::infinite:
            return true;

        case TimeControlMode::depth:
            if (!obj.isMember("depth")) return false;
            depth = obj["depth"].asInt();
            return depth > 0;

        case TimeControlMode::nodes:
            if (!obj.isMember("nodes")) return false;
            nodes = obj["nodes"].asInt();
            return nodes > 0;

        case TimeControlMode::movetime:
            return parseTime(obj);

        case TimeControlMode::standard:
        case TimeControlMode::allmoves: {
            auto s = mode == TimeControlMode::standard;
            /// "moves" is how many moves the clock covers, and 0 -- the whole
            /// game -- is what "10+0.1" means and what nearly every tournament
            /// wants. Requiring it spelled out made two of our own shipped
            /// examples fail to load, so treat it as optional and default it.
            if (!obj.isMember("time") || !obj.isMember("increment")) {
                return false;
            }
            if (!parseTime(obj)) {
                return false;
            }
            if (s) {
                moves = obj.isMember("moves") ? obj["moves"].asInt() : 0;
            }
            increment = obj["increment"].asDouble();
            margin = obj.isMember("margin") ? obj["margin"].asDouble() : 0;
            return increment >= 0 && margin >= 0 && moves >= 0;
        }
        default:
            return false;
    }

    return true;
}

Json::Value TimeController::saveToJson() const
{
    Json::Value obj;
    obj["mode"] = timeControllerNams[static_cast<int>(mode)];

    switch (mode) {
        case TimeControlMode::infinite:
            break;
        case TimeControlMode::depth:
            obj["depth"] = depth;
            break;
        case TimeControlMode::nodes:
            obj["nodes"] = nodes;
            break;
        case TimeControlMode::movetime:
            obj["time"] = time;
            break;
        case TimeControlMode::standard:
            obj["moves"] = moves;
        case TimeControlMode::allmoves:
            obj["time"] = time;
            obj["increment"] = increment;
            obj["margin"] = margin;
            break;

        default:
            break;
    }

    return obj;
}

void TimeController::cloneFrom(const TimeController& other)
{
    mode = other.mode;
    depth = other.depth;
    nodes = other.nodes;
    moves = other.moves;
    time = other.time;
    increment = other.increment;
    margin = other.margin;
    incrementMode = other.incrementMode;
}


////////////////////////
/// Every multi-timer slot exists (the timer tables show MaxMultiTimeControl rows). Not in the
/// constructor: the ICS and xiangqi-server games fill a fresh record with push_back and use
/// slots 0 and 1. Fresh settings had none, and choosing Multi timers in the Tour Creator ended
/// the program (std::out_of_range): TimeControlWidget
/// pads the record it edits.
void TimeControllerRecord::padMultiTimers()
{
    TimeController t;
    t.setup(); /// as load() always padded: 40 moves in 5 minutes
    while (multiTcVec.size() < MaxMultiTimeControl) {
        multiTcVec.push_back(t);
    }
}

bool TimeControllerRecord::loadFromJsonString(const std::string& str)
{
    auto s = banksia::replaceString(str, "'", "\"");
    return Jsonable::loadFromJsonString(s);
}

std::string TimeControllerRecord::saveToJsonString() const
{
    auto str = Jsonable::saveToJsonString();
    return banksia::replaceString(str, "\"", "'");
}

bool TimeControllerRecord::load(const Json::Value& obj)
{
    bool b0 = false, b1 = false;
    auto s = "time control";
    if (obj.isMember(s)) {
        auto v = obj[s];
        b0 = tc.load(v);
    }

    tcType = TcType::normal;
    armageddonResultType = ArmageddonResultType::white_must_win;
    multiTcVec.clear();
    s = "multi time controls";
    if (obj.isMember(s)) {
        auto v = obj[s];
        if (v.isMember("multimode") && v["multimode"].isString()) {
            tcType = TimeController::string2MultiType(v["multimode"].asString());
        }

        s = "armageddonResultType";
        if (v.isMember(s)) {
            auto ss = v[s].asString();
            armageddonResultType = banksia::TimeController::string2ArmageddonResultType(ss);
        }

        s = "time controls";
        if (v.isMember(s)) {
            auto array = v[s];
            for (auto&& a : array) {
                TimeController t;
                if (t.load(a)) {
                    multiTcVec.push_back(t);
                }
            }
        }
    }

    padMultiTimers();

    return b0 || b1;
}


Json::Value TimeControllerRecord::saveToJson() const
{
    Json::Value obj;
    saveToJson(obj);
    return obj;
}

void TimeControllerRecord::saveToJson(Json::Value& obj) const
{
    auto o = tc.saveToJson();
    obj["time control"] = o;

    Json::Value v, array;
    {
        auto k = static_cast<int>(tcType);
        v["multimode"] = multiTypeNames[k];

        k = static_cast<int>(armageddonResultType);
        v["armageddonResultType"] = armageddonResultTypeNames[k];
    }


    for (auto&& t : multiTcVec) {
        auto o = t.saveToJson();
        array.append(o);
    }
    v["time controls"] = array;
    obj["multi time controls"] = v;
}

bool TimeControllerRecord::isValid() const
{
    if (tcType == TcType::normal) {
        return tc.isValid();
    }

    auto n = tcType == TcType::multitimers ? multiTcVec.size() : 2;
    for (size_t i = 0; i < n; ++i) {
        auto t = multiTcVec.at(i);
        if (!t.isValid()) {
            return false;
        }
    }

    return true;
}

std::string TimeControllerRecord::toString() const
{
    if (tcType != TcType::normal) {
        return tcType == TcType::multitimers ? "multi" : "armageddon";
    }

    return tc.toString();
}

bool TimeControllerRecord::equal(const TimeControllerRecord& other) const
{
    if (tcType != TcType::normal) {
        auto n = tcType == TcType::multitimers ? multiTcVec.size() : 2;
        for (size_t i = 0; i < n; ++i) {
            auto t0 = multiTcVec.at(i);
            auto t1 = other.multiTcVec.at(i);
            if (!t0.equal(t1)) {
                return false;
            }
        }
        return true;
    }

    return tc.equal(other.tc);
}

void TimeControllerRecord::cloneFrom(const TimeControllerRecord& other)
{
    tc.cloneFrom(other.tc);
    multiTcVec = other.multiTcVec;
    tcType = other.tcType;
    armageddonResultType = other.armageddonResultType;
}
