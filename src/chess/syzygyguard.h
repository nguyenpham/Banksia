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

#ifndef BANKSIA_CHESS_SYZYGYGUARD_H
#define BANKSIA_CHESS_SYZYGYGUARD_H

#include <shared_mutex>

namespace banksia {

    /// Serialises Syzygy tablebase (re)initialisation against probing.
    ///
    /// Fathom's probe functions are thread-safe once the tablebases are loaded, but
    /// tb_init() is not something they can be run against: it calls free_tb_entry()
    /// on every entry, clears the mmap vector and does LOCK_DESTROY(tbMutex) before
    /// rebuilding. A probe running on another thread at that moment reads freed
    /// entries and locks a destroyed mutex.
    ///
    /// That is reachable from normal use: tb_init() runs on LoadDataThread (see
    /// BaseWindow::reloadData / LoadDataThread::run), so changing the Syzygy folder
    /// in Settings while a game, analysis or adjudication is probing races it.
    ///
    /// Probes take a shared lock, tb_init an exclusive one. Uncontended shared
    /// locking costs far less than the probe it guards.
    inline std::shared_mutex& syzygyInitMutex()
    {
        static std::shared_mutex m;
        return m;
    }

    /// Hold while probing.
    using SyzygyProbeLock = std::shared_lock<std::shared_mutex>;

    /// Hold across tb_init()/tb_free().
    using SyzygyInitLock = std::unique_lock<std::shared_mutex>;

} // namespace banksia

#endif // BANKSIA_CHESS_SYZYGYGUARD_H
