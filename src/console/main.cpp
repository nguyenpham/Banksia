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
 Entry point for the standalone console tournament managers:
   banksia      - chess family    (built with _CHESS_)
   banksia-xq   - xiangqi family  (built with _XIANGQI_)
 */

#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <chrono>
#include <thread>
#include <iostream>

#include "base/comm.h"
#include "mng/tourmng.h"
#ifdef _XIANGQI_
#include "fegtb/fegtbdb.h"
#endif
#include "mng/gamemng.h"
#include "consolerunner.h"
#include "platformhooks.h"
#include "player/engine.h"

#include <cctype>
#include <string>
#include <vector>

/// The core expects the host application to own this singleton. It lives in the
/// executable, not in consolerunner.cpp, so that another host reusing that file
/// cannot define it twice.
///
/// TourMng derives from GameMng, so it is the game manager as well; the console
/// needs no second one.
banksia::TourMng tourMng;

#ifdef _XIANGQI_
/// BoardCore::probeEgtbAll() reaches for a host-owned Felicity endgame database.
/// It is only dereferenced when GameMng::egtbSource == EgtbSource::felicity, so
/// a null pointer is the correct "no endgame tablebases configured" state for a
/// console run. The GUI applications set theirs up at startup instead.
fegtb::EgtbDb* egtbDb = nullptr;
#endif

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>

/// The command line as UTF-8, the encoding the core uses for every path (fsPath, fileutil). The
/// narrow argv of main() is in the ANSI code page, so a folder such as "Động cơ cờ" given to -u or
/// -d arrived broken and was never found.
/// The strings live until the program ends.
static void utf8CommandLine(int& argc, const char**& argv)
{
    int wargc = 0;
    auto wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv) return;

    static std::vector<std::string> strings;
    static std::vector<const char*> pointers;
    strings.reserve(wargc);
    for (int i = 0; i < wargc; ++i) {
        auto n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n - 1 : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, &s[0], n, nullptr, nullptr);
        strings.push_back(std::move(s));
    }
    LocalFree(wargv);

    for (auto&& s : strings) pointers.push_back(s.c_str());
    pointers.push_back(nullptr);
    argc = wargc;
    argv = pointers.data();
}
#endif

/// The system / session is going away, or the user pressed Ctrl+C or closed the console: note it
/// before the engines die, so Game does not score their deaths as crashes (banksia::isSystemShuttingDown();
/// the games stay unfinished and "-recover" replays them). The default action still follows: Windows' next
/// handler ends the process, a POSIX signal is raised again with its default action.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
static BOOL WINAPI shutdownCtrlHandler(DWORD)
{
    banksia::setSystemShuttingDown();
    return FALSE;
}
#else
static void shutdownSignalHandler(int sig)
{
    banksia::setSystemShuttingDown();
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}
#endif

