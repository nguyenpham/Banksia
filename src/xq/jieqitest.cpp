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

#include "jieqitest.h"

#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "base/rng.h"
#include "jieqiboard.h"
#include "game/game.h"
#include "base/comm.h"

namespace banksia {

    namespace {

        int failures = 0;

        void check(bool ok, const std::string& what)
        {
            if (!ok) {
                std::cout << "  FAIL " << what << std::endl;
                failures++;
            }
        }

        static auto& startFen() // built on first use, not at load time (clazy non-pod-global-static)
        {
            static const std::string v = "xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/XXXXKXXXX w - - 0 1";
            return v;
        }

        /// Red's left-hand pawn, e.g. a3a4 in the 0-9 numbering: a covered man
        /// on a pawn's square, so a one-step advance is legal whatever it turns
        /// out to be.
        const int pawnFrom = 9 * 6 + 0;
        const int pawnDest = 9 * 5 + 0;

        std::string typeName(int t)
        {
            static const char* names[] = { "empty",  "king",   "advisor", "elephant", "rook",
                                           "cannon", "horse",  "pawn",    "cover" };
            return (t >= 0 && t <= 8) ? names[t] : "?";
        }

        /// A covered man's identity is drawn, not chosen, and the draw is
        /// weighted by what is left in the bag. From the start position every
        /// side has {A2 E2 R2 C2 H2 P5}, so a pawn should come up 5/15 of the
        /// time and everything else 2/15.
        void testRevealDistribution()
        {
            const int trials = 30000;
            std::map<int, int> tally;

            seedRng(12345);

            for (auto i = 0; i < trials; i++) {
                JieqiBoard board;
                board.newGame(startFen());
                check(board._checkMake(pawnFrom, pawnDest, EMPTY),
                      "a covered pawn's advance should be legal");
                tally[board.getLastHist().move.promotion]++;
            }

            check(tally.find(static_cast<int>(PieceTypeXq::king)) == tally.end(),
                  "a covered man must never reveal as a king");
            check(tally.find(EMPTY) == tally.end(), "every reveal must name a type");

            for (auto t = KING + 1; t < COVERXQ; t++) {
                auto expected = (t == PAWNXQ ? 5.0 : 2.0) / 15.0;
                auto got = double(tally[t]) / trials;
                /// 30k trials puts the standard error near 0.002; 0.01 is a
                /// wide margin that still fails loudly if the weighting is
                /// wrong (uniform-over-six would give 0.167 for every type).
                check(std::fabs(got - expected) < 0.01,
                      "reveal rate for " + typeName(t) + " was " + std::to_string(got)
                              + ", expected " + std::to_string(expected));
            }
        }

        /// The engine does not choose. Asking for a chariot 200 times must not
        /// produce 200 chariots -- the board draws, and a supplied type is only
        /// honoured on the replay path where it is a record, not a request.
        void testEngineCannotChoose()
        {
            seedRng(999);

            int chariots = 0;
            const int trials = 200;
            for (auto i = 0; i < trials; i++) {
                JieqiBoard board;
                board.newGame(startFen());
                /// EMPTY is what Game::make() passes for jieqi, having dropped
                /// whatever the engine claimed.
                board._checkMake(pawnFrom, pawnDest, EMPTY);
                if (board.getLastHist().move.promotion == ROOKXQ) {
                    chariots++;
                }
            }
            check(chariots > 0 && chariots < trials,
                  "reveals should vary, got " + std::to_string(chariots) + " chariots of "
                          + std::to_string(trials));
        }

        /// A supplied revelation is honoured, which is what lets a recorded
        /// game be replayed move for move.
        void testSuppliedRevelationIsHonoured()
        {
            for (auto t = KING + 1; t < COVERXQ; t++) {
                JieqiBoard board;
                board.newGame(startFen());
                check(board._checkMake(pawnFrom, pawnDest, t),
                      "replaying a reveal as " + typeName(t) + " should be legal");
                check(board.getLastHist().move.promotion == t,
                      "replay must reproduce the recorded reveal " + typeName(t));
            }
        }

