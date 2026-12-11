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

#ifndef BANKSIA_BASE_PERFT_H
#define BANKSIA_BASE_PERFT_H

#include <cstdint>
#include <string>

namespace banksia {

    /// Count legal move sequences to `depth` from `fen` (empty for the
    /// variant's start position).
    ///
    /// `threads` splits the root moves across that many threads. `divide`
    /// prints the count under each root move, which is what tells you *where*
    /// two engines part company.
    std::uint64_t runPerft(int depth, const std::string& fen, int threads, bool divide);

} // namespace banksia

#endif // BANKSIA_BASE_PERFT_H
