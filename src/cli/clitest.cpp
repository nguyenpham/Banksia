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


#include <cmath>
#include "clitest.h"

#include <iostream>
#include <string>
#include <vector>

#include "cliarg.h"
#include "clispec.h"
#include "elo/sprt.h"
#include "cliclassa.h"
#include "clitour.h"
#include "mng/gamemng.h"
#include "game/matchrecord.h"
#include "game/game.h"
#include <memory>

#ifdef _JIEQI_
    #include "xq/jieqitest.h"
#endif

#ifdef _XQ_TESTRULES_
    #include "xq/xqchasejudge.h"
#endif

namespace banksia {

    namespace {

        int failures = 0;

        void check(bool condition, const std::string& what)
        {
            if (!condition) {
                failures++;
                std::cout << "  FAIL: " << what << std::endl;
            }
        }

        /// Parse a command line given as a token list, exactly as argv would arrive.
        std::vector<CliOption> parseTokens(const std::vector<std::string>& tokens)
        {
            std::vector<const char*> argv;
            argv.push_back("banksia");
            for (const auto& t : tokens) {
                argv.push_back(t.c_str());
            }
            return parseArgv(static_cast<int>(argv.size()), argv.data());
        }

        Json::Value resolve(const std::vector<std::string>& tokens, CliDiag& diag)
        {
            Json::Value tour = defaultTourJson();
            applyClassB(parseTokens(tokens), tour, diag);
            return tour;
        }

        void testGrammar()
        {
            const auto opts
                    = parseTokens({ "-tournament", "swiss", "rounds=9", "-bye", "player=A B", "count=2" });
            check(opts.size() == 2, "two options parsed");
            check(opts[0].name == "tournament", "option name");
            check(opts[0].firstPositional() == "swiss", "positional value");
            check(opts[0].get("rounds") == "9", "key=value parameter");
            check(opts[1].get("player") == "A B", "value containing a space survives");
            check(opts[1].get("count") == "2", "second parameter");

            /// A negative number is a value, not the start of a new option.
            const auto neg = parseTokens({ "-elo-offset", "player=X", "value=-50" });
            check(neg.size() == 1, "negative value does not open a new option");
            check(neg[0].get("value") == "-50", "negative value preserved");
        }

        void testDefaults()
        {
            const Json::Value d = defaultTourJson();
            check(d["base"]["type"].asString() == "roundrobin", "default type is roundrobin");
            check(d["base"]["concurrency"].asInt() >= 1, "concurrency detected");
            check(d["override options"]["base"]["threads"].asInt() == kDefaultThreads, "default threads");
            check(d["override options"]["base"]["memory"].asInt() == kDefaultHashMB, "default hash");
            check(d["game adjudication"]["mode"].asBool(), "adjudication on by default");

            check(detectBookType("a/b/book.epd") == "epd", "detect epd");
            check(detectBookType("BOOK.PGN") == "pgn", "detect pgn (case-insensitive)");
            check(detectBookType("x.bin") == "polyglot", "detect polyglot");
            check(detectBookType("noextension") == "epd", "unknown extension falls back to epd");
        }

        void testTimeControl()
        {
            CliDiag diag;
            Json::Value tc;

            check(parseTimeControl("40/60+0.6", tc, "t", diag), "parse moves/time+inc");
            check(tc["moves"].asInt() == 40 && tc["time"].asDouble() == 60.0
                          && tc["increment"].asDouble() == 0.6,
                  "moves/time+inc values");

            tc = Json::Value();
            check(parseTimeControl("2:10:30", tc, "t", diag), "parse h:m:s");
            check(tc["time"].asDouble() == 7830.0, "h:m:s seconds");

            tc = Json::Value();
            check(parseTimeControl("inf", tc, "t", diag), "parse inf");
            check(tc["mode"].asString() == "infinite", "inf mode");

            CliDiag bad;
            tc = Json::Value();
            check(!parseTimeControl("nonsense", tc, "t", bad), "reject nonsense");
            check(bad.hasErrors(), "nonsense reports an error");
        }