        /// A revelation that is not in the bag must be refused. This is what
        /// the promotion match in _checkMake() is for: the loop only proves the
        /// from/dest pair is playable, while the move actually made is built
        /// from the caller's promotion, so without the match a supplied type
        /// nobody has left would be accepted and put on the board.
        void testRevelationOutsideTheBagIsRefused()
        {
            /// Red's back rank with two chariots already face up, so Red's bag
            /// holds no chariot at all.
            const std::string twoRooksOut
                    = "xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/RRXXKXXXX w - - 0 1";

            JieqiBoard board;
            check(board.newGame(twoRooksOut), "the two-chariots-revealed position should load");
            check(board.availableRevelationCount(ROOKXQ, Side::white) == 0,
                  "no chariots should be left in Red's bag");

            check(!board._checkMake(pawnFrom, pawnDest, ROOKXQ),
                  "revealing a third chariot must be refused");

            /// A type still in the bag is of course fine from the same position.
            JieqiBoard other;
            other.newGame(twoRooksOut);
            check(other._checkMake(pawnFrom, pawnDest, CANNON),
                  "revealing a cannon should still be allowed");
            check(other.getLastHist().move.promotion == CANNON,
                  "the cannon should be what landed on the board");

            /// The case that catches counting only the board: one chariot face
            /// up, the other revealed earlier and since captured. Two are
            /// spent, so the bag is empty -- but a check that looks only at
            /// what is standing sees one and lets a third through.
            const std::string oneOutOneLost
                    /// one man short on the back rank -- the captured chariot
                    = "xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/RXXXKXXX1[R1] w - - 0 1";

            JieqiBoard third;
            check(third.newGame(oneOutOneLost), "the chariot-lost position should load");
            check(third.pieceCount[static_cast<int>(Side::white)][ROOKXQ] == 1,
                  "one chariot should be standing");
            check(third.capturedCount[static_cast<int>(Side::white)][ROOKXQ] == 1,
                  "one chariot should be recorded as captured");
            check(third.availableRevelationCount(ROOKXQ, Side::white) == 0,
                  "both chariots are spent, so the bag holds none");
            check(!third._checkMake(pawnFrom, pawnDest, ROOKXQ),
                  "a chariot revealed and then captured must not free its slot");
        }

        /// The bag is the initial complement less what has been revealed,
        /// whether it is still on the board or has since been captured.
        /// Counting only the board would let a type come back after a loss.
        void testBagCountsCapturedRevealedPieces()
        {
            JieqiBoard board;
            board.newGame(startFen());

            auto sd = static_cast<int>(Side::white);

            check(board.availableRevelationCount(ROOKXQ, Side::white) == 2,
                  "two chariots should start in the bag");

            /// Two chariots revealed and still standing: none left.
            board.pieceCount[sd][ROOKXQ] = 2;
            check(board.availableRevelationCount(ROOKXQ, Side::white) == 0,
                  "no chariots left once both are revealed");

            /// One of them is then captured. It was face up when it was taken,
            /// so it stays spent -- the bag must not refill.
            board.pieceCount[sd][ROOKXQ] = 1;
            board.capturedCount[sd][ROOKXQ] = 1;
            check(board.availableRevelationCount(ROOKXQ, Side::white) == 0,
                  "a revealed chariot that was captured must not free its slot");

            check(!board.isValidPromotion(ROOKXQ, Side::white),
                  "isValidPromotion must agree with the bag");
        }

