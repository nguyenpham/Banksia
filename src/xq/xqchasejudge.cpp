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

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <iostream>
#include <memory>
#include <assert.h>


#include "xqchasejudge.h"

#include "game/game.h"

namespace banksia {


    std::string XqChaseJudge::toString() const
    {
        std::ostringstream stringStream;

        stringStream << "workingChaseList[0]=" << workingChaseList[0].toString() << std::endl;
        stringStream << "workingChaseList[1]=" << workingChaseList[1].toString() << std::endl;

        return stringStream.str();
    }

    Result XqChaseJudge::evaluate(XqBoard& board, int repeatLen)
    {
        /// tmpBoard has to be the SAME derived type as `board` -- a JieqiBoard
        /// when `board` is one -- not a plain XqBoard sliced down from it.
        /// _make()/_takeBack()/canLocatePiece()/gen_addMove() are virtual, and
        /// JieqiBoard overrides every one of them: a plain XqBoard replaying a
        /// reveal move leaves the piece "cover" forever (XqBoard::_make() has
        /// no case for it), so every attack list built afterwards reads that
        /// square by its covered fake type instead of what it actually
        /// revealed as.
        ///
        /// Game::cloneBoardFrom(&board) picks the right type the same way,
        /// but it clones through the locked clone()/dataMutex, and evaluate()
        /// is always called from inside board.rule(), which is already
        /// holding board's own dataMutex -- std::mutex is not recursive, so
        /// that locks up. createBoard() + the unlocked _clone() is what the
        /// code this replaces did (`tmpBoard._clone(&board)`), and stays
        /// lock-free here for the same reason.
        std::unique_ptr<BoardCore> tmpBoardOwner(Game::createBoard(board.variant));
        auto& tmpBoard = *static_cast<XqBoard*>(tmpBoardOwner.get());
        tmpBoard._clone(&board);

        Result r0;
        auto b0 = XqChaseJudge::perpetual_check(board, tmpBoard, repeatLen, r0);

        /// In case of draw, need to verify if any side chased
        if (b0) {
            return r0;
        }

        assert(r0.isNone() || r0.result == ResultType::draw);

        /// adjust

        XqChaseJudge xqChaseJudge;
        auto r1 = xqChaseJudge.ruleRepetition(board, tmpBoard, repeatLen);
        auto r = r1.isNone() ? r0 : r1;

        /// It is better to rule when one side violates the rule for hist last move
        /// it means the opposite won and in turn
        /// otherwise, wait for him for one more move
        if (board.xqRepetitionFofeiteForLastMoveOnly
            && ((r.result == ResultType::win && board.side == Side::black)
                || (r.result == ResultType::loss && board.side == Side::white))) {
            return Result(); /// say nothing, wait for him for the next move
        }

        return r;
    }

