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


#include "cliarg.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace banksia {

    const int INT_MIN_SENTINEL = std::numeric_limits<int>::min();
    const int INT_MAX_SENTINEL = std::numeric_limits<int>::max();

    // ---------------------------------------------------------------- CliOption

    bool CliOption::has(const std::string& key) const
    {
        return params.find(key) != params.end();
    }

    std::string CliOption::get(const std::string& key, const std::string& fallback) const
    {
        const auto it = params.find(key);
        return it == params.end() ? fallback : it->second;
    }

    std::string CliOption::firstPositional() const
    {
        return positional.empty() ? std::string() : positional.front();
    }

    // ------------------------------------------------------------------ CliDiag

    void CliDiag::error(const std::string& message)
    {
        errors_.push_back(message);
    }
    void CliDiag::warning(const std::string& message)
    {
        warnings_.push_back(message);
    }

    void CliDiag::clear()
    {
        errors_.clear();
        warnings_.clear();
    }

    bool CliDiag::report() const
    {
        for (const auto& w : warnings_) {
            std::cerr << "Warning: " << w << std::endl;
        }
        for (const auto& e : errors_) {
            std::cerr << "Error: " << e << std::endl;
        }
        return !errors_.empty();
    }

    // ------------------------------------------------------------------ parsing

    static std::string trimCopy(const std::string& s)
    {
        const auto b = s.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) {
            return std::string();
        }
        const auto e = s.find_last_not_of(" \t\r\n");
        return s.substr(b, e - b + 1);
    }

    bool isOptionToken(const std::string& token)
    {
        if (token.size() < 2 || token[0] != '-') {
            return false;
        }
        /// A negative number is a value, not an option: `-5`, `-0.5`.
        const char c = token[1];
        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') {
            return false;
        }
        return true;
    }

    std::vector<CliOption> parseArgv(int argc, const char* const* argv, std::vector<std::string>* leading)
    {
        std::vector<CliOption> options;

        int i = 1;
        /// Anything before the first option token belongs to the caller.
        for (; i < argc; ++i) {
            const std::string token = argv[i];
            if (isOptionToken(token)) {
                break;
            }
            if (leading) {
                leading->push_back(token);
            }
        }

        for (; i < argc; ++i) {
            const std::string token = argv[i];

            if (isOptionToken(token)) {
                CliOption opt;
                /// Accept both -name and --name; they mean the same thing.
                std::size_t dash = 0;
                while (dash < token.size() && token[dash] == '-') {
                    dash++;
                }
                opt.name = token.substr(dash);
                opt.argIndex = i;

                /// `-name=value` is accepted as a convenience for single-value options.
                const auto eq = opt.name.find('=');
                if (eq != std::string::npos) {
                    const std::string value = opt.name.substr(eq + 1);
                    opt.name = opt.name.substr(0, eq);
                    opt.positional.push_back(value);
                }
                options.push_back(opt);
                continue;
            }

            if (options.empty()) {
                continue; /// stray token; the leading loop above already took these
            }

            CliOption& cur = options.back();
            const auto eq = token.find('=');
            if (eq != std::string::npos && eq > 0) {
                cur.params[trimCopy(token.substr(0, eq))] = token.substr(eq + 1);
            } else {
                cur.positional.push_back(token);
            }
        }

        return options;
    }

    // ---------------------------------------------------------- typed accessors

    bool cliBool(const CliOption& opt, const std::string& key, bool fallback, CliDiag& diag)
    {
        if (!opt.has(key)) {
            return fallback;
        }
        std::string v = opt.get(key);
        std::transform(v.begin(), v.end(), v.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (v == "true" || v == "on" || v == "yes" || v == "1") return true;
        if (v == "false" || v == "off" || v == "no" || v == "0") return false;

        diag.error("-" + opt.name + " " + key + "=" + opt.get(key)
                   + ": expected a yes/no value (true, false, on, off, yes, no, 1, 0)");
        return fallback;
    }

    int cliInt(const CliOption& opt, const std::string& key, int fallback, CliDiag& diag, int minValue,
               int maxValue)
    {
        if (!opt.has(key)) {
            return fallback;
        }
        const std::string raw = opt.get(key);
        try {
            std::size_t used = 0;
            const int value = std::stoi(raw, &used);
            if (used != raw.size()) {
                throw std::invalid_argument("trailing");
            }
            if (value < minValue || value > maxValue) {
                std::string range;
                if (minValue != INT_MIN_SENTINEL && maxValue != INT_MAX_SENTINEL) {
                    range = " (expected " + std::to_string(minValue) + ".." + std::to_string(maxValue) + ")";
                } else if (minValue != INT_MIN_SENTINEL) {
                    range = " (expected at least " + std::to_string(minValue) + ")";
                }
                diag.error("-" + opt.name + " " + key + "=" + raw + ": out of range" + range);
                return fallback;
            }
            return value;
        } catch (const std::exception&) {
            diag.error("-" + opt.name + " " + key + "=" + raw + ": expected a whole number");
            return fallback;
        }
    }

    double cliDouble(const CliOption& opt, const std::string& key, double fallback, CliDiag& diag)
    {
        if (!opt.has(key)) {
            return fallback;
        }
        const std::string raw = opt.get(key);
        try {
            std::size_t used = 0;
            const double value = std::stod(raw, &used);
            if (used != raw.size()) {
                throw std::invalid_argument("trailing");
            }
            return value;
        } catch (const std::exception&) {
            diag.error("-" + opt.name + " " + key + "=" + raw + ": expected a number");
            return fallback;
        }
    }

    int cliEnum(const std::string& value, const char* const* candidates, const std::string& context,
                CliDiag& diag)
    {
        std::vector<std::string> all;
        for (auto i = 0; candidates[i]; ++i) {
            all.emplace_back(candidates[i]);
        }

        std::string lower = value;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        for (std::size_t i = 0; i < all.size(); ++i) {
            std::string c = all[i];
            std::transform(c.begin(), c.end(), c.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (c == lower) {
                return static_cast<int>(i);
            }
            /// Accept a hyphenated spelling of an underscored name, and the
            /// hyphen-free spelling of a hyphenated one: strong-weak == strong_weak,
            /// round-robin == roundrobin. Costs nothing and removes a whole class of
            /// "why doesn't this work" reports.
            std::string relaxedCandidate, relaxedValue;
            for (char ch : c) {
                if (ch != '-' && ch != '_') relaxedCandidate += ch;
            }
            for (char ch : lower) {
                if (ch != '-' && ch != '_') relaxedValue += ch;
            }
            if (relaxedCandidate == relaxedValue) {
                return static_cast<int>(i);
            }
        }

        std::string message = context + ": '" + value + "' is not valid. Expected one of: ";
        for (std::size_t i = 0; i < all.size(); ++i) {
            message += (i ? ", " : "") + all[i];
        }
        const auto hint = cliSuggest(value, all);
        if (!hint.empty()) {
            message += ". Did you mean '" + hint + "'?";
        }
        diag.error(message);
        return -1;
    }

    std::vector<std::string> cliList(const std::string& value)
    {
        std::vector<std::string> out;
        std::string cur;
        for (const char c : value) {
            if (c == ',') {
                const auto t = trimCopy(cur);
                if (!t.empty()) out.push_back(t);
                cur.clear();
            } else {
                cur += c;
            }
        }
        const auto t = trimCopy(cur);
        if (!t.empty()) out.push_back(t);
        return out;
    }

    // ------------------------------------------------------------- suggestions

    static std::size_t editDistance(const std::string& a, const std::string& b)
    {
        std::vector<std::size_t> prev(b.size() + 1), cur(b.size() + 1);
        for (std::size_t j = 0; j <= b.size(); ++j) {
            prev[j] = j;
        }
        for (std::size_t i = 1; i <= a.size(); ++i) {
            cur[0] = i;
            for (std::size_t j = 1; j <= b.size(); ++j) {
                const std::size_t cost = (std::tolower(static_cast<unsigned char>(a[i - 1]))
                                          == std::tolower(static_cast<unsigned char>(b[j - 1])))
                                                 ? 0
                                                 : 1;
                cur[j] = std::min({ prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost });
            }
            prev = cur;
        }
        return prev[b.size()];
    }

    std::string cliSuggest(const std::string& given, const std::vector<std::string>& candidates)
    {
        std::string best;
        std::size_t bestDistance = 0;

        for (const auto& c : candidates) {
            const auto d = editDistance(given, c);
            if (best.empty() || d < bestDistance) {
                bestDistance = d;
                best = c;
            }
        }

        /// Only suggest when it is genuinely close: at most a third of the length,
        /// so an unrelated word does not get a confident-looking wrong hint.
        const std::size_t limit = std::max<std::size_t>(1, given.size() / 3);
        return bestDistance <= limit ? best : std::string();
    }

} // namespace banksia
