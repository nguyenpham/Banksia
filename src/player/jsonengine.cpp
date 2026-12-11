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

#include <iostream>
#include <regex>
#include <map>

#include <algorithm>

#include "jsonengine.h"
#include "game/game.h"

using namespace banksia;

JsonEngine::JsonEngine() { }

JsonEngine::~JsonEngine() { }

JsonEngine::JsonEngine(const Config& _config)
{
    config = _config;
    assert(!config.command.empty());

    originalProtocol = config.protocol;
    if (config.protocol == Protocol::none) {
#ifdef _XIANGQI_
        /// For Xiangqi, test with ucci first since it has consistent standard
        config.protocol = Protocol::ucci;
#else
        config.protocol = Protocol::uci;
#endif
    }
}

void JsonEngine::setupEngine()
{
    if (config.protocol == Protocol::uci) {
        engine = &uciEngine;
#ifdef _XIANGQI_
    } else if (config.protocol == Protocol::ucci) {
        engine = &ucciEngine;
#endif
    } else {
        engine = &wbEngine;
    }

    /// engine will auto delete this board when being deleted
    auto board = Game::createBoard(banksia::chessVariant);
    engine->setBoard(board);

    engine->attach(
            board->variant, &gameTimeController,
            [=](bool isEngine, const Move& move, const std::string& moveString, double timeConsumed,
                int wtime, int btime, EngineComputingState state) {
                (void)state;
                (void)moveString;
                (void)btime;
                (void)wtime;
                (void)isEngine;
                (void)move;
                (void)timeConsumed;
            },
            nullptr);


    engine->config = config;
    engine->setState(PlayerState::none);

    /// Installed here, before kickStart() creates the process and its reader
    /// thread, and never reassigned -- see the note on Engine::lineObserver.
    /// The callback itself is what turns on and off, via probeCapturing.
    wbAnswerSeen.store(false);
    engine->lineObserver = [this](const std::string& line) {
        observeWbAnswer(line);
#ifdef _XIANGQI_
        observeProbeLine(line);
#endif
    };
}

/// Reader thread. A program probed as UCI that answers "uci" the way a WinBoard engine answers a
/// command it does not know ("Error (unknown command): uci", "Illegal move: uci") or sends
/// "feature" lines is a WinBoard engine: tickWork() tries WinBoard at once instead of waiting
/// twice 12 s for a UCI answer that never comes -- every WinBoard engine took 25 s in "Auto detect".
void JsonEngine::observeWbAnswer(const std::string& line)
{
    /// (config.protocol is the tick thread's: tickWork() looks at it, not this thread)
    if (wbAnswerSeen.load(std::memory_order_relaxed)) {
        return;
    }
    /// WinBoard's own commands (Anubis answers "uci" with "telluser Error en protocolo: El primer comando
    /// debe ser 'xboard'" and exits)
    if (line.compare(0, 8, "feature ") == 0 || line.compare(0, 8, "telluser") == 0 || line.compare(0, 7, "askuser") == 0) {
        wbAnswerSeen.store(true);
        return;
    }
    if (line.size() > 200) {
        return;
    }
    std::string s(line);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (s.find("uci") != std::string::npos
        && (s.find("error") != std::string::npos || s.find("illegal") != std::string::npos
            || s.find("unknown") != std::string::npos)) {
        wbAnswerSeen.store(true);
    }
}

#ifdef _XIANGQI_

void JsonEngine::observeProbeLine(const std::string& line)
{
    /// Reader thread. Cheap: one relaxed atomic read for every line of every
    /// normal game, and nothing else unless a probe is in flight.
    if (!probeCapturing.load(std::memory_order_relaxed)) {
        return;
    }

    if (line.size() > 5 && (line.compare(0, 4, "Fen:") == 0 || line.compare(0, 4, "fen:") == 0)) {
        std::lock_guard<std::mutex> lock(probeMutex);
        if (probeFenLine.empty()) {
            probeFenLine = line;
        }
    } else if (line.compare(0, 8, "bestmove") == 0) {
        std::lock_guard<std::mutex> lock(probeMutex);
        if (probeBestmoveLine.empty()) {
            probeBestmoveLine = line;
        }
    }
}

#endif


void JsonEngine::kickStart(std::function<void(Config* config)> _taskComplete)
{
    jsonstate = JsonEngineState::working;
    taskComplete = _taskComplete;

    setupEngine();
    testDeadline.arm(test_period);
}