        /// A revealing move written out has to parse back to the same move,
        /// in both rank numberings. The suffix sits right after the two
        /// squares, and "a10" is three characters where "a9" is two.
        void testMoveStringRoundTrip()
        {
            for (auto rankFrom1 : { false, true }) {
                MoveFormat mf;
                mf.rankFrom1 = rankFrom1;
                const std::string which = rankFrom1 ? " (ranks 1-10)" : " (ranks 0-9)";

                for (auto t = KING + 1; t < COVERXQ; t++) {
                    JieqiBoard board;
                    board.newGame(startFen());
                    board._checkMake(pawnFrom, pawnDest, t);

                    auto hist = board.getLastHist();
                    auto s = board.moveString_coordinate(Move(hist.move.from, hist.move.dest,
                                                              hist.move.promotion),
                                                         mf);
                    auto back = XqBoard::xqMoveFromCoordiateString(s, mf);

                    check(back.from == hist.move.from && back.dest == hist.move.dest,
                          "squares of '" + s + "' should round-trip" + which);
                    check(back.promotion == t,
                          "'" + s + "' should read back as " + typeName(t) + which);
                }

                /// The top rank is the case the offsets have to get right.
                JieqiBoard board;
                board.newGame(startFen());
                auto s = board.moveString_coordinate(Move(0, 9, EMPTY), mf);
                auto back = XqBoard::xqMoveFromCoordiateString(s, mf);
                check(back.from == 0 && back.dest == 9,
                      "a move off the top rank, '" + s + "', should round-trip" + which);
            }
        }

        /// Same seed, same reveals. This is what makes a jieqi game replayable.
        void testSeedReproducesReveals()
        {
            std::vector<int> first, second;

            for (auto pass = 0; pass < 2; pass++) {
                seedRng(4242);
                auto& out = pass == 0 ? first : second;
                for (auto i = 0; i < 50; i++) {
                    JieqiBoard board;
                    board.newGame(startFen());
                    board._checkMake(pawnFrom, pawnDest, EMPTY);
                    out.push_back(board.getLastHist().move.promotion);
                }
            }

            check(first == second, "the same seed must produce the same reveals");
        }

        /// The shuffle: every covered man's identity decided once, at the start.
        ///
        /// Two boards seeded alike must agree square for square, and a man
        /// revealed must turn out to be what the shuffle said. That is what
        /// makes the two games of a paired match share a hidden board rather
        /// than merely a stream of random numbers -- the games diverge at the
        /// first move, so the stream alone was worth about 4%.
        void testAssignedRevealsAreShuffledOnce()
        {
            JieqiBoard a, b;
            a.newGame(startFen());
            b.newGame(startFen());

            a.seedRevealRng(12345);
            b.seedRevealRng(12345);
            a.assignReveals();
            b.assignReveals();

            check(a.revealAssigned && b.revealAssigned, "both boards should be assigned");

            auto covered = 0, agree = 0;
            for (auto i = 0; i < 90; i++) {
                if (a.revealAssign[i] == EMPTY) continue;
                covered++;
                if (a.revealAssign[i] == b.revealAssign[i]) agree++;
            }
            check(covered == 30, "thirty covered men at the start, got " + std::to_string(covered));
            check(agree == covered, "the same seed must give the same shuffle");

            /// A different seed should give a different shuffle -- not proof,
            /// but it catches an assignment that ignores the generator.
            JieqiBoard c;
            c.newGame(startFen());
            c.seedRevealRng(999);
            c.assignReveals();
            auto differs = 0;
            for (auto i = 0; i < 90; i++) {
                if (a.revealAssign[i] != c.revealAssign[i]) differs++;
            }
            check(differs > 0, "a different seed should give a different shuffle");

            /// Each side's assignment is its own complement: 2 advisors,
            /// 2 elephants, 2 chariots, 2 cannons, 2 horses, 5 pawns.
            for (auto sd = 0; sd < 2; sd++) {
                int cnt[COVERXQ + 1] = {};
                for (auto i = 0; i < 90; i++) {
                    if (a.revealAssign[i] == EMPTY) continue;
                    if (static_cast<int>(a._getPiece(i).side) != sd) continue;
                    cnt[a.revealAssign[i]]++;
                }
                for (auto t = KING + 1; t < COVERXQ; t++) {
                    auto want = t == PAWNXQ ? 5 : 2;
                    check(cnt[t] == want,
                          "side " + std::to_string(sd) + " should hold " + std::to_string(want)
                                  + " " + typeName(t) + ", got " + std::to_string(cnt[t]));
                }
            }

            /// And revealing a man gives what the shuffle said it would.
            auto want = a.revealAssign[pawnFrom];
            check(want != EMPTY, "the pawn square should be assigned");
            check(a._checkMake(pawnFrom, pawnDest, EMPTY), "the advance should be legal");
            check(a.getLastHist().move.promotion == want,
                  "the revealed type should be the one the shuffle assigned");
        }

