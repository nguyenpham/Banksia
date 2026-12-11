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

#ifndef BANKSIA_XQ_JIEQITEST_H
#define BANKSIA_XQ_JIEQITEST_H

namespace banksia {

    /// Returns the number of failures; 0 means everything passed. Prints a line
    /// per failing case.
    int runJieqiSelfTests();

} // namespace banksia

#endif // BANKSIA_XQ_JIEQITEST_H
