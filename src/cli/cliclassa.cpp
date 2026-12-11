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


#include <map>
#include "cliclassa.h"

#include <algorithm>
#include <cctype>

#include "base/comm.h"
#include "clitour.h"

namespace banksia {

    static const char* const kProtoValues[] = { "uci", "ucci", "wb", "xboard", nullptr };
    static const char* const kFormatValues[] = { "auto", "epd", "pgn", "polyglot", nullptr };
    static const char* const kOrderValues[] = { "random", "sequential", nullptr };
#ifdef _XIANGQI_
    /// 1 and 2 rather than 0 and 1: the JSON key charSet is a zero-based index
    /// into the letter tables, which is an implementation detail, and "set 1"
    /// and "set 2" is how the two are spoken about.
    static const char* const kCharSetValues[] = { "auto", "1", "2", nullptr };
#endif

    static const char* const kRecoverAliases[] = { "r", nullptr };
    static const char* const kPgnoutAliases[] = { "pgn", nullptr };

    static std::vector<CliParamSpec> engineParams()
    {
        return {
            { "cmd", CliValueType::path, nullptr, nullptr, "the engine executable" },
            { "conf", CliValueType::text, nullptr, nullptr, "name of an engine in engines.json instead" },
            { "name", CliValueType::text, nullptr, nullptr,
              "how to refer to it; defaults to the command's file name" },
            { "dir", CliValueType::path, nullptr, nullptr, "working folder" },
            { "args", CliValueType::text, nullptr, nullptr, "command-line arguments, space separated" },
            { "proto", CliValueType::enumeration, kProtoValues, "uci", "engine protocol" },
            { "tc", CliValueType::timecontrol, nullptr, nullptr, "this engine's clock (time odds)" },
            { "st", CliValueType::number, nullptr, nullptr, "seconds per move" },
            { "depth", CliValueType::integer, nullptr, nullptr, "fixed search depth per move" },
            { "nodes", CliValueType::integer, nullptr, nullptr, "fixed node count per move (go nodes N)" },
            { "timemargin", CliValueType::number, nullptr, nullptr, "grace seconds before flagging" },
            { "initstr", CliValueType::text, nullptr, nullptr, "sent verbatim after the handshake" },
            { "elo", CliValueType::integer, nullptr, nullptr, "known rating, for the Elo anchor" },
            { "gpu", CliValueType::boolean, nullptr, "false", "engine needs an accelerator" },
            { "ponder", CliValueType::boolean, nullptr, "false", "allow pondering" },
#ifdef _XIANGQI_
            /// Xiangqi only: the chess family has one letter set and one rank
            /// numbering, so neither parameter would mean anything in the chess
            /// binary and neither is offered there
            { "rankfrom1", CliValueType::boolean, nullptr, "false",
              "engine numbers ranks 1-10 rather than 0-9" },
            { "charset", CliValueType::enumeration, kCharSetValues, "auto",
              "piece letters to write: 1 = n/b (UCCI), 2 = h/e" },
#endif
            { "option.", CliValueType::text, nullptr, nullptr, "set an engine option, e.g. option.Hash=128" },
        };
    }

