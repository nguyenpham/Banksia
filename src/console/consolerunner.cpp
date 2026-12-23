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
 See consolerunner.h. No Qt here, by design.
 */

#include "consolerunner.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <thread>

#include "base/comm.h"
#include "mng/configmng.h"
#include "mng/tourmng.h"
#include "cli/cliclassa.h"
#include "elo/sprt.h"
#include "cli/clispec.h"
#include "cli/clitest.h"
#include "base/perft.h"
#include "game/game.h"
#include "cli/clitour.h"
#include "player/jsonmaker.h"

/// The core does not own its tournament manager: matchrecord.cpp reaches for a GLOBAL
/// `tourMng` that the host application is expected to define. Driving a local
/// instance here would mean loading a json into one object and playing from
/// another, so the runner deliberately uses the global.
extern banksia::TourMng tourMng;

namespace banksia {

/// The variant family this binary was compiled for. The board geometry is a
/// compile-time choice so the wording is too.
#ifdef _CHESS_
    static const char* kFamilyName = "chess";
    static const char* kSampleTour = "tour.json";
    static const char* kDefaultTourJson = "tour.json";
    static const char* kDefaultEnginesJson = "engines.json";
    /// Stand-ins for the examples. Short and obviously fake, so nobody pastes
    /// one and wonders why it does not run.
    static const char* kEngineA = "c:\\eng\\sf.exe";
    static const char* kEngineB = "c:\\eng\\rival.exe";
#else
    static const char* kFamilyName = "xiangqi";
    static const char* kSampleTour = "xqtour.json";
    static const char* kDefaultTourJson = "xqtour.json";
    static const char* kDefaultEnginesJson = "xqengines.json";
    static const char* kEngineA = "c:\\eng\\eleeye.exe";
    static const char* kEngineB = "c:\\eng\\rival.exe";
#endif

    /// The tablebase folder of a tournament's "endgames" section. "egtbpath" is what the core writes; "-tb"
    /// and the tour.json template write "syzygypath" (chess), which GameMng::loadJson reads too but this
    /// runner did not, so "-tb" alone never loaded a table
    static std::string egtbFolderOf(const Json::Value& endgames)
    {
        auto path = endgames.get("egtbpath", "").asString();
#ifdef _CHESS_
        if (path.empty()) {
            path = endgames.get("syzygypath", "").asString();
        }
#endif
        return path;
    }