        void testApply()
        {
            CliDiag diag;
            const Json::Value t = resolve(
                    {
                            "-tournament", "swiss",       "rounds=9",    "-seeding",     "mode=strong-weak",
                            "-shuffle",    "carousel",    "-bye",        "player=Vet",   "count=1",
                            "-lockside",   "player=An",   "side=black",  "-inclusive",   "players=New",
                            "side=white",  "-crosstable", "detailplus",  "-concurrency", "threads=16",
                            "-book",       "file=x.epd",  "-adjudicate", "maxmoves=200",
                    },
                    diag);

            check(!diag.hasErrors(), "complex command line resolves without error");
            check(t["base"]["type"].asString() == "swiss", "type applied");
            check(t["base"]["swiss rounds"].asInt() == 9, "swiss rounds applied");
            check(t["base"]["seeding mode"].asInt() == 2, "seeding stored as enum index");
            check(t["base"]["shuffle"].asString() == "carousel", "carousel is reachable");
            check(t["base"]["crosstableScore"].asInt() == 2, "crosstable stored as index");
            check(t["base"]["concurrencyThreads"].asBool(), "concurrency by threads");
            check(t["bye players"]["Vet"].asInt() == 1, "bye recorded");
            check(t["locked side players"]["players"][0]["side"].asString() == "black", "locked side");
            check(t["inclusive players"]["side"].asString() == "white", "inclusive side");
            check(t["openings"]["books"][0]["type"].asString() == "epd", "book type detected");
            check(t["game adjudication"]["draw if game length over"].asInt() == 400,
                  "maxmoves=200 full moves becomes 400 plies");
        }

        void testValidation()
        {
            { /// gauntlet without gauntlet players
                CliDiag diag;
                const Json::Value t = resolve({ "-tournament", "gauntlet" }, diag);
                validateTourJson(t, diag);
                check(diag.hasErrors(), "gauntlet with no players is rejected");
            }
            { /// a locked side of "any" is meaningless
                CliDiag diag;
                resolve({ "-lockside", "player=X", "side=any" }, diag);
                check(diag.hasErrors(), "lockside side=any is rejected");
            }
            { /// unknown option and unknown parameter
                CliDiag diag;
                validateClassB(parseTokens({ "-tournemant", "swiss" }), { }, diag);
                check(diag.hasErrors(), "unknown option is rejected");

                CliDiag diag2;
                validateClassB(parseTokens({ "-tournament", "swiss", "round=9" }), { }, diag2);
                check(diag2.hasErrors(), "unknown parameter is rejected");
            }
            { /// names that are not playing are a warning, not silence
                CliDiag diag;
                Json::Value t = resolve({ "-bye", "player=Ghost" }, diag);
                t["players"].append("A");
                t["players"].append("B");
                validateTourJson(t, diag);
                check(diag.hasWarnings(), "bye for a non-participant warns");
            }
        }

        void testClassA()
        {
            CliDiag diag;
            Json::Value tour = defaultTourJson();
            const auto opts = parseTokens({
                    "-games",      "2",         "-rounds",   "50",
                    "-noswap",     "-maxmoves", "150",       "-resign",
                    "movecount=4", "score=800", "-draw",     "movenumber=40",
                    "movecount=8", "score=10",  "-openings", "file=book.epd",
                    "-srand",      "99",        "-pgnout",   "out.pgn",
                    "-tb",         "/tb",       "-tbpieces", "6",
            });
            applyClassA(opts, tour, diag);

            check(!diag.hasErrors(), "class A options resolve without error");
            check(tour["base"]["games per pair"].asInt() == 100, "-games 2 -rounds 50 = 100");
            check(!tour["base"]["swap pair sides"].asBool(), "-noswap");
            const Json::Value& adj = tour["game adjudication"];
            check(adj["draw if game length over"].asInt() == 300,
                  "-maxmoves 150 full moves becomes 300 plies");
            check(adj["score resign mode"].asBool(), "-resign turns score resign on");
            check(adj["score resign score"].asInt() == -800, "-resign score is stored negative");
            check(adj["score resign ply range"].asInt() == 8, "-resign movecount becomes plies");
            check(adj["score draw mode"].asBool(), "-draw turns score draw on");
            check(adj["score draw from ply"].asInt() == 80, "-draw movenumber becomes plies");
            check(adj["tablebase max pieces"].asInt() == 6, "-tbpieces");
            check(tour["endgames"]["syzygypath"].asString() == "/tb", "-tb");
            check(tour["openings"]["books"][0]["type"].asString() == "epd", "-openings detects the format");
            check(tour["openings"]["base"]["seed"].asInt() == 99, "-srand");
            check(tour["logs"]["pgn"]["path"].asString() == "out.pgn", "-pgnout");

            /// A paired match shares one opening per couple of games by default (cutechess
            /// -repeat).
            check(defaultTourJson()["openings"]["base"]["pair select type"].asString() == "one2games",
                  "the two games of a pair share an opening by default");
            check(tour["openings"]["base"]["select type"].asString() == "allnew",
                  "-openings without order= keeps random order");
            {
                CliDiag d2;
                Json::Value t2 = defaultTourJson();
                applyClassA(parseTokens({ "-openings", "file=book.epd", "order=sequential" }), t2, d2);
                check(t2["openings"]["base"]["select type"].asString() == "allnewsequence",
                      "order=sequential walks the book in file order");
            }
        }

