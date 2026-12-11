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


#include "clispec.h"

#include <algorithm>
#include <sstream>

namespace banksia {

    const char* const kTourTypeValues[] = { "roundrobin", "knockout", "swiss", "gauntlet", nullptr };
    const char* const kShuffleValues[] = { "none", "players", "games", "carousel", nullptr };
    const char* const kSeedingValues[] = { "none", "similar", "strong-weak", nullptr };
    const char* const kSideValues[] = { "white", "black", "any", nullptr };
    const char* const kCrosstableValues[] = { "point", "detail", "detailplus", "wdl", nullptr };
    const char* const kResumeValues[] = { "auto", "yes", "no", nullptr };
    const char* const kBookTypeValues[] = { "auto", "epd", "pgn", "polyglot", "mrbk", nullptr };
    const char* const kVariantValues[] = { "chess", "chess960", "xiangqi", "jieqi", nullptr };
    const char* const kOnOffValues[] = { "on", "off", nullptr };

    static const char* const kConcurrencyAliases[] = { "c", nullptr };
    static const char* const kTournamentAliases[] = { "tour", nullptr };
    static const char* const kAdjudicateAliases[] = { "adjudication", nullptr };

    const std::vector<CliOptionSpec>& classBSpecs()
    {
        static const std::vector<CliOptionSpec> specs = {
            { "tournament",
              kTournamentAliases,
              kTourTypeValues,
              false,
              false,
              {
                      { "rounds", CliValueType::integer, nullptr, "6",
                        "number of Swiss rounds (Swiss only)" },
                      { "games", CliValueType::integer, nullptr, "2", "games played by each pairing" },
                      { "tiebreak", CliValueType::integer, nullptr, "10",
                        "extra games a level knockout pairing may play before it is settled (knockout only)" },
                      { "swap", CliValueType::boolean, nullptr, "true",
                        "alternate colours within a pairing" },
              },
              "Tournament format. Defaults to roundrobin when not given." },
            { "gauntlet",
              nullptr,
              nullptr,
              false,
              true,
              {
                      { "players", CliValueType::list, nullptr, nullptr,
                        "comma-separated gauntlet players; they meet everyone else" },
              },
              "Gauntlet players. Implies -tournament gauntlet." },
            { "bye",
              nullptr,
              nullptr,
              true,
              true,
              {
                      { "player", CliValueType::text, nullptr, nullptr, "player receiving the bye" },
                      { "count", CliValueType::integer, nullptr, "1", "how many byes already given" },
              },
              "Record a bye. Repeat the option for more than one player." },
            { "lockside",
              nullptr,
              nullptr,
              true,
              false,
              {
                      { "player", CliValueType::text, nullptr, nullptr, "player to pin to one colour" },
                      { "side", CliValueType::enumeration, kSideValues, nullptr, "white or black" },
              },
              "Force a player to always take one colour. Repeatable." },
            { "inclusive",
              nullptr,
              nullptr,
              false,
              true,
              {
                      { "players", CliValueType::list, nullptr, nullptr,
                        "only games involving these players are scored" },
                      { "side", CliValueType::enumeration, kSideValues, "any",
                        "restrict further to games where they had this colour" },
                      { "mode", CliValueType::boolean, nullptr, "true", "enable inclusive scoring" },
              },
              "Score only the games involving certain players." },
            { "seeding",
              nullptr,
              kSeedingValues,
              false,
              false,
              {
                      { "mode", CliValueType::enumeration, kSeedingValues, "none", "pairing seed strategy" },
                      { "first-round-only", CliValueType::boolean, nullptr, "true",
                        "seed the first round only" },
              },
              "Seeded pairing." },
            { "shuffle", nullptr, kShuffleValues, false, false, { }, "Randomise player or game order." },
            { "timer",
              nullptr,
              nullptr,
              true,
              false,
              {
                      { "id", CliValueType::integer, nullptr, nullptr,
                        "timer number, referenced by engines" },
                      { "tc", CliValueType::timecontrol, nullptr, nullptr, "time control, e.g. 40/60+0.6" },
                      { "margin", CliValueType::number, nullptr, "0.8", "grace seconds before flagging" },
              },
              "Define a named time control, so different players can have different\n"
              "clocks (time odds). Repeat once per timer." },
            { "crosstable",
              nullptr,
              kCrosstableValues,
              false,
              false,
              { },
              "Detail level of the printed crosstable." },
            { "resume",
              nullptr,
              kResumeValues,
              false,
              false,
              { },
              "What to do with a saved, unfinished tournament. 'auto' asks." },
            { "concurrency",
              kConcurrencyAliases,
              nullptr,
              false,
              true,
              {
                      { "threads", CliValueType::integer, nullptr, nullptr,
                        "budget by total engine threads instead of by game count" },
              },
              "Games in parallel: -concurrency 8. Defaults to the machine's core count." },
            { "book",
              nullptr,
              nullptr,
              true,
              true,
              {
                      { "file", CliValueType::path, nullptr, nullptr, "book or position file" },
                      { "type", CliValueType::enumeration, kBookTypeValues, "auto",
                        "detected from the file extension when 'auto'" },
                      { "maxply", CliValueType::integer, nullptr, "12", "plies to take from the book" },
                      { "top100", CliValueType::integer, nullptr, "20",
                        "percent of top moves to choose among; 0 always plays the best" },
                      { "mode", CliValueType::boolean, nullptr, "true", "enable this book" },
              },
              "Opening book or position file. Repeatable." },
            { "adjudicate",
              kAdjudicateAliases,
              kOnOffValues,
              false,
              false,
              {
                      { "maxmoves", CliValueType::integer, nullptr, nullptr,
                        "draw once this many moves have been played" },
                      { "tablebase", CliValueType::boolean, nullptr, "true", "adjudicate from tablebases" },
                      { "tbpieces", CliValueType::integer, nullptr, "7", "tablebase piece limit" },
              },
              "Finish dead games early. On by default." },
            { "elo-offset",
              nullptr,
              nullptr,
              false,
              false,
              {
                      { "player", CliValueType::text, nullptr, nullptr, "anchor player" },
                      { "value", CliValueType::integer, nullptr, "0", "that player's assumed rating" },
              },
              "Anchor the Elo scale to a player of known strength." },
            { "variant",
              nullptr,
              kVariantValues,
              false,
              false,
              { },
              "Chess variant. Defaults to what this build plays." },
            { "event", nullptr, nullptr, false, true, { }, "PGN Event tag." },
            { "site", nullptr, nullptr, false, true, { }, "PGN Site tag." },
        };
        return specs;
    }

