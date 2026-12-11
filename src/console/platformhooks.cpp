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


#include "platformhooks.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <iostream>
#include <system_error>
#include <thread>

#include "base/comm.h"
#include "base/fileutil.h"

#ifdef _CHESS_
#include "chess/chess.h"
#endif

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace banksia {

    namespace {

        /// Retry a filesystem operation that can fail for a moment on Windows.
        ///
        /// A file that has just been written and closed is commonly still held
        /// open by something else -- Defender's real-time scan is the usual
        /// culprit -- so a rename or delete issued immediately afterwards fails
        /// with a sharing violation and succeeds a few milliseconds later.
        ///
        /// It is not hypothetical and it is not rare. A 12-engine xiangqi
        /// tournament at concurrency 4 leaked 102 temp files and did not once
        /// manage to save its resume state, reporting "cannot move ... into
        /// place" throughout; the identical tournament at concurrency 1 leaked
        /// none. Every one of those files deleted without complaint seconds
        /// after the run ended, which is what says the lock was transient.
        ///
        /// Nine retries over a rising delay, 225 ms in the worst case, then give
        /// up and let the caller report the failure as before.
        bool retryTransient(const std::function<bool()>& op, int attempts = 10, int stepMs = 5)
        {
            for (auto attempt = 0;; ++attempt) {
                if (op()) {
                    return true;
                }
                if (attempt >= attempts - 1) {
                    return false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(stepMs * (attempt + 1)));
            }
        }

    } // namespace


    void installDefaultFileHooks()
    {
        copyFile = [](const std::string& sourcePath, const std::string& targetPath) -> bool {
            std::error_code ec;
            /// No overwrite, matching QFile::copy, which the GUI installs.
            return std::filesystem::copy_file(sourcePath, targetPath, ec) && !ec;
        };

        createFolder = [](const std::string& path) -> bool {
            std::error_code ec;
            /// create_directories creates intermediate levels and, like QDir::mkpath,
            /// must report success when the folder is already there - create_directories
            /// returns false in that case, so test the directory itself.
            std::filesystem::create_directories(path, ec);
            return !ec && std::filesystem::is_directory(path, ec);
        };

        removeFile = [](const std::string& path) -> bool {
            /// remove() returns false with no error when there is nothing to
            /// remove: that is success, not a failure to retry.
            return retryTransient([&]() {
                std::error_code ec;
                std::filesystem::remove(path, ec);
                return !ec;
            });
        };

        renameFile = [](const std::string& oldPath, const std::string& newPath) -> bool {
#if defined(_WIN32)
            /// Windows: MoveFileEx(REPLACE_EXISTING) replaces the target in one
            /// step, so a failure leaves the old file where it was.
            const auto from = fsPath(oldPath).wstring(), to = fsPath(newPath).wstring();
            DWORD err = 0;
            auto ok = retryTransient(
                    [&]() {
                        if (MoveFileExW(from.c_str(), to.c_str(),
                                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                            return true;
                        }
                        err = GetLastError();
                        return false;
                    },
                    20, 10);
            if (!ok) {
                std::cerr << "Error: rename " << oldPath << " -> " << newPath << " failed, Windows error " << err
                          << std::endl;
            }
            return ok;
#else
            /// The whole sequence is retried, not just the first rename: when the
            /// target is the one being held, `remove` fails for exactly as long as
            /// `rename` does, so retrying the rename alone and then falling
            /// through to a single un-retried remove still gives up too early.
            /// That was measured -- wrapping only the rename cut the failures but
            /// did not end them.
            return retryTransient([&]() {
                std::error_code ec;
                std::filesystem::rename(oldPath, newPath, ec);
                if (!ec) {
                    return true;
                }
                /// Clear the target and retry, so an atomic-ish replace still
                /// works where the platform refuses to overwrite.
                /// std::filesystem::rename does overwrite on POSIX, but not
                /// reliably on Windows.
                std::error_code ec2;
                if (std::filesystem::exists(newPath, ec2) && std::filesystem::remove(newPath, ec2)) {
                    std::filesystem::rename(oldPath, newPath, ec2);
                    return !ec2;
                }
                return false;
            });
#endif
        };
    }


} // namespace banksia