        /// The tournament's `variant` setting has to reach the board.
        ///
        /// This checks the two ends: that a jieqi variant builds a JieqiBoard,
        /// and that the board it builds starts from jieqi's position and not
        /// xiangqi's. It cannot check the json plumbing from here, which is
        /// why tests/run-tests.sh also plays a jieqi game and reads the PGN.
        void testVariantReachesTheBoard()
        {
            auto* board = Game::createBoard(ChessVariant::jieqi);
            check(board != nullptr, "a jieqi variant should build a board");

            if (board) {
                check(board->variant == ChessVariant::jieqi,
                      "the board built for jieqi should say it is jieqi");

                board->newGame(getOriginFen(ChessVariant::jieqi));
                check(board->getFen(false, false).find('x') != std::string::npos,
                      "jieqi's origin position should have covered men in it");
                delete board;
            }

            auto* xq = Game::createBoard(ChessVariant::xq);
            check(xq != nullptr && xq->variant == ChessVariant::xq,
                  "a xiangqi variant should still build a xiangqi board");
            delete xq;

            check(getOriginFen(ChessVariant::jieqi) != getOriginFen(ChessVariant::xq),
                  "the two variants must not share a start position");
        }

        /// Play a whole game's worth of moves and check the bag never goes
        /// negative, never over-reveals a type, and always sums to what is
        /// left unrevealed.
        void testBagInvariantsOverAGame()
        {
            seedRng(7);

            for (auto game = 0; game < 40; game++) {
                JieqiBoard board;
                board.newGame(startFen());

                for (auto ply = 0; ply < 120; ply++) {
                    /// _gen() is pseudo-legal and will happily offer a move
                    /// that captures the enemy general. Playing one leaves a
                    /// board with no king, which findKing() answers with -1 and
                    /// everything downstream then indexes with. A real game
                    /// ends before that, so drop those here.
                    std::vector<MoveFull> moves;
                    for (auto&& m : board._gen(board.side)) {
                        if (board._getPiece(m.dest).type != KING) {
                            moves.push_back(m);
                        }
                    }
                    if (moves.empty()) {
                        break;
                    }
                    auto& m = moves[rngIndex(moves.size())];
                    if (!board._checkMake(m.from, m.dest, EMPTY)) {
                        continue;
                    }

                    for (auto s : { Side::black, Side::white }) {
                        auto sd = static_cast<int>(s);
                        int revealed = 0;
                        for (auto t = KING + 1; t < COVERXQ; t++) {
                            auto left = board.availableRevelationCount(t, s);
                            check(left >= 0, "the bag must never go negative");
                            auto spent = board.pieceCount[sd][t] + board.capturedCount[sd][t];
                            check(spent <= (t == PAWNXQ ? 5 : 2),
                                  "more " + typeName(t) + "s revealed than exist");
                            revealed += spent;
                        }
                        check(revealed <= 15, "more than fifteen men revealed");
                        check(board.pieceCount[sd][COVERXQ] >= 0, "covered count went negative");
                    }

                }
            }
        }