    void ConsoleRunner::showUsage(const std::string& appName)
    {
        std::cout << appName << " - " << kFamilyName << " tournament manager, version " << getVersion()
                  << "\n\n"
                  << "Usage: " << appName << " <options>\n"
                  << "\n"
                  << "Options:\n"
                  << "  -h, --help       Show this help message\n"
                  << "  -t PATH          Path to a tournament json file; runs/manages that tournament.\n"
                  << "                   e.g. " << appName << " -t " << kSampleTour << "\n"
                  << "  -jsonpath PATH   Same as -t.\n"
                  << "  -yes             Auto-answer yes when asked (e.g. to resume a tournament).\n"
                  << "  -no              Auto-answer no when asked.\n"
                  << "  -u               Create/update engines.json and tour.json instead of playing.\n"
                  << "                   e.g. " << appName << " -u -d /path/to/engines\n"
                  << "  -d PATH          Folder holding the engines (searched recursively). Used with -u.\n"
                  << "  -c VALUE         Concurrency: how many games/probes run at once (default 2).\n"
                  << "  -v on|off        Verbose: show or hide individual matches (default on).\n"
                  << "  -configpath PATH Folder holding the configuration files.\n"
                  << "  -r               Recover from the previous interrupted session.\n"
                  << "  -priority VALUE  Engines' process priority: normal, belownormal or idle\n"
                  << "                   (default: the same as " << appName << "'s own). Fixed-node or\n"
                  << "                   fixed-depth matches play the same at any priority.\n"
#if (defined(_WIN32) || defined(_WIN64))
                  << "  -profile         Profile engines (cpu, mem, threads).\n"
#endif
                  << "\n"
                  << "Utilities:\n"
                  << "  -save-json FILE  Resolve everything, write it as a tournament json, exit.\n"
                  << "  -print-cli       Print the command line equivalent to the resolved setup.\n"
                  << "  -dry-run         Resolve and show the tournament; play nothing.\n"
                  << "  --strict         Treat warnings as failures (for scripts and CI).\n"
                  << "  -explain [PATH]  Show each setting and which layer set it.\n"
                  << "  --compat cutechess\n"
                  << "                   Accept cutechess-only options, warning instead of failing.\n"
                  << "  -set PATH=VALUE  Set any tournament setting directly, e.g.\n"
                  << "                   -set base.games-per-pair=4 -set logs.engine.mode=true\n"
                  << "                   -set --list shows every settable path.\n"
                  << "  -perft DEPTH     Count legal move sequences to DEPTH and exit. Use with\n"
                  << "                   -variant, -perft-fen FEN, -perft-threads N,\n"
                  << "                   -perft-divide (count under each root move).\n"
                  << "\n"
                  << helpTextFor(classASpecs(), "Engine and match options (the cutechess-cli spelling)")
                  << "\n"
                  << classBHelpText() << "\n"
                  << "Examples - a whole tournament on the command line, no json at all.\n"
                  << "Each is one line; they are shown with Windows paths but nothing about them\n"
                  << "is platform-specific.\n"
                  << "\n"
                  << "  Two engines, one game each way, 10 seconds plus 0.1 per move:\n"
                  << "    " << appName << " -engine cmd=" << kEngineA << " -engine cmd=" << kEngineB
                  << " -each tc=10+0.1\n"
                  << "\n"
                  << "  Name them, set options, 100 games four at a time, save the pgn:\n"
                  << "    " << appName << " -engine cmd=" << kEngineA << " name=A -engine cmd=" << kEngineB
                  << " name=B -each tc=30+0.3 option.Hash=256 -games 2 -rounds 50 -concurrency 4"
                     " -pgnout c:\\out\\games.pgn\n"
                  << "\n"
                  << "  Openings and a fixed seed, so the run can be repeated:\n"
                  << "    " << appName << " -engine cmd=" << kEngineA << " name=A -engine cmd=" << kEngineB
                  << " name=B -each tc=60+0.6 -games 2 -rounds 200"
                     " -openings file=c:\\book\\8moves.epd order=random plies=8 -srand 42\n"
                  << "\n"
                  << "  Adjudicate dead games, so a long run is not spent on drawn endings:\n"
                  << "    " << appName << " -engine cmd=" << kEngineA << " name=A -engine cmd=" << kEngineB
                  << " name=B -each tc=60+0.6 -games 2 -rounds 200"
                     " -draw movenumber=40 movecount=8 score=10 -resign movecount=4 score=600\n"
                  << "\n"
                  << "  Is the patch stronger? Stops as soon as it can decide:\n"
                  << "    " << appName << " -engine cmd=c:\\eng\\base.exe name=base"
                  << " -engine cmd=c:\\eng\\patch.exe name=patch -each tc=10+0.1"
                     " -games 2 -rounds 5000 -concurrency 8 -sprt elo0=0 elo1=5 alpha=0.05 beta=0.05\n"
                  << "\n"
#ifdef _XIANGQI_
                  << "  An engine that numbers ranks 1-10 and writes h/e rather than n/b:\n"
                  << "    " << appName << " -engine cmd=" << kEngineA
                  << " name=A proto=wb rankfrom1=true charset=2 -engine cmd=" << kEngineB
                  << " name=B -each tc=10+0.1\n"
                  << "\n"
#endif
                  << "  Other formats, all without a tournament file:\n"
                  << "    " << appName << " ... -tournament swiss rounds=7\n"
                  << "    " << appName << " ... -tournament knockout\n"
                  << "    " << appName << " ... -gauntlet players=A\n"
                  << "\n"
                  << "Examples using json:\n"
                  << "  " << appName << " -t " << kSampleTour << "\n"
                  << "  " << appName << " -u -d c:\\eng\n"
                  << "  " << appName << " -u -c 4 -t " << kSampleTour << " -d c:\\eng\n"
                  << "  " << appName << " -u -c 4                 (update json files in the current folder)\n"
                  << "\n"
                  << "FAQ:\n"
                  << "  Q0. Do I need a json file at all?\n"
                  << "  A0. No. Everything above the \"using json\" line defines a whole tournament\n"
                  << "      on the command line. Add -save-json my.json to freeze one as a file.\n"
                  << "\n"
                  << "  Q1. How do I create engines.json?\n"
                  << "  A1. " << appName << " -u -d c:\\eng\n"
                  << "      engines.json and tour.json are written to the current folder, or to\n"
                  << "      -configpath PATH when it is given.\n"
                  << "      tour.json can then be edited and used to run a tournament.\n"
                  << "\n"
                  << "  Q2. How do I run a tournament?\n"
                  << "  A2. Edit tour.json, then: " << appName << " -t " << kSampleTour << "\n"
                  << std::endl;
    }

