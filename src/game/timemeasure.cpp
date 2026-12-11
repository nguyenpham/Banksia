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

#include "timemeasure.h"

using namespace banksia;

std::chrono::steady_clock::time_point TimeMeasure::getNow()
{
    return std::chrono::steady_clock::now();
}

void TimeMeasure::measure_elapse_start()
{
    measure_elapse_begin = getNow();
    measure_elapse_count++;
}

int64_t TimeMeasure::measure_elapse_current_diff(std::chrono::steady_clock::time_point begin,
                                                 std::chrono::steady_clock::time_point end)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(end - begin).count();
}

int64_t TimeMeasure::measure_elapse_current_diff(std::chrono::steady_clock::time_point begin)
{
    return measure_elapse_current_diff(begin, getNow());
}

int64_t TimeMeasure::measure_elapse_current_diff() const
{
    return measure_elapse_current_diff(measure_elapse_begin, getNow());
}

void TimeMeasure::measure_elapse_end()
{
    measure_elapse_last_diff = measure_elapse_current_diff();
    measure_elapse += measure_elapse_last_diff;
}

int TimeMeasure::measure_elapse_average() const
{
    return static_cast<int>(measure_elapse / (measure_elapse_count + 1));
}