        /// XqChaseJudge::evaluate() needs a working copy of the board to undo
        /// and replay moves on while it walks a repetition. That copy has to
        /// be the SAME derived type as the board being judged -- a JieqiBoard
        /// for a jieqi game -- because _make()/_takeBack() are virtual and
        /// only JieqiBoard's override resolves a reveal (a plain XqBoard's
        /// _make() has no case for a COVERXQ piece, so the square it moves to
        /// stays "cover" forever instead of becoming whatever it revealed
        /// as). This shows that against a sliced XqBoard clone, then checks
        /// cloning through Game::createBoard() (which reads board.variant)
        /// plus the unlocked _clone(), exactly what XqChaseJudge::evaluate() does.
        ///
        /// (Game::cloneBoardFrom() would pick the right type too, but through
        /// the locked clone()/dataMutex -- fine here, but not inside
        /// evaluate(), which runs from board.rule() while already holding
        /// board's own dataMutex; locking it again there deadlocks.)
        void testChaseJudgeCloneReplaysReveal()
        {
            JieqiBoard board;
            board.newGame(startFen());
            check(board._checkMake(pawnFrom, pawnDest, ROOKXQ),
                  "setting up the reveal should succeed");
            check(board._getPiece(pawnDest).type == ROOKXQ,
                  "the real JieqiBoard should show the revealed chariot");

            auto histMove = board.getLastHist().move;

            /// The bug: a plain XqBoard clone can't replay a reveal.
            {
                XqBoard slicedBoard;
                slicedBoard._clone(&board);
                slicedBoard._takeBack();
                Hist hist;
                slicedBoard._make(histMove, hist);
                check(slicedBoard._getPiece(pawnDest).type == COVERXQ,
                      "a plain XqBoard clone should reproduce the bug (still 'cover')");
            }

            /// Cloning as the board's own derived type replays the reveal
            /// correctly.
            {
                std::unique_ptr<BoardCore> cloned(Game::createBoard(board.variant));
                check(dynamic_cast<JieqiBoard*>(cloned.get()) != nullptr,
                      "cloning a jieqi board should yield a JieqiBoard");
                auto& properBoard = *static_cast<XqBoard*>(cloned.get());
                properBoard._clone(&board);
                properBoard._takeBack();
                Hist hist;
                properBoard._make(histMove, hist);
                check(properBoard._getPiece(pawnDest).type == ROOKXQ,
                      "cloning as the real derived type should replay the reveal correctly");
            }
        }

        /// End-to-end: board.rule() on a JieqiBoard, with a genuine
        /// repetition, going through the real call chain -- BoardCore::rule()
        /// holding board's own dataMutex, into XqBoard::ruleRepetition(),
        /// into XqChaseJudge::evaluate(). This is what the previous test's
        /// pieces are unit-tested out of context from, and it is also what
        /// caught a second bug the unit test could not: evaluate() cloning
        /// through Game::cloneBoardFrom()'s locked clone() deadlocked here,
        /// self-locking board's already-held dataMutex, even though the
        /// clone type itself was correct. If this test hangs, that is what
        /// came back.
        void testChaseJudgeOnRealJieqiRepetition()
        {
            JieqiBoard board;
            board.newGame(startFen());
            board.repetitionThreatHold = 1;

            /// Reveal one pawn on each side as a chariot, then shuffle each
            /// chariot one square and back, twice -- a plain repetition with
            /// nothing attacking anything, so the expected ruling is a draw
            /// and the point of the test is that ruling arrives at all.
            const int blackPawnFrom = 9 * 3 + 0, blackPawnDest = 9 * 4 + 0;

            check(board._checkMake(pawnFrom, pawnDest, ROOKXQ), "white reveal should succeed");
            check(board._checkMake(blackPawnFrom, blackPawnDest, ROOKXQ), "black reveal should succeed");

            for (auto i = 0; i < 2; i++) {
                check(board._checkMake(pawnDest, pawnFrom, EMPTY), "white chariot back");
                check(board._checkMake(blackPawnDest, blackPawnFrom, EMPTY), "black chariot back");
                check(board._checkMake(pawnFrom, pawnDest, EMPTY), "white chariot forward");
                check(board._checkMake(blackPawnFrom, blackPawnDest, EMPTY), "black chariot forward");
            }

            auto result = board.rule();
            check(!result.isNone(), "a repeated, attack-free shuffle should be ruled, not left undecided");
            check(result.result == ResultType::draw,
                  "a repetition with nothing attacking anything should be a draw, got "
                          + std::to_string(static_cast<int>(result.result)));
        }