    void ConsoleRunner::showHelp()
    {
        std::cout << "Commands:\n"
                  << "  help                    show this help message\n"
                  << "  status                  current standings\n"
                  << "  v [on|off]              verbose on/off; show/hide individual matches\n"
                  << "  quit                    stop the tournament and quit\n"
                  << std::endl;
    }

    /// The legacy flags, handled here rather than by the class B table. Listed so
    /// validateClassB does not report them as unknown options.
    static const std::vector<std::string>& legacyOptionNames()
    {
        static const std::vector<std::string> names
                = { "t",         "jsonpath",      "u",       "d",       "v",         "yes",
                    "no",        "configpath",    "r",       "profile", "h",         "help",
                    "save-json", "print-cli",     "dry-run", "strict",  "self-test", "set",
                    "perft",     "perft-fen",     "perft-threads", "perft-divide",
                    "list",      "list-settings", "explain", "compat" };
        return names;
    }

    bool ConsoleOptions::hasTournamentOptions() const
    {
        for (const auto& opt : cliOptions) {
            if (findClassBSpec(opt.name) || findClassASpec(opt.name) || opt.name == "set") {
                return true;
            }
        }
        return false;
    }

    ConsoleParseResult ConsoleRunner::parse(int argc, const char* const* argv, ConsoleOptions& options)
    {
        std::vector<std::string> leading;
        const auto parsed = parseArgv(argc, argv, &leading);

        /// A bare word where an option was expected: the old parser showed usage,
        /// and a file dropped on the binary should still do that rather than being
        /// silently ignored.
        if (!leading.empty()) {
            return ConsoleParseResult::handled;
        }

        CliDiag diag;

        for (const auto& opt : parsed) {
            /// Dispatch on the spec's own name, not on what the user typed,
            /// so every alias of an option is handled.
            const auto* spec = findClassASpec(opt.name);
            const std::string name = spec ? spec->name : opt.name;

            if (name == "h" || name == "help") {
                return ConsoleParseResult::handled;
            }

            if (name == "self-test") {
                std::exit(runCliSelfTests() == 0 ? 0 : 1);
            }

            /// -perft N [-variant jieqi] [-perft-fen FEN] [-perft-threads N]
            ///          [-perft-divide]
            ///
            /// Counts legal move sequences, for checking move generation
            /// against another engine. Collected here and run after the whole
            /// command line is parsed, so -variant and -perft may appear in
            /// either order.
            if (name == "perft") {
                options.perftDepth = std::atoi(opt.firstPositional().c_str());
                options.consoleMode = true;
            } else if (name == "perft-fen") {
                options.perftFen = opt.firstPositional();
            } else if (name == "perft-threads") {
                options.perftThreads = std::max(1, std::atoi(opt.firstPositional().c_str()));
            } else if (name == "perft-divide") {
                options.perftDivide = true;
            }

            if (name == "t" || name == "jsonpath") {
                options.tourJsonPath = opt.firstPositional();
                if (options.tourJsonPath.empty()) {
                    std::cerr << "Error: -" << name << " requires a path." << std::endl;
                    return ConsoleParseResult::error;
                }
                options.consoleMode = true;

            } else if (name == "d") {
                options.enginesPath = opt.firstPositional();

            } else if (name == "configpath") {
                options.configPath = opt.firstPositional();

            } else if (name == "u") {
                options.updateJson = true;
                options.consoleMode = true;

            } else if (name == "yes") {
                options.yesReply = true;

            } else if (name == "no") {
                options.noReply = true;

            } else if (name == "profile") {
                options.profile = true;

            } else if (name == "recover") {
                options.recover = true;

            } else if (name == "v") {
                options.verboseGiven = true;
                options.verbose = opt.firstPositional() != "off";

            } else if (name == "save-json") {
                options.saveJsonPath = opt.firstPositional();
                if (options.saveJsonPath.empty()) {
                    std::cerr << "Error: -save-json requires a path." << std::endl;
                    return ConsoleParseResult::error;
                }
                options.consoleMode = true;

            } else if (name == "print-cli") {
                options.printCli = true;
                options.consoleMode = true;

            } else if (name == "dry-run") {
                options.dryRun = true;
                options.consoleMode = true;

            } else if (name == "strict") {
                options.strict = true;

            } else if (name == "explain") {
                options.explain = true;
                options.explainFilter = opt.firstPositional();
                options.consoleMode = true;

            } else if (name == "compat") {
                options.compat = opt.firstPositional();
                if (options.compat != "cutechess") {
                    std::cerr << "Error: --compat takes 'cutechess'." << std::endl;
                    return ConsoleParseResult::error;
                }

            } else if (name == "list" || name == "list-settings") {
                options.listSettings = true;
                options.consoleMode = true;

            } else {
                /// Class B and anything else: kept for clitour to apply.
                options.cliOptions.push_back(opt);
                if (name == "set" && (opt.firstPositional() == "--list" || opt.firstPositional() == "list")) {
                    options.listSettings = true;
                }
                /// Class A counts too: `-engine cmd=... -each tc=...` with no
                /// Banksia-specific option is a complete cutechess-style command
                /// line.
                if (findClassBSpec(name) || findClassASpec(name) || name == "set") {
                    options.consoleMode = true;
                }
            }
        }

        /// -c is both the legacy concurrency flag and a class B option. It is kept
        /// in cliOptions (so it reaches the tournament) and also read here, because
        /// -u uses it for how many engines to probe at once.
        for (const auto& opt : parsed) {
            if (opt.name == "c" || opt.name == "concurrency") {
                const auto value = opt.firstPositional();
                if (!value.empty()) {
                    const int n = std::atoi(value.c_str());
                    if (n <= 0) {
                        std::cerr << "Error: -" << opt.name << " requires a positive number, got '" << value
                                  << "'." << std::endl;
                        return ConsoleParseResult::error;
                    }
                    options.concurrency = n;
                }
            }
        }

        if (options.compat == "cutechess") {
            /// Accept the whole cutechess vocabulary. Options Banksia has no
            /// concept of are reported and ignored rather than failing the run, so
            /// an existing harness can be pointed at Banksia to see how far it gets
            /// before anything is rewritten.
            CliDiag compatDiag;
            validateOptions(options.cliOptions, { &classASpecs(), &classBSpecs() }, legacyOptionNames(),
                            compatDiag);
            for (const auto& e : compatDiag.errors()) {
                if (e.compare(0, 15, "unknown option ") == 0) {
                    diag.warning(e + " - not supported by Banksia, ignored (--compat cutechess)");
                } else {
                    diag.error(e);
                }
            }
            for (const auto& w : compatDiag.warnings()) {
                diag.warning(w);
            }
        } else {
            validateOptions(options.cliOptions, { &classASpecs(), &classBSpecs() }, legacyOptionNames(),
                            diag);
        }
        if (diag.report()) {
            return ConsoleParseResult::error;
        }
        if (options.strict && diag.hasWarnings()) {
            return ConsoleParseResult::error;
        }

        /// A variant this binary cannot play is an error, not a fallback.
        /// Game::standardiseVariant() turns it into the binary's own variant,
        /// which left `banksia -variant xiangqi` playing chess.
        for (const auto& opt : options.cliOptions) {
            if (opt.name != "variant") continue;
            auto requested = string2ChessVariant(opt.firstPositional());
            auto cv = requested;
            Game::standardiseVariant(cv);
            if (cv != requested) {
                std::cerr << "Error: this binary does not play the variant '" << opt.firstPositional()
                          << "'." << std::endl;
                return ConsoleParseResult::error;
            }
        }

        /// Run perft here, after the whole command line is in, so that
        /// -variant has been applied whichever order the two were given in.
        /// The tournament variant reaches the board through the tournament
        /// json, which perft does not build, so it is applied directly.
        if (options.perftDepth > 0) {
            for (const auto& opt : options.cliOptions) {
                if (opt.name != "variant") continue;
                auto cv = string2ChessVariant(opt.firstPositional());
                Game::standardiseVariant(cv);
                banksia::chessVariant = cv;
            }
            auto n = runPerft(options.perftDepth, options.perftFen, options.perftThreads,
                              options.perftDivide);
            std::exit(n > 0 ? 0 : 1);
        }

        return ConsoleParseResult::ok;
    }

