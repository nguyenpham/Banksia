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

#ifndef BANKSIA_GAME_TIME_H
#define BANKSIA_GAME_TIME_H

#include <stdio.h>
#include <functional>
#include <map>
#include <mutex>

#include "base/comm.h"

namespace banksia {

    enum class TimeControlMode { depth, nodes, movetime, standard, allmoves, infinite, none };

    enum class TcType { normal, multitimers, armageddon };

    enum class ArmageddonResultType { off, white_must_win, black_must_win };

    class TimeController : public Jsonable
    {
    public:
        TimeController();
        virtual ~TimeController();

        void setup(TimeControlMode mode = TimeControlMode::standard, int val = 40, double t0 = 300,
                   double t1 = 0, double t2 = 0);

        virtual const char* className() const override { return "TimeController"; }

        virtual std::string toString() const override;
        virtual bool isValid() const override;

        virtual bool load(const Json::Value& obj) override;
        virtual Json::Value saveToJson() const override;

        static TimeControlMode string2TimeControlMode(const std::string& name);
        static TcType string2MultiType(const std::string& name);
        static ArmageddonResultType string2ArmageddonResultType(const std::string& name);

        virtual void cloneFrom(const TimeController&);
        bool equal(const TimeController&) const;

        bool operator==(const TimeController& other) const { return equal(other); }

        /// a value from the start: it had none, so a default-made controller (a multi-timer
        /// slot) saved and played whatever was in memory; saving one crashed
        TimeControlMode mode = TimeControlMode::standard;
        int depth = 10, moves = 40, nodes = 100000;
        double time = 60, increment = 1, margin = 0.5;

        /// For Libot, avoid adding time before making move since its timeleft should be unchanged
        bool incrementMode = true;

    private:
        bool parseTime(const Json::Value& obj);
    };


    //////////////////////////////////////////////////
    class TimeControllerRecord : public Jsonable
    {
    public:
        static const int MaxMultiTimeControl = 10;

        TimeControllerRecord() { }
        /// fills multiTcVec up to MaxMultiTimeControl valid controls
        void padMultiTimers();
        TimeControllerRecord(const TimeControllerRecord& other) { cloneFrom(other); }
        TimeControllerRecord& operator=(const TimeControllerRecord& other)
        {
            cloneFrom(other);
            return *this;
        }


        virtual const char* className() const override { return "TimeControllerRecord"; }

        virtual std::string toString() const override;
        virtual bool isValid() const override;

        virtual bool load(const Json::Value& obj) override;
        virtual bool loadFromJsonString(const std::string&) override;
        virtual std::string saveToJsonString() const override;

        void saveToJson(Json::Value& obj) const;

        bool equal(const TimeControllerRecord&) const;

        TimeController tc;
        std::vector<TimeController> multiTcVec;
        TcType tcType = TcType::normal;
        ArmageddonResultType armageddonResultType = ArmageddonResultType::white_must_win;

        virtual void cloneFrom(const TimeControllerRecord&);

    private:
        virtual Json::Value saveToJson() const override;
    };

} // namespace banksia

#endif /* BANKSIA_GAME_TIME_H */