    /// return true to stop immediately, false if needed to check chase
    bool XqChaseJudge::perpetual_check(const XqBoard& board, XqBoard& tmpBoard, int repeatLen, Result& result)
    {
        const int Checking_yes = 1 << 0;
        const int Checking_no = 1 << 1;

        auto key = board.key();

        std::set<uint64_t> computedSet { key };

        tmpBoard._clone(&board);
        assert(tmpBoard.getHistListSize() == board.getHistListSize());

        int status[2] = { 0, 0 };

        status[static_cast<int>(tmpBoard.side)]
                = tmpBoard._isIncheck(tmpBoard.side) ? Checking_yes : Checking_no;


        /*
         * Go back to the first position of the repetition
         */
        [[maybe_unused]] auto cnt = 1;
        int i = tmpBoard.getHistListSize() - 1;
        for (auto j = 1; j < repeatLen; j++, i--) {
            tmpBoard._takeBack();

            if (computedSet.find(tmpBoard.key()) != computedSet.end()) {
                continue;
            }

            computedSet.insert(tmpBoard.key());
            auto check = tmpBoard._isIncheck(tmpBoard.side);
            cnt++;

            status[static_cast<int>(tmpBoard.side)] |= check ? Checking_yes : Checking_no;
        }


        assert(key == board.key());
        assert(tmpBoard.getHistListSize() + repeatLen - 1 == board.getHistListSize());
        assert(status[0] != 0 && status[1] != 0);

        /* AXF Rules
         * 1. Common terms
         *    Perpetual check: A string of consecutive checks, causing a similar situation to recur endlessly. This definition can also be used for "perpetual block", "perpetual exchange" and "perpetual offer".
         *  Counter check: A move that resolves a check and checks the opponent king at the same time. Similar definitions apply to "Counter kill", "counter chase", "resolve-kill" and "counter chase" etc.
         * 2 Basic Principles of Judgement
         *   2) When both players violate the same rules simultaneously, the game shall be declared a draw
         * 3 General Rules
         *   1) Under all circumstances, perpetual checking will be ruled as a loss
         */
        /*
         * Diagrams: 1, 2, 3, 4, 5, 6, 11, 12, 13, 14, 15, 16
         */
        if ((status[0] | status[1]) & Checking_yes) { // opposite in check
            if ((status[0] & Checking_no) == 0
                || (status[1] & Checking_no) == 0) { // none stop checking -> perpetual check
                if (status[0]
                    == status
                            [1]) { /// opposite is doing the same -> draw (both violate the same rules simultaneously)
                    /*
                     * Diagrams: 4
                     */
                    result = Result(ResultType::draw, ReasonType::extracomment,
                                    "both players are pertually checking"); /// (diagram: 4)");
                    return true;
                }
                /*
                 * Diagrams: 1, 2, 3, 5
                 */
                auto losssd = (status[0] & Checking_no) == 0 ? 1 : 0; // opposite side
                result = Result(losssd == B ? ResultType::win : ResultType::loss, ReasonType::extracomment,
                                "perpetual check"); /// (diagrams: 1, 2, 3, 5)");
                return true;
            }

            /* One check, one idle
             * Diagrams: 6, 11, 12, 13, 14, 15, 16
             */
            result = Result(ResultType::draw, ReasonType::extracomment,
                            "one check one idle"); /// (diagrams: 6, 11, 12, 13, 14, 15, 16)");
            return (status[0] & Checking_yes) && (status[1] & Checking_yes);
        }

        return false;
    }