    bool ConsoleRunner::resolveTournament(const ConsoleOptions& options, Json::Value& tour, CliDiag& diag,
                                          std::vector<Config>* inlineEngines)
    {
        /// Layer 1: a tour.json when given, otherwise the built-in defaults. The
        /// defaults are complete enough to run, so `-engine`-less quick tournaments
        /// only have to say what is unusual about them.
        if (!options.tourJsonPath.empty()) {
            if (!JsonSavable::loadFromJsonFile(options.tourJsonPath, tour, true)) {
                diag.error("cannot read tournament file '" + options.tourJsonPath + "'");
                return false;
            }
            /// A tournament is a JSON object. Handing -t an engine catalogue is
            /// an easy mistake -- engines.json sits beside tour.json -- so it is
            /// reported here instead of throwing later.
            if (!tour.isObject()) {
                diag.error("'" + options.tourJsonPath
                           + "' is not a tournament file. A tournament is a JSON object; this file"
                             " holds "
                           + (tour.isArray() ? "an array, which is the shape of an engine catalogue"
                                               " -- did you mean -t tour.json?"
                                             : "something else."));
                return false;
            }
        } else {
            tour = defaultTourJson();
        }

        /// Layer 2: named options, then -set. -set runs last so it can reach
        /// anything the named options did not cover, and can override them.
        /// Class A first: where both spell the same setting, the Banksia-native
        /// class B spelling is the more specific request and should win.
        applyClassA(options.cliOptions, tour, diag);
        applyClassB(options.cliOptions, tour, diag);
        if (!options.listSettings) {
            /// `-set --list` leaves a bare `-set` behind, which has nothing to
            /// apply; listing the paths is the whole request.
            applySet(options.cliOptions, tour, diag);
        }

        /// Engines defined inline with -engine. Their names go into the player
        /// list so the tournament can refer to them, and their clocks become either
        /// the tournament time control or a set of timers when they differ.
        const auto engines = buildInlineEngines(options.cliOptions, diag);
        if (!engines.empty()) {
            Json::Value players(Json::arrayValue);
            for (const auto& e : engines) {
                players.append(e.name);
            }
            tour["players"] = players;

            applyEngineTimeControls(engines, engineClocks(options.cliOptions), tour, diag);

            if (inlineEngines) {
                *inlineEngines = engines;
            }
        }

        validateTourJson(tour, diag);
        return !diag.hasErrors();
    }