        /// A covered man taken is not written in the FEN's [...] list (never seen), so a FEN read
        /// back counts the missing men as covered men taken (setupCapturedCount()); isValid() wants
        /// on board + taken = 16.
        void testFenAfterCoveredCapture()
        {
            const int W = static_cast<int>(Side::white), B = static_cast<int>(Side::black);

            /// played: the covered man on Red's cannon point b2 jumps the screen on b7 and takes
            /// the covered man on b9; the FEN written must read back as a valid position
            JieqiBoard board;
            board.newGame(startFen());
            check(board._checkMake(9 * 7 + 1, 9 * 0 + 1, CANNON), "b2 takes the covered man on b9");
            check(board.capturedCount[B][COVERXQ] == 1, "the board counts one covered man taken");
            auto fen = board.getFen(false, false);
            JieqiBoard again;
            check(again.newGame(fen) && again.isValid(), "the FEN after a covered capture is valid: " + fen);
            check(again.capturedCount[B][COVERXQ] == 1 && again.capturedCount[W][COVERXQ] == 0,
                  "read back: one black covered man taken, no red one");

            /// a real game (Club Xiangqi, both players 2800+): two red and three black covered men
            /// taken, four revealed men of each side listed
            const std::string midgame
                    = "2xxk3x/4a4/7x1/3Cp1B2/br7/4N1P2/9/4P3A/4P4/X3KA3[B1R1C1N1r1c2p1] b - - 0 21";
            JieqiBoard game;
            check(game.newGame(midgame) && game.isValid(), "the middle-game jieqi FEN is valid");
            check(game.capturedCount[W][COVERXQ] == 2 && game.capturedCount[B][COVERXQ] == 3,
                  "two red and three black covered men taken");
            check(game.capturedCount[W][ROOKXQ] == 1 && game.capturedCount[B][CANNON] == 2,
                  "the listed men taken are kept");

            /// the variant detector reads the placement only, not the men taken (it counted
            /// "[B1R1…]" as squares and found no board)
            const auto theSet = BoardCore::detectVariantFromFENString(midgame);
            check(theSet.count(ChessVariant::jieqi) == 1,
                  "a jieqi FEN with men taken is detected as jieqi (got " + std::to_string(theSet.size()) + " variants)");
        }

        /// A covered man's move handed over without what it reveals (a move made up by a tool, not one of the
        /// game's, whose revelation is drawn): refused, the board unchanged. _make() asserted on it, and in
        /// Release the man became one of no type
        void testMoveWithoutRevelationIsRefused()
        {
            JieqiBoard board;
            check(board.newGame(""), "the jieqi start position should load");
            const auto fen = board.getFen();
            Hist hist;
            hist.move = MoveFull(board._getPiece(pawnFrom), pawnFrom, pawnDest, EMPTY);
            check(!board.checkMake(hist, false), "a covered man's move without its revelation must be refused");
            check(board.getFen() == fen && board.isValid(), "the refused move must leave the board as it was");
            hist.move.promotion = CANNON;
            check(board.checkMake(hist, false), "the same move with its revelation is made");
        }
    } // namespace

    int runJieqiSelfTests()
    {
        failures = 0;

        std::cout << "Jieqi board self-tests" << std::endl;
        testRevealDistribution();
        testEngineCannotChoose();
        testSuppliedRevelationIsHonoured();
        testRevelationOutsideTheBagIsRefused();
        testBagCountsCapturedRevealedPieces();
        testMoveStringRoundTrip();
        testSeedReproducesReveals();
        testVariantReachesTheBoard();
        testAssignedRevealsAreShuffledOnce();
        testBagInvariantsOverAGame();
        testChaseJudgeCloneReplaysReveal();
        testChaseJudgeOnRealJieqiRepetition();
        testFenAfterCoveredCapture();
        testMoveWithoutRevelationIsRefused();

        if (failures == 0) {
            std::cout << "All jieqi board self-tests passed." << std::endl;
        } else {
            std::cout << failures << " jieqi board self-test(s) FAILED." << std::endl;
        }
        return failures;
    }

} // namespace banksia
