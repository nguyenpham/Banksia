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
 Console tournament driver, shared by the standalone Banksia binaries and by
 the console mode embedded in Banksia GUI / MoonRiver.

 It is deliberately free of Qt: it must compile in this repository, which never
 puts Qt on the include path. Anything a caller needs that requires Qt (for example
 Banksia GUI storing -configpath in a QString global) is injected through the
 hook members below rather than referenced directly.
 */

#ifndef BANKSIA_CONSOLE_CONSOLERUNNER_H
#define BANKSIA_CONSOLE_CONSOLERUNNER_H

#include <functional>
#include <string>
#include <vector>

#include "3rdparty/json/json.h"
#include "player/config.h"
#include "cli/cliarg.h"

namespace banksia {

    /// Everything the console mode accepts on the command line.
    struct ConsoleOptions
    {
        std::string tourJsonPath; /// -t / -jsonpath
        std::string enginesPath; /// -d
        std::string configPath; /// -configpath

        int concurrency = 2; /// -c
        bool updateJson = false; /// -u
        bool yesReply = false; /// -yes
        bool noReply = false; /// -no
        bool recover = false; /// -r
        bool profile = false; /// -profile

        bool verboseGiven = false; /// -v was present at all
        bool verbose = true; /// -v on|off

        /// True when a tournament path was given, i.e. the caller really does
        /// want console mode. Banksia GUI uses this to decide whether to fall
        /// through to the GUI instead.
        bool consoleMode = false;

        /// -perft and friends. Collected while parsing and acted on afterwards,
        /// so -variant and -perft may be given in either order.
        int  perftDepth = 0;
        int  perftThreads = 1;
        bool perftDivide = false;
        std::string perftFen;

        // ---- tournament options (class B) and the utilities around them ----

        /// Every option that is not one of the legacy flags above, kept in the
        /// order given. Applied onto the tournament tree by clitour.
        std::vector<CliOption> cliOptions;

        std::string saveJsonPath; /// -save-json FILE
        bool printCli = false; /// -print-cli
        bool dryRun = false; /// -dry-run
        bool listSettings = false; /// -set --list
        bool explain = false; /// -explain
        std::string explainFilter; /// -explain base  (a path prefix)
        std::string compat; /// --compat cutechess
        bool strict = false; /// --strict: warnings become failures

        /// True when any class B option was given, i.e. the command line has
        /// something to say about the tournament itself.
        bool hasTournamentOptions() const;
    };

    enum class ConsoleParseResult {
        ok, /// options filled in, carry on
        handled, /// nothing to do (usage was printed) - exit successfully
        error /// bad arguments - exit with failure
    };

    class ConsoleRunner
    {
    public:
        /// Print the full command-line reference for `appName`.
        static void showUsage(const std::string& appName);

        /// Build the tournament tree the options describe: the -t file when one
        /// was given, otherwise the built-in defaults, with the class B options
        /// applied on top. Reports through `diag` and returns false on error.
        /// `inlineEngines`, when given, receives the engines defined with
        /// -engine so the caller can register them before the tournament runs.
        static bool resolveTournament(const ConsoleOptions& options, Json::Value& tour, CliDiag& diag,
                                      std::vector<Config>* inlineEngines = nullptr);

        /// Print the interactive (in-tournament) command list.
        static void showHelp();

        /// Parse argv into `options`. Never throws, never exits.
        static ConsoleParseResult parse(int argc, const char* const* argv, ConsoleOptions& options);

        /// Run a tournament (or the -u json build) to completion, then serve the
        /// interactive prompt until "quit". Returns a process exit code.
        ///
        /// Blocks until the work is done; it does not call exit().
        std::function<void(const std::string&)> onConfigPath = nullptr;
        std::function<void(bool)> onRecoverMode = nullptr;

        int run(const ConsoleOptions& options);

        /// Optional hooks for hosts that need to react to an option in their own
        /// (possibly Qt) world. Left null by the standalone binaries.

        /// Called with the tournament's endgame-database folder, once the
        /// tournament is resolved and before any game starts. The standalone
        /// xiangqi binary uses it to build the Felicity database the core
        /// probes; Banksia GUI and MoonRiver do their own setup and leave this
        /// null.
        std::function<void(const std::string&)> onEgtbPath = nullptr;

    private:
        /// The interactive command loop. Split out so `run` stays readable.
        /// The command line that reproduces a resolved tournament, engines included.
        static std::string equivalentCommandLine(const ConsoleOptions& options, const Json::Value& tour);

        void commandLoop(class TourMng& tourMng);
    };

} // namespace banksia

#endif // BANKSIA_CONSOLE_CONSOLERUNNER_H