    std::string ConsoleRunner::equivalentCommandLine(const ConsoleOptions& options, const Json::Value& tour)
    {
        std::string line = getAppName();
        const auto add = [&line](const std::string& token) { line += " " + cliQuote(token); };

        /// The engines are not in the tournament json. Engines given on the
        /// command line are repeated as given; engines from a catalogue are named
        /// with conf=, and the catalogue path follows among the -set options.
        auto inlineGiven = false;
        for (const auto& opt : options.cliOptions) {
            if (opt.name != "engine" && opt.name != "each") {
                continue;
            }
            inlineGiven = inlineGiven || opt.name == "engine";
            add("-" + opt.name);
            for (const auto& p : opt.positional) {
                add(p);
            }
            for (const auto& kv : opt.params) {
                add(kv.first + "=" + kv.second);
            }
        }
        if (!inlineGiven && tour.isMember("players") && tour["players"].isArray()) {
            for (const auto& p : tour["players"]) {
                add("-engine");
                add("conf=" + p.asString());
            }
        }

        const auto rest = tourJsonToCliString(tour);
        if (!rest.empty()) {
            line += " " + rest;
        }

        /// The one part of a tournament file with no command-line spelling: say
        /// so, rather than print a command that quietly plays something else.
        if (tour.isMember("override options") && tour["override options"].isMember("options")
            && tour["override options"]["options"].isArray() && !tour["override options"]["options"].empty()) {
            std::cerr << "Note: the " << tour["override options"]["options"].size()
                      << " entries of \"override options\".\"options\" in the tournament file have no "
                         "command-line form and are not in this command; set them with option.NAME=VALUE "
                         "on -each if they matter."
                      << std::endl;
        }
        return line;
    }