#ifdef _XIANGQI_

namespace {

    /// The variant an engine is probed in: the program's (banksia::chessVariant), except that
    /// an engine whose UCI_Variant offers jieqi and no xiangqi (a jieqi-only engine) is probed in
    /// jieqi.
    ChessVariant probeVariantOf(const Config& config)
    {
        if (banksia::chessVariant != ChessVariant::xq) {
            return banksia::chessVariant;
        }
        for (auto&& option : config.optionList) {
            if (option.lowerName != "uci_variant") {
                continue;
            }
            auto has = [&](const char* name) {
                return std::find(option.choiceList.begin(), option.choiceList.end(), name) != option.choiceList.end();
            };
            if (has("jieqi") && !has("xiangqi") && !has("minixiangqi")) {
                return ChessVariant::jieqi;
            }
        }
        return banksia::chessVariant;
    }

    /// "Fen: rnbakabnr/9/... b - - 1 1" -> true when it is Black's turn, i.e.
    /// the move we sent was accepted.
    bool fenSaysBlackToMove(const std::string& fenLine)
    {
        auto vec = banksia::splitString(fenLine, ' ');
        return vec.size() > 2 && (vec.at(2) == "b" || vec.at(2) == "black");
    }

    /// The piece letters an engine uses. Both are in circulation: UCCI proper
    /// writes the horse as 'n' and the elephant as 'b', while some engines
    /// write 'h' and 'e'.
    ///
    /// Reported, not acted on -- but NOT because Banksia cannot translate: it
    /// can, via XqBoard::getStartingFen(), which round-trips through
    /// XqBoard::getFen() and applies mf.charSet there. The reason is that what
    /// an engine PRINTS is not evidence of what it ACCEPTS. Some engines print
    /// 'h/e' and parses both, so setting charSet from its output would be
    /// inferring input tolerance from output preference. Deciding this properly
    /// needs its own probe: hand the engine a FEN in one dialect and see
    /// whether it took it.
    std::string fenLetterSet(const std::string& fenLine)
    {
        auto vec = banksia::splitString(fenLine, ' ');
        if (vec.size() < 2) return "";
        for (auto ch : vec.at(1)) {
            if (ch == 'h' || ch == 'H') return "h/e";
            if (ch == 'n' || ch == 'N') return "n/b";
        }
        return "";
    }

    /// Black's men start on ranks 5-9 whichever way the ranks are numbered, so
    /// a reply from there means our move was taken. For engines with no `d`.
    bool bestmoveIsFromBlackHalf(const std::string& bestmoveLine)
    {
        auto vec = banksia::splitString(bestmoveLine, ' ');
        if (vec.size() < 2 || vec.at(1).size() < 4) return false;
        auto ch = vec.at(1).at(1);
        return ch >= '5' && ch <= '9';
    }

    constexpr auto probe_wait_fen = std::chrono::seconds(2); /// for a `d`
    constexpr auto probe_wait_search = std::chrono::seconds(8); /// for a depth-1 search
    constexpr auto probe_wait_mate = std::chrono::seconds(10); /// for the mate-in-one

    /// A mate in one, used to find out which piece letters an engine ACCEPTS.
    ///
    /// It carries advisors, horses and elephants for both colours, so both
    /// disputed letters -- horse n/h, elephant b/e -- appear in both cases and
    /// a wrongly-read FEN cannot come out as a legal position by accident. The
    /// mate is unique (checked with MultiPV against two engines), so the right
    /// bestmove is proof the position was read correctly, and it is found at
    /// depth 1 by anything, so the probe costs milliseconds.
    ///
    /// The two spellings are the same position.
    constexpr auto probe_mate_move = "d4d8";
    constexpr auto probe_fen_std
            = "1C1R1ab2/4k4/2n1bc2n/p1p1p1p2/5r2p/3R5/2P1P3P/N2cB4/9/3AK1B2 w - - 0 1";
    constexpr auto probe_fen_set2
            = "1C1R1ae2/4k4/2h1ec2h/p1p1p1p2/5r2p/3R5/2P1P3P/H2cE4/9/3AK1E2 w - - 0 1";

