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


#include "clitour.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <thread>

#include "base/comm.h"
#include "clispec.h"
#include "cliclassa.h"

namespace banksia {

    const char* const kDefaultProtocol = "uci";
    const int kDefaultThreads = 1;
    const int kDefaultHashMB = 64;
    const char* const kDefaultTourType = "roundrobin";
    const int kDefaultBookMaxPly = 12;
    const int kDefaultBookTop100 = 20;

    // --------------------------------------------------------------- detection

    int detectConcurrency()
    {
        const auto n = static_cast<int>(std::thread::hardware_concurrency());
        return n > 0 ? n : 1;
    }

    std::string detectBookType(const std::string& path)
    {
        std::string lower = path;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        const auto ends = [&lower](const char* suffix) {
            const std::string s = suffix;
            return lower.size() >= s.size() && lower.compare(lower.size() - s.size(), s.size(), s) == 0;
        };

        if (ends(".epd")) return "epd";
        if (ends(".pgn")) return "pgn";
        if (ends(".bin")) return "polyglot";
        if (ends(".mrbk")) return "mrbk";

        /// An unrecognised extension is far more often a position list than a
        /// binary book, and guessing wrong is loud rather than silent - the book
        /// simply fails to load and says so.
        return "epd";
    }

    std::string defaultVariantName()
    {
#ifdef _CHESS_
        return "chess";
#else
        return "xiangqi";
#endif
    }

    Json::Value defaultTourJson()
    {
        Json::Value tour;

        Json::Value base;
        base["type"] = kDefaultTourType;
        base["variant"] = defaultVariantName();
        base["event"] = "Computer event";
        base["site"] = "Somewhere on Earth";
        base["games per pair"] = 2;
        base["swap pair sides"] = true;
        base["shuffle"] = "none";
        base["swiss rounds"] = 6;
        base["knockout tiebreak games"] = 10;
        base["seeding mode"] = 0;
        base["seeding 1st round"] = true;
        base["concurrency"] = detectConcurrency();
        base["concurrencyThreads"] = false;
        base["resumable"] = true;
        base["ponder"] = false;
        tour["base"] = base;

        Json::Value tc;
        tc["mode"] = "standard";
        tc["time"] = 10.0;
        tc["increment"] = 0.1;
        tc["moves"] = 0;
        tc["margin"] = 0.8;
        tour["time control"] = tc;

        Json::Value adj;
        adj["mode"] = true;
        adj["draw if game length over"] = 500;
        adj["tablebase"] = true;
        adj["tablebase max pieces"] = 7;
        tour["game adjudication"] = adj;

        /// Threads and hash are the two settings people most often forget, and an
        /// engine left on its own defaults makes a tournament meaningless. Set them
        /// explicitly so a bare command line still produces comparable games.
        Json::Value oo, ooBase;
        ooBase["mode"] = true;
        ooBase["threads"] = kDefaultThreads;
        ooBase["memory"] = kDefaultHashMB;
        oo["base"] = ooBase;
        oo["options"] = Json::Value(Json::arrayValue);
        tour["override options"] = oo;

        Json::Value openings, openBase;
        openBase["select type"] = "allnew";
        /// Both games of a couple share one opening, colours swapped - what cutechess calls
        openBase["pair select type"] = "one2games";
        openBase["seed"] = -1;
        openings["base"] = openBase;
        openings["books"] = Json::Value(Json::arrayValue);
        tour["openings"] = openings;

        /// The remaining sections are present, with their defaults, so that every
        /// setting has a `-set` path and a mistyped one can be told from a real
        /// one. An empty path is still an empty path; what matters is that the key
        /// exists to be set.
        Json::Value logs;
        Json::Value pgn;
        pgn["mode"] = true;
        pgn["path"] = "games.pgn";
        pgn["one file"] = true;
        pgn["game title surfix"] = false;
        pgn["rich info"] = true;
        logs["pgn"] = pgn;

        Json::Value engineLog;
        /// Off by default: engine logs record every protocol line from both sides
        /// and reach hundreds of KB for a single fast game, so a long tournament
        /// silently fills a disk. Turn them on when debugging one engine.
        engineLog["mode"] = false;
        engineLog["path"] = "logengine.txt";
        engineLog["one file"] = false;
        engineLog["game title surfix"] = true;
        engineLog["separate by sides"] = false;
        engineLog["show time"] = true;
        logs["engine"] = engineLog;

        Json::Value resultLog;
        resultLog["mode"] = true;
        resultLog["path"] = "logresult.txt";
        logs["result"] = resultLog;

        tour["logs"] = logs;

        Json::Value endgames;
        endgames["syzygypath"] = "";
        tour["endgames"] = endgames;

        Json::Value engineConfig;
        engineConfig["path"] = "";
        engineConfig["update"] = false;
        tour["engine configurations"] = engineConfig;

        tour["players"] = Json::Value(Json::arrayValue);

        return tour;
    }

    // ------------------------------------------------------------ time control