    void ConsoleRunner::commandLoop(TourMng& tourMng)
    {
        while (true) {
            std::string line;
            if (!std::getline(std::cin, line)) {
                /// stdin is closed or not a terminal - a CI job, nohup, a pipe.
                /// There are no interactive commands to serve, but the tournament is
                /// still being played on the worker threads, and in console mode it
                /// is TourMng/JsonMaker that ends the process once the work is done
                /// (tourmng.cpp and jsonmaker.cpp both call exit(0)). So park the
                /// main thread instead of unwinding.
                while (true) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                }
            }

            trim(line);
            if (line.empty()) {
                continue;
            }

            const auto vec = splitString(line, ' ');
            if (vec.empty()) {
                continue;
            }

            const auto cmd = vec.front();

            if (cmd == "help") {
                showHelp();
            } else if (cmd == "status") {
                tourMng.calElo = true;
                /// createTournamentStatsString asserts on a null `working` flag, so
                /// give it a real one rather than the nullptr the old call passed.
                const bool working = true;
                std::cout << tourMng.createTournamentStatsString(nullptr, &working) << std::endl;
                if (tourMng.sprtMode && tourMng.participantList.size() == 2) {
                    std::cout << tourMng.createSprtReportString() << std::endl;
                }
            } else if (cmd == "v") {
                banksiaVerbose = (vec.size() > 1) && (vec[1] == "on");
            } else if (cmd == "quit") {
                /// Stopping early still leaves the standings so far in the
                /// results file, when there is one and any game has finished.
                if (tourMng.logResultMode && tourMng.getBrief()["completed"] > 0) {
                    tourMng.writeResultFile(tourMng.createReportForResultFile());
                }
                break;
            } else {
                std::cout << line << ": unknown command!\n";
                showHelp();
            }
        }
    }

    int ConsoleRunner::run(const ConsoleOptions& options)
    {
        /// Tells the core it is running headless. The core keys a lot off this:
        /// TourMng requires an explicit tournament "type", skips the GUI-only
        /// match-list swap, and - with JsonMaker - ends the process when the work
        /// finishes. Without it a console run never terminates on its own.
        consoleMode = true;

        /// Give the run a config folder.
        ///
        /// TourMng derives the resume-file locations from
        /// banksia::configFolderPath, and nothing else sets it. Left empty,
        /// TourMng builds
        /// "" + "/" + "banksiaplaying.json" and tries to write the filesystem root:
        /// an assertion in a debug build, a silent failure in a release one, and
        /// either way no resumable tournaments.
        ///
        /// Prefer -configpath, then the folder holding the tournament json - which
        /// is where a console user expects a tournament's own files to live - and
        /// fall back to the working directory.
        if (configFolderPath.empty()) {
            std::string folder = options.configPath;
            if (folder.empty() && !options.tourJsonPath.empty()) {
                folder = getFolder(options.tourJsonPath);
            }
            if (folder.empty()) {
                folder = currentWorkingFolder();
            }
            /// The GUI stores it with a trailing separator (setupConfigPath), and
            /// ui/eca concatenates onto it assuming one. Match that.
            if (!folder.empty()) {
                const auto last = folder.back();
                if (last != '/' && last != '\\') {
                    folder += folderSlash;
                }
            }
            configFolderPath = folder;
        }

        /// Now that the folder is known, wire the resume/backup paths. The GUI
        /// does this from tourMng.initData() during its own startup, which a
        /// console run never reaches.

        /// Let a host that wraps this runner see the same two settings. Banksia
        /// GUI assigns both, to keep its own mainConfigPath and recoverMode in
        /// step; a console-only build assigns neither and they stay null.
        if (!options.configPath.empty() && onConfigPath) {
            onConfigPath(options.configPath);
        }
        if (options.recover && onRecoverMode) {
            onRecoverMode(true);
        }

        /// -recover means "continue the interrupted tournament", which is
        /// precisely the yes answer to the resume prompt TourMng asks when it
        /// finds a playing json.
        auto yesReply = options.yesReply, noReply = options.noReply;

        /// -resume yes|no answers the resume question too, so "-resume yes" does
        /// not stop to ask.
        for (const auto& opt : options.cliOptions) {
            if (opt.name == "resume") {
                const auto v = opt.firstPositional();
                if (v == "yes") {
                    yesReply = true;
                } else if (v == "no") {
                    noReply = true;
                }
            }
        }
        if (options.recover) {
            if (noReply) {
                std::cerr << "Warning: -recover asks to resume and -no answers no; "
                             "ignoring -recover." << std::endl;
            } else {
                yesReply = true;
            }
        }

        /// The core defaults banksiaVerbose to false, but every version of the
        /// -v help text has promised "default on", and a silent tournament manager
        /// looks hung. Always apply, so the documented default is the real one.
        banksiaVerbose = options.verbose;

        if (options.profile) {
#if (defined(_WIN32) || defined(_WIN64))
            profileMode = true;
            std::cout << "Warning: profile mode is on." << std::endl;
#else
            std::cout << "Sorry: profile has been implemented for Windows only." << std::endl;
#endif
        }

        /// -print-cli / -save-json / -dry-run resolve the tournament and report on
        /// it without playing anything, so they must run before any engine starts.
        if (options.printCli || !options.saveJsonPath.empty() || options.dryRun || options.listSettings
            || options.explain || options.hasTournamentOptions()) {
            CliDiag diag;
            Json::Value tour;
            std::vector<Config> inlineEngines;
            const bool ok = resolveTournament(options, tour, diag, &inlineEngines);
            diag.report();
            if (!ok || (options.strict && diag.hasWarnings())) {
                return 1;
            }

            if (options.explain) {
                /// Resolve again, one layer at a time, recording which layer last
                /// changed each setting. A layered configuration always provokes
                /// the question "where did this value come from"; this answers it.
                CliDiag quiet;
                struct Layer
                {
                    const char* name;
                    Json::Value tree;
                };
                std::vector<Layer> layers;

                Json::Value work = defaultTourJson();
                layers.push_back({ "default", work });

                if (!options.tourJsonPath.empty()) {
                    Json::Value loaded;
                    if (JsonSavable::loadFromJsonFile(options.tourJsonPath, loaded, false)) {
                        work = loaded;
                    }
                    layers.push_back({ "tournament file", work });
                }

                applyClassA(options.cliOptions, work, quiet);
                layers.push_back({ "command line", work });
                applyClassB(options.cliOptions, work, quiet);
                layers.push_back({ "command line", work });
                applySet(options.cliOptions, work, quiet);
                layers.push_back({ "command line (-set)", work });

                const auto valueAt = [](const Json::Value& tree, const std::string& path) -> std::string {
                    /// Walk the dotted path; missing is "-".
                    const Json::Value* node = &tree;
                    std::string key;
                    std::string rest = path;
                    while (!rest.empty()) {
                        const auto dot = rest.find('.');
                        key = dot == std::string::npos ? rest : rest.substr(0, dot);
                        rest = dot == std::string::npos ? "" : rest.substr(dot + 1);
                        std::replace(key.begin(), key.end(), '-', ' ');
                        if (!node->isObject() || !node->isMember(key)) {
                            return "-";
                        }
                        node = &(*node)[key];
                    }
                    if (node->isString()) return node->asString();
                    if (node->isBool()) return node->asBool() ? "true" : "false";
                    if (node->isObject() || node->isArray()) return "-";
                    return node->asString();
                };

                std::cout << "  Setting" << std::string(31, ' ') << "Value" << std::string(21, ' ')
                          << "From\n";
                for (const auto& path : tourJsonPaths(work)) {
                    if (!options.explainFilter.empty()
                        && path.compare(0, options.explainFilter.size(), options.explainFilter) != 0) {
                        continue;
                    }
                    const std::string value = valueAt(work, path);
                    const char* origin = layers.front().name;
                    for (std::size_t i = 1; i < layers.size(); ++i) {
                        if (valueAt(layers[i].tree, path) != valueAt(layers[i - 1].tree, path)) {
                            origin = layers[i].name;
                        }
                    }
                    std::string line = "  " + path;
                    if (line.size() < 40) line += std::string(40 - line.size(), ' ');
                    std::string v = value;
                    if (v.size() > 24) {
                        v = v.substr(0, 21) + "...";
                    }
                    if (v.size() < 26) v += std::string(26 - v.size(), ' ');
                    std::cout << line << v << origin << "\n";
                }
                std::cout << std::flush;
                return 0;
            }

            if (options.listSettings) {
                std::cout << "Settable paths (-set path=value):\n";
                for (const auto& path : tourJsonPaths(tour)) {
                    std::cout << "  " << path << "\n";
                }
                std::cout << std::flush;
                return 0;
            }

            if (options.printCli) {
                std::cout << equivalentCommandLine(options, tour) << std::endl;
                return 0;
            }

            if (!options.saveJsonPath.empty()) {
                /// Engines defined with -engine live only in memory, so a saved
                /// tournament that referred to them by name could not be run: the
                /// loader looked for an engines.json that had never existed. Write
                /// one alongside and point the tournament at it, which is what
                /// makes "prototype on the command line, then freeze it" actually
                /// work.
                if (!inlineEngines.empty()) {
                    const auto folder = getFolder(options.saveJsonPath);
                    const std::string enginesPath
                            = (folder.empty() ? std::string() : folder + folderSlash) + "engines.json";

                    Json::Value array(Json::arrayValue);
                    for (const auto& e : inlineEngines) {
                        array.append(e.saveToJson());
                    }
                    if (!JsonSavable::saveToJsonFile(enginesPath, enginesPath + ".bk", array, true)) {
                        std::cerr << "Error: could not write '" << enginesPath << "'." << std::endl;
                        return 1;
                    }
                    tour["engine configurations"]["path"] = enginesPath;
                    std::cout << "Wrote " << enginesPath << std::endl;
                }

                const std::string backup = options.saveJsonPath + ".bk";
                if (!JsonSavable::saveToJsonFile(options.saveJsonPath, backup, tour, true)) {
                    std::cerr << "Error: could not write '" << options.saveJsonPath << "'." << std::endl;
                    return 1;
                }
                std::cout << "Wrote " << options.saveJsonPath << std::endl;
                if (!options.dryRun) {
                    return 0;
                }
            }

            if (options.dryRun) {
                std::cout << "--- resolved tournament ---\n"
                          << Jsonable::json2String(tour, true) << "\n"
                          << "--- equivalent command line ---\n"
                          << equivalentCommandLine(options, tour) << "\n"
                          << "(dry run: nothing was played)" << std::endl;
                return 0;
            }

            if (!options.updateJson) {
                /// Endgame tablebases, if the tournament names a folder.
                if (onEgtbPath && tour.isMember("endgames")) {
                    const auto path = egtbFolderOf(tour["endgames"]);
                    if (!path.empty()) {
                        onEgtbPath(path);
                    }
                }

                /// Engines defined with -engine never touch engines.json: register
                /// them directly and tell the core not to look for a file.
                if (!inlineEngines.empty()) {
                    auto fromCatalogue = false;
                    for (const auto& e : inlineEngines) {
                        /// conf=NAME carries only a name; its definition is in engines.json.
                        if (e.command.empty()) {
                            fromCatalogue = true;
                            continue;
                        }
                        configMng.insert(new Config(e), true);
                    }
                    /// Skip the catalogue only when every engine was defined here,
                    /// so -engine conf=NAME can find its engine in engines.json.
                    ::tourMng.enginesSuppliedInline = !fromCatalogue;
                }

                /// Run the resolved tree rather than the file, so the command line
                /// options are actually in effect. The path is only used to decide
                /// where logs, the resume file and backups live.
                const std::string nominalPath = options.tourJsonPath.empty()
                                                        ? currentWorkingFolder() + folderSlash + "tour.json"
                                                        : options.tourJsonPath;

                if (!::tourMng.startFromJsonString(Jsonable::json2String(tour, false), nominalPath,
                                                   yesReply, noReply)) {
                    std::cerr << "Error: could not start the tournament." << std::endl;
                    return 1;
                }

                commandLoop(::tourMng);
                ::tourMng.shutdown();
                return 0;
            }
        }

        JsonMaker maker;

        if (options.updateJson) {
            /// Default the output next to where the user is standing. Variant-specific
            /// names so that running banksia and banksia-xq in one folder cannot collide.
            ///
            /// -configpath, when given, names that folder instead, for both files and
            /// the log and PGN paths written into tour.json.
            std::string folder = options.configPath.empty() ? currentWorkingFolder() : options.configPath;
            if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') {
                folder += folderSlash;
            }
            safeCreateFolder(folder);
            const std::string tourPath
                    = options.tourJsonPath.empty() ? folder + kDefaultTourJson : options.tourJsonPath;
            maker.setOutputPaths(tourPath, folder + kDefaultEnginesJson);

            std::cout << "Writing " << tourPath << " and " << folder + kDefaultEnginesJson << std::endl;

            /// Terminates the process by itself once every engine has been probed.
            maker.build(options.enginesPath, options.concurrency);
        } else {
            if (options.tourJsonPath.empty()) {
                std::cerr << "Error: no tournament json path given (use -t PATH)." << std::endl;
                return 1;
            }

            /// Endgame tablebases, if the tournament names a folder. The resolved-tournament
            /// path above does this for command-line tournaments; a plain "-t tour.json" run has
            /// to read the file itself, or "endgames": { "egtbpath": ... } is silently ignored and
            /// nothing is ever probed.
            if (onEgtbPath) {
                Json::Value tour;
                if (JsonSavable::loadFromJsonFile(options.tourJsonPath, tour, false)
                    && tour.isMember("endgames")) {
                    const auto path = egtbFolderOf(tour["endgames"]);
                    if (!path.empty()) {
                        onEgtbPath(path);
                    }
                }
            }

            if (!::tourMng.start(options.tourJsonPath, yesReply, noReply)) {
                std::cerr << "Error: could not start the tournament from '" << options.tourJsonPath << "'."
                          << std::endl;
                return 1;
            }
        }

        commandLoop(::tourMng);

        ::tourMng.shutdown();
        maker.shutdown();
        return 0;
    }

} // namespace banksia