    /// Fold the wiki letters onto the UCCI ones, so a board written either way
    /// compares equal. An engine may ACCEPT n/b and still PRINT h/e
    std::string foldLetters(const std::string& board)
    {
        std::string out;
        for (auto ch : board) {
            switch (ch) {
                case 'h': out += 'n'; break;
                case 'H': out += 'N'; break;
                case 'e': out += 'b'; break;
                case 'E': out += 'B'; break;
                default: out += ch; break;
            }
        }
        return out;
    }

    /// Did the engine's `d` come back with the position we sent it?
    bool fenIsSamePosition(const std::string& fenLine, const std::string& sentFen)
    {
        auto got = banksia::splitString(fenLine, ' ');
        auto want = banksia::splitString(sentFen, ' ');
        if (got.size() < 2 || want.empty()) return false;
        return foldLetters(got.at(1)) == foldLetters(want.front());
    }

    bool bestmoveIs(const std::string& bestmoveLine, const char* move)
    {
        auto vec = banksia::splitString(bestmoveLine, ' ');
        return vec.size() > 1 && vec.at(1) == move;
    }

} // namespace

bool JsonEngine::probeNotation()
{
    /// Returns true when the whole probe is finished. It is not finished when
    /// the charset phase still has to run.
    auto setResult = [&](bool rankFrom1, const char* how) {
        config.moveFormat.rankFrom1 = rankFrom1;
        engine->config.moveFormat.rankFrom1 = rankFrom1;

        std::string letters, fenLine_;
        {
            std::lock_guard<std::mutex> lock(probeMutex);
            fenLine_ = probeFenLine;
            letters = fenLetterSet(probeFenLine);
        }
        std::cout << "  notation: ranks " << (rankFrom1 ? "1-10" : "0-9")
                  << (letters.empty() ? "" : ", pieces " + letters) << " (" << how << ")" << std::endl;

        /// `d` answered during the rank probe, so the charset probe can use it
        /// too rather than paying for a search.
        probeHasDisplay = !fenLine_.empty();

        /// UCCI settles the letters by specification -- horse 'n', elephant
        /// 'b' -- so there is nothing to find out and no reason to spend a
        /// second finding it out. Everything else gets asked.
        if (config.protocol == Protocol::ucci) {
            probeCapturing.store(false, std::memory_order_relaxed);
            notationProbe = NotationProbe::done;
            return true;
        }
        notationProbe = NotationProbe::charStd;
        return false;
    };

    auto sendProbe = [&](const char* moves, bool useDisplay) {
        {
            std::lock_guard<std::mutex> lock(probeMutex);
            probeFenLine.clear();
            probeBestmoveLine.clear();
        }
        probeCapturing.store(true, std::memory_order_relaxed);
        /// The FEN form, not "startpos". Several UCCI engines implement only
        /// the FEN form and silently ignore a startpos line rather than
        /// rejecting it, which made this probe report "replied to c3c4" for an
        /// engine that had never seen c3c4 -- it answered from the start
        /// position. The engine then passed detection and lost every game it
        /// played on an illegal move. See BoardCore::getUciPositionString().
        engine->write("position fen " + banksia::getOriginFen(probeVariantOf(engine->config))
                      + " moves " + moves);
        engine->write(useDisplay ? "d" : "go depth 1");
        probeDeadline.arm(useDisplay ? std::chrono::milliseconds(probe_wait_fen)
                                     : std::chrono::milliseconds(probe_wait_search));
    };

    auto sendCharsetProbe = [&](const char* fen) {
        {
            std::lock_guard<std::mutex> lock(probeMutex);
            probeFenLine.clear();
            probeBestmoveLine.clear();
        }
        probeCapturing.store(true, std::memory_order_relaxed);
        engine->write(std::string("position fen ") + fen);
        engine->write(probeHasDisplay ? "d" : "go depth 4");
        probeDeadline.arm(probeHasDisplay ? std::chrono::milliseconds(probe_wait_fen)
                                          : std::chrono::milliseconds(probe_wait_mate));
    };

    auto setCharSet = [&](FENCharactorSet cs) {
        config.moveFormat.charSet = cs;
        engine->config.moveFormat.charSet = cs;
        std::cout << "  pieces: accepts " << (cs == FENCharactorSet::set2 ? "h/e" : "n/b")
                  << (probeHasDisplay ? " (echoed the position back)" : " (solved the test mate)")
                  << std::endl;
        probeCapturing.store(false, std::memory_order_relaxed);
        notationProbe = NotationProbe::done;
    };

    std::string fenLine, bestmoveLine;
    {
        std::lock_guard<std::mutex> lock(probeMutex);
        fenLine = probeFenLine;
        bestmoveLine = probeBestmoveLine;
    }

    /// Entering the charset phase: fire the first question.
    if (notationProbe == NotationProbe::charStd && !charsetProbeSent) {
        charsetProbeSent = true;
        sendCharsetProbe(probe_fen_std);
        return false;
    }

    switch (notationProbe) {
        case NotationProbe::none:
            /// A multi-variant engine is playing CHESS until told otherwise,
            /// and in chess "c3c4" is a legal pawn move -- so probing before
            /// this reports every Fairy-Stockfish build as ranks 0-9, which is
            /// the very answer that is wrong. Mirrors UciEngine::sendOptions(),
            /// which does the same thing later, during game setup.
            for (auto&& option : engine->config.optionList) {
                if (option.lowerName != "uci_variant") {
                    continue;
                }
                auto s = banksia::chessVariant2String(probeVariantOf(engine->config));
                if (std::find(option.choiceList.begin(), option.choiceList.end(), s)
                    != option.choiceList.end()) {
                    engine->write("setoption name " + option.name + " value " + s);
                    engine->write("isready");
                }
                break;
            }
            notationProbe = NotationProbe::sentRank0;
            sendProbe("c3c4", true);
            return false;

        case NotationProbe::sentRank0:
            if (!fenLine.empty()) {
                if (fenSaysBlackToMove(fenLine)) {
                    return setResult(false, "accepted c3c4");
                }
                notationProbe = NotationProbe::sentRank1;
                sendProbe("c4c5", true);
                return false;
            }
            if (!probeDeadline.expired()) return false;
            /// No `d`. Fall back to asking the engine for a move.
            notationProbe = NotationProbe::searchRank0;
            sendProbe("c3c4", false);
            return false;

        case NotationProbe::sentRank1:
            if (!fenLine.empty()) {
                return setResult(fenSaysBlackToMove(fenLine), "accepted c4c5");
            }
            if (!probeDeadline.expired()) return false;
            return setResult(config.moveFormat.rankFrom1, "no answer; kept the default");

        case NotationProbe::searchRank0:
            if (!bestmoveLine.empty()) {
                if (bestmoveIsFromBlackHalf(bestmoveLine)) {
                    return setResult(false, "replied to c3c4");
                }
                notationProbe = NotationProbe::searchRank1;
                sendProbe("c4c5", false);
                return false;
            }
            if (!probeDeadline.expired()) return false;
            return setResult(config.moveFormat.rankFrom1, "no answer; kept the default");

        case NotationProbe::searchRank1:
            if (!bestmoveLine.empty()) {
                return setResult(bestmoveIsFromBlackHalf(bestmoveLine), "replied to c4c5");
            }
            if (!probeDeadline.expired()) return false;
            return setResult(config.moveFormat.rankFrom1, "no answer; kept the default");

        case NotationProbe::charStd:
        case NotationProbe::charSet2: {
            const bool set2 = notationProbe == NotationProbe::charSet2;
            const std::string sent = set2 ? probe_fen_set2 : probe_fen_std;
            const bool accepted = probeHasDisplay ? (!fenLine.empty() && fenIsSamePosition(fenLine, sent))
                                                  : (!bestmoveLine.empty()
                                                     && bestmoveIs(bestmoveLine, probe_mate_move));
            if (accepted) {
                setCharSet(set2 ? FENCharactorSet::set2 : FENCharactorSet::standard);
                return true;
            }

            /// Not accepted yet -- but an engine that has said nothing at all
            /// may simply still be thinking, so only move on once the wait is up.
            const bool answered = probeHasDisplay ? !fenLine.empty() : !bestmoveLine.empty();
            if (!answered && !probeDeadline.expired()) {
                return false;
            }

            if (!set2) {
                notationProbe = NotationProbe::charSet2;
                sendCharsetProbe(probe_fen_set2);
                return false;
            }

            /// Neither spelling was taken. Say so rather than recording a
            /// guess: a wrong charSet is not an error the engine reports, it is
            /// a board that quietly loads with the wrong pieces.
            std::cout << "  pieces: could not tell which letters this engine accepts;"
                      << " keeping n/b" << std::endl;
            probeCapturing.store(false, std::memory_order_relaxed);
            notationProbe = NotationProbe::done;
            return true;
        }

        default:
            return true;
    }
}