    static bool parseClockSeconds(const std::string& text, double& seconds)
    {
        /// "2:10:30" or "10:30" or "90"
        if (text.find(':') == std::string::npos) {
            try {
                std::size_t used = 0;
                seconds = std::stod(text, &used);
                return used == text.size();
            } catch (const std::exception&) {
                return false;
            }
        }

        double total = 0;
        std::string part;
        std::istringstream is(text);
        int fields = 0;
        while (std::getline(is, part, ':')) {
            try {
                std::size_t used = 0;
                const double v = std::stod(part, &used);
                if (used != part.size()) return false;
                total = total * 60.0 + v;
                fields++;
            } catch (const std::exception&) {
                return false;
            }
        }
        if (fields < 2 || fields > 3) return false;
        seconds = total;
        return true;
    }

    bool parseTimeControl(const std::string& tc, Json::Value& out, const std::string& context, CliDiag& diag)
    {
        std::string text = tc;
        std::transform(text.begin(), text.end(), text.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (text == "inf" || text == "infinite") {
            out["mode"] = "infinite";
            out["time"] = 0.0;
            out["increment"] = 0.0;
            out["moves"] = 0;
            return true;
        }

        int moves = 0;
        std::string rest = text;

        const auto slash = rest.find('/');
        if (slash != std::string::npos) {
            try {
                std::size_t used = 0;
                moves = std::stoi(rest.substr(0, slash), &used);
                if (used != slash) throw std::invalid_argument("moves");
            } catch (const std::exception&) {
                diag.error(context + ": '" + tc + "' - the part before '/' should be a move count");
                return false;
            }
            rest = rest.substr(slash + 1);
        }

        double increment = 0;
        const auto plus = rest.find('+');
        if (plus != std::string::npos) {
            const std::string incText = rest.substr(plus + 1);
            try {
                std::size_t used = 0;
                increment = std::stod(incText, &used);
                if (used != incText.size()) throw std::invalid_argument("inc");
            } catch (const std::exception&) {
                diag.error(context + ": '" + tc + "' - the part after '+' should be an increment in seconds");
                return false;
            }
            rest = rest.substr(0, plus);
        }

        double seconds = 0;
        if (!parseClockSeconds(rest, seconds)) {
            diag.error(context + ": '" + tc
                       + "' is not a time control. Expected forms like "
                         "40/60+0.6, 10+0.1, 60, 2:10:30 or inf");
            return false;
        }

        out["mode"] = "standard";
        out["time"] = seconds;
        out["increment"] = increment;
        out["moves"] = moves;
        if (!out.isMember("margin")) {
            out["margin"] = 0.8;
        }
        return true;
    }

    std::string timeControlToString(const Json::Value& tc)
    {
        const std::string mode = tc.get("mode", "standard").asString();
        if (mode == "infinite") {
            return "inf";
        }
        if (mode == "movetime") {
            std::ostringstream os;
            os << tc.get("time", 0).asDouble();
            return os.str();
        }

        std::ostringstream os;
        const int moves = tc.get("moves", 0).asInt();
        if (moves > 0) {
            os << moves << "/";
        }
        os << tc.get("time", 0).asDouble();
        const double inc = tc.get("increment", 0).asDouble();
        if (inc > 0) {
            os << "+" << inc;
        }
        return os.str();
    }

    // ------------------------------------------------------------------- apply

    static void ensureObject(Json::Value& parent, const char* key)
    {
        if (!parent.isMember(key) || !parent[key].isObject()) {
            parent[key] = Json::Value(Json::objectValue);
        }
    }


    void writeTimeControls(const Json::Value& timers, const std::map<std::string, int>& playerTimer,
                           Json::Value& tour)
    {
        if (timers.empty()) {
            return;
        }

        /// One clock is just the tournament clock.
        if (timers.size() == 1) {
            Json::Value tc = timers[0];
            tc.removeMember("id");
            tour["time control"] = tc;
            return;
        }

        /// Several clocks are "multi time controls", which the core reads as
        ///     "time control":       <the first one>
        ///     "multi time controls": { "multimode": "multi",
        ///                              "time controls": [ ... ] }
        ///     "playerTimerId":      { name: index }
        /// with a ZERO-BASED index into that array (TimeControllerRecord::load and
        /// GameMng::createMatch). Writing the array into "time control" instead
        /// makes the loader throw, because it calls isMember() on a value that is
        /// not an object.
        Json::Value list(Json::arrayValue);
        for (const auto& t : timers) {
            Json::Value tc = t;
            tc.removeMember("id");
            list.append(tc);
        }

        Json::Value first = list[0];
        tour["time control"] = first;

        Json::Value multi;
        multi["multimode"] = "multi";
        multi["time controls"] = list;
        tour["multi time controls"] = multi;

        if (!playerTimer.empty()) {
            Json::Value map(Json::objectValue);
            for (const auto& kv : playerTimer) {
                map[kv.first] = kv.second;
            }
            tour["playerTimerId"] = map;
        }
    }

    bool applyClassB(const std::vector<CliOption>& options, Json::Value& tour, CliDiag& diag)
    {
        const std::size_t errorsBefore = diag.errors().size();

        ensureObject(tour, "base");
        Json::Value& base = tour["base"];

        /// Timers are collected first: -timer defines the clocks that engines
        /// reference by id, so they must exist before anything points at them.
        Json::Value timers(Json::arrayValue);

        for (const auto& opt : options) {
            const auto* spec = findClassBSpec(opt.name);
            if (!spec) {
                continue; /// handled elsewhere; validateClassB already reported unknowns
            }
            const std::string name = spec->name;

            if (name == "tournament") {
                const auto pos = opt.firstPositional();
                if (!pos.empty()) {
                    const int idx = cliEnum(pos, kTourTypeValues, "-tournament", diag);
                    if (idx >= 0) {
                        base["type"] = kTourTypeValues[idx];
                    }
                }
                if (opt.has("rounds")) {
                    base["swiss rounds"] = cliInt(opt, "rounds", 6, diag, 1);
                }
                if (opt.has("tiebreak")) {
                    base["knockout tiebreak games"] = cliInt(opt, "tiebreak", 10, diag, 0);
                }
                if (opt.has("games")) {
                    base["games per pair"] = cliInt(opt, "games", 2, diag, 1);
                }
                if (opt.has("swap")) {
                    base["swap pair sides"] = cliBool(opt, "swap", true, diag);
                }

            } else if (name == "gauntlet") {
                const auto players = cliList(opt.get("players", opt.firstPositional()));
                if (players.empty()) {
                    diag.error("-gauntlet: needs players=NAME[,NAME...]");
                } else {
                    Json::Value array(Json::arrayValue);
                    for (const auto& p : players) {
                        array.append(p);
                    }
                    tour["gauntlet players"] = array;
                    /// Naming gauntlet players and then playing a round-robin is
                    /// almost certainly not what was meant.
                    base["type"] = "gauntlet";
                }

            } else if (name == "bye") {
                const auto player = opt.get("player", opt.firstPositional());
                if (player.empty()) {
                    diag.error("-bye: needs player=NAME");
                } else {
                    ensureObject(tour, "bye players");
                    tour["bye players"][player] = cliInt(opt, "count", 1, diag, 0);
                }

            } else if (name == "lockside") {
                const auto player = opt.get("player");
                const auto side = opt.get("side");
                if (player.empty() || side.empty()) {
                    diag.error("-lockside: needs player=NAME and side=white|black");
                } else {
                    const int idx = cliEnum(side, kSideValues, "-lockside side", diag);
                    if (idx == 2) {
                        diag.error("-lockside side=any: a locked side must be white or black");
                    } else if (idx >= 0) {
                        ensureObject(tour, "locked side players");
                        Json::Value& node = tour["locked side players"];
                        node["mode"] = true;
                        if (!node.isMember("players") || !node["players"].isArray()) {
                            node["players"] = Json::Value(Json::arrayValue);
                        }
                        Json::Value entry;
                        entry["name"] = player;
                        entry["side"] = kSideValues[idx];
                        node["players"].append(entry);
                    }
                }

            } else if (name == "inclusive") {
                const auto players = cliList(opt.get("players", opt.firstPositional()));
                ensureObject(tour, "inclusive players");
                Json::Value& node = tour["inclusive players"];
                node["mode"] = cliBool(opt, "mode", true, diag);
                if (!players.empty()) {
                    Json::Value array(Json::arrayValue);
                    for (const auto& p : players) {
                        array.append(p);
                    }
                    node["players"] = array;
                }
                if (opt.has("side")) {
                    const int idx = cliEnum(opt.get("side"), kSideValues, "-inclusive side", diag);
                    if (idx >= 0) {
                        /// The core stores "none" for "either side"; the CLI calls
                        /// that "any", which reads better next to white/black.
                        node["side"] = (idx == 2) ? "none" : kSideValues[idx];
                    }
                }
                if (players.empty() && !node.isMember("players")) {
                    diag.error("-inclusive: needs players=NAME[,NAME...]");
                }

            } else if (name == "seeding") {
                std::string mode = opt.get("mode", opt.firstPositional());
                if (mode.empty()) {
                    mode = "none";
                }
                const int idx = cliEnum(mode, kSeedingValues, "-seeding", diag);
                if (idx >= 0) {
                    base["seeding mode"] = idx; /// stored as an enum index
                }
                if (opt.has("first-round-only")) {
                    base["seeding 1st round"] = cliBool(opt, "first-round-only", true, diag);
                }

            } else if (name == "shuffle") {
                const auto pos = opt.firstPositional();
                const int idx = cliEnum(pos.empty() ? "players" : pos, kShuffleValues, "-shuffle", diag);
                if (idx >= 0) {
                    base["shuffle"] = kShuffleValues[idx];
                }

            } else if (name == "timer") {
                if (!opt.has("tc")) {
                    diag.error("-timer: needs tc=TIMECONTROL");
                } else {
                    Json::Value tc;
                    if (opt.has("margin")) {
                        tc["margin"] = cliDouble(opt, "margin", 0.8, diag);
                    }
                    if (parseTimeControl(opt.get("tc"), tc, "-timer tc", diag)) {
                        tc["id"] = cliInt(opt, "id", static_cast<int>(timers.size()) + 1, diag, 0);
                        timers.append(tc);
                    }
                }

            } else if (name == "crosstable") {
                const int idx = cliEnum(opt.firstPositional(), kCrosstableValues, "-crosstable", diag);
                if (idx >= 0) {
                    base["crosstableScore"] = idx;
                }

            } else if (name == "resume") {
                /// "-resume no" answers the question about a saved tournament
                /// (ConsoleRunner turns it into the "no" reply): start this one
                /// afresh. base.resumable stays as it is, so the PGN journal of
                /// the new run keeps working.
                const int idx = cliEnum(opt.firstPositional(), kResumeValues, "-resume", diag);
                if (idx >= 0) {
                    base["resumable"] = true;
                }

            } else if (name == "concurrency") {
                if (opt.has("threads")) {
                    base["concurrency"] = cliInt(opt, "threads", detectConcurrency(), diag, 1);
                    base["concurrencyThreads"] = true;
                }
                const auto pos = opt.firstPositional();
                if (!pos.empty()) {
                    try {
                        std::size_t used = 0;
                        const int n = std::stoi(pos, &used);
                        if (used != pos.size() || n < 1) throw std::invalid_argument("n");
                        base["concurrency"] = n;
                        base["concurrencyThreads"] = false;
                    } catch (const std::exception&) {
                        diag.error("-concurrency " + pos + ": expected a positive whole number");
                    }
                }

            } else if (name == "book") {
                const auto file = opt.get("file", opt.firstPositional());
                if (file.empty()) {
                    diag.error("-book: needs file=PATH");
                } else {
                    std::string type = opt.get("type", "auto");
                    if (type == "auto") {
                        type = detectBookType(file);
                    } else {
                        const int idx = cliEnum(type, kBookTypeValues, "-book type", diag);
                        type = (idx >= 0) ? kBookTypeValues[idx] : detectBookType(file);
                    }

                    Json::Value book;
                    book["path"] = file;
                    book["type"] = type;
                    book["mode"] = cliBool(opt, "mode", true, diag);
                    if (type == "polyglot" || opt.has("maxply") || opt.has("top100")) {
                        book["maxply"] = cliInt(opt, "maxply", kDefaultBookMaxPly, diag, 0);
                        book["top100"] = cliInt(opt, "top100", kDefaultBookTop100, diag, 0, 100);
                    }

                    ensureObject(tour, "openings");
                    if (!tour["openings"].isMember("books") || !tour["openings"]["books"].isArray()) {
                        tour["openings"]["books"] = Json::Value(Json::arrayValue);
                    }
                    tour["openings"]["books"].append(book);
                }

            } else if (name == "adjudicate") {
                ensureObject(tour, "game adjudication");
                Json::Value& adj = tour["game adjudication"];
                const auto pos = opt.firstPositional();
                if (!pos.empty()) {
                    const int idx = cliEnum(pos, kOnOffValues, "-adjudicate", diag);
                    if (idx >= 0) {
                        adj["mode"] = (idx == 0);
                    }
                } else if (!opt.params.empty()) {
                    adj["mode"] = true; /// giving it settings means wanting it on
                }
                if (opt.has("maxmoves")) {
                    /// full moves in, plies out -- see cliclassa.cpp
                    adj["draw if game length over"] = cliInt(opt, "maxmoves", 500, diag, 0) * 2;
                }
                if (opt.has("tablebase")) {
                    adj["tablebase"] = cliBool(opt, "tablebase", true, diag);
                }
                if (opt.has("tbpieces")) {
                    adj["tablebase max pieces"] = cliInt(opt, "tbpieces", 7, diag, 3, 7);
                }

            } else if (name == "elo-offset") {
                const auto player = opt.get("player");
                if (player.empty()) {
                    diag.error("-elo-offset: needs player=NAME");
                } else {
                    base["eloOffsetName"] = player;
                    base["eloOffset"] = cliInt(opt, "value", 0, diag);
                }

            } else if (name == "variant") {
                const int idx = cliEnum(opt.firstPositional(), kVariantValues, "-variant", diag);
                if (idx >= 0) {
                    base["variant"] = kVariantValues[idx];
                }

            } else if (name == "event") {
                if (!opt.firstPositional().empty()) base["event"] = opt.firstPositional();

            } else if (name == "site") {
                if (!opt.firstPositional().empty()) base["site"] = opt.firstPositional();
            }
        }

        if (!timers.empty()) {
            writeTimeControls(timers, { }, tour);
        }

        return diag.errors().size() == errorsBefore;
    }


    // --------------------------------------------------------------------- -set

    namespace {

        /// json key -> the `-set` spelling of it, and back.
        std::string keyToPath(const std::string& key)
        {
            std::string out = key;
            std::replace(out.begin(), out.end(), ' ', '-');
            return out;
        }

        void collectPaths(const Json::Value& node, const std::string& prefix, std::vector<std::string>& out)
        {
            if (node.isObject()) {
                for (auto it = node.begin(); it != node.end(); ++it) {
                    const std::string key = keyToPath(it.key().asString());
                    if (key == "guide") {
                        continue; /// documentation, not a setting
                    }
                    const std::string path = prefix.empty() ? key : prefix + "." + key;
                    if (it->isObject() || it->isArray()) {
                        collectPaths(*it, path, out);
                    } else {
                        out.push_back(path);
                    }
                }
            } else if (node.isArray()) {
                for (Json::ArrayIndex i = 0; i < node.size(); ++i) {
                    const std::string path = prefix + "[" + std::to_string(i) + "]";
                    if (node[i].isObject() || node[i].isArray()) {
                        collectPaths(node[i], path, out);
                    } else {
                        out.push_back(path);
                    }
                }
            }
        }

        /// One step of a path: a key, optionally followed by an array subscript.
        struct PathStep
        {
            std::string key;
            bool indexed = false;
            bool append = false;
            int index = 0;
        };

        bool splitPath(const std::string& path, std::vector<PathStep>& steps, std::string& error)
        {
            std::string cur;
            auto flush = [&](void) -> bool {
                if (cur.empty()) {
                    return true;
                }
                PathStep step;
                const auto br = cur.find('[');
                if (br == std::string::npos) {
                    step.key = cur;
                } else {
                    if (cur.back() != ']') {
                        error = "malformed array subscript in '" + cur + "'";
                        return false;
                    }
                    step.key = cur.substr(0, br);
                    const std::string idx = cur.substr(br + 1, cur.size() - br - 2);
                    step.indexed = true;
                    if (idx == "+") {
                        step.append = true;
                    } else {
                        try {
                            step.index = std::stoi(idx);
                        } catch (const std::exception&) {
                            error = "'" + idx + "' is not an array index";
                            return false;
                        }
                        if (step.index < 0) {
                            error = "array index cannot be negative";
                            return false;
                        }
                    }
                }
                /// hyphens in a path are spaces in the json key
                std::replace(step.key.begin(), step.key.end(), '-', ' ');
                steps.push_back(step);
                cur.clear();
                return true;
            };

            for (const char c : path) {
                if (c == '.') {
                    if (!flush()) return false;
                } else {
                    cur += c;
                }
            }
            if (!flush()) return false;

            if (steps.empty()) {
                error = "empty path";
                return false;
            }
            return true;
        }

        /// Coerce `text` to the type the existing value already has, so `-set` does
        /// not silently turn a number into a string and break the loader.
        bool coerce(const std::string& text, const Json::Value& existing, Json::Value& out,
                    std::string& error)
        {
            const auto asBool = [&](bool& b) {
                std::string v = text;
                std::transform(v.begin(), v.end(), v.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (v == "true" || v == "on" || v == "yes" || v == "1") {
                    b = true;
                    return true;
                }
                if (v == "false" || v == "off" || v == "no" || v == "0") {
                    b = false;
                    return true;
                }
                return false;
            };

            if (existing.isBool()) {
                bool b = false;
                if (!asBool(b)) {
                    error = "expected a yes/no value";
                    return false;
                }
                out = b;
                return true;
            }
            if (existing.isIntegral()) {
                try {
                    std::size_t used = 0;
                    const int v = std::stoi(text, &used);
                    if (used != text.size()) throw std::invalid_argument("n");
                    out = v;
                    return true;
                } catch (const std::exception&) {
                    /// A number is a number: the default time control happens to be
                    /// a whole 60, and "-set time-control.time=0.2" is accepted.
                    try {
                        std::size_t used = 0;
                        const double v = std::stod(text, &used);
                        if (used != text.size()) throw std::invalid_argument("n");
                        out = v;
                        return true;
                    } catch (const std::exception&) {
                        error = "expected a number";
                        return false;
                    }
                }
            }
            if (existing.isDouble()) {
                try {
                    std::size_t used = 0;
                    const double v = std::stod(text, &used);
                    if (used != text.size()) throw std::invalid_argument("n");
                    out = v;
                    return true;
                } catch (const std::exception&) {
                    error = "expected a number";
                    return false;
                }
            }

            out = text;
            return true;
        }

        /// The node a `-set` path names, or nullptr.
        const Json::Value* findPath(const Json::Value& tour, const std::string& path)
        {
            std::vector<PathStep> steps;
            std::string error;
            if (!splitPath(path, steps, error)) {
                return nullptr;
            }
            const Json::Value* node = &tour;
            for (const auto& step : steps) {
                if (!node->isObject() || !node->isMember(step.key)) {
                    return nullptr;
                }
                node = &(*node)[step.key];
                if (step.indexed) {
                    if (!node->isArray() || step.append
                        || static_cast<Json::ArrayIndex>(step.index) >= node->size()) {
                        return nullptr;
                    }
                    node = &(*node)[static_cast<Json::ArrayIndex>(step.index)];
                }
            }
            return node;
        }

        /// A scalar as `-set` reads it back.
        std::string scalarText(const Json::Value& v)
        {
            if (v.isBool()) {
                return v.asBool() ? "true" : "false";
            }
            if (v.isIntegral()) {
                return v.asString();
            }
            if (v.isDouble()) {
                std::ostringstream os;
                os.precision(15);
                os << v.asDouble();
                return os.str();
            }
            return v.asString();
        }

    } // namespace

    std::vector<std::string> tourJsonPaths(const Json::Value& tour)
    {
        std::vector<std::string> out;
        collectPaths(tour, "", out);
        std::sort(out.begin(), out.end());
        return out;
    }

    bool applySet(const std::vector<CliOption>& options, Json::Value& tour, CliDiag& diag)
    {
        const std::size_t errorsBefore = diag.errors().size();

        for (const auto& opt : options) {
            if (opt.name != "set") {
                continue;
            }

            /// `-set --list` prints the path space and is handled by the caller;
            /// here it simply has no parameters to apply.
            if (opt.params.empty()) {
                if (opt.firstPositional() != "--list" && opt.firstPositional() != "list") {
                    diag.error("-set needs path=value, for example -set base.games-per-pair=4");
                }
                continue;
            }

            for (const auto& kv : opt.params) {
                std::vector<PathStep> steps;
                std::string error;
                if (!splitPath(kv.first, steps, error)) {
                    diag.error("-set " + kv.first + ": " + error);
                    continue;
                }

                /// Walk to the parent of the leaf, creating array elements for [+]
                /// but never inventing object keys - an unknown key is a typo.
                Json::Value* node = &tour;
                bool ok = true;
                for (std::size_t i = 0; i + 1 < steps.size(); ++i) {
                    const PathStep& step = steps[i];
                    if (!node->isObject() || !node->isMember(step.key)) {
                        diag.error("-set " + kv.first + ": no such section '" + keyToPath(step.key) + "'");
                        ok = false;
                        break;
                    }
                    node = &(*node)[step.key];

                    if (step.indexed) {
                        if (!node->isArray()) {
                            diag.error("-set " + kv.first + ": '" + keyToPath(step.key) + "' is not a list");
                            ok = false;
                            break;
                        }
                        if (step.append) {
                            node->append(Json::Value(Json::objectValue));
                            node = &(*node)[node->size() - 1];
                        } else {
                            if (static_cast<Json::ArrayIndex>(step.index) >= node->size()) {
                                diag.error("-set " + kv.first + ": index " + std::to_string(step.index)
                                           + " is past the end of '" + keyToPath(step.key) + "' (size "
                                           + std::to_string(node->size()) + ")");
                                ok = false;
                                break;
                            }
                            node = &(*node)[static_cast<Json::ArrayIndex>(step.index)];
                        }
                    }
                }
                if (!ok) {
                    continue;
                }

                const PathStep& leaf = steps.back();
                if (!node->isObject()) {
                    diag.error("-set " + kv.first + ": the path does not lead to a settable value");
                    continue;
                }

                /// An unknown leaf is a typo, except inside an element just created
                /// with [+], which is by definition empty.
                const bool inFreshElement = steps.size() > 1 && steps[steps.size() - 2].append;
                if (!node->isMember(leaf.key) && !inFreshElement) {
                    std::string message = "-set: unknown setting '" + kv.first + "'";
                    const auto hint = cliSuggest(kv.first, tourJsonPaths(tour));
                    if (!hint.empty()) {
                        message += ". Did you mean '" + hint + "'?";
                    }
                    message += " (use -set --list to see them all)";
                    diag.error(message);
                    continue;
                }

                Json::Value value;
                std::string coerceError;
                const Json::Value existing = node->isMember(leaf.key) ? (*node)[leaf.key] : Json::Value();
                if (!coerce(kv.second, existing, value, coerceError)) {
                    diag.error("-set " + kv.first + "=" + kv.second + ": " + coerceError);
                    continue;
                }
                (*node)[leaf.key] = value;
            }
        }

        return diag.errors().size() == errorsBefore;
    }

    // -------------------------------------------------------------- convert back


    static void pushOpt(std::vector<std::string>& out, const std::string& flag)
    {
        out.push_back("-" + flag);
    }

    std::vector<std::string> tourJsonToCli(const Json::Value& tour)
    {
        std::vector<std::string> out;
        const Json::Value def = defaultTourJson();
        const Json::Value& base = tour["base"];
        const Json::Value& defBase = def["base"];

        const auto differs = [&](const char* key) { return base.isMember(key) && base[key] != defBase[key]; };

        /// -tournament, with its sub-options folded in when they differ
        {
            const std::string type = base.get("type", kDefaultTourType).asString();
            std::string token;
            if (type != kDefaultTourType) {
                pushOpt(out, "tournament");
                out.push_back(type);
                token = "tournament";
            }
            if (differs("swiss rounds") || differs("games per pair") || differs("swap pair sides")
                || differs("knockout tiebreak games")) {
                if (token.empty()) {
                    pushOpt(out, "tournament");
                    out.push_back(type);
                }
                if (type == "swiss" && differs("swiss rounds")) {
                    out.push_back("rounds=" + std::to_string(base["swiss rounds"].asInt()));
                }
                if (differs("games per pair")) {
                    out.push_back("games=" + std::to_string(base["games per pair"].asInt()));
                }
                if (differs("knockout tiebreak games")) {
                    out.push_back("tiebreak=" + std::to_string(base["knockout tiebreak games"].asInt()));
                }
                if (differs("swap pair sides")) {
                    out.push_back(std::string("swap=")
                                  + (base["swap pair sides"].asBool() ? "true" : "false"));
                }
            }
        }

        if (tour.isMember("gauntlet players") && tour["gauntlet players"].isArray()
            && !tour["gauntlet players"].empty()) {
            std::string list;
            for (const auto& p : tour["gauntlet players"]) {
                list += (list.empty() ? "" : ",") + p.asString();
            }
            pushOpt(out, "gauntlet");
            out.push_back("players=" + list);
        }

        if (tour.isMember("bye players") && tour["bye players"].isObject()) {
            for (auto it = tour["bye players"].begin(); it != tour["bye players"].end(); ++it) {
                pushOpt(out, "bye");
                out.push_back("player=" + it.key().asString());
                out.push_back("count=" + std::to_string(it->asInt()));
            }
        }

        if (tour.isMember("locked side players")) {
            const Json::Value& node = tour["locked side players"];
            if (node.get("mode", false).asBool() && node.isMember("players")) {
                for (const auto& e : node["players"]) {
                    pushOpt(out, "lockside");
                    out.push_back("player=" + e.get("name", "").asString());
                    out.push_back("side=" + e.get("side", "white").asString());
                }
            }
        }

        if (tour.isMember("inclusive players")) {
            const Json::Value& node = tour["inclusive players"];
            if (node.get("mode", false).asBool()) {
                std::string list;
                for (const auto& p : node["players"]) {
                    list += (list.empty() ? "" : ",") + p.asString();
                }
                pushOpt(out, "inclusive");
                out.push_back("players=" + list);
                const std::string side = node.get("side", "none").asString();
                if (side != "none") {
                    out.push_back("side=" + side);
                }
            }
        }

        if (differs("seeding mode") || differs("seeding 1st round")) {
            const int idx = base.get("seeding mode", 0).asInt();
            pushOpt(out, "seeding");
            out.push_back(std::string("mode=") + (idx >= 0 && idx <= 2 ? kSeedingValues[idx] : "none"));
            if (differs("seeding 1st round")) {
                out.push_back(std::string("first-round-only=")
                              + (base["seeding 1st round"].asBool() ? "true" : "false"));
            }
        }

        if (differs("shuffle")) {
            pushOpt(out, "shuffle");
            out.push_back(base["shuffle"].asString());
        }

        if (differs("crosstableScore")) {
            const int idx = base["crosstableScore"].asInt();
            pushOpt(out, "crosstable");
            out.push_back(idx >= 0 && idx <= 3 ? kCrosstableValues[idx] : "point");
        }

        /// resumable = false is written as "-set base.resumable=false" by the
        /// generic -set list at the end; "-resume no" means something else (see
        /// the "resume" option above).

        if (differs("concurrency") || differs("concurrencyThreads")) {
            pushOpt(out, "concurrency");
            if (base.get("concurrencyThreads", false).asBool()) {
                out.push_back("threads=" + std::to_string(base.get("concurrency", 1).asInt()));
            } else {
                out.push_back(std::to_string(base.get("concurrency", 1).asInt()));
            }
        }

        if (tour.isMember("openings") && tour["openings"].isMember("books")) {
            for (const auto& b : tour["openings"]["books"]) {
                if (!b.get("mode", false).asBool() || b.get("path", "").asString().empty()) {
                    continue;
                }
                pushOpt(out, "book");
                out.push_back("file=" + b["path"].asString());
                const std::string type = b.get("type", "").asString();
                if (!type.empty() && type != detectBookType(b["path"].asString())) {
                    out.push_back("type=" + type);
                }
                /// A book's depth and randomness were dropped, so the printed
                /// command played a different opening set.
                if (b.isMember("maxply") && (type != "polyglot" || b["maxply"].asInt() != kDefaultBookMaxPly)) {
                    out.push_back("maxply=" + std::to_string(b["maxply"].asInt()));
                }
                if (b.isMember("top100") && (type != "polyglot" || b["top100"].asInt() != kDefaultBookTop100)) {
                    out.push_back("top100=" + std::to_string(b["top100"].asInt()));
                }
            }
        }

        if (tour.isMember("game adjudication")) {
            const Json::Value& adj = tour["game adjudication"];
            const Json::Value& defAdj = def["game adjudication"];
            const bool on = adj.get("mode", true).asBool();
            std::vector<std::string> sub;
            if (adj.isMember("draw if game length over")
                && adj["draw if game length over"] != defAdj["draw if game length over"]) {
                /// plies in the json, full moves on the command line
                sub.push_back("maxmoves=" + std::to_string(adj["draw if game length over"].asInt() / 2));
            }
            if (adj.isMember("tablebase") && adj["tablebase"] != defAdj["tablebase"]) {
                sub.push_back(std::string("tablebase=") + (adj["tablebase"].asBool() ? "true" : "false"));
            }
            if (adj.isMember("tablebase max pieces")
                && adj["tablebase max pieces"] != defAdj["tablebase max pieces"]) {
                sub.push_back("tbpieces=" + std::to_string(adj["tablebase max pieces"].asInt()));
            }
            if (!on || !sub.empty()) {
                pushOpt(out, "adjudicate");
                if (!on) {
                    out.push_back("off");
                }
                for (const auto& s : sub) {
                    out.push_back(s);
                }
            }
        }

        if (base.isMember("eloOffsetName") && !base["eloOffsetName"].asString().empty()) {
            pushOpt(out, "elo-offset");
            out.push_back("player=" + base["eloOffsetName"].asString());
            out.push_back("value=" + std::to_string(base.get("eloOffset", 0).asInt()));
        }

        if (differs("variant")) {
            pushOpt(out, "variant");
            out.push_back(base["variant"].asString());
        }
        if (differs("event")) {
            pushOpt(out, "event");
            out.push_back(base["event"].asString());
        }
        if (differs("site")) {
            pushOpt(out, "site");
            out.push_back(base["site"].asString());
        }

        if (tour.isMember("sprt") && tour["sprt"].get("mode", false).asBool()) {
            const auto& sprt = tour["sprt"];
            pushOpt(out, "sprt");
            for (const char* key : { "elo0", "elo1", "alpha", "beta" }) {
                if (sprt.isMember(key)) {
                    out.push_back(std::string(key) + "=" + scalarText(sprt[key]));
                }
            }
        }

        /// Everything the named options above do not reach -- the time control,
        /// the PGN and log paths, override options, the engine catalogue path.
        /// Resolve what has been emitted so far, and add a -set for each
        /// setting that still differs.
        {
            std::vector<const char*> argv { "banksia" };
            for (const auto& t : out) {
                argv.push_back(t.c_str());
            }
            const auto opts = parseArgv(static_cast<int>(argv.size()), argv.data());
            Json::Value rebuilt = defaultTourJson();
            CliDiag quiet;
            applyClassA(opts, rebuilt, quiet);
            applyClassB(opts, rebuilt, quiet);

            std::vector<std::string> sets;
            for (const auto& path : tourJsonPaths(tour)) {
                /// Books are positional in the json and -book above already names
                /// every enabled one; setting elements by index would clobber them.
                if (path.compare(0, 14, "openings.books") == 0) {
                    continue;
                }
                const auto want = findPath(tour, path);
                const auto have = findPath(rebuilt, path);
                /// Only what -set can write: an existing scalar of the same kind.
                if (!want || !have || want->isObject() || want->isArray() || have->isObject()
                    || have->isArray() || *want == *have) {
                    continue;
                }
                if (have->isNumeric() && want->isNumeric() && have->asDouble() == want->asDouble()) {
                    continue;
                }
                sets.push_back(path + "=" + scalarText(*want));
            }
            if (!sets.empty()) {
                pushOpt(out, "set");
                for (const auto& s : sets) {
                    out.push_back(s);
                }
            }
        }

        return out;
    }

    static std::string shellQuote(const std::string& s)
    {
        const bool needs = s.empty() || s.find_first_of(" \t\"'\\$`*?[]{}()|&;<>#") != std::string::npos;
        if (!needs) {
            return s;
        }
        std::string out = "\"";
        for (const char c : s) {
            if (c == '"' || c == '\\' || c == '$' || c == '`') {
                out += '\\';
            }
            out += c;
        }
        out += '"';
        return out;
    }

    std::string cliQuote(const std::string& s)
    {
        return shellQuote(s);
    }

    std::string tourJsonToCliString(const Json::Value& tour)
    {
        const auto tokens = tourJsonToCli(tour);
        std::string out;
        for (const auto& t : tokens) {
            out += (out.empty() ? "" : " ") + shellQuote(t);
        }
        return out;
    }

    /// validate

    void validateTourJson(const Json::Value& tour, CliDiag& diag)
    {
        if (tour.isMember("sprt") && tour["sprt"].get("mode", false).asBool()) {
            const auto& sprt = tour["sprt"];
            if (sprt.get("elo1", 5.0).asDouble() <= sprt.get("elo0", 0.0).asDouble()) {
                diag.error("-sprt: elo1 must be greater than elo0");
            }
            for (const char* key : { "alpha", "beta" }) {
                const double v = sprt.get(key, 0.05).asDouble();
                if (v <= 0.0 || v >= 1.0) {
                    diag.error(std::string("-sprt: ") + key + " must be between 0 and 1");
                }
            }
            if (tour.isMember("players") && tour["players"].size() > 2) {
                diag.error("-sprt compares exactly two engines; this tournament has "
                           + std::to_string(tour["players"].size())
                           + ". It is a hypothesis test, not a ranking.");
            }
        }

        if (!tour.isMember("base")) {
            diag.error("tournament has no \"base\" section");
            return;
        }
        const Json::Value& base = tour["base"];

        const std::string type = base.get("type", "").asString();
        if (type.empty()) {
            diag.error("no tournament type: pass -tournament roundrobin|knockout|swiss|gauntlet");
        }

        if (type == "gauntlet") {
            const bool named = tour.isMember("gauntlet players") && tour["gauntlet players"].isArray()
                               && !tour["gauntlet players"].empty();
            if (!named) {
                diag.error("-tournament gauntlet needs -gauntlet players=NAME[,NAME...]");
            }
        }

        if (type == "swiss" && base.get("swiss rounds", 0).asInt() < 1) {
            diag.error("-tournament swiss needs rounds=N (at least 1)");
        }

        /// Names referenced by the other options must actually be playing, or the
        /// setting quietly does nothing.
        std::vector<std::string> players;
        if (tour.isMember("players")) {
            for (const auto& p : tour["players"]) {
                players.push_back(p.asString());
            }
        }
        const auto isPlaying = [&players](const std::string& name) {
            return std::find(players.begin(), players.end(), name) != players.end();
        };

        if (!players.empty()) {
            if (tour.isMember("gauntlet players")) {
                for (const auto& g : tour["gauntlet players"]) {
                    if (!isPlaying(g.asString())) {
                        diag.warning("-gauntlet names '" + g.asString() + "', who is not in the player list");
                    }
                }
            }
            if (tour.isMember("locked side players") && tour["locked side players"].isMember("players")) {
                for (const auto& e : tour["locked side players"]["players"]) {
                    const auto n = e.get("name", "").asString();
                    if (!isPlaying(n)) {
                        diag.warning("-lockside names '" + n + "', who is not in the player list");
                    }
                }
            }
            if (tour.isMember("bye players")) {
                for (auto it = tour["bye players"].begin(); it != tour["bye players"].end(); ++it) {
                    if (!isPlaying(it.key().asString())) {
                        diag.warning("-bye names '" + it.key().asString()
                                     + "', who is not in the player list");
                    }
                }
            }
            if (players.size() < 2) {
                diag.error("a tournament needs at least two players");
            }
        }

        if (base.get("concurrency", 1).asInt() < 1) {
            diag.error("concurrency must be at least 1");
        }
    }

} // namespace banksia