    const std::vector<CliOptionSpec>& classASpecs()
    {
        static const std::vector<CliOptionSpec> specs = {
            { "engine", nullptr, nullptr, true, false, engineParams(),
              "Define an engine inline - no engines.json needed. Repeat per engine." },
            { /// The same parameters as -engine: -each is those settings applied
              /// to all of them, so validating it against an empty list rejected
              /// the very thing it exists for.
              "each", nullptr, nullptr, false, false, engineParams(),
              "Apply the same -engine settings to every engine." },
            { "games", nullptr, nullptr, false, true, { }, "Games each pairing plays." },
            { "rounds",
              nullptr,
              nullptr,
              false,
              true,
              { },
              "Multiply the games per pairing by this. -games 2 -rounds 100 plays 200." },
            { "repeat", nullptr, nullptr, false, true, { }, "Shorthand for -games 2 with colours swapped." },
            { "noswap", nullptr, nullptr, false, false, { }, "Do not alternate colours within a pairing." },
            { "recover", kRecoverAliases, nullptr, false, false, { }, "Continue an interrupted tournament." },
            { "openings",
              nullptr,
              nullptr,
              true,
              false,
              {
                      { "file", CliValueType::path, nullptr, nullptr, "opening or position file" },
                      { "format", CliValueType::enumeration, kFormatValues, "auto",
                        "detected from the file extension when 'auto'" },
                      { "order", CliValueType::enumeration, kOrderValues, "random",
                        "how positions are picked" },
                      { "plies", CliValueType::integer, nullptr, nullptr, "plies to take from the book" },
                      { "policy", CliValueType::text, nullptr, nullptr,
                        "how openings are shared between games" },
              },
              "Opening book, in the cutechess spelling. Same thing as -book." },
            { "srand", nullptr, nullptr, false, true, { }, "Random seed, so a run can be reproduced." },
            { "maxmoves", nullptr, nullptr, false, true, { }, "Adjudicate a draw after this many moves." },
            { "tb", nullptr, nullptr, false, true, { }, "Syzygy tablebase folder(s) for adjudication." },
            { "tbpieces", nullptr, nullptr, false, true, { }, "Tablebase piece limit." },
            { "resign",
              nullptr,
              nullptr,
              false,
              false,
              {
                      { "movecount", CliValueType::integer, nullptr, nullptr,
                        "consecutive moves below the score before resigning" },
                      { "score", CliValueType::integer, nullptr, nullptr, "centipawns below zero" },
                      { "twosided", CliValueType::boolean, nullptr, "false",
                        "require both engines to agree on the verdict" },
              },
              "Adjudicate a loss when an engine's score stays far enough below zero." },
            { "draw",
              nullptr,
              nullptr,
              false,
              false,
              {
                      { "movenumber", CliValueType::integer, nullptr, nullptr,
                        "do not adjudicate before this move" },
                      { "movecount", CliValueType::integer, nullptr, nullptr,
                        "consecutive moves within the score" },
                      { "score", CliValueType::integer, nullptr, nullptr, "centipawns either side of zero" },
              },
              "Adjudicate a draw when both scores stay near zero." },
            { "pgnout", kPgnoutAliases, nullptr, false, true, { }, "Write games to this PGN file." },
            { "sprt",
              nullptr,
              nullptr,
              false,
              false,
              {
                      { "elo0", CliValueType::number, nullptr, "0", "H0: the change is worth this many Elo" },
                      { "elo1", CliValueType::number, nullptr, "5", "H1: the change is worth this many Elo" },
                      { "alpha", CliValueType::number, nullptr, "0.05", "tolerated false positives" },
                      { "beta", CliValueType::number, nullptr, "0.05", "tolerated false negatives" },
              },
              "Stop as soon as the result is decided, instead of playing a fixed\n"
              "number of games. Two engines only; uses pentanomial (game-pair)\n"
              "statistics, so it needs paired games - -games 2 with colours swapped." },
        };
        return specs;
    }