#endif

void JsonEngine::completed(Config* config)
{
    if (engine) {
        engine->stop();
        engine->quit();
        engine->deattach();
        engine->setState(PlayerState::stopped);
        engine->kill();
        engine->tickWork();
        engine = nullptr;
    }

    jsonstate = JsonEngineState::done;
    finishing.arm(finishing_period);

    (taskComplete)(config);
}

/// 20ms 1000/20 = 50
void JsonEngine::tickWork()
{
    if (jsonstate == JsonEngineState::done || !engine) {
        return;
    }

    if (needKickstart) {
        needKickstart = false;
        engine->setState(PlayerState::none);
        engine->kickStart();
        return;
    }

    engine->tickWork();


    auto st = engine->getState();
    if (st == PlayerState::stopped) {
        /// Auto detect: a program that answered "uci" as a WinBoard engine does and then ended
        /// (Anubis 3.06 exits on any first command but "xboard") is tried as WinBoard; any other
        /// program that ends is not an engine
        if (!(originalProtocol == Protocol::none && config.protocol == Protocol::uci && wbAnswerSeen.load())) {
            return completed(nullptr);
        }
        tryNextProtocol();
        return;
    }

    /// a WinBoard engine with feature ping=1 answers the ping sent after `feature done=1` at once, and that pong moves
    /// it from ready to playing (WbEngine::parseLine) -- usually before this 20 ms tick has seen
    /// `ready`, so playing counts as ready too.
    if (st == PlayerState::ready || st == PlayerState::playing) {
        if (engine->correctCmdCnt == 0) { /// hm, wait for a pong (in case of wb)
            return;
        }

        /// Hack for Lc0 to add special option to turn on/off stats mode
        if (config.protocol == Protocol::uci && engine->config.getOption("WeightsFile")
            && engine->config.getOption("VerboseMoveStats") && !engine->config.getOption("LogLiveStats")) {
            Option option(OptionType::check, "LogLiveStats");
            option.defaultChecked = false;
            engine->config.appendOption(option);
        }

#ifdef _XIANGQI_
        /// Ask the engine how it names squares before accepting it. Only the
        /// move-based protocols; WinBoard engines are driven differently.
        if (banksia::isXqFamily(banksia::chessVariant)
            && (config.protocol == Protocol::uci || config.protocol == Protocol::ucci)
            && notationProbe != NotationProbe::done) {
            if (!probeNotation()) {
                return;
            }
        }
#endif

        completed(&engine->config);
        return;
    }

    /// Auto detect, probed as UCI: it answered as a WinBoard engine (observeWbAnswer), try that now
    const bool wbAnswer = originalProtocol == Protocol::none && config.protocol == Protocol::uci
                          && engine->correctCmdCnt == 0 && wbAnswerSeen.load();

    if (!wbAnswer && !testDeadline.expired()) {
        return;
    }


    if (!wbAnswer && tryNum > 0 && engine->correctCmdCnt > 2) {
        tryNum--;
        testDeadline.arm(test_period);
        return;
    }

    /// Still running and no answer yet: most likely an engine loading big networks while others
    /// do the same. One more period before
    /// trying another protocol. A program that exits, or answers, is not delayed
    if (!wbAnswer && !silentExtended && engine->correctCmdCnt == 0) { /// a stopped engine was handled above
        silentExtended = true;
        testDeadline.arm(test_period);
        return;
    }

    if (originalProtocol != Protocol::none || config.protocol == Protocol::wb) {
        completed(nullptr);
        return;
    }

    tryNextProtocol();
}

/// The probe as one protocol has failed: start the program again as the next one (UCI -> WinBoard;
/// xiangqi: UCCI -> UCI)
void JsonEngine::tryNextProtocol()
{

    if (engine) {
        engine->stop();
        engine->quit();
        engine = nullptr;
    }


#ifdef _BANKSIA_
    config.protocol = Protocol::wb;
#else
    config.protocol = config.protocol == Protocol::ucci ? Protocol::uci : Protocol::wb;
#endif
    setupEngine();
    needKickstart = true;

    testDeadline.arm(test_period);
    tryNum = 3;
}
