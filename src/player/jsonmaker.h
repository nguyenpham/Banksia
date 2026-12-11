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

#ifndef BANKSIA_PLAYER_JSONMAKER_H
#define BANKSIA_PLAYER_JSONMAKER_H

#include <stdio.h>
#include <memory>
#include <limits>

#include "jsonengine.h"
#include "3rdparty/cpptime/cpptime.h"

namespace banksia {

    class JsonMaker : public Obj, public Tickable
    {
    private:
        enum class JsonMakerState { begin, working, done };


    public:
        JsonMaker();
        virtual ~JsonMaker() override;

        virtual bool isValid() const override;
        virtual std::string toString() const override;
        virtual const char* className() const override { return "JsonMaker"; }

        void build(Config* config);

        void build(const std::string& mainEnginesPath, int concurrency);
        void updateConfigs(int concurrency);
        void shutdown();

        /// Where a -u run writes its results.
        ///
        /// completed() saves to jsonTourMngPath / jsonEngineConfigPath, but the
        /// only overload that ever set them was the 4-argument build() that was
        /// removed. Banksia GUI does not notice: it passes a completedTask and
        /// takes the early return, driving configMng itself. A console run has
        /// no such callback, so without this both paths are empty strings and
        /// `-u` probes every engine and then writes nothing at all.
        void setOutputPaths(const std::string& tourJsonPath, const std::string& engineConfigPath);

        static std::vector<std::string> listExcecutablePaths(const std::string& dirname);
        static bool isRunable(const std::string& path);

        std::function<void(const std::vector<Config>&)> completedTask = nullptr;
        std::function<void(int, int)> progressFunc = nullptr;

    private:
        void kickStart();
        virtual void tickWork() override;
        void completed();

        JsonMakerState state = JsonMakerState::begin;

        static constexpr std::chrono::milliseconds idle_max { 5 * 60 * 1000 }; // 5 min
        int concurrency = 4;
        Stopwatch idleWatch;
        int progressCnt = 0, progressInit = 0;
        std::vector<Config*> configVec;

        std::vector<JsonEngine*> workingEngineVec;
        std::vector<Config> goodConfigVec;

        /// Held by pointer, not by value: CppTime::Timer starts its worker
        /// thread in its constructor, so a Timer member costs a thread for the
        /// lifetime of the owner even if it never ticks. The console's global
        /// tourMng is exactly that case.
        std::unique_ptr<CppTime::Timer> timer;
        /// "no timer running". CppTime hands ids out from 0 upwards, so the
        /// largest representable id can never collide with a real one. This was
        /// a bare 12345, and JsonMaker::shutdown() tested against 1234 -- one
        /// digit short, so that guard was always true and it called
        /// timer.remove() on a timer it had already removed.
        static constexpr CppTime::timer_id noTimerId = (std::numeric_limits<CppTime::timer_id>::max)();
        CppTime::timer_id mainTimerId = noTimerId;


        time_t startTime;

        std::string jsonTourMngPath, jsonEngineConfigPath, motherEngineFolder;
    };

} // namespace banksia


#endif /* player_hpp */