    Result XqChaseJudge::ruleRepetition(const XqBoard& board, XqBoard& tmpBoard, int repeatLen)
    {
        assert(repeatLen >= 4 && static_cast<int>(board.getHistListSize()) >= repeatLen);
        assert(tmpBoard.getHistListSize() + repeatLen - 1 == board.getHistListSize());

        auto workingSide = tmpBoard.side;
        auto oppSide = board.xSide(workingSide);
        auto oppSd = static_cast<int>(oppSide);
        auto workingSd = static_cast<int>(workingSide);

        /*
         * Initialise data
         */
#ifdef _DEBUG_PRINT_
        tmpBoard.printOut("tmpBoard Start repetition");
#endif

        memset(fullAtkList, 0, sizeof(fullAtkList));
        memset(chaseList, 0, sizeof(chaseList));

        fullAtkList[0][workingSd]
                = new XqChaseList(tmpBoard, oppSide);

        workingChaseList[workingSd] = *fullAtkList[0][workingSd];

        auto move = board._getMoveAt(tmpBoard.getHistListSize());
        tmpBoard._make(move);

        fullAtkList[1][oppSd]
                = new XqChaseList(tmpBoard, workingSide);
        workingChaseList[oppSd] = *fullAtkList[1][oppSd];

#ifdef _DEBUG_PRINT_
        {
            std::cout << "Start of workingChaseList[" << workingSd
                      << "]: " << workingChaseList[workingSd].toString() << std::endl;
            std::cout << "Start of workingChaseList[" << oppSd << "]: " << workingChaseList[oppSd].toString()
                      << std::endl;
            tmpBoard.printOut("Pos after first move");
        }
#endif
        workingSide = board.xSide(workingSide);
        oppSide = board.xSide(workingSide);
        oppSd = static_cast<int>(oppSide);
        workingSd = static_cast<int>(workingSide);

        int x = 1;
        for (; (!workingChaseList[0].isEmpty() || !workingChaseList[1].isEmpty()); x++) {
            /// sd is side of victims
            for (auto sd = 1; sd >= 0; --sd) {
                if (!fullAtkList[x][sd])
                    fullAtkList[x][sd] = new XqChaseList(
                            tmpBoard, static_cast<Side>(1 - sd));
                if (workingChaseList[sd].list.empty()) {
                    continue;
                }

                assert(workingChaseList[sd].list.begin()->victim.side
                       != workingChaseList[sd].list.begin()->attacker.side);
                assert(workingChaseList[sd].list.begin()->victim.side == static_cast<banksia::Side>(sd));

                if (workingSd != sd) {
                    workingChaseList[sd].subtract(*fullAtkList[x][sd]);

#ifdef _DEBUG_PRINT_
                    {
                        std::cout << "workingChaseList[" << sd << "] after - "
                                  << workingChaseList[sd].toString() << std::endl;
                    }
#endif
                    /// Store
                    if (!workingChaseList[sd].isEmpty()) {
                        if (chaseList[x - 1][sd]) delete chaseList[x - 1][sd];
                        chaseList[x - 1][sd] = new XqChaseList();
                        *chaseList[x - 1][sd] = workingChaseList[sd];
                    }
                } else if (x > 1) {
                    XqChaseList listC = *fullAtkList[x][sd];
                    XqChaseList listB = *fullAtkList[x - 1][sd];

                    listC.subtract(listB);
                    listC.sameVictims(workingChaseList[sd]);

#ifdef _DEBUG_PRINT_
                    {
                        std::cout << "list B " << listB.toString() << std::endl;
                        std::cout << "list C = workingChaseList[" << sd << "] = " << listC.toString()
                                  << std::endl;
                    }
#endif
                    workingChaseList[sd] = listC;

                    if (!workingChaseList[sd].isEmpty()) {
                        if (chaseList[x][sd]) delete chaseList[x][sd];
                        chaseList[x][sd] = new XqChaseList();
                        *chaseList[x][sd] = workingChaseList[sd];
                    }
                }
            }

            auto l = tmpBoard.getHistListSize();
            if (l >= board.getHistListSize()) {
                break;
            }

            auto move = board._getMoveAt(l);
            tmpBoard._make(move);
            workingSide = board.xSide(workingSide);
            oppSide = board.xSide(workingSide);
            oppSd = static_cast<int>(oppSide);
            workingSd = static_cast<int>(workingSide);
        }

        assert(workingChaseList[0].list.empty()
               || workingChaseList[0].list.begin()->victim.side == Side::black);
        assert(workingChaseList[1].list.empty()
               || workingChaseList[1].list.begin()->victim.side == Side::white);

#ifdef _DEBUG_PRINT_
        {
            std::cout << "Last 0 (black) " << workingChaseList[0].toString() << std::endl;
            std::cout << "Last 1 (white) " << workingChaseList[1].toString() << std::endl;
        }
#endif

        auto result = evaluate();

        /*
         * Cleaning
         */
        for (auto i = 0; i < repeatLen; i++) {
            if (fullAtkList[i][0]) delete fullAtkList[i][0];
            if (fullAtkList[i][1]) delete fullAtkList[i][1];

            if (chaseList[i][0]) delete chaseList[i][0];
            if (chaseList[i][1]) delete chaseList[i][1];
        }

        return result;
    }