static void installShutdownHandlers()
{
    /// Test hook (no effect unless set): with BANKSIA_SHUTDOWN_TEST_FILE=<path>, a watcher thread raises the
    /// shutdown flag when <path> appears, so a test can then kill the engines the way a system shutdown does
    /// and check that the running games are not scored (tests/shutdown-test.py).
    if (const char* testFile = std::getenv("BANKSIA_SHUTDOWN_TEST_FILE")) {
        std::thread([path = std::string(testFile)]() {
            for (;;) {
                if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
                    std::fclose(f);
                    banksia::setSystemShuttingDown();
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }).detach();
    }

#if defined(_WIN32)
    SetConsoleCtrlHandler(shutdownCtrlHandler, TRUE);
#else
    for (auto sig : { SIGTERM, SIGHUP, SIGINT }) {
        std::signal(sig, shutdownSignalHandler);
    }
#endif
}

/// -priority normal|belownormal|idle: the
/// operating-system priority of every engine process (Engine::defaultProcessPriority). Taken out of the command
/// line here, before the cutechess-style and Banksia parsers, so both spellings of a run accept it anywhere.
/// Fixed-node matches lose nothing at a low priority; a time-control match beside other work should stay normal.
static bool takePriority(int& argc, const char**& argv)
{
    static std::vector<const char*> kept;
    kept.assign(argv, argv + argc);
    for (size_t i = 1; i < kept.size(); ++i) {
        std::string a = kept[i];
        if (a != "-priority" && a != "--priority") continue;
        if (i + 1 >= kept.size()) {
            std::cerr << "Error: -priority needs a value: normal, belownormal or idle\n";
            return false;
        }
        std::string v = kept[i + 1];
        for (auto& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (v == "normal") banksia::Engine::defaultProcessPriority = 0;
        else if (v == "belownormal" || v == "below" || v == "low") banksia::Engine::defaultProcessPriority = 1;
        else if (v == "idle") banksia::Engine::defaultProcessPriority = 2;
        else {
            std::cerr << "Error: -priority " << kept[i + 1] << ": expected normal, belownormal or idle\n";
            return false;
        }
        kept.erase(kept.begin() + static_cast<long>(i), kept.begin() + static_cast<long>(i) + 2);
        --i;
    }
    argc = static_cast<int>(kept.size());
    argv = kept.data();
    return true;
}

int main(int argc, const char* argv[])
{
#if defined(_MSC_VER)
    /// Line-buffering stdout makes printing from MSVC builds dramatically faster.
    setvbuf(stdout, nullptr, _IOLBF, 4096);
#endif

#if defined(SIGPIPE)
    /// An engine that dies mid-game leaves us writing to a pipe with no reader.
    /// Without this the default action terminates the whole tournament.
    signal(SIGPIPE, SIG_IGN);
#endif

    installShutdownHandlers();

    /// The core's filesystem hooks and board tables are the host's job to
    /// install; nothing works properly before this runs.
    banksia::installDefaultFileHooks();

#if defined(_WIN32)
    utf8CommandLine(argc, argv);
#endif

    if (!takePriority(argc, argv)) {
        return 1;
    }

    if (argc < 2) {
        banksia::ConsoleRunner::showUsage(banksia::getAppName());
        return 1;
    }

    banksia::ConsoleOptions options;
    switch (banksia::ConsoleRunner::parse(argc, argv, options)) {
        case banksia::ConsoleParseResult::handled:
            banksia::ConsoleRunner::showUsage(banksia::getAppName());
            return 0;
        case banksia::ConsoleParseResult::error:
            return 1;
        case banksia::ConsoleParseResult::ok:
            break;
    }

    if (!options.consoleMode) {
        std::cerr << "Error: nothing to do. Use -t PATH to run a tournament, "
                  << "or -u to build the json files." << std::endl;
        banksia::ConsoleRunner::showUsage(banksia::getAppName());
        return 1;
    }

    banksia::ConsoleRunner runner;

#ifdef _XIANGQI_
    /// Build the Felicity endgame database the core probes. Banksia GUI does
    /// the equivalent in main/basewindow.cpp; the console has to do it itself,
    /// and only once the tournament has said where the files are.
    ///
    /// This enables adjudication probing (BoardCore::probeEgtbAll). The GUI
    /// additionally registers an EgtbBook for book-style lookups, which lives
    /// in ui/tools and is not available here.
    runner.onEgtbPath = [](const std::string& path) {
        if (!egtbDb) {
            egtbDb = new fegtb::EgtbDb();
        }
        egtbDb->preload(path, fegtb::EgtbMemMode::tiny, fegtb::EgtbLoadMode::onrequest);
        const auto size = egtbDb->getSize();
        std::cout << "Endgame database: " << size << " file(s) from " << path << std::endl;
        if (size > 0) {
            banksia::GameMng::egtbSource = banksia::EgtbSource::felicity;
        }
    };
#else
    /// Chess: the tournament file's "endgames" folder is not read by the core in a console run, so a
    /// Syzygy folder never reached adjudication ("-tb" never adjudicated). Tell the core here; it opens
    /// the files when the tournament loads (GameMng::loadJson) and gives engines SyzygyPath
    runner.onEgtbPath = [](const std::string& path) {
        banksia::GameMng::setEgtbPath(path);
    };
#endif

    return runner.run(options);
}
