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

#include "xqchaselist.h"
#include <sstream>
#include <iostream>
#include <assert.h>


namespace banksia {

    /*
 * ignoreSubverstProtection is used to run the special code to solve game diagrams 39, 40, 41 and 61
 * However it makes the game diagram 108 be failed
 */
    bool XqChaseList::ignoreSubverstProtection = true; //false;

    /*
 * Build the chase list for the given board and side
 */
    void XqChaseList::build(XqBoard& board, Side side)
    {
        /// Generate all capture moves only
        std::vector<MoveFull> moveList;
        board.gen(moveList, side);

        auto xside = BoardCore::xSide(side);
        auto incheck = board._isIncheck(side);

        for (auto&& move : moveList) {
            auto victim = board._getPiece(move.dest);
            if (victim.isEmpty()) {
                continue;
            }
            if (victim.type == KING) {
                list.clear();
                break;
            }

            /// allow to chase pawn at home
            if (victim.type == PAWNXQ
                && ((victim.side == Side::white && move.dest >= 45)
                    || (victim.side == Side::black && move.dest < 45))) {
                continue;
            }

            assert(victim.side == xside);

            /// Make a caputure
            Hist hist;
            board._make(move, hist);

            /// Make sure if the capture move is legal
            if (!board._isIncheck(side)) {
                auto attacker = board._getPiece(move.dest);
                auto beProtected = false;
                assert(attacker.side == side);

                /*
             * AFX RULES
             * 1 Common terms
             *   Protected: A piece is said to be "protected" (literally "rooted") if any opponet piece caputures it can be captured immediately.
             *              Otherwise, it is "unprotected". The protector of a piece is called the "root".
             *   Real root: When a protected piece is captured, and the protector can in turn capture the captor, the protector is a "real root".
             *   Fake root: When a protected piece is captured, the protector is immobilized and cannot take the captor immediately
             *
             * 3 General Rules
             *   6) Perpetual chase on a piece with real root will be declared a draw. It is a draw if the protector is a fake root.
             *      However, perpetual chase on a chariot (rook) by a horse or a cannon is prohibited
             */

                /*
             * Except attacker is a rook, capture a rook won't be considered having a protector
             */
                if (!incheck
                    && (victim.type != static_cast<int>(PieceTypeXq::rook)
                        || attacker.type == static_cast<int>(PieceTypeXq::rook))
                    && attacker.type != KING) {
                    /*
                 * We will check if the being attack side could capture back but count legal ones only.
                 * If it could legally, the capture piece is actually protected
                 */
                    std::vector<MoveFull> reCapMoves;
                    board.gen(reCapMoves, xside);

                    for (auto j = 0; static_cast<size_t>(j) < reCapMoves.size(); j++) {
                        auto& reCapMove = reCapMoves[j];
                        if (move.dest != reCapMove.dest) {
                            continue;
                        }

                        Hist caphist;
                        board._make(reCapMove, caphist);
                        auto reCapIncheck = board._isIncheck(xside);
                        board._takeBack(caphist);

                        if (!reCapIncheck) {
                            beProtected = true;

                            /*
                         * Below code to solve special cases game diagrams 39, 40, 41 and 61
                         * However this code makes game diagram 108 be failed
                         */
                            /*
                         * Check subversted protection:
                         * If attacker is a rook, find all protecters if they are rooks or cannon and in the same line/columne but in opposite direction,
                         * that protection is subversted
                         */

                            if (ignoreSubverstProtection) {
                                if (attacker.type != static_cast<int>(PieceTypeXq::rook)
                                    && attacker.type != static_cast<int>(PieceTypeXq::cannon)) {
                                    break;
                                }

                                /// Only a cannon guard is subverted: a rook guard behind
                                /// the attacker recaptures along the line the attacker has
                                /// just left, a real root.
                                auto guarder = board._getPiece(reCapMove.from).type;
                                if (guarder == static_cast<int>(PieceTypeXq::cannon)) {
                                    int r1 = move.from / 9, r0 = reCapMove.from / 9;
                                    if (r0 == r1) {
                                        int c1 = move.from % 9, c0 = move.dest % 9, c2 = reCapMove.from % 9;
                                        if ((c0 < c1 && c1 < c2) || (c0 > c1 && c1 > c2)) {
                                            beProtected = false;
                                            break;
                                        }
                                    } else if (move.from % 9 == reCapMove.from % 9) {
                                        int r2 = move.dest / 9;
                                        if ((r0 < r1 && r1 < r2) || (r0 > r1 && r1 > r2)) {
                                            beProtected = false;
                                            break;
                                        }
                                    }
                                }
                            } /// end if (ignoreSubverstProtection)
                        }
                    }
                }

                XqChaseRecord chaseRecord(attacker, move.from, victim, move.dest, beProtected);
                list.push_back(chaseRecord);
            }

            board._takeBack(hist);
        }
    }

    /*
 * Keep common victims between two lists only.
 * A kept record takes the protection flag of the other list's record with the same attacker
 * (else of its first record with the same victim). Taking it from the first same-victim record
 * whatever its attacker made the verdict depend on the order of the men, so it changed when
 * the board was mirrored or the colours swapped.
 */
    void XqChaseList::sameVictims(const XqChaseList& otherXqChaseList)
    {
        std::vector<XqChaseRecord> tmpList;

        for (auto&& record : list) {
            const XqChaseRecord* match = nullptr;
            for (auto&& oRecord : otherXqChaseList.list) {
                if (record.victim.idx == oRecord.victim.idx) {
                    if (!match) {
                        match = &oRecord;
                    }
                    if (oRecord.attacker.idx == record.attacker.idx) {
                        match = &oRecord;
                        break;
                    }
                }
            }
            if (match) {
                if (match->beProtected) {
                    record.beProtected = true;
                }
                tmpList.push_back(record);
            }
        }
        list.clear();
        list = tmpList;
    }

