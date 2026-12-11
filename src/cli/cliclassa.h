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
 Class A - the command-line dialect that cutechess-cli, c-chess-cli and
 fastchess all share. Three independent projects converged on it, so an
 existing script should run against Banksia after changing the program name and
 little else.

 Two halves:
   * tournament options (-games, -rounds, -openings, -resign, -pgnout, ...)
     which map onto the tournament json, exactly as class B does;
   * -engine / -each, which build engine definitions in memory so a quick match
     needs no engines.json at all.

 Pure std C++ - shared by the console binaries and the GUIs.
 */

#ifndef BANKSIA_CLI_CLICLASSA_H
#define BANKSIA_CLI_CLICLASSA_H

#include <string>
#include <vector>

#include "3rdparty/json/json.h"
#include "player/config.h"
#include "cliarg.h"
#include "clispec.h"

namespace banksia {

    /// The class A option table, in the same form as classBSpecs().
    const std::vector<CliOptionSpec>& classASpecs();

    /// Look up a class A option by name or alias. Null when unknown.
    const CliOptionSpec* findClassASpec(const std::string& name);

    /// Apply the class A tournament options onto `tour`.
    ///
    /// Applied before class B, so where the two spell the same setting
    /// differently (-games and -tournament games=) the Banksia-native spelling
    /// wins - it is the more specific request.
    bool applyClassA(const std::vector<CliOption>& options, Json::Value& tour, CliDiag& diag);

    /// Build engine definitions from -each and -engine.
    ///
    /// `-each` supplies defaults; each `-engine` starts a new definition and
    /// overrides them. Returns an empty vector when no -engine was given, which
    /// is not an error: the tournament then uses engines.json as before.
    ///
    /// An engine with no name= is named after its command's file name, so it
    /// can be referred to in the player list. The engine's own `id name` still
    /// wins once it starts and reports itself.
    std::vector<Config> buildInlineEngines(const std::vector<CliOption>& options, CliDiag& diag);

    /// Write the time controls the engines asked for into `tour`.
    ///
    /// One shared time control becomes `time control`. Engines that asked for
    /// different ones become a set of numbered timers plus a player-to-timer
    /// map, which is how the core expresses time odds.
    /// What one engine asked for on the clock. `tc` is the cutechess grammar;
    /// `st`, `depth` and `nodes` are the per-move limits, which take precedence
    /// over `tc` exactly as they do in cutechess.
    struct CliEngineClock
    {
        std::string tc;
        std::string st;
        std::string depth;
        std::string nodes;
        std::string timemargin;

        bool empty() const { return tc.empty() && st.empty() && depth.empty() && nodes.empty(); }
        bool operator==(const CliEngineClock& o) const
        {
            return tc == o.tc && st == o.st && depth == o.depth && nodes == o.nodes
                   && timemargin == o.timemargin;
        }
    };

    /// Read the clock settings for each -engine, with -each as the default.
    std::vector<CliEngineClock> engineClocks(const std::vector<CliOption>& options);

    /// Turn one clock into Banksia's time-control json.
    bool clockToJson(const CliEngineClock&, Json::Value& out, const std::string& context, CliDiag& diag);

    void applyEngineTimeControls(const std::vector<Config>& engines,
                                 const std::vector<CliEngineClock>& clocks, Json::Value& tour, CliDiag& diag);

} // namespace banksia

#endif // BANKSIA_CLI_CLICLASSA_H