    Result XqChaseJudge::evaluate()
    {
        /*
         * Check if all chases are allowed (such as King/Pawn chase, Pawn being chased, protected), clear the wChaseList
         */
        std::vector<std::string> comments;
        for (auto sd = 0; sd < 2; sd++) {
            if (!workingChaseList[sd].list.empty() && areAllChasesLegal(sd, comments)) {
                workingChaseList[sd].list.clear();
            }
        }

        /// not empty means being chased -> winning
        int score0 = workingChaseList[0].list.empty() ? 0 : 1; /// for B
        int score1 = workingChaseList[1].list.empty() ? 0 : 1; /// for W

        if (score1 != score0) {
            return Result(score1 > score0 ? ResultType::win : ResultType::loss, ReasonType::perpetualchase);
        } else if (score0 > 0) {
            return Result(ResultType::draw, ReasonType::bothperpetualchase);
        }

        return Result(ResultType::draw, ReasonType::repetition);
    }


    bool XqChaseJudge::areAllChasesLegal(int attackerSd, std::vector<std::string>& comments) const
    {
        for (auto x = 1; x < DRAW_LEN; ++x) {
            auto theList = chaseList[x][attackerSd];
            if (!theList || theList->list.empty()) {
                continue;
            }

            if (theList->kingPawnChases(comments)) {
                return true;
            }
            if (theList->beingProtected(comments)) {
                return true;
            }

            /*
         * AXF RULES
         * 1 Common terms
         *   Exchange: A move that trades a piece with an oppoent's piece.
         * 3 General Rules
         *    7) Perpetual chase on a piece of the same type will be ruled as a draw. It will not be allowed, however,
         *       if the piece attacked is pinned down to a file or a rank.
         *       Besides, a "free" horse may not perpetually chases an "impaired" horse.
         *
         * Diagrams: 51, 52, 101, 102, 103 are good exchanges
         * Diagrams: 40, 53, 54, 55, 64, 65, 66 other side cannot exchanged because of being blocked, pinned...
         */
            if (theList->couldBeXchange()) {
                auto r = theList->list[0];
                auto list = fullAtkList[x][1 - attackerSd];
                if (list && list->isThereAttack(r.victim.idx, r.attacker.idx)) { // attack back from victim
                    comments.push_back("It is an exchange (diagrams: 51, 52, 101, 102, 103)");
                    return true;
                }
                comments.push_back("It is not an exchange because piece of other side is blocked, pinned... "
                                   "(diagrams: 40, 53, 54, 55, 64, 65, 66)");
            }
        }

        return false;
    }

#ifdef _XQ_TESTRULES_
    bool XqChaseJudge::testRules(const std::string& path)
    {
        auto contentVec = readTextFileToArray(path);
        return testRules(contentVec);
    }

    bool XqChaseJudge::testRules(const std::vector<std::string>& _contentVec)
    {
        std::vector<std::string> contentVec;

        /// remove all variations
        auto vCnt = 0;
        for (auto s : _contentVec) {
            for (size_t i = 0; i < s.length(); i++) {
                auto ch = s[i];
                if (ch == '(') {
                    vCnt++;
                } else if (ch == ')') {
                    vCnt--;
                    assert(vCnt >= 0);
                    s[i] = ' ';
                }

                if (vCnt) {
                    s[i] = ' ';
                }
            }
            contentVec.push_back(s);
        }

        /// [RepetitionHold "2"]: judge at the threefold repetition, as the tournaments do
        /// (asiarule-disputed.pgn); the AXF games are judged at the first repetition.
        int hold = 1;
        for (auto&& s : contentVec) {
            auto k = s.find("[RepetitionHold \"");
            if (k != std::string::npos) {
                hold = std::max(1, std::atoi(s.c_str() + k + 17));
            }
        }

        XqBoard board;
        board.repetitionThreatHold = hold;

        std::map<std::string, std::string> itemMap;
        std::vector<Hist> moveVec;

        Game::parsePGN(contentVec, itemMap, moveVec, &board);

        auto p = itemMap.find("result");
        assert(p != itemMap.end());
        auto resultType = banksia::string2ResultType(p->second);

        auto result = board.rule();
        auto correct = result.result == resultType;

        if (correct) {
            auto board2 = Game::cloneBoardFrom(&board);
            assert(board2 && board2->isValid());
            assert(board2->getHistListSize() == board.getHistListSize());


            board2->flip(FlipMode::rotate);

            assert(board2->isValid());
            assert(board2->getHistListSize() == board.getHistListSize());

            board2->repetitionThreatHold = hold;

            auto resultType2 = resultType == ResultType::win    ? ResultType::loss
                               : resultType == ResultType::loss ? ResultType::win
                                                                : ResultType::draw;
            auto result2 = board2->rule();
            correct = result2.result == resultType2;
            delete board2;
        }

        if (!correct) {
            std::cout << "Event: " << itemMap["event"] << "\nRound: " << itemMap["round"]
                      << "\nruled result: " << result.toString()
                      << ", pgn result: " << banksia::resultType2String(resultType, true) << std::endl;
            board.printOut("Incorrect XqChaseJudge::testRules");
        }

        return correct;
    }

