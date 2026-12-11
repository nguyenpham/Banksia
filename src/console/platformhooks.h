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

/*
 The core deliberately does not implement filesystem access itself: comm.h
 declares copyFile / createFolder / renameFile / removeFile as std::function
 hooks that the host application installs. Banksia GUI installs Qt-backed ones
 in main/main.cpp. A console build has no Qt, so it installs the std::filesystem
 equivalents here.

 Leaving them unset is not harmless: safeRenameFile() returns false for a null
 hook, so `-u` writes its json to a temp file and then fails to move it into
 place, reporting "cannot move ... into place at ...".
 */

#ifndef BANKSIA_CONSOLE_PLATFORMHOOKS_H
#define BANKSIA_CONSOLE_PLATFORMHOOKS_H

namespace banksia {

    /// Install std::filesystem implementations of the core's filesystem hooks.
    /// Call once, before anything touches a file.
    void installDefaultFileHooks();

    /// Run whatever one-off static initialisation the compiled-in board needs
    /// (ChessBoard builds its attack tables here). Call once at startup.

} // namespace banksia

#endif // BANKSIA_CONSOLE_PLATFORMHOOKS_H
