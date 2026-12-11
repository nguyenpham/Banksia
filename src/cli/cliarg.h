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
 The `-flag key=value` command-line grammar shared by cutechess-cli,
 c-chess-cli and fastchess, and now by Banksia. Pure std C++ - it is compiled
 into the console binaries and into the GUI applications alike, so nothing
 here may use Qt.
 */

#ifndef BANKSIA_CLI_CLIARG_H
#define BANKSIA_CLI_CLIARG_H

#include <map>
#include <string>
#include <vector>

namespace banksia {

    /// One `-name [positional...] [key=value...]` group from the command line.
    ///
    ///     -tournament swiss rounds=9
    ///      name       = "tournament"
    ///      positional = { "swiss" }
    ///      params     = { {"rounds", "9"} }
    ///
    /// Options may repeat (`-bye` once per player); the parser keeps every
    /// occurrence in order rather than collapsing them.
    struct CliOption
    {
        std::string name; /// without the leading '-'
        std::vector<std::string> positional;
        std::map<std::string, std::string> params;
        int argIndex = 0; /// argv position, for error messages

        bool has(const std::string& key) const;
        std::string get(const std::string& key, const std::string& fallback = "") const;

        /// First positional, or empty. `-shuffle players` style options.
        std::string firstPositional() const;
    };

    /// Collected problems. Nothing is thrown: the caller decides whether to
    /// stop, and a batch of errors is far more useful than the first one.
    class CliDiag
    {
    public:
        void error(const std::string& message);
        void warning(const std::string& message);

        bool hasErrors() const { return !errors_.empty(); }
        bool hasWarnings() const { return !warnings_.empty(); }

        const std::vector<std::string>& errors() const { return errors_; }
        const std::vector<std::string>& warnings() const { return warnings_; }

        /// Print warnings to stderr, then errors. Returns true if any error.
        bool report() const;

        void clear();

    private:
        std::vector<std::string> errors_;
        std::vector<std::string> warnings_;
    };

    /// Split argv into option groups.
    ///
    /// A token starting with '-' opens a new group, unless it is a negative
    /// number (so `value=-5` and a bare `-5` are not mistaken for options).
    /// Tokens containing '=' become params; other tokens are positional.
    /// Anything before the first '-' token is returned in `leading`.
    std::vector<CliOption> parseArgv(int argc, const char* const* argv,
                                     std::vector<std::string>* leading = nullptr);

    /// True when the token looks like an option name rather than a value.
    bool isOptionToken(const std::string& token);

    /// Sentinels meaning "no bound" for the range arguments below.
    extern const int INT_MIN_SENTINEL;
    extern const int INT_MAX_SENTINEL;

    // ---- typed accessors -------------------------------------------------
    //
    // Each validates and reports through CliDiag, and returns the fallback
    // when the value is absent or bad, so a caller can keep going and collect
    // every problem in one pass.

    bool cliBool(const CliOption& opt, const std::string& key, bool fallback, CliDiag&);
    int cliInt(const CliOption& opt, const std::string& key, int fallback, CliDiag&,
               int minValue = INT_MIN_SENTINEL, int maxValue = INT_MAX_SENTINEL);
    double cliDouble(const CliOption& opt, const std::string& key, double fallback, CliDiag&);

    /// Match `value` against `candidates` (null-terminated). Returns the index,
    /// or -1 with an error naming the nearest candidate.
    int cliEnum(const std::string& value, const char* const* candidates, const std::string& context,
                CliDiag&);

    /// Comma-separated list, with surrounding spaces trimmed and blanks dropped.
    std::vector<std::string> cliList(const std::string& value);

    /// Levenshtein-nearest entry of `candidates`, or empty when nothing is close.
    /// Used to turn "unknown option" into "unknown option; did you mean X?".
    std::string cliSuggest(const std::string& given, const std::vector<std::string>& candidates);

} // namespace banksia

#endif // BANKSIA_CLI_CLIARG_H