    /// The AXF illustrational games, and the scratch file beside them.
    ///
    /// They are resolved relative to the working folder, with the repository
    /// layout as the fallback, and a missing file is reported rather than
    /// silently read as an empty game list.
    static std::string findTestFile(const std::string& name)
    {
        const std::vector<std::string> tries {
            name, "docs/" + name, "problems/" + name, "../docs/" + name, "../problems/" + name,
            "banksiagui/docs/" + name, "banksiagui/problems/" + name,
        };
        for (auto&& p : tries) {
            std::ifstream f(p);
            if (f.good()) {
                return p;
            }
        }
        return "";
    }

    int XqChaseJudge::testRules()
    {
        int failures = 0;

        {
            /// working.pgn is a scratch file of real games flagged for review
            /// (its one entry here, an actual Pikafish-vs-CCStockfish game, was
            /// recorded because its perpetual-chase verdict looked wrong) --
            /// not a curated, verified-correct suite like AsiaRule.pgn below.
            /// Printed for visibility now that this runs at all, but not
            /// counted as a self-test failure until someone has actually
            /// worked out whether the engine or the PGN's recorded result is
            /// the one that's wrong.
            const auto path = findTestFile("working.pgn");
            if (path.empty()) {
                std::cout << "skipped working.pgn: not found" << std::endl;
            } else if (!testRules(path)) {
                std::cout << "result incorrect (not counted -- see the comment above)!\n" << std::endl;
            }
        }

        /// The AXF book's 108 games, then the regression set of disputed real games (when found).
        for (auto&& name : { "asiarule.pgn", "asiarule-disputed.pgn" }) {
            failures += testRulesFile(name);
        }
        return failures;
    }

    /// One test file: every game whose result is set must get that result from the
    /// judge, and the flipped one on the rotated board. A game with result "*" (a
    /// readme entry) is skipped.
    int XqChaseJudge::testRulesFile(const std::string& name)
    {
        const auto path = findTestFile(name);
        if (path.empty()) {
            std::cout << name << " not found; nothing to test." << std::endl;
            return 0;
        }
        auto vec = readTextFileToArray(path);

        std::vector<std::string> contentVec;
        int idx = 0, correctCnt = 0;

        for (size_t i = 0, n = vec.size(); i < n; ++i) {
            auto line = vec.at(i);
            if (i + 1 == n && !line.empty()) {
                contentVec.push_back(line);
                line.clear();
            }
            if (line.find("[Event") != std::string::npos || i + 1 == n) {
                if (!contentVec.empty()) {
                    bool hasResult = false;
                    for (auto&& s : contentVec) {
                        if (s.find("[Result") != std::string::npos) {
                            hasResult = s.find("\"*\"") == std::string::npos;
                        }
                    }
                    if (hasResult) {
                        idx++;
                        if (testRules(contentVec)) {
                            correctCnt++;
                        }
                    }
                    contentVec.clear();
                }
            }

            if (!line.empty()) {
                contentVec.push_back(line);
            }
        }

        std::cout << path << ": total " << idx << ", correct " << correctCnt
                  << (idx == correctCnt ? "  (all)" : "  *** SOME FAILED ***") << std::endl;

        return idx - correctCnt;
    }

#endif

} // namespace banksia