    const CliOptionSpec* findClassASpec(const std::string& name)
    {
        for (const auto& spec : classASpecs()) {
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

    // -------------------------------------------------------------- tournament

    static void ensureObj(Json::Value& parent, const char* key)
    {
        if (!parent.isMember(key) || !parent[key].isObject()) {
            parent[key] = Json::Value(Json::objectValue);
        }
    }

    bool applyClassA(const std::vector<CliOption>& options, Json::Value& tour, CliDiag& diag)
    {
        const std::size_t errorsBefore = diag.errors().size();

        ensureObj(tour, "base");
        Json::Value& base = tour["base"];

        int games = -1, rounds = -1;

        for (const auto& opt : options) {
            const auto* spec = findClassASpec(opt.name);
            if (!spec) {
                continue;
            }
            const std::string name = spec->name;

            if (name == "games") {
                games = std::atoi(opt.firstPositional().c_str());
                if (games < 1) {
                    diag.error("-games needs a positive number");
                    games = -1;
                }

            } else if (name == "rounds") {
                rounds = std::atoi(opt.firstPositional().c_str());
                if (rounds < 1) {
                    diag.error("-rounds needs a positive number");
                    rounds = -1;
                }

            } else if (name == "repeat") {
                const auto pos = opt.firstPositional();
                const int n = pos.empty() ? 2 : std::atoi(pos.c_str());
                if (n < 1) {
                    diag.error("-repeat needs a positive number");
                } else {
                    games = n;
                    base["swap pair sides"] = true;
                }

            } else if (name == "noswap") {
                base["swap pair sides"] = false;

            } else if (name == "srand") {
                ensureObj(tour, "openings");
                ensureObj(tour["openings"], "base");
                tour["openings"]["base"]["seed"] = std::atoi(opt.firstPositional().c_str());

            } else if (name == "maxmoves") {
                ensureObj(tour, "game adjudication");
                tour["game adjudication"]["mode"] = true;
                tour["game adjudication"]["draw if game length over"]
                        = std::atoi(opt.firstPositional().c_str()) * 2;

            } else if (name == "tb") {
                ensureObj(tour, "endgames");
                tour["endgames"]["syzygypath"] = opt.firstPositional();
                ensureObj(tour, "game adjudication");
                tour["game adjudication"]["mode"] = true;
                tour["game adjudication"]["tablebase"] = true;

            } else if (name == "tbpieces") {
                ensureObj(tour, "game adjudication");
                tour["game adjudication"]["tablebase max pieces"] = std::atoi(opt.firstPositional().c_str());

            } else if (name == "sprt") {
                Json::Value sprt;
                sprt["mode"] = true;
                sprt["elo0"] = cliDouble(opt, "elo0", 0.0, diag);
                sprt["elo1"] = cliDouble(opt, "elo1", 5.0, diag);
                sprt["alpha"] = cliDouble(opt, "alpha", 0.05, diag);
                sprt["beta"] = cliDouble(opt, "beta", 0.05, diag);
                tour["sprt"] = sprt;

                /// An SPRT needs paired games: both engines must play both sides of
                /// the same opening, or the pentanomial model has nothing to cancel.
                if (base.get("games per pair", 2).asInt() % 2 != 0) {
                    diag.warning("-sprt works on game pairs; set an even -games so both "
                                 "engines play each opening from both sides");
                }
                base["swap pair sides"] = true;

                /// Pentanomial statistics only mean anything when both games of a
                /// couple share an opening; otherwise the opening's own bias stays
                /// in the variance and the pairing cancels nothing. Sharing is the
                /// "pair select type"; "select type" only says how openings are
                /// drawn from the books, and has no value meaning "pair them".
                ensureObj(tour, "openings");
                ensureObj(tour["openings"], "base");
                tour["openings"]["base"]["pair select type"] = "one2games";

            } else if (name == "pgnout") {
                ensureObj(tour, "logs");
                ensureObj(tour["logs"], "pgn");
                tour["logs"]["pgn"]["mode"] = true;
                tour["logs"]["pgn"]["path"] = opt.firstPositional();
                tour["logs"]["pgn"]["one file"] = true;

            } else if (name == "openings") {
                const auto file = opt.get("file", opt.firstPositional());
                if (file.empty()) {
                    diag.error("-openings needs file=PATH");
                } else {
                    std::string format = opt.get("format", "auto");
                    if (format == "auto") {
                        format = detectBookType(file);
                    }
                    Json::Value book;
                    book["path"] = file;
                    book["type"] = format;
                    book["mode"] = true;
                    if (opt.has("plies")) {
                        book["maxply"] = cliInt(opt, "plies", kDefaultBookMaxPly, diag, 0);
                    }
                    ensureObj(tour, "openings");
                    if (!tour["openings"].isMember("books") || !tour["openings"]["books"].isArray()) {
                        tour["openings"]["books"] = Json::Value(Json::arrayValue);
                    }
                    tour["openings"]["books"].append(book);
                    if (opt.get("order", "random") == "sequential") {
                        ensureObj(tour["openings"], "base");
                        tour["openings"]["base"]["select type"] = "allnewsequence";
                    }
                }

            } else if (name == "resign") {
                ensureObj(tour, "game adjudication");
                Json::Value& adj = tour["game adjudication"];
                adj["mode"] = true;
                adj["score resign mode"] = true;
                if (opt.has("score")) {
                    /// cutechess: "score centipawns BELOW zero", given positive.
                    /// The core stores the threshold as the negative score itself.
                    const int s = cliInt(opt, "score", 0, diag);
                    adj["score resign score"] = s > 0 ? -s : s;
                }
                if (opt.has("movecount")) {
                    /// movecount is in moves; the core counts plies.
                    adj["score resign ply range"] = cliInt(opt, "movecount", 1, diag, 1) * 2;
                }
                adj["score resign one side"] = !cliBool(opt, "twosided", false, diag);

            } else if (name == "draw") {
                ensureObj(tour, "game adjudication");
                Json::Value& adj = tour["game adjudication"];
                adj["mode"] = true;
                adj["score draw mode"] = true;
                if (opt.has("score")) {
                    adj["score draw score range"] = cliInt(opt, "score", 0, diag, 0);
                }
                if (opt.has("movecount")) {
                    adj["score draw ply range"] = cliInt(opt, "movecount", 1, diag, 1) * 2;
                }
                if (opt.has("movenumber")) {
                    adj["score draw from ply"] = cliInt(opt, "movenumber", 0, diag, 0) * 2;
                }
            }
        }

        /// -games and -rounds combine the way cutechess users expect: -rounds
        /// multiplies the number of games each pairing plays.
        if (games > 0 || rounds > 0) {
            const int g = games > 0 ? games : base.get("games per pair", 2).asInt();
            const int r = rounds > 0 ? rounds : 1;
            base["games per pair"] = g * r;
        }

        return diag.errors().size() == errorsBefore;
    }

    // ------------------------------------------------------------------ engines

    namespace {

        std::string baseNameOf(const std::string& path)
        {
            auto pos = path.find_last_of("/\\");
            std::string name = pos == std::string::npos ? path : path.substr(pos + 1);
            /// Drop a trailing .exe so Windows and Unix produce the same name.
            if (name.size() > 4) {
                std::string tail = name.substr(name.size() - 4);
                std::transform(tail.begin(), tail.end(), tail.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (tail == ".exe") {
                    name = name.substr(0, name.size() - 4);
                }
            }
            return name;
        }

        std::vector<std::string> splitArgs(const std::string& text)
        {
            std::vector<std::string> out;
            std::string cur;
            bool quoted = false;
            for (const char c : text) {
                if (c == '"') {
                    quoted = !quoted;
                } else if (c == ' ' && !quoted) {
                    if (!cur.empty()) {
                        out.push_back(cur);
                        cur.clear();
                    }
                } else {
                    cur += c;
                }
            }
            if (!cur.empty()) {
                out.push_back(cur);
            }
            return out;
        }

        /// Merge `-each` defaults under an engine's own parameters.
        std::map<std::string, std::string> merged(const std::map<std::string, std::string>& each,
                                                  const std::map<std::string, std::string>& own)
        {
            std::map<std::string, std::string> out = each;
            for (const auto& kv : own) {
                out[kv.first] = kv.second;
            }
            return out;
        }

    } // namespace

    std::vector<Config> buildInlineEngines(const std::vector<CliOption>& options, CliDiag& diag)
    {
        std::map<std::string, std::string> each;
        for (const auto& opt : options) {
            if (opt.name == "each") {
                for (const auto& kv : opt.params) {
                    each[kv.first] = kv.second;
                }
            }
        }

        std::vector<Config> engines;
        int index = 0;

        for (const auto& opt : options) {
            if (opt.name != "engine") {
                continue;
            }
            index++;
            const auto params = merged(each, opt.params);

            const auto find = [&params](const std::string& key) -> std::string {
                const auto it = params.find(key);
                return it == params.end() ? std::string() : it->second;
            };

            Config config;
            config.empty = false;

            const std::string conf = find("conf");
            const std::string cmd = find("cmd");

            if (!conf.empty()) {
                /// Named engine from engines.json; the loader resolves it later.
                config.name = conf;
                engines.push_back(config);
                continue;
            }

            if (cmd.empty()) {
                diag.error("-engine #" + std::to_string(index)
                           + ": needs cmd=PATH (or conf=NAME to use one from engines.json)");
                continue;
            }

            config.command = cmd;
            config.name = find("name");
            if (config.name.empty()) {
                /// Named after the executable, so it can be referred to at all. The
                /// engine's own `id name` replaces this once it starts and answers.
                config.name = baseNameOf(cmd);
            }
            /// Config::isValid() requires fullName as well as name, and configMng
            /// silently refuses to insert an invalid config - which showed up as
            /// "player X is not existent in engine configurations" rather than as
            /// anything about the insert.
            config.fullName = config.name;

            config.workingFolder = find("dir");
            if (config.workingFolder.empty()) {
                config.workingFolder = getFolder(cmd);
            }

            const std::string proto = find("proto");
            config.protocol = proto.empty() ? protocolFromString(kDefaultProtocol)
                                            : protocolFromString(proto == "xboard" ? "wb" : proto);
            if (config.protocol == Protocol::none) {
                diag.error("-engine " + config.name + ": unknown protocol '" + proto + "'");
                config.protocol = protocolFromString(kDefaultProtocol);
            }

            const std::string args = find("args");
            if (!args.empty()) {
                config.argumentList = splitArgs(args);
            }
            const std::string initstr = find("initstr");
            if (!initstr.empty()) {
                config.initStringList.push_back(initstr);
            }
            const std::string elo = find("elo");
            if (!elo.empty()) {
                config.elo = std::atoi(elo.c_str());
            }
            const std::string gpu = find("gpu");
            config.gpu = gpu == "true" || gpu == "on" || gpu == "yes" || gpu == "1";
            const std::string ponder = find("ponder");
            config.ponderable = !(ponder == "false" || ponder == "off" || ponder == "no" || ponder == "0");

#ifdef _XIANGQI_
            /// Which end of the board rank 0 is. Default false, meaning ranks
            /// 0-9 as UCCI numbers them; true means 1-10.
            const std::string rankFrom1 = find("rankfrom1");
            if (!rankFrom1.empty()) {
                const bool on
                        = rankFrom1 == "true" || rankFrom1 == "on" || rankFrom1 == "yes" || rankFrom1 == "1";
                /// UCCI defines its own notation and Config::load() pins a UCCI
                /// engine to it, so accepting the parameter silently here would
                /// promise something the engine never sees.
                if (config.protocol == Protocol::ucci && on) {
                    diag.warning("-engine " + config.name
                                 + ": rankfrom1 does not apply to a UCCI engine, which always numbers"
                                   " ranks 0-9; ignored");
                } else {
                    config.moveFormat.rankFrom1 = on;
                }
            }

            /// Which letters Banksia WRITES. It reads both sets whatever this
            /// says, so "auto" -- the default -- simply leaves the engine on
            /// Banksia's default set rather than pinning it to one.
            const std::string charSet = find("charset");
            if (!charSet.empty() && charSet != "auto" && charSet != "1" && charSet != "2") {
                /// CliValueType::enumeration lists the values in the help text
                /// but does not police them, so the check is here -- as it is
                /// for proto above.
                diag.error("-engine " + config.name + ": charset must be auto, 1 or 2, not '" + charSet
                           + "'");
            } else if (!charSet.empty() && charSet != "auto") {
                if (config.protocol == Protocol::ucci) {
                    diag.warning("-engine " + config.name
                                 + ": charset does not apply to a UCCI engine, which always uses the"
                                   " n/b letters; ignored");
                } else {
                    config.moveFormat.charSet = charSet == "2" ? FENCharactorSet::set2
                                                               : FENCharactorSet::standard;
                }
            }
#endif

            /// option.NAME=VALUE, in cutechess's spelling.
            for (const auto& kv : params) {
                if (kv.first.rfind("option.", 0) != 0) {
                    continue;
                }
                const std::string optName = kv.first.substr(7);
                if (optName.empty()) {
                    diag.error("-engine " + config.name + ": option. needs a name after the dot");
                    continue;
                }
                /// The type has to be inferred from the value, not left unset:
                /// Option::isValid() rejects OptionType::none, Config::isValid()
                /// rejects a config holding an invalid option, and configMng::insert
                /// silently refuses an invalid config.
                Option o(optName);
                const std::string& text = kv.second;

                std::string lower = text;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

                bool isInt = !text.empty();
                for (std::size_t k = 0; k < text.size(); ++k) {
                    const char ch = text[k];
                    if (!(std::isdigit(static_cast<unsigned char>(ch))
                          || (k == 0 && (ch == '-' || ch == '+')))) {
                        isInt = false;
                        break;
                    }
                }

                if (lower == "true" || lower == "false" || lower == "on" || lower == "off") {
                    o.type = OptionType::check;
                    o.setDefaultValue(lower == "true" || lower == "on");
                } else if (isInt) {
                    const int v = std::atoi(text.c_str());
                    o.type = OptionType::spin;
                    /// A permissive range: the engine reports its real bounds when
                    /// it starts, and this only has to be self-consistent.
                    const int lo = std::min(0, v);
                    const int hi = std::max(v + 1, v * 2 + 1);
                    o.setDefaultValue(v, lo, hi);
                } else {
                    o.type = OptionType::string;
                    o.setDefaultValue(text);
                }

                if (!o.isValid()) {
                    diag.warning("-engine " + config.name + ": ignoring option." + optName + "=" + text
                                 + " (could not be interpreted)");
                    continue;
                }
                config.optionList.push_back(o);
            }

            engines.push_back(config);
        }

        if (engines.size() == 1) {
            diag.warning("only one -engine was given; a tournament needs at least two");
        }

        return engines;
    }

    std::vector<CliEngineClock> engineClocks(const std::vector<CliOption>& options)
    {
        CliEngineClock defaults;
        for (const auto& opt : options) {
            if (opt.name != "each") {
                continue;
            }
            if (opt.has("tc")) defaults.tc = opt.get("tc");
            if (opt.has("st")) defaults.st = opt.get("st");
            if (opt.has("depth")) defaults.depth = opt.get("depth");
            if (opt.has("nodes")) defaults.nodes = opt.get("nodes");
            if (opt.has("timemargin")) defaults.timemargin = opt.get("timemargin");
        }

        std::vector<CliEngineClock> clocks;
        for (const auto& opt : options) {
            if (opt.name != "engine") {
                continue;
            }
            CliEngineClock clock = defaults;
            if (opt.has("tc")) clock.tc = opt.get("tc");
            if (opt.has("st")) clock.st = opt.get("st");
            if (opt.has("depth")) clock.depth = opt.get("depth");
            if (opt.has("nodes")) clock.nodes = opt.get("nodes");
            if (opt.has("timemargin")) clock.timemargin = opt.get("timemargin");
            clocks.push_back(clock);
        }
        return clocks;
    }

    /// The grace an engine gets before it is flagged. Banksia's default is
    /// 0.8s; cutechess-cli and fastchess default to none, so timemargin=0 is
    /// what makes a Banksia tournament directly comparable with theirs.
    static void applyTimeMargin(const CliEngineClock& clock, Json::Value& out)
    {
        if (!clock.timemargin.empty()) {
            out["margin"] = std::atof(clock.timemargin.c_str());
        } else if (!out.isMember("margin")) {
            out["margin"] = 0.8;
        }
    }

    bool clockToJson(const CliEngineClock& clock, Json::Value& out, const std::string& context, CliDiag& diag)
    {
        /// Per-move limits win over a clock, as in cutechess.
        if (!clock.st.empty()) {
            out["mode"] = "movetime";
            out["time"] = std::atof(clock.st.c_str());
            out["increment"] = 0.0;
            out["moves"] = 0;
            applyTimeMargin(clock, out);
            return true;
        }
        if (!clock.depth.empty()) {
            const int depth = std::atoi(clock.depth.c_str());
            if (depth <= 0) {
                diag.error(context + ": depth= needs a positive number, got '" + clock.depth + "'");
                return false;
            }
            out["mode"] = "depth";
            out["depth"] = depth;
            return true;
        }
        if (!clock.nodes.empty()) {
            /// The core's TimeController has a nodes mode (`go nodes N`)
            const int nodes = std::atoi(clock.nodes.c_str());
            if (nodes <= 0) {
                diag.error(context + ": nodes= needs a positive number, got '" + clock.nodes + "'");
                return false;
            }
            out["mode"] = "nodes";
            out["nodes"] = nodes;
            return true;
        }
        if (!clock.tc.empty()) {
            if (!parseTimeControl(clock.tc, out, context, diag)) {
                return false;
            }
            applyTimeMargin(clock, out);
            return true;
        }
        return false;
    }

    void applyEngineTimeControls(const std::vector<Config>& engines,
                                 const std::vector<CliEngineClock>& clocks, Json::Value& tour, CliDiag& diag)
    {
        if (engines.empty() || clocks.size() != engines.size()) {
            return;
        }

        /// All the same clock (the usual case, and what -each produces).
        const bool uniform = std::all_of(clocks.begin(), clocks.end(),
                                         [&](const CliEngineClock& c) { return c == clocks.front(); });

        if (uniform) {
            if (clocks.front().empty()) {
                return; /// nothing asked for; leave the default alone
            }
            Json::Value tc;
            if (clockToJson(clocks.front(), tc, "-each", diag)) {
                tour["time control"] = tc;
            }
            return;
        }

        /// Different clocks: several time controls plus a player-to-timer map,
        /// which is how the core expresses time odds. Indices are zero-based.
        Json::Value timers(Json::arrayValue);
        std::map<std::string, int> playerTimer;

        for (std::size_t i = 0; i < engines.size(); ++i) {
            Json::Value tc;
            const CliEngineClock& clock = clocks[i].empty() ? clocks.front() : clocks[i];
            if (!clockToJson(clock, tc, "-engine " + engines[i].name, diag)) {
                continue;
            }
            playerTimer[engines[i].name] = static_cast<int>(timers.size());
            timers.append(tc);
        }

        writeTimeControls(timers, playerTimer, tour);
    }

} // namespace banksia