        void testInlineEngines()
        {
            { /// names default to the command's file name, -each supplies defaults
                CliDiag diag;
                const auto engines = buildInlineEngines(parseTokens({
                                                                "-each",
                                                                "proto=uci",
                                                                "option.Hash=64",
                                                                "-engine",
                                                                "cmd=/path/to/stockfish",
                                                                "-engine",
                                                                "cmd=/other/ethereal",
                                                                "name=ETH",
                                                        }),
                                                        diag);

                check(!diag.hasErrors(), "inline engines build without error");
                check(engines.size() == 2, "two engines");
                check(engines[0].name == "stockfish", "name defaults to the command's file name");
                check(engines[1].name == "ETH", "explicit name wins");
                check(!engines[0].fullName.empty(), "fullName is set, or configMng refuses the insert");
                check(engines[0].protocol == protocolFromString("uci"), "protocol defaults to uci");
                check(!engines[0].optionList.empty(), "-each option.Hash reaches every engine");
            }
            { /// a .exe suffix should not become part of the name
                CliDiag diag;
                const auto engines = buildInlineEngines(
                        parseTokens({ "-engine", "cmd=C:\\engines\\Stockfish.exe" }), diag);
                check(engines.size() == 1 && engines[0].name == "Stockfish",
                      "windows .exe is stripped from the derived name");
            }
            { /// cmd is required
                CliDiag diag;
                buildInlineEngines(parseTokens({ "-engine", "name=x" }), diag);
                check(diag.hasErrors(), "-engine without cmd is rejected");
            }
        }

        void testSet()
        {
            { /// applies, and coerces to the existing type
                CliDiag diag;
                Json::Value tour = defaultTourJson();
                applySet(parseTokens({ "-set", "base.games-per-pair=6", "-set", "logs.engine.mode=true",
                                       "-set", "base.event=Club" }),
                         tour, diag);
                check(!diag.hasErrors(), "-set applies without error");
                check(tour["base"]["games per pair"].asInt() == 6, "-set an int");
                check(tour["logs"]["engine"]["mode"].asBool(), "-set a bool");
                check(tour["base"]["event"].asString() == "Club", "-set a string");
            }
            { /// a typo is an error, not a shrug
                CliDiag diag;
                Json::Value tour = defaultTourJson();
                applySet(parseTokens({ "-set", "base.games-per-pare=6" }), tour, diag);
                check(diag.hasErrors(), "-set rejects an unknown path");
            }
            { /// so is the wrong type
                CliDiag diag;
                Json::Value tour = defaultTourJson();
                applySet(parseTokens({ "-set", "base.games-per-pair=lots" }), tour, diag);
                check(diag.hasErrors(), "-set rejects a value of the wrong type");
            }
            { /// every path the lister offers must actually be settable
                Json::Value tour = defaultTourJson();
                const auto paths = tourJsonPaths(tour);
                check(paths.size() > 20, "the path list is populated");
                check(std::find(paths.begin(), paths.end(), "base.games-per-pair") != paths.end(),
                      "spaces in json keys appear as hyphens");
            }
        }