    const CliOptionSpec* findClassBSpec(const std::string& name)
    {
        for (const auto& spec : classBSpecs()) {
            if (name == spec.name) {
                return &spec;
            }
            if (spec.aliases) {
                for (auto i = 0; spec.aliases[i]; ++i) {
                    if (name == spec.aliases[i]) {
                        return &spec;
                    }
                }
            }
        }
        return nullptr;
    }

    void validateClassB(const std::vector<CliOption>& options, const std::vector<std::string>& alsoKnown,
                        CliDiag& diag)
    {
        validateOptions(options, { &classBSpecs() }, alsoKnown, diag);
    }

    static const CliOptionSpec* findIn(const std::vector<const std::vector<CliOptionSpec>*>& tables,
                                       const std::string& name)
    {
        for (const auto* table : tables) {
            for (const auto& spec : *table) {
                if (name == spec.name) {
                    return &spec;
                }
                if (spec.aliases) {
                    for (auto i = 0; spec.aliases[i]; ++i) {
                        if (name == spec.aliases[i]) {
                            return &spec;
                        }
                    }
                }
            }
        }
        return nullptr;
    }

    void validateOptions(const std::vector<CliOption>& options,
                         const std::vector<const std::vector<CliOptionSpec>*>& specTables,
                         const std::vector<std::string>& alsoKnown, CliDiag& diag)
    {
        /// Every name we are willing to accept, for the suggestion list.
        std::vector<std::string> known = alsoKnown;
        for (const auto* table : specTables)
            for (const auto& spec : *table) {
                known.emplace_back(spec.name);
                if (spec.aliases) {
                    for (auto i = 0; spec.aliases[i]; ++i) {
                        known.emplace_back(spec.aliases[i]);
                    }
                }
            }

        for (const auto& opt : options) {
            const auto* spec = findIn(specTables, opt.name);
            if (!spec) {
                if (std::find(alsoKnown.begin(), alsoKnown.end(), opt.name) == alsoKnown.end()) {
                    std::string message = "unknown option '-" + opt.name + "'";
                    const auto hint = cliSuggest(opt.name, known);
                    if (!hint.empty()) {
                        message += ". Did you mean '-" + hint + "'?";
                    }
                    diag.error(message);
                }
                continue;
            }

            /// Unknown parameter keys are an error, not a shrug. A silently ignored
            /// key is how a whole configuration block can go missing without anyone
            /// noticing for years.
            std::vector<std::string> keys;
            for (const auto& p : spec->params) {
                keys.emplace_back(p.key);
            }
            for (const auto& kv : opt.params) {
                /// A spec key ending in '.' is a prefix: option. matches option.Hash.
                const bool prefixed = std::any_of(keys.begin(), keys.end(), [&kv](const std::string& k) {
                    return !k.empty() && k.back() == '.' && kv.first.size() > k.size()
                           && kv.first.compare(0, k.size(), k) == 0;
                });
                if (!prefixed && std::find(keys.begin(), keys.end(), kv.first) == keys.end()) {
                    std::string message = "-" + opt.name + ": unknown parameter '" + kv.first + "'";
                    if (keys.empty()) {
                        message += " (this option takes no parameters)";
                    } else {
                        const auto hint = cliSuggest(kv.first, keys);
                        message += hint.empty() ? "" : ". Did you mean '" + hint + "'?";
                    }
                    diag.error(message);
                }
            }

            /// A bare positional is only meaningful when the option defines one.
            if (!opt.positional.empty() && !spec->positionalValues && !spec->takesValue) {
                diag.warning("-" + std::string(spec->name) + ": ignoring unexpected value '"
                             + opt.positional.front() + "'");
            }
        }
    }

