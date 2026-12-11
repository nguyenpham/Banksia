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
 Declarative description of the command-line options, in one table.
 Validation, "did you mean" suggestions, the defaults shown to users and the
 generated help text all read from it, so they cannot drift apart.

 Pure std C++ - shared by the console binaries and the GUIs.
 */

#ifndef BANKSIA_CLI_CLISPEC_H
#define BANKSIA_CLI_CLISPEC_H

#include <string>
#include <vector>

#include "cliarg.h"

namespace banksia {

    enum class CliValueType {
        text, /// any string
        integer,
        number, /// floating point
        boolean, /// true/false/on/off/yes/no/1/0
        enumeration, /// one of `enumValues`
        list, /// comma-separated
        path,
        timecontrol /// cutechess grammar: moves/time+increment, or "inf"
    };

    struct CliParamSpec
    {
        const char* key = nullptr;
        CliValueType type = CliValueType::text;
        const char* const* enumValues = nullptr;
        /// Shown in help as the value used when the user omits the parameter.
        /// nullptr means there is no default and the parameter may be required.
        const char* defaultValue = nullptr;
        const char* help = nullptr;
    };

    struct CliOptionSpec
    {
        const char* name = nullptr;
        /// Null-terminated alternative spellings, or nullptr.
        const char* const* aliases = nullptr;
        /// Allowed values for a bare positional (`-shuffle players`), or nullptr
        /// when the positional is free text or unused.
        const char* const* positionalValues = nullptr;
        bool repeatable = false;
        /// True when a bare value after the option name is expected and free
        /// text (`-pgnout games.pgn`), as opposed to one of positionalValues.
        bool takesValue = false;
        std::vector<CliParamSpec> params;
        const char* help = nullptr;
    };

    /// Class B - the tournament features that no other engine-match tool has.
    const std::vector<CliOptionSpec>& classBSpecs();

    /// Look up by name or alias. Null when unknown.
    const CliOptionSpec* findClassBSpec(const std::string& name);

    /// Report unknown option names and unknown parameter keys, with suggestions.
    ///
    /// `alsoKnown` lists option names handled elsewhere (the existing -t/-u/-c
    /// options, and later the class A set) so they are not reported as unknown.
    void validateClassB(const std::vector<CliOption>& options, const std::vector<std::string>& alsoKnown,
                        CliDiag& diag);

    /// Validate against several spec tables at once, so class A and class B are
    /// both checked and neither is mistaken for an unknown option.
    ///
    /// A spec parameter whose key ends in '.' is a prefix: `option.` accepts
    /// `option.Hash`, `option.Threads` and so on.
    void validateOptions(const std::vector<CliOption>& options,
                         const std::vector<const std::vector<CliOptionSpec>*>& specTables,
                         const std::vector<std::string>& alsoKnown, CliDiag& diag);

    /// Human-readable reference, generated from a spec table.
    std::string helpTextFor(const std::vector<CliOptionSpec>& specs, const std::string& title);

    /// The class B section.
    std::string classBHelpText();

    // ---- shared value vocabularies --------------------------------------
    // Exposed because both the spec table and the appliers need them, and a
    // second copy would be a spelling bug waiting to happen.

    extern const char* const kTourTypeValues[]; /// roundrobin, knockout, swiss, gauntlet
    extern const char* const kShuffleValues[]; /// none, players, games, carousel
    extern const char* const kSeedingValues[]; /// none, similar, strong-weak
    extern const char* const kSideValues[]; /// white, black, any
    extern const char* const kCrosstableValues[]; /// point, detail, detailplus, wdl
    extern const char* const kResumeValues[]; /// auto, yes, no
    extern const char* const kBookTypeValues[]; /// auto, epd, pgn, polyglot, mrbk
    extern const char* const kVariantValues[]; /// chess, chess960, xiangqi, jieqi
    extern const char* const kOnOffValues[]; /// on, off

} // namespace banksia

#endif // BANKSIA_CLI_CLISPEC_H