        void testSprt()
        {
            SprtParams p; /// elo0=0, elo1=5, alpha=beta=0.05

            /// Bounds are log(beta/(1-alpha)) and log((1-beta)/alpha); at 0.05 both
            /// are log(19) = 2.9444.
            check(std::abs(sprtUpperBound(p) - std::log(19.0)) < 1e-9, "upper bound is log(19)");
            check(std::abs(sprtLowerBound(p) + std::log(19.0)) < 1e-9, "lower bound is -log(19)");

            /// Elo <-> score, and the 2 Elo figure quoted in the study.
            check(std::abs(eloToScore(0.0) - 0.5) < 1e-12, "0 Elo is an even score");
            check(std::abs(eloToScore(2.0) - 0.50288) < 1e-4, "2 Elo is about 50.3%");
            check(std::abs(scoreToElo(eloToScore(35.0)) - 35.0) < 1e-6, "elo -> score -> elo round trips");

            /// Pair classification.
            {
                PentanomialCounts c;
                c.addPair(0.0, 0.0); /// LL
                c.addPair(0.0, 0.5); /// LD
                c.addPair(1.0, 0.0); /// WL, scored as the shared middle
                c.addPair(0.5, 0.5); /// DD, also the middle
                c.addPair(1.0, 0.5); /// WD
                c.addPair(1.0, 1.0); /// WW
                check(c.ll == 1 && c.ld == 1 && c.dd == 2 && c.wd == 1 && c.ww == 1,
                      "pair outcomes are classified by total score");
                check(c.total() == 6, "pair total");
                /// The whole point: a win and a loss on the same opening is the same
                /// observation as two draws, so the opening's bias cancels.
            }

            /// A clearly stronger engine should reach H1.
            {
                PentanomialCounts c;
                c.ww = 60;
                c.wd = 40;
                c.dd = 20;
                const auto st = computeSprt(c, p);
                check(st.valid, "a decisive sample is valid");
                check(st.verdict == SprtVerdict::acceptH1, "a strong result accepts H1");
                check(st.mean > 0.5, "mean above even");
                check(st.normalizedElo > 0, "normalized Elo is positive");
            }

            /// A clearly equal one should reach H0 - but only once there are enough
            /// pairs. At 1000 pairs of this shape the LLR is -2.07, short of the -2.94
            /// bound, so the test is still "continuing"; 2000 reaches -4.14. That is
            /// the whole point of a sequential test, and worth asserting both halves.
            {
                PentanomialCounts few;
                few.dd = 800;
                few.ld = 100;
                few.wd = 100;
                const auto notYet = computeSprt(few, p);
                check(notYet.valid, "an even sample is valid");
                check(notYet.verdict == SprtVerdict::continuing,
                      "1000 even pairs is not yet enough to accept H0");

                PentanomialCounts many;
                many.dd = 1600;
                many.ld = 200;
                many.wd = 200;
                const auto decided = computeSprt(many, p);
                check(decided.verdict == SprtVerdict::acceptH0, "2000 even pairs accepts H0");
                check(decided.llr < notYet.llr, "more evidence pushes the LLR further");
            }

            /// All pairs identical: the plain variance is zero. It used to say "not
            /// yet" for ever -- a 1000-0 match never stopped. With half a
            /// sample of each outcome added: nothing decided on a handful, decided on
            /// many, never a division by zero.
            {
                PentanomialCounts c;
                c.dd = 500;
                const auto st = computeSprt(c, p);
                check(st.valid && st.regularized, "zero variance is tested (regularised)");
                check(std::isfinite(st.llr), "llr stays finite");
                check(st.verdict == SprtVerdict::acceptH0, "500 drawn pairs accept H0");

                PentanomialCounts won;
                won.ww = 500;
                const auto w = computeSprt(won, p);
                check(w.verdict == SprtVerdict::acceptH1, "500 won pairs accept H1");

                PentanomialCounts two;
                two.ww = 2;
                const auto t = computeSprt(two, p);
                check(t.verdict == SprtVerdict::continuing, "2 won pairs decide nothing yet");

                PentanomialCounts mixed;
                mixed.ww = 499;
                mixed.wd = 1;
                check(!computeSprt(mixed, p).regularized, "one different pair: the plain estimate");
            }

            /// Normalized Elo is (800/ln10) * (mean - 0.5) / sigma.
            {
                PentanomialCounts c;
                c.ww = 25;
                c.ll = 25; /// mean 0.5, sigma 0.5
                const auto st = computeSprt(c, p);
                check(std::abs(st.mean - 0.5) < 1e-12, "symmetric sample has an even mean");
                check(std::abs(st.normalizedElo) < 1e-9, "even score is zero normalized Elo");
            }

            /// Bad parameters are rejected.
            {
                std::string why;
                SprtParams bad;
                bad.elo0 = 5;
                bad.elo1 = 0;
                check(!bad.isValid(why), "elo1 <= elo0 is rejected");
                SprtParams bad2;
                bad2.alpha = 0;
                check(!bad2.isValid(why), "alpha of 0 is rejected");
            }

            /// Trinomial works too, and is noisier for the same underlying strength.
            {
                const auto tri = computeSprtTrinomial(60, 40, 20, p);
                check(tri.valid && !tri.pentanomial, "trinomial path works");
            }
        }