    /*
 * Keep the diffirent records of the first list
 */
    void XqChaseList::subtract(const XqChaseList& otherXqChaseList)
    {
        std::vector<XqChaseRecord> tmpList;

        for (auto&& record : list) {
            bool keep = true;
            for (auto&& oRecord : otherXqChaseList.list) {
                if (record == oRecord) {
                    keep = false;
                    break;
                }
            }

            if (keep) {
                tmpList.push_back(record);
            }
        }

        list.clear();
        list = tmpList;
    }

    /*
 * AFX RULES
 * 3. General Rules
 *    7) Perpetual chase on a piece of the same type will be ruled as a draw. It will not be allowed, however, if the piece attacked is pinned down to a file or a rank.
 *       Besides, a "free" horse may not perpetually chases an "impaired" horse.
 */
    /*
 * The victim could attack back the attacker -> it is an exchange
 * Diagrams:
 */
    bool XqChaseList::isThereAttack(int fromPieceIdx, int toPieceIdx) const
    {
        for (auto&& record : list) {
            if (record.attacker.idx == fromPieceIdx && record.victim.idx == toPieceIdx) {
                return true;
            }
        }
        return false;
    }

    /*
 * AFX RULES
 * 3. General Rules
 *   3) Perpetual chase of one piece on another (other than a pawn that has yet to cross the river) will ruled as a loss.
 *      It is also illegal for two or more pieces to make perpetual on one piece, except when one of chasing pieces is a pawn or a king.
 *   9) A king or a pawn chasing any piece perpetually will be ruled as a draw. A king or a pawn,
 *      in combination with another piece, chasing pertually on a piece will also be ruled as a draw
 */
    bool XqChaseList::kingPawnChases(std::vector<std::string>& comments) const
    {
        assert(!list.empty());

        std::string aComment;
        for (auto&& record : list) {
            /*
         * AFX RULES
         * 3. General Rules
         *   3) "when one of chasing pieces is a pawn or a king"
         *   9) "A king or a pawn chasing any piece perpetually will be ruled as a draw. A king or a pawn,
         *      in combination with another piece, chasing pertually on a piece will also be ruled as a draw"
         * diagrams:
         */
            /*
         * King and/or pawns can chase
         * Diagrams: 67, 68, 68, 70, 72, 73,
         */
            if (record.attacker.type == KING || record.attacker.type == PAWNXQ) {
                aComment = "King or Pawns can legally chase (term: 3. General Rules, 3) allow \"when one of "
                           "chasing pieces is a pawn or a king\" & 9) \"A king or a pawn chasing any piece "
                           "perpetually will be ruled as a draw. A king or a pawn, in combination with "
                           "another piece, chasing pertually on a piece will also be ruled as a draw\" "
                           "(diagrams: 67, 68, 68, 70, 72, 73))";
                continue;
            }
            /*
         * 3. General Rules, 3) Perpetual chase of one piece on another (other than a pawn that has yet to cross the river) will ruled as a loss.
         * Pawns which are not crossed the river could be chased
         * Diagrams: 42, 43, 44, 60
         */
            assert(record.victimPos >= 0 && record.victimPos < 90);
            if (record.victim.type == PAWNXQ
                && ((record.victim.side == Side::white && record.victimPos >= 45)
                    || (record.victim.side == Side::black && record.victimPos < 45))) {
                /// the chase is allow (the Pawn must be at home)
                aComment = "Pawns which are not crossed the river can be legally chased (term: 3. General "
                           "Rules, 3) Perpetual chase of one piece on another (other than a pawn that has "
                           "yet to cross the river) will ruled as a loss (diagrams: 42, 43, 44, 60).";
                continue;
            }
            return false;
        }
        comments.push_back(aComment);
        return true;
    }

    /*
 * AFX RULES
 * 3. General Rules
 *    7) Perpetual chase on a piece of the same type will be ruled as a draw. It will not be allowed, however, if the piece attacked is pinned down to a file or a rank.
 *       Besides, a "free" horse may not perpetually chases an "impaired" horse.
 */
    /*
 * Two pieces could be exchanged if they are same type (R-R, C-C, H-H). All attacks should be from 1 piece only
 */
    bool XqChaseList::couldBeXchange() const
    {
        assert(!list.empty());
        auto idx = list[0].attacker.idx;
        for (auto&& record : list) {
            if (record.attacker.idx != idx || record.attacker.type != record.victim.type) {
                return false;
            }
        }
        return true;
    }

    /*
 * AFX RULES
 * 3. General Rules
 *    6) Perpetual chase on a piece with real root will be declared a draw. It is a draw if the protector is a fake root.
 *       However, perpetual chase on a chariot (rook) by a horse or a cannon is prohibited
 */
    bool XqChaseList::beingProtected(std::vector<std::string>& comments) const
    {
        assert(!list.empty());

        auto victimIdx = list[0].victim.idx;
        for (auto&& record : list) {
            if (record.victim.idx != victimIdx || !record.beProtected) {
                return false;
            }
        }
        std::string comment
                = "";
        comments.push_back(comment);

        return true;
    }

    std::string XqChaseList::toString() const
    {
        std::ostringstream stringStream;

        for (auto&& record : list) {
            stringStream << record.toString() << "; ";
        }
        return stringStream.str();
    }

    void XqChaseList::updatePieceIndecesAfterMove(int from, int dest)
    {
        for (auto&& record : list) {
            record.updatePieceIndecesAfterMove(from, dest);
        }
    }


} // namespace banksia
