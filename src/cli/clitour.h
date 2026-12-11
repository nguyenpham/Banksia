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
 Turns parsed command-line options into a tournament JSON tree, and back again.
 Everything downstream - validation, pairing, playing, resuming - then works on
 exactly the tree a hand-written tour.json produces, so the command line is a
 front end rather than a second implementation of the tournament model.

 Also holds the defaults and the auto-detection, so a user can leave out
 anything that can reasonably be worked out for them.

 Pure std C++ - shared by the console binaries and the GUIs.
 */

#ifndef BANKSIA_CLI_CLITOUR_H
#define BANKSIA_CLI_CLITOUR_H

#include <map>
#include <string>
#include <vector>

#include "3rdparty/json/json.h"
#include "cliarg.h"

namespace banksia {

    // ---- defaults and detection -----------------------------------------

    /// Engines that do not say otherwise are assumed to speak UCI. Their names
    /// are NOT defaulted: they are read from the engine's own `id name` during
    /// the handshake, which is always more accurate than anything we could guess.
    extern const char* const kDefaultProtocol; /// "uci"
    extern const int kDefaultThreads; /// 1
    extern const int kDefaultHashMB; /// 64
    extern const char* const kDefaultTourType; /// "roundrobin"
    extern const int kDefaultBookMaxPly; /// 12
    extern const int kDefaultBookTop100; /// 20

    /// Number of games to run in parallel when the user does not say.
    /// The machine's core count, clamped to at least 1.
    int detectConcurrency();

    /// Book/position file type from the file extension: .epd, .pgn, .bin
    /// (polyglot), .mrbk. Returns "epd" when nothing matches, since a
    /// position list is the most common thing to hand a tournament.
    std::string detectBookType(const std::string& path);

    /// The variant this build plays: "chess" or "xiangqi".
    std::string defaultVariantName();

    /// A tournament tree with every default filled in. Safe to run as-is once
    /// players and a time control are added.
    Json::Value defaultTourJson();

    // ---- time control ---------------------------------------------------

    /// Parse the cutechess time-control grammar into Banksia's representation:
    ///
    ///     40/60+0.6   40 moves in 60s, 0.6s increment
    ///     10+0.1      10s for the game, 0.1s increment
    ///     60          60s, no increment
    ///     2:10:30     2h 10m 30s
    ///     inf         no limit
    ///
    /// Writes {mode, time, increment, moves, margin}. Returns false and reports
    /// through `diag` when the string cannot be read.
    bool parseTimeControl(const std::string& tc, Json::Value& out, const std::string& context, CliDiag& diag);

    /// The inverse, for -print-cli.
    std::string timeControlToString(const Json::Value& tc);

    /// Write one or more time controls into `tour` in the shape the core
    /// reads: a single object for one clock, or "multi time controls" plus a
    /// zero-based player-to-timer map for several (time odds).
    void writeTimeControls(const Json::Value& timers, const std::map<std::string, int>& playerTimer,
                           Json::Value& tour);

    // ---- apply ----------------------------------------------------------

    /// Apply the class B options onto `tour`, which should already hold the
    /// defaults (or a loaded tour.json). Later options win over earlier ones,
    /// and every option wins over what was already in the tree - the command
    /// line is the higher layer.
    ///
    /// Returns false when `diag` gained an error; the tree may be partly
    /// modified, so callers should not run a tournament from it in that case.
    bool applyClassB(const std::vector<CliOption>& options, Json::Value& tour, CliDiag& diag);

    // ---- -set: reach any key in the tournament tree ----------------------

    /// Apply `-set <path>=<value>` options onto `tour`.
    ///
    /// The path is the json path with sections dotted and spaces in keys
    /// written as hyphens, so `base.games per pair` is `base.games-per-pair`.
    /// The mapping is mechanical and total, which is the point: every key is
    /// reachable without a dedicated flag, and a key added to the json schema
    /// becomes settable with no work here.
    ///
    /// Arrays are indexed, and `[+]` appends:
    ///     -set openings.books[0].mode=true
    ///     -set override-options.options[+].name=Contempt
    ///
    /// An unknown path is an error, not a shrug - a silently ignored setting is
    /// how a whole configuration block can go missing unnoticed.
    bool applySet(const std::vector<CliOption>& options, Json::Value& tour, CliDiag& diag);

    /// Every settable path in `tour`, in the `-set` spelling. Used for
    /// `-set --list` and to suggest a correction for a mistyped path.
    std::vector<std::string> tourJsonPaths(const Json::Value& tour);

    // ---- convert back ---------------------------------------------------

    /// The command line equivalent to `tour`, one token per element: named
    /// options where one exists, -sprt, and -set for every other setting that
    /// differs from the defaults. Engines are not part of `tour`; the console
    /// adds them (ConsoleRunner::equivalentCommandLine).
    std::vector<std::string> tourJsonToCli(const Json::Value& tour);

    /// The same, joined and shell-quoted, ready to print or paste.
    std::string tourJsonToCliString(const Json::Value& tour);

    /// Quote one token for a POSIX shell, as tourJsonToCliString does.
    std::string cliQuote(const std::string& s);

    // ---- validate -------------------------------------------------------

    /// Semantic checks that a single option cannot make on its own: a Swiss
    /// with no rounds, a gauntlet with no gauntlet players, a locked side for
    /// somebody who is not playing, and so on.
    void validateTourJson(const Json::Value& tour, CliDiag& diag);

} // namespace banksia

#endif // BANKSIA_CLI_CLITOUR_H