        void testRoundTrip()
        {
            /// The invariant the whole design rests on: json -> cli -> json is a no-op.
            const std::vector<std::vector<std::string>> cases = {
                { "-tournament", "swiss", "rounds=9" },
                { "-tournament", "knockout", "tiebreak=4" },
                { "-shuffle", "carousel", "-crosstable", "wdl" },
                { "-bye", "player=A", "count=2", "-bye", "player=B", "count=1" },
                { "-lockside", "player=A", "side=white", "-inclusive", "players=A,B", "side=black" },
                { "-concurrency", "threads=12", "-adjudicate", "maxmoves=150", "tbpieces=5" },
                { "-book", "file=o.epd", "-elo-offset", "player=A", "value=2700" },
                { "-event", "E", "-site", "S", "-variant", "chess960" },
            };

            /// Every class of option, in the order the console applies them.
            const auto resolveAll = [](const std::vector<std::string>& tokens, CliDiag& diag) {
                Json::Value tour = defaultTourJson();
                const auto opts = parseTokens(tokens);
                applyClassA(opts, tour, diag);
                applyClassB(opts, tour, diag);
                applySet(opts, tour, diag);
                return tour;
            };

            /// Settings with no named option come back as -set, and -sprt as itself.
            /// Before these, -print-cli dropped the clock, the PGN path and SPRT.
            const std::vector<std::vector<std::string>> more = {
                { "-set", "time-control.mode=movetime", "time-control.time=0.25" },
                { "-pgnout", "/runs/a b/games.pgn", "-set", "logs.engine.mode=true" },
                { "-sprt", "elo0=0", "elo1=10", "alpha=0.01", "-games", "2" },
                { "-set", "override-options.base.memory=256", "engine-configurations.path=/e/engines.json" },
            };

            auto all = cases;
            all.insert(all.end(), more.begin(), more.end());

            for (const auto& tokens : all) {
                CliDiag d1;
                const Json::Value first = resolveAll(tokens, d1);

                /// Regenerate a command line from it, then resolve that.
                const auto regenerated = tourJsonToCli(first);
                CliDiag d2;
                Json::Value second = resolveAll(regenerated, d2);

                std::string label;
                for (const auto& t : tokens)
                    label += t + " ";
                check(!d2.hasErrors(), "regenerated command line parses: " + label);
                std::string regen;
                for (const auto& t : regenerated)
                    regen += t + " ";
                check(first == second, "round trip is identity: " + label + " -> " + regen);
            }
        }

        /// Output file names. A result such as 1/2-1/2 must not put a slash into
        /// per-game PGN names.
        void testLogPaths()
        {
            Result draw(ResultType::draw, ReasonType::repetition);
            Result win(ResultType::win, ReasonType::mate);

            auto p = GameMng::createLogPath("/out/games.pgn", false, true, true, 1, "A", "B", draw, true,
                                            Side::none);
            check(p == "/out/games, 2) A (draw) B.pgn", "draw in a per-game name has no slash: " + p);

            p = GameMng::createLogPath("/out/games.pgn", false, true, true, 0, "A", "B", win, true, Side::none);
            check(p == "/out/games, 1) A (1-0) B.pgn", "win in a per-game name: " + p);

            p = GameMng::createLogPath("/out/games.pgn", false, true, true, 0, "E 1.0/NNUE", "F:G", win, false,
                                       Side::none);
            check(p == "/out/games, 1) E 1.0_NNUE vs F_G.pgn", "unsafe characters in engine names: " + p);

            p = GameMng::createLogPath("/runs/v1.2/games", false, false, true, 4, "A", "B", win, false,
                                       Side::none);
            check(p == "/runs/v1.2/games-5)", "a dot in a folder name is not an extension: " + p);

            p = GameMng::createLogPath("logengine.txt", false, true, true, 0, "A", "B", win, false, Side::white);
            check(p == "logengine, 1) A vs B, white.txt", "side suffix: " + p);
        }

