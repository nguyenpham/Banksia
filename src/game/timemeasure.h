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

#ifndef BANKSIA_GAME_TIMEMEASURE_H
#define BANKSIA_GAME_TIMEMEASURE_H

#include <chrono>

namespace banksia {

    class TimeMeasure
    {
    public:
        TimeMeasure() { }
        virtual ~TimeMeasure() { }

        void measure_elapse_start();
        void measure_elapse_end();
        int64_t measure_elapse_current_diff() const;
        int measure_elapse_average() const;
        static std::chrono::steady_clock::time_point getNow();
        static int64_t measure_elapse_current_diff(std::chrono::steady_clock::time_point begin,
                                                   std::chrono::steady_clock::time_point end);
        static int64_t measure_elapse_current_diff(std::chrono::steady_clock::time_point begin);

        std::chrono::steady_clock::time_point measure_elapse_begin;

        /// all in millisecond
        int64_t measure_elapse = 0, measure_elapse_count = 0, measure_elapse_last_diff;
    };

}

#endif // BANKSIA_GAME_TIMEMEASURE_H