    static std::string joinValues(const char* const* values)
    {
        std::string out;
        for (auto i = 0; values && values[i]; ++i) {
            out += (i ? "|" : "") + std::string(values[i]);
        }
        return out;
    }

    std::string classBHelpText()
    {
        return helpTextFor(classBSpecs(), "Tournament options");
    }

    std::string helpTextFor(const std::vector<CliOptionSpec>& specs, const std::string& title)
    {
        std::ostringstream os;
        os << title << ":\n";

        for (const auto& spec : specs) {
            std::string head = std::string("  -") + spec.name;
            if (spec.positionalValues) {
                head += " " + joinValues(spec.positionalValues);
            }
            os << head;
            if (head.size() < 34) {
                os << std::string(34 - head.size(), ' ');
            } else {
                os << "\n" << std::string(34, ' ');
            }

            /// First line of the option's own help.
            std::string h = spec.help ? spec.help : "";
            const auto nl = h.find('\n');
            os << (nl == std::string::npos ? h : h.substr(0, nl));
            if (spec.repeatable) {
                os << " (repeatable)";
            }
            os << "\n";
            if (nl != std::string::npos) {
                os << std::string(36, ' ') << h.substr(nl + 1) << "\n";
            }

            for (const auto& p : spec.params) {
                std::string line = std::string("      ") + p.key + "=";
                line += p.enumValues ? joinValues(p.enumValues) : "VALUE";
                os << line;
                if (line.size() < 34) {
                    os << std::string(34 - line.size(), ' ');
                } else {
                    os << "\n" << std::string(34, ' ');
                }
                os << (p.help ? p.help : "");
                if (p.defaultValue) {
                    os << " [default " << p.defaultValue << "]";
                }
                os << "\n";
            }
        }

        return os.str();
    }

} // namespace banksia