        /// The resume file's compact line (MatchRecord::toCompactLine) must load
        /// back to the same record as the object form: compare saveToJson()
        /// before and after a round trip, for a game not yet played, a finished
        /// one whose opening was released, and one with a FEN, moves and a
        /// comment holding the separator, the escape and a quote.
        void testCompactRecord()
        {
            std::unique_ptr<BoardCore> board(Game::createBoard(chessVariant));
            check(board != nullptr, "compact record: a board");
            if (!board) {
                return;
            }

#ifdef _CHESS_
            const std::string moves = "e2e4 e7e5 g1f3 b8c6 f1b5 ";
            const std::string fen = "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1";
            const std::string gameMoves = "e7e5 g1f3";
#else
            const std::string moves = "h2e2 h9g7 h0g2 i9h9 ";
            const std::string fen = "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1";
            const std::string gameMoves = "h2e2 h9g7";
#endif

            auto roundTrip = [&board](const Json::Value& obj, const std::string& what) {
                MatchRecord r;
                check(r.load(board.get(), obj), what + ": the object form loads");
                const std::vector<std::string> players { r.playernames[0], r.playernames[1] };
                const auto line = r.toCompactLine(0, 1);
                MatchRecord r2;
                check(r2.loadCompactLine(board.get(), line, players), what + ": the compact line loads: " + line);
                check(r2.saveToJson() == r.saveToJson(), what + ": the same record after the round trip: " + line);
                check(r2.needOpening == r.needOpening && r2.openingReleased == r.openingReleased
                              && r2.state == r.state,
                      what + ": the same opening and state flags");
            };

            Json::Value players;
            players.append("Engine A 1.0");
            players.append("B|50% \"x\"");

            Json::Value a;
            a["players"] = players;
            a["startMoves"] = moves;
            a["timerIds"].append(0);
            a["timerIds"].append(1);
            a["result"] = "*";
            a["reason"] = "*";
            a["gameIdx"] = 41;
            a["round"] = 3;
            a["pairId"] = 7;
            a["gameLen"] = 0;
            roundTrip(a, "compact record, not yet played");

            Json::Value b = a;
            b.removeMember("startMoves");
            b["result"] = "1-0";
            b["reason"] = "mate";
            roundTrip(b, "compact record, finished, opening released");

            Json::Value c = a;
            c["startFen"] = fen;
            c["gameMoves"] = gameMoves;
            c["gameLen"] = 2;
            c["result"] = "1/2-1/2";
            c["reason"] = "adjudication by engines' scores";
            c["reason comment"] = "a|b %7C 100% \"q\" \\ end";
            roundTrip(c, "compact record, FEN, moves and a comment to escape");

            /// And the packed opening itself: the moves come back unchanged.
            MatchRecord r;
            r.load(board.get(), a);
            check(r.startMovesString() == moves, "packed opening: " + r.startMovesString());
            MatchRecord r2;
            r2.setOpening(r.getStartFen(), r.getStartMoves());
            check(r2.openingIdx == r.openingIdx && r.openingIdx != 0,
                  "packed opening survives getStartMoves/setOpening, as the same pool entry");

            /// One copy per distinct opening: another record with the same
            /// moves shares the entry, a different FEN does not.
            const auto poolBefore = OpeningPool::size();
            MatchRecord r3;
            r3.load(board.get(), a);
            check(r3.openingIdx == r.openingIdx && OpeningPool::size() == poolBefore,
                  "the same opening is stored once");
            MatchRecord r4;
            r4.setOpening(fen, r.getStartMoves());
            check(r4.openingIdx != r.openingIdx && r4.getStartFen() == fen, "a different FEN is a different opening");
            MatchRecord r5;
            r5.setOpening("", std::vector<uint32_t>());
            check(r5.openingIdx == 0 && !r5.hasOpening(), "no opening is index 0");

            /// The resume file's openings table: "@k" in the line, the opening
            /// once in the table, parsed once however many lines name it.
            const std::vector<std::string> table { r.openingTableEntry() };
            const std::vector<std::string> names { r.playernames[0].str(), r.playernames[1].str() };
            const auto line = r.toCompactLine(0, 1, 0);
            check(line.find("|@0|") != std::string::npos, "a line names its opening by table index: " + line);
            std::vector<uint32_t> resolved;
            MatchRecord t1, t2;
            check(t1.loadCompactLine(board.get(), line, names, &table, &resolved)
                          && t2.loadCompactLine(board.get(), line, names, &table, &resolved),
                  "a line with @k loads");
            check(t1.saveToJson() == r.saveToJson() && t2.saveToJson() == r.saveToJson(),
                  "@k round-trips to the same record, first and second time");
            check(t1.openingIdx == r.openingIdx && t2.openingIdx == r.openingIdx && !t2.needOpening,
                  "@k resolves to the same pool entry");

            /// Names are interned: equal names share one copy.
            MatchRecord n1, n2;
            n1.playernames[0] = std::string("Engine A 1.0");
            n2.playernames[1] = "Engine A 1.0";
            check(n1.playernames[0] == n2.playernames[1] && &n1.playernames[0].str() == &n2.playernames[1].str(),
                  "one copy of a name");
            check(n1.playernames[1].empty() && n1.playernames[0] == std::string("Engine A 1.0")
                          && std::string("Engine A 1.0") == n1.playernames[0] && n1.playernames[0] != n2.playernames[0],
                  "PlayerName compares like a string");

            /// Records come from chunks and are reused after delete.
            auto p1 = new MatchRecord;
            delete p1;
            auto p2 = new MatchRecord;
            check(p2 == p1, "a freed record's slot is reused");
            delete p2;
        }

        void testBoardFixes()
        {
            {
                /// the FEN's full-move number: one more after each move of Black, from
                /// the starting FEN's own number
                auto fenAfter = [](ChessVariant v, const std::string& start, const std::string& moves) {
                    std::unique_ptr<BoardCore> b(Game::createBoard(v));
                    b->newGame(start);
                    PgnRecord r;
                    r.moveString = moves;
                    b->fromMoveList(r, Notation::san);
                    auto fen = b->getFen(false, false);
                    auto epd = b->getEPDMap(false, b->getLastHist(), false);
                    return fen.substr(fen.rfind(' ') + 1) + "/" + epd["fmvn"];
                };
#ifdef _CHESS_
                auto start = getOriginFen(ChessVariant::standard);
                check(fenAfter(ChessVariant::standard, start, "1. e4") == "1/1", "full move after 1.e4 is 1");
                check(fenAfter(ChessVariant::standard, start, "1. e4 e5") == "2/2", "full move after 1.e4 e5 is 2");
                check(fenAfter(ChessVariant::standard, "4k3/8/8/8/8/8/4P3/4K3 b - - 0 24", "24... Kd7 25. Kd2")
                              == "25/25",
                      "from a FEN of move 24 with Black to move, two plies later it is move 25");
#endif
#ifdef _XIANGQI_
                auto start = getOriginFen(ChessVariant::xq);
                check(fenAfter(ChessVariant::xq, start, "1. Che2 Ng7") == "2/2", "xiangqi: full move after 1.Che2 Ng7 is 2");
#endif
            }
#ifdef _CHESS_
            {
                /// a promotion tried and taken back keeps the pawn's index
                std::unique_ptr<BoardCore> b(Game::createBoard(ChessVariant::standard));
                b->newGame("8/8/8/8/8/k7/1p6/7K b - - 0 1");
                auto idx = b->getPiece(49).idx;
                std::vector<MoveFull> moves;
                b->genLegalOnly(moves, Side::black);
                check(idx >= 0 && b->getPiece(49).idx == idx, "a promotion taken back keeps the pawn's index");
            }
            {
                /// chess960: the piece list is right after a castling and its take-back
                std::unique_ptr<BoardCore> b(Game::createBoard(ChessVariant::chess960));
                b->newGame("nrqkbrnb/pppppppp/8/8/8/8/PPPPPPPP/NRQKBRNB w KQkq - 0 1");
                PgnRecord r;
                r.moveString = "1. g4 Nf6 2. Bd5 c5 3. Bc6 dxc6 4. Nf3 Ne4 5. Rg1 Bd7 6. Nh4 O-O";
                b->fromMoveList(r, Notation::san);
                check(b->getHistListSize() == 12 && b->isValid(), "chess960: the board is valid after O-O");
                b->takeBack();
                check(b->isValid(), "chess960: the board is valid after taking O-O back");
            }
            {
                /// a skipped variation with brackets inside its comment
                std::unique_ptr<BoardCore> b(Game::createBoard(ChessVariant::standard));
                b->newGame();
                PgnRecord r;
                r.moveString = "1. e4 e5 (1... c5 {an (open bracket} 2. Nf3) 2. Nf3 Nc6 (2... d6 {x) y} 3. d4) 3. Bb5 *";
                b->fromMoveList(r, Notation::san);
                check(b->getHistListSize() == 5, "brackets inside a skipped variation's comment: "
                                                     + std::to_string(b->getHistListSize()) + " moves");
            }
            {
                /// a damaged SAN naming its destination as its origin is an illegal move (was an
                /// assert in a debug build; oobsbk 0f4e61c)
                std::unique_ptr<BoardCore> b(Game::createBoard(ChessVariant::standard));
                b->newGame();
                auto m = b->moveFromString_san("Nf6xf6", MoveFormat());
                check(m.from < 0, "chess SAN Nf6xf6 is an illegal move");
            }
#endif
#ifdef _XIANGQI_
            {
                /// xiangqi SAN: '=' (no promotion in xiangqi) and a word too short for a
                /// destination are illegal moves (an assert, and std::out_of_range from substr)
                std::unique_ptr<BoardCore> b(Game::createBoard(ChessVariant::xq));
                b->newGame();
                check(b->moveFromString_san("b2a2=b5f5", MoveFormat()).from < 0, "xiangqi SAN with '=' is illegal");
                check(b->moveFromString_san("a", MoveFormat()).from < 0, "a one-letter xiangqi SAN is illegal");
                /// a plain xiangqi FEN lists no captures: a position with pieces missing is valid
                /// (newGame refused every mid-game FEN), an impossible one is still refused
                check(b->newGame("1C1k1ab2/4a4/2R6/p3P3p/7r1/2P6/P2r4P/2N1p4/9/2BAKAB2 w - - 0 1") && b->isValid(),
                      "a mid-game xiangqi FEN is a valid position");
                check(!b->newGame("rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKKBNR w - - 0 1"),
                      "a xiangqi FEN with two red kings is refused");
            }
#endif
            {
                /// a PGN tag value with a quote and a backslash is written escaped and read back whole
                std::unique_ptr<BoardCore> b(Game::createBoard(chessVariant));
                b->newGame();
                PgnRecord rec;
                rec.tags["Event"] = "Cup \"A\" \\ B";
                rec.tags["White"] = "W";
                auto pgn = b->toPgn(&rec);
                check(pgn.find("[Event \"Cup \\\"A\\\" \\\\ B\"]") != std::string::npos, "a tag value is escaped: " + pgn);
                std::map<std::string, std::string> itemMap;
                std::vector<Hist> moves;
                Game::parsePGN(splitString(pgn, '\n'), itemMap, moves);
                check(itemMap["event"] == "Cup \"A\" \\ B", "an escaped tag value reads back: " + itemMap["event"]);
            }
#if defined(_CHESS_) && !defined(_XIANGQI_)
            {
                /// a xiangqi game read by a chess-only build: createBoard gives a chess960 board for
                /// xiangqi, whose FEN hit an assert in the castling reader; now refused
                std::map<std::string, std::string> itemMap;
                std::vector<Hist> moves;
                std::string pgn = "[Variant \"xiangqi\"]\n"
                                  "[FEN \"rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1\"]\n"
                                  "\n1. h2e2 h9g7 *\n";
                check(!Game::parsePGN(splitString(pgn, '\n'), itemMap, moves),
                      "a xiangqi PGN is refused by a chess-only build");
            }
#endif
#ifdef _JIEQI_
            {
                /// jieqi: the covered man on h0 jumps to g2 (as a horse); the one on h2 could slide
                /// there (as a cannon): the SAN names which, and reads back as the same move
                std::unique_ptr<BoardCore> b(Game::createBoard(ChessVariant::jieqi));
                b->newGame();
                auto ok = b->checkMake(88, 69, static_cast<int>(PieceTypeXq::pawn));
                std::vector<Hist> hl;
                b->copyHistListTo(hl);
                auto san = hl.empty() ? std::string() : hl.back().sanString;
                check(ok && san != "Xg2=P" && san.find("g2") != std::string::npos,
                      "jieqi: a covered man's SAN is not ambiguous: " + san);
                std::unique_ptr<BoardCore> b2(Game::createBoard(ChessVariant::jieqi));
                b2->newGame();
                PgnRecord r;
                r.moveString = "1. " + san;
                b2->fromMoveList(r, Notation::san);
                check(b2->getHistListSize() == 1 && b2->getMoveAt(0).from == 88,
                      "jieqi: the SAN reads back as the same move");
            }
#endif
        }

    } // namespace

    int runCliSelfTests()
    {
        failures = 0;

        std::cout << "Banksia command-line self-tests" << std::endl;
        testGrammar();
        testDefaults();
        testTimeControl();
        testApply();
        testClassA();
        testInlineEngines();
        testSet();
        testValidation();
        testSprt();
        testRoundTrip();
        testLogPaths();
        testCompactRecord();
        testBoardFixes();

        if (failures == 0) {
            std::cout << "All command-line self-tests passed." << std::endl;
        } else {
            std::cout << failures << " command-line self-test(s) FAILED." << std::endl;
        }

#ifdef _XQ_TESTRULES_
        /// The Asia-rule chase/perpetual-check suite
        std::cout << std::endl;
        failures += XqChaseJudge::testRules();
#endif

#ifdef _JIEQI_
        /// The jieqi board's own tests run here rather than in a second binary,
        /// so `--self-test` stays the one thing to run.
        std::cout << std::endl;
        return failures + runJieqiSelfTests();
#else
        return failures;
#endif
    }

} // namespace banksia
