/**
 This file is part of Felicity Egtb, distributed under MIT license.

 Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.
 */

#include "fegtb.h"
#include "fegtbdb.h"
#include "fegtbkey.h"
#include "base/comm.h"
#include <functional>

namespace banksia {
}

using namespace fegtb;
using namespace banksia;


extern const int egtbOrderPieceValue[8];

/// The key tables must exist before any probe: without EgtbKey::initOnce() a probe gives wrong
/// scores instead of an error, so the database does it itself.
EgtbDb::EgtbDb()
{
    EgtbKey::initOnce();
}

EgtbDb::~EgtbDb()
{
    closeAll();
}

void EgtbDb::closeAll()
{
    for (auto&& egtbFile : egtbFileVec) {
        delete egtbFile;
    }
    folders.clear();
    egtbFileVec.clear();
    nameMap.clear();
    signMap.clear();
}

void EgtbDb::removeAllProbedBuffers()
{
    for (auto&& egtbFile : egtbFileVec) {
        egtbFile->removeBuffers();
    }
}

void EgtbDb::setFolders(const std::vector<std::string>& folders_)
{
    folders.clear();
    folders.insert(folders.end(), folders_.begin(), folders_.end());
}

void EgtbDb::addFolders(const std::string& folderName)
{
    folders.push_back(folderName);
}

EgtbFile* EgtbDb::getEgtbFile(const std::string& name)
{
    auto it = nameMap.find(name); /// not operator[], which inserts null items
    return it != nameMap.end() ? it->second : nullptr;
}

void EgtbDb::preload(const std::string& folder, EgtbMemMode egtbMemMode, EgtbLoadMode loadMode)
{
    addFolders(folder);
    preload(egtbMemMode, loadMode);
}

void EgtbDb::preload(EgtbMemMode egtbMemMode, EgtbLoadMode loadMode)
{
    EgtbKey::initOnce(); /// in case the object was created before the key tables were needed

    for (auto&& folderName : folders) {
        auto vec = listdir(folderName);

        for (auto&& path : vec) {
            if (EgtbFile::getExtensionType(path) == EgtbType::dtm) {
                auto egtbFile = new EgtbFile();
                if (egtbFile->preload(path, egtbMemMode, loadMode)) {
                    auto pos = nameMap.find(egtbFile->getName());
                    if (pos == nameMap.end()) {
                        addEgtbFile(egtbFile);
                        continue;
                    }
                    pos->second->merge(*egtbFile);
                } else {
                    std::cout << "Error: not loaded: " << path << std::endl;
                }
                delete egtbFile;
            }
        }
    }
}


bool EgtbDb::verifyEgtbFileSides() const
{
    auto r = true;
    for (auto&& egtbFile : egtbFileVec) {
        auto header = egtbFile->getHeader();
        if (header && (!header->isSide(Side::white) || !header->isSide(Side::black))) {
            std::cerr << "Error, missing sides for endgame " << egtbFile->getName() << std::endl;
            r = false;
        }
    }
    return r;
}

void EgtbDb::addEgtbFile(EgtbFile* egtbFile)
{
    egtbFileVec.push_back(egtbFile);

    auto s = egtbFile->getName();
    nameMap[s] = egtbFile;
    signMap[materialSign(s)] = egtbFile;

    /// swap strong-weak sides
    auto p = s.find_last_of("k");
    auto s0 = s.substr(0, p);
    auto s1 = s.substr(p);
    s = s1 + s0;
    nameMap[s] = egtbFile;
    signMap[materialSign(s)] = egtbFile;
}

u64 EgtbDb::materialSign(const BoardCore& board)
{
    u64 sign = 0;
    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 0; i < 16; i++) {
            auto pos = board.pieceList[sd][i];
            if (pos >= 0) {
                sign += u64(1) << (4 * (8 * sd + static_cast<int>(board.getPiece(pos).type)));
            }
        }
    }
    return sign;
}

/// A name is the pieces of White then of Black, each part starting with its King
u64 EgtbDb::materialSign(const std::string& name)
{
    u64 sign = 0;
    auto sd = W, kings = 0;
    for (auto ch : name) {
#ifdef _FELICITY_CHESS_
        auto t = chessCharactorToPieceType(ch);
#else
        auto t = xqCharactorToPieceType(ch);
#endif
        if (t == KING && ++kings == 2) {
            sd = B;
        }
        if (t > 0 && t < 8) {
            sign += u64(1) << (4 * (8 * sd + t));
        }
    }
    return sign;
}

////////////////////////////////////////////////////////////////////////

int EgtbDb::getScore(EgtbBoard& board)
{
    return getScore(board, board.side);
}

int EgtbDb::getScore(EgtbBoard& board, Side side)
{
#ifdef _FELICITY_CHESS_
    /// the files hold no en passant right: a board that has one is searched
    if (board.getEnpassant() > 0 && side == (board.getEnpassant() < 32 ? Side::white : Side::black)) {
        return getScoreEnpassant(board, side);
    }
#endif
    return getScoreAndIdx(board, side).first;
}

#ifdef _FELICITY_CHESS_
/// The en passant captures of `side` on a board with an en passant square: how many are legal
/// (epCnt), whether `side` has any other legal move (otherCnt, counted up to 1), and the best score
/// they give `side`, one ply nearer to zero as a stored score is (meaningless when epCnt is 0).
/// The generator calls it too (egtbgendb_backward.cpp)
int EgtbDb::getScoreEnpassantCaptures(EgtbBoard& board, Side side, int& epCnt, int& otherCnt)
{
    auto ep = board.getEnpassant();
    auto xside = BoardCore::getXSide(side);

    auto best = -EGTB_SCORE_MATE - 1;
    epCnt = otherCnt = 0;
    Hist hist;
    for (auto&& move : board.gen(side)) {
        auto isEp = move.dest == ep && static_cast<int>(board.getPiece(move.from).type) == PAWNSTD;
        if (!isEp && otherCnt) {
            continue; /// one other legal move is all that is needed of them
        }
        board.make(move, hist);
        if (!board.isIncheck(side)) {
            if (isEp) {
                epCnt++;
                auto score = board.pieceList_isDraw() ? EGTB_SCORE_DRAW : getScore(board, xside);
                if (abs(score) > EGTB_SCORE_MATE) {
                    board.takeBack(hist);
                    return EGTB_SCORE_MISSING;
                }
                best = std::max(best, -score);
            } else {
                otherCnt++;
            }
        }
        board.takeBack(hist);
    }

    if (epCnt && best != EGTB_SCORE_DRAW) {
        best += best > 0 ? -1 : +1;
    }
    return best;
}

/// The score of a board whose side to move may capture en passant: the stored score covers every move
/// but the en passant captures, so the result is the better of it and of those captures searched one
/// ply (Syzygy's method). When the en passant captures are the only legal moves, the stored score
/// (mate or stalemate there) is not used.
int EgtbDb::getScoreEnpassant(EgtbBoard& board, Side side)
{
    auto ep = board.getEnpassant();

    board.setEnpassant(-1);
    auto stored = getScoreAndIdx(board, side).first;
    board.setEnpassant(ep);

    int epCnt, otherCnt;
    auto best = getScoreEnpassantCaptures(board, side, epCnt, otherCnt);
    return combineEnpassant(stored, best, epCnt, otherCnt);
}

int EgtbDb::combineEnpassant(int stored, int best, int epCnt, int otherCnt)
{
    if (!epCnt) {
        return stored;
    }
    if (abs(best) > EGTB_SCORE_MATE) {
        return best; /// missing data
    }
    if (!otherCnt) {
        return best;
    }
    return abs(stored) > EGTB_SCORE_MATE ? stored : std::max(stored, best);
}
#endif

std::pair<int, i64> EgtbDb::getScoreAndIdx(EgtbBoard& board, Side side)
{
    assert(side == Side::white || side == Side::black);

    std::pair<int, i64> p;

    auto pEgtbFile = getEgtbFile(board);
    if (pEgtbFile == nullptr || pEgtbFile->getLoadStatus() == EgtbLoadStatus::error) {
        /// it is normal for sub-endgames without data (such as after capturing the last attacker)
        if (egtbVerbose) {
            board.printOut("Error: cannot probe endgame for this board");
        }
    } else {
        pEgtbFile->checkToLoadHeaderAndTables(Side::none);

        if (pEgtbFile->getLoadStatus() != EgtbLoadStatus::error && pEgtbFile->getHeader()) {
            auto r = pEgtbFile->getIdx(board);

            /// a file whose illegal cells hold any value
            if (pEgtbFile->isIllegalDontCare() && board.isIncheck(BoardCore::getXSide(side))) {
                p.first = EGTB_SCORE_ILLEGAL;
                p.second = r.key;
                return p;
            }
            auto querySide = r.flipSide ? BoardCore::getXSide(side) : side;

            if (pEgtbFile->getHeader()->isSide(querySide)) {
                p.first = pEgtbFile->getScore(r.key, querySide);
                p.second = r.key;
                return p;
            }

            /// One-side cut: only the other side's file is there, so the score
            /// is rebuilt from the children, whose side to move is the side kept
            if (pEgtbFile->getHeader()->isSide(BoardCore::getXSide(querySide))) {
                p.first = getScoreOnePly(board, side);
                p.second = r.key;
                /// the positions whose rebuild is not their true value are listed in the file
                /// (Felicity EGTB docs/RebuildExceptions.md); a missing child still means missing
                int s;
                if (p.first != EGTB_SCORE_MISSING && pEgtbFile->getRebuildException(r.key, s)) {
                    p.first = s;
                }
                return p;
            }

            /// the file of that side is missing. A library must not terminate the caller
            if (egtbVerbose) {
                board.printOut("Error: missing endgame for this board with side "
                               + side2String(querySide, false));
            }
        }
    }

    p.first = EGTB_SCORE_MISSING;
    p.second = -1;
    return p;
}

i64 EgtbDb::getKey(EgtbBoard& board)
{
    auto pEgtbFile = getEgtbFile(board);
    return pEgtbFile == nullptr ? -1 : pEgtbFile->getIdx(board).key;
}

int EgtbDb::getScoreOnePly(EgtbBoard& board, Side side)
{
    auto xside = BoardCore::getXSide(side);
    if (board.isIncheck(xside)) {
        return EGTB_SCORE_ILLEGAL;
    }

#ifdef _FELICITY_CHESS_
    /// a stored score is of the board without its en passant square (getScoreEnpassant adds it)
    auto ep = board.getEnpassant();
    board.setEnpassant(-1);
#endif

    Hist hist;
    auto legalCnt = 0;
#ifdef _FELICITY_XQ_
    auto xqBest = EGTB_SCORE_UNSET;
#else
    auto bestscore = -EGTB_SCORE_MATE;
#endif

    for (auto move : board.gen(side)) {
        board.make(move, hist);

        if (!board.isIncheck(side)) {
            legalCnt++;
            int score;
            if (!hist.cap.isEmpty() && board.pieceList_isDraw()) {
                score = EGTB_SCORE_DRAW;
            } else {
                score = getScore(board, xside);
            }

            if (abs(score) > EGTB_SCORE_MATE) {
                /// a missing or broken child: the rebuilt score would be wrong, say so
                board.takeBack(hist);
#ifdef _FELICITY_CHESS_
                board.setEnpassant(ep);
#endif
                return EGTB_SCORE_MISSING;
            }
#ifdef _FELICITY_XQ_
            /// the generator's own rule for a parent's value (EgtbFile::revertScore): a perpetual check cycle
            /// becomes a "toward" value two plies off, a "toward" value past the 60-move rule a draw. A plain
            /// "one ply less" turned a check cycle (8199) into a chase cycle (8198) (Felicity EGTB docs/RebuildExceptions.md)
            EgtbFile::pickBestFromRivalScore(xqBest, score, true);
#else
            bestscore = std::max(bestscore, -score);
#endif
        }
        board.takeBack(hist);
    }

#ifdef _FELICITY_CHESS_
    board.setEnpassant(ep);
#endif

    if (legalCnt) {
#ifdef _FELICITY_XQ_
        return xqBest;
#else
        if (bestscore != EGTB_SCORE_DRAW) {
            bestscore += bestscore > 0 ? -1 : +1;
        }
        return bestscore;
#endif
    }

#ifdef _FELICITY_CHESS_
    return board.isIncheck(side) ? -EGTB_SCORE_MATE : EGTB_SCORE_DRAW;
#else
    return -EGTB_SCORE_MATE;
#endif
}


std::string EgtbDb::getEgtbFileName(const BoardCore& board)
{
#ifdef _FELICITY_CHESS_
    std::string names[2][8], wname, bname;

    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 0; i < 16; i++) {
            auto pos = board.pieceList[sd][i];
            if (pos >= 0) {
                auto piece = board.getPiece(pos);
                assert(piece.isValid() && !piece.isEmpty());
                auto t = static_cast<int>(piece.type);
                names[sd][t] += banksia::chessPieceType2Char(t);
            }
        }
    }

    for (auto i = 0; i < 8; i++) {
        wname += names[W][i];
        bname += names[B][i];
    }

    assert(wname.find('k') != std::string::npos);
    assert(bname.find('k') != std::string::npos);
    return wname + bname;

#else
    std::string names[2];
    int mats[2] = { 0, 0 };

    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 0; i < 16; i++) {
            /// king, rook, cannon, horse, pawn, advisor, elephant
            static int nameOrder[] = { 0, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 1, 2, 3, 4 };
            auto j = nameOrder[i];
            auto pos = board.pieceList[sd][j];

            if (pos >= 0) {
                auto piece = board.getPiece(pos);
                assert(piece.isValid() && !piece.isEmpty());
                auto t = static_cast<int>(piece.type);
                names[sd] += xqPieceType2Char(t);

                mats[sd] += t * egtbOrderPieceValue[t];
            }
        }
    }

    return mats[W] >= mats[B] ? names[W] + names[B] : names[B] + names[W];

#endif
}

/// By the material signature: building the name (getEgtbFileName, 16 small strings) and finding it
/// in nameMap cost ~0.55 us a probe, more than the key itself
EgtbFile* EgtbDb::getEgtbFile(const BoardCore& board) const
{
    auto it = signMap.find(materialSign(board));
    return it != signMap.end() ? it->second : nullptr;
}

int EgtbDb::probe(const std::string& fenString, std::vector<MoveFull>& moveList)
{
    EgtbBoard board;
    board.setFen(fenString);
    return probe(board, moveList);
}


int EgtbDb::probe(EgtbBoard& board, std::vector<MoveFull>& moveList)
{
    /// A host hands over positions a user may have set up by hand. One that breaks the rules of the
    /// board (three Elephants, say) does not fit the piece list: the list and the squares then
    /// disagree and generating moves from it crashed (a release build has no assert to catch it).
    if (!board.isValid()) {
        if (egtbVerbose) {
            std::cerr << "Error: the board to probe is not valid" << std::endl;
            board.printOut();
        }
        return EGTB_SCORE_MISSING;
    }

    auto bestScore = EGTB_SCORE_UNSET, legalMoveCnt = 0, unsetCount = 0;
    auto side = board.side, xside = BoardCore::getXSide(side);
    auto cont = true;
    auto bestMove = MoveFull::illegalMove;

    Hist hist;
    for (auto&& move : board.gen(side)) {
        if (!cont) {
            break;
        }
        board.make(move, hist);

        if (!board.isIncheck(side)) {
            legalMoveCnt++;

            int score;
            if (!hist.cap.isEmpty() && board.pieceList_isDraw()) {
                score = EGTB_SCORE_DRAW;
            } else {
                score = getScore(board, xside);

                if (score == EGTB_SCORE_MISSING) {
                    if (egtbVerbose) {
                        std::cerr << "Error: missing or broken data when probing:" << std::endl;
                        board.printOut();
                    }
                    return EGTB_SCORE_MISSING;
                }

                if (score == EGTB_SCORE_UNSET) {
                    unsetCount++;
                    bestScore = EGTB_SCORE_UNSET;
                }
            }

            move.score = score <= EGTB_SCORE_MATE ? -score : score;
            moveList.push_back(move);

            if (unsetCount == 0 && EgtbFile::pickBestFromRivalScore(bestScore, score)) {
                bestMove = move;

                if (score == EGTB_SCORE_MATE) {
                    cont = false;
                }
            }

            if (egtbVerbose) {
                board.printOut("probe after move=" + board.toString(move) + ", score=" + std::to_string(score)
                               + ", bestScore=" + std::to_string(bestScore));
            }
        }

        board.takeBack(hist);
    }

    if (!legalMoveCnt) {
#ifdef _CHESS_
        bestScore = board.isIncheck(side) ? -EGTB_SCORE_MATE : EGTB_SCORE_DRAW;
#else
        bestScore = -EGTB_SCORE_MATE;
#endif
    }

    return bestScore;
}


int EgtbDb::probeByChildren(EgtbBoard& board, Side side, EgtbFile* mainEgtbFile, bool rule120, bool debugging)
{
    assert(mainEgtbFile);

    auto bestScore = EGTB_SCORE_UNSET, legalCount = 0, unsetCount = 0;
    auto xside = BoardCore::getXSide(side);

    if (debugging) {
        board.printOut("EgtbDb::probeByChildren, debugging, side=" + side2String(side, false));
    }
    Hist hist;
    for (auto&& move : board.gen(side)) {
        board.make(move, hist);

        if (!board.isIncheck(side)) {
            legalCount++;

            int score;
            i64 sIdx = -1;

            if (hist.cap.isEmpty() && !move.hasPromotion()) { /// score from current working buffers
                auto r = mainEgtbFile->getIdx(board);
                auto xs = r.flipSide ? side : xside;
                sIdx = r.key;
                score = mainEgtbFile->getScore(r.key, xs, false);
#ifdef _FELICITY_CHESS_
                /// a double push the opponent may answer by an en passant capture
                if (board.getEnpassant() > 0) {
                    int epCnt, otherCnt;
                    auto best = getScoreEnpassantCaptures(board, xside, epCnt, otherCnt);
                    score = combineEnpassant(score, best, epCnt, otherCnt);
                }
#endif
            } else if (!board.hasAttackers()) {
                score = EGTB_SCORE_DRAW;
            } else { /// probe from a sub-endgame
                score = getScore(board, xside);
                if (score == EGTB_SCORE_MISSING) {
                    if (egtbVerbose) {
                        board.printOut("Missing endgame for probing the board:");
                    }
                    board.takeBack(hist);
                    return EGTB_SCORE_MISSING;
                }
            }

            if (!EgtbFile::pickBestFromRivalScore(bestScore, score, rule120)) {
                unsetCount++;
                bestScore = EGTB_SCORE_UNSET;
            }

            if (debugging) {
                board.printOut("after a move=" + board.toString(move) + ", sIdx=" + std::to_string(sIdx)
                               + ", score=" + std::to_string(score) + ", bestScore="
                               + std::to_string(bestScore) + ", unsetCount=" + std::to_string(unsetCount));
            }
        }
        board.takeBack(hist);

        if (unsetCount && !debugging) {
            return EGTB_SCORE_UNSET;
        }
    }

    if (legalCount == 0) {
#ifdef _FELICITY_CHESS_
        bestScore = board.isIncheck(side) ? -EGTB_SCORE_MATE : EGTB_SCORE_DRAW;
#else
        bestScore = -EGTB_SCORE_MATE;
#endif
    }

    if (debugging) {
        std::cout << "Debugging completed, bestScore=" << bestScore << ", legalCount=" << legalCount
                  << std::endl;
    }

    return unsetCount ? EGTB_SCORE_UNSET : bestScore;
}

#ifdef _FELICITY_XQ_
/// The best line of a xiangqi position, perpetual values included, under the 60-move rule. It follows
/// the "toward" distances and does not search on through repetitions judged a draw. Here:
///  * a mate value or a "toward" value: the child with the best stored value (the winner gets one ply closer to
///    the mate or to the perpetual cycle, the loser takes the longest way), as a mate line follows DTM;
///  * an exact perpetual value (in the cycle): the shortest continuation, by iterative deepening over the moves
///    that stay on exact perpetual values, until a position of the line repeats and the repetition judge
///    (XqChaseJudge, board.ruleRepetition) gives the root's result;
///  * the 60-move rule: plies since the last capture are counted; at 120 the line is a draw by the rule; the
///    cycle search may use only what is left of the 120. A capture also clears the repetition table.
std::pair<Result, std::vector<Move>> EgtbDb::getBestLineXq(EgtbBoard& board, std::string& report, int startQuiet,
                                                           i64 probeBudget, int quietLimit)
{
    /// quietLimit: plies without a capture or a Pawn's forward move that end the game (120: the 60-move rule the
    /// tables are made with; Banksia's games draw at 100, BoardCore::rule)
    /// probeBudget > 0: give up (no result) after that many probed positions, for callers that must not
    /// wait (an adjudication during a game, e.g. MoonRiver XqBoard::probeEgtb)
    i64 probes = 0;
    auto overBudget = [&]() { ++probes; return probeBudget > 0 && probes > probeBudget; };
    std::pair<Result, std::vector<Move>> p;
    auto keyOf = [](i64 idx, Side side) { return idx < 0 ? (i64)-1 : idx * 2 + static_cast<int>(side); };
    auto isCycle = [](int score) {
        return EgtbFile::isPerpetualScore(score) && std::abs(score) >= EGTB_SCORE_PERPETUAL_CHASE;
    };

    auto root = getScoreAndIdx(board, board.side);
    auto rootScore = root.first;
    ResultType rootType = rootScore == EGTB_SCORE_DRAW ? ResultType::draw
        : ((rootScore > 0) == (board.side == Side::white) ? ResultType::win : ResultType::loss);

    auto winnerSide = rootType == ResultType::win ? Side::white : Side::black;
    std::unordered_map<i64, int> seen;       /// position -> the number of plies made when it was reached
    seen[keyOf(root.second, board.side)] = 0;
    int ply = 0, quiet = startQuiet, towardPlies = 0, matePlies = 0, cyclePlies = 0, lastCapturePly = -1;
    i64 drawVerdicts = 0;   /// repetitions the judge ruled a draw on the way (searched through)
    std::vector<Move> moves;

    /// the cycle: shortest repetition the judge gives to the root's side, depth-limited
    std::function<bool(int, int)> cycleDfs = [&](int depthLeft, int plyNow) -> bool {
        auto side = board.side, xside = BoardCore::getXSide(side);
        for (auto&& move : board.gen(side)) {
            board.make(move);
            /// a capture or a Pawn's forward move leaves the cycle (nothing before it can repeat)
            auto lh = board._getLastHistPointer();
            if (board.isIncheck(side) || !lh->cap.isEmpty()
                || (move.piece.type == static_cast<int>(PieceType::pawn) && std::abs(move.dest - move.from) == 9)) {
                board.takeBack();
                continue;
            }
            if (overBudget()) {
                board.takeBack();
                return false;
            }
            auto r = getScoreAndIdx(board, xside);
            /// stay where the root's side keeps its perpetual win: a perpetual value (exact or "toward"), won
            /// by the winner. Not only exact values: which positions of a loop got the exact value depends on
            /// the line the generator's search filled (krrkr: Kd2-e2 / Rd0-e0 runs through "toward" positions)
            if (!EgtbFile::isPerpetualScore(r.first) || ((r.first > 0) != (xside == winnerSide))) {
                board.takeBack();
                continue;
            }
            auto key = keyOf(r.second, xside);
            auto it = seen.find(key);
            if (it != seen.end()) {
                auto repeatLen = plyNow + 1 - it->second + 1;   /// as getBestLine: plies between + 1
                auto res = board.ruleRepetition(repeatLen);
                if (res.result == rootType) {
                    moves.push_back(move);
                    p.first = res;
                    board.takeBack();
                    return true;
                }
                /// the judge rules only after a move of the side that breaks the rule ("wait for him for one
                /// more move", xqRepetitionFofeiteForLastMoveOnly): go on through the repetition (kcckn chases:
                /// the repetition comes after White's move, Black is the chasing side)
                /// and through a repetition ruled a draw: the judge's verdict depends on where the window starts
                /// (kcckn, Black to move, -8198: the window from the Black root is ruled a draw, the same four
                /// moves from White's position one ply later 1-0 "perpetual chase"); counted in the report
                if (res.result == ResultType::draw) {
                    drawVerdicts++;
                }
                if ((res.isNone() || res.result == ResultType::draw) && depthLeft > 1) {
                    moves.push_back(move);
                    auto ok = cycleDfs(depthLeft - 1, plyNow + 1);
                    if (ok) {
                        board.takeBack();
                        return true;
                    }
                    moves.pop_back();
                }
            } else if (depthLeft > 1) {
                seen[key] = plyNow + 1;
                moves.push_back(move);
                auto ok = cycleDfs(depthLeft - 1, plyNow + 1);
                seen.erase(key);
                if (ok) {
                    board.takeBack();
                    return true;
                }
                moves.pop_back();
            }
            board.takeBack();
        }
        return false;
    };

    int made = 0;    /// moves made on the board (taken back at the end)
    for (; ply < 2000; ) {
        if (quiet >= quietLimit) {
            p.first.result = ResultType::draw;
            p.first.reason = ReasonType::fiftymoves;
            report += "the move-count rule ends the line (" + std::to_string(quietLimit) + " plies without a capture)";
            break;
        }
        auto side = board.side, xside = BoardCore::getXSide(side);
        auto cur = getScoreAndIdx(board, side).first;
        if (cur == EGTB_SCORE_DRAW) {
            p.first.result = ResultType::draw;
            report += "a draw position";
            break;
        }

        if (isCycle(cur)) {
            /// the cycle: iterative deepening within the moves left before the 60-move rule
            auto found = false;
            for (auto limit = 1; limit <= quietLimit - quiet && !found; limit++) {
                auto before = moves.size();
                found = cycleDfs(limit, ply);
                if (!found) moves.resize(before);
            }
            if (!found && probeBudget > 0 && probes > probeBudget) {
                p.first.result = ResultType::noresult;
                report += "the probe budget ran out";
                break;
            }
            if (found) {
                cyclePlies = (int)moves.size() - ply;
                ply = (int)moves.size();
                quiet += cyclePlies;
                report += "the repetition rule ends the line";
            } else {
                p.first.result = ResultType::noresult;
                report += "no repetition with the root's result before the 60-move rule";
            }
            break;
        }

        /// the child with the best stored value (mate or "toward" distance)
        auto best = EGTB_SCORE_UNSET;
        MoveFull bestMove;
        auto bestCap = false, bestNoAttackers = false;
        i64 bestIdx = -1;
        auto legal = 0;
        for (auto&& move : board.gen(side)) {
            board.make(move);
            if (!board.isIncheck(side)) {
                legal++;
                /// a capture or a Pawn's forward move resets the move count (as the board's quietCnt)
                auto cap = !board._getLastHistPointer()->cap.isEmpty()
                    || (move.piece.type == static_cast<int>(PieceType::pawn) && std::abs(move.dest - move.from) == 9);
                int score;
                i64 idx = -1;
                auto noAttackers = cap && !board.hasAttackers();
                if (noAttackers) {
                    score = EGTB_SCORE_DRAW;
                } else {
                    overBudget();
                    auto r = getScoreAndIdx(board, xside);
                    score = EgtbFile::revertScore(r.first);
                    idx = r.second;
                }
                if (EgtbFile::isSmallerScore(best, score)) {
                    best = score; bestMove = move; bestCap = cap; bestIdx = idx; bestNoAttackers = noAttackers;
                }
            }
            board.takeBack();
        }
        if (legal == 0) {
            p.first.result = side == Side::white ? ResultType::loss : ResultType::win;
            p.first.reason = ReasonType::mate;
            report += "mate";
            break;
        }
        if (EgtbFile::isPerpetualScore(cur)) towardPlies++; else matePlies++;
        board.make(bestMove);
        made++;
        moves.push_back(bestMove);
        ply++;
        if (bestCap) {
            quiet = 0;
            lastCapturePly = ply;
            seen.clear();       /// no position before a capture can come again
        } else {
            quiet++;
        }
        if (bestNoAttackers) {
            p.first.result = ResultType::draw;
            p.first.reason = ReasonType::insufficientmaterial;
            report += "no attackers left";
            break;
        }
        auto key = keyOf(bestIdx, xside);
        auto it = seen.find(key);
        if (it != seen.end()) {
            auto res = board.ruleRepetition(ply - it->second + 1);
            report += "a repetition outside the cycle (" + res.toString() + ")";
            p.first = res;
            break;
        }
        seen[key] = ply;
    }

    for (; made > 0; made--) board.takeBack();
    p.second = moves;

    report = "plies " + std::to_string(moves.size()) + " (to mate " + std::to_string(matePlies) + ", toward the perpetual "
        + std::to_string(towardPlies) + ", in the cycle " + std::to_string(cyclePlies) + "); plies without a capture at the end "
        + std::to_string(quiet) + (lastCapturePly >= 0 ? ", last capture at ply " + std::to_string(lastCapturePly) : std::string(", no capture"))
        + (drawVerdicts ? "; repetitions ruled a draw while searching (all branches): " + std::to_string(drawVerdicts) : std::string())
        + "; " + report + "; expected " + (rootType == ResultType::win ? "1-0" : rootType == ResultType::loss ? "0-1" : "1/2-1/2")
        + ", got " + p.first.toString() + (p.first.result == rootType ? " (OK)" : " (NOT the stored result)")
        + "; positions probed " + std::to_string(probes);
    return p;
}

std::pair<Result, std::vector<Move>> EgtbDb::getBestLineXq(const std::string& fen)
{
    EgtbBoard board;
    board.setFen(fen);
    std::string report;
    auto score = getScore(board, board.side);
    auto p = getBestLineXq(board, report, 0, 0);

    std::string s = "\n[Event \"FelicityEgtb\"]\n[Site \"banksiagui.com\"]\n[White \"White\"]\n[Black \"Black\"]\n"
                    "[PlyCount \"" + std::to_string(p.second.size()) + "\"]\n[Variant \"xiangqi\"]\n"
                    "[Result \"" + p.first.toString() + "\"]\n[FEN \"" + fen + "\"]\n[SetUp \"1\"]\n\n";
    auto cnt = 0;
    s += "1.";
    if (board.side == Side::black) { s += ".."; cnt++; }
    for (auto&& m : p.second) {
        if (cnt > 1 && (cnt & 1) == 0) s += std::to_string(1 + cnt / 2) + ".";
        s += board.toString(m) + " ";
        cnt++;
    }
    s += "\n" + p.first.toString() + "\n";
    std::cout << "root score " << score << "; " << report << s << std::endl;
    return p;
}
#endif

std::pair<Result, std::vector<Move>> EgtbDb::getBestLine(const std::string& fen)
{
    EgtbBoard board;
    board.setFen(fen);
    return getBestLine(board);
}


static i64 getBestLineCnt = 0;

std::pair<Result, std::vector<Move>> EgtbDb::getBestLine(EgtbBoard& board)
{
    getBestLineCnt = 0;

    auto score = getScore(board, board.side);
    if (egtbVerbose) {
        board.printOut("getBestLine, root score: " + std::to_string(score));
    }

    ResultType rootResultType = score == EGTB_SCORE_DRAW ? ResultType::draw
                                : (score > EGTB_SCORE_DRAW && board.side == Side::white)
                                                || (score < EGTB_SCORE_DRAW && board.side == Side::black)
                                        ? ResultType::win
                                        : ResultType::loss;

    std::unordered_map<i64, int> idxPlyMap;
    auto p = getBestLine(board, rootResultType, idxPlyMap, 0);
    auto fen = board.getStartingFen();

    std::cout << "result: " << p.first.toString() << ", sz: " << p.second.size()
              << ", getBestLineCnt: " << getBestLineCnt << std::endl;

    std::string s = "\n[Event \"FelicityEgtb\"]\n"
                    "[Site \"banksiagui.com\"]\n"
                    "[White \"White\"]\n"
                    "[Black \"Black\"]\n"
                    "[PlyCount \""
                    + std::to_string(p.second.size()) + "\"]\n";


#ifdef _FELICITY_XQ_
    s += "[Variant \"xiangqi\"]\n";
#endif

    s += "[Result \"" + p.first.toString() + "\"]\n";

    if (!fen.empty()) {
        s += "[FEN \"" + fen
             + "\"]\n"
               "[SetUp \"1\"]\n\n";
    }

    auto cnt = 0;
    s += "1.";
    if (board.side == Side::black) {
        s += "..";
        cnt++;
    }

    for (auto&& m : p.second) {
        if (cnt > 1 && (cnt & 1) == 0) {
            s += std::to_string(1 + cnt / 2) + ".";
        }
        s += board.toString(m) + " ";
        cnt++;
    }
    s += "\n" + p.first.toString() + "\n";
    std::cout << s << std::endl;
    return p;
}

std::pair<Result, std::vector<Move>> EgtbDb::getBestLine(EgtbBoard& board, ResultType rootResultType,
                                                         std::unordered_map<i64, int>& idxPlyMap,
                                                         int quietCnt)
{
    getBestLineCnt++;

    std::pair<Result, std::vector<Move>> p;

    if (quietCnt >= 120) {
        p.first.result = ResultType::draw;
        return p;
    }

    auto side = board.side;
    auto xside = BoardCore::getXSide(side);
    auto legalCount = 0;
    auto bestScore = EGTB_SCORE_UNSET;
    std::vector<std::pair<MoveFull, i64>> bestMoves;

#ifdef _FELICITY_XQ_
    auto bestPerpetualScore = EGTB_SCORE_UNSET;
    std::vector<std::pair<MoveFull, i64>> bestPerpetualMoves;
#endif

    for (auto&& move : board.gen(side)) {
        board.make(move);

        if (!board.isIncheck(side)) {
            legalCount++;

            int score;
            i64 idx;
            auto lastHist = board._getLastHistPointer();
            if (!lastHist->cap.isEmpty() && !board.hasAttackers()) {
                score = EGTB_SCORE_DRAW;
                idx = -1;
            } else {
                auto r = getScoreAndIdx(board, xside);
                score = EgtbFile::revertScore(r.first);
                idx = r.second;
            }

#ifdef _FELICITY_CHESS_
            if (EgtbFile::isSmallerScore(bestScore, score)) {
                bestScore = score;
                bestMoves.clear();
            }

            if (bestScore == score) {
                std::pair<MoveFull, i64> q;
                q.first = move;
                q.second = idx;
                bestMoves.push_back(q);
            }
#else
            if (EgtbFile::isPerpetualScore(score)) {
                if (EgtbFile::isSmallerScore(bestPerpetualScore, score)) {
                    bestPerpetualScore = score;
                    bestPerpetualMoves.clear();
                }

                if (bestPerpetualScore == score) {
                    std::pair<MoveFull, i64> q;
                    q.first = move;
                    q.second = idx; //r.second;
                    bestPerpetualMoves.push_back(q);
                }
            } else {
                if (EgtbFile::isSmallerScore(bestScore, score)) {
                    bestScore = score;
                    bestMoves.clear();
                }

                if (bestScore == score) {
                    std::pair<MoveFull, i64> q;
                    q.first = move;
                    q.second = idx; //r.second;
                    bestMoves.push_back(q);
                }
            }
#endif
        }

        board.takeBack();
    }


    if (!legalCount) {
        p.first.result = side == Side::white ? ResultType::loss : ResultType::win;
        return p;
    }

    if (bestScore == EGTB_SCORE_DRAW) {
        if (rootResultType == ResultType::draw) {
            p.first.result = ResultType::draw;
            p.second.push_back((*bestMoves.begin()).first);
            return p;
        } else {
        }
    }

#ifdef _FELICITY_XQ_
    if (!bestPerpetualMoves.empty()) {
        bestMoves.insert(bestMoves.end(), bestPerpetualMoves.begin(), bestPerpetualMoves.end());
    }
#endif

    for (auto&& b : bestMoves) {
        if (b.second < 0) {
            continue;
        }

        board.make(b.first);
        assert(!board.isIncheck(side));
        Result result;

        auto idxx = b.second;
        if (side == Side::white) {
            idxx = -idxx;
        }
        auto x = idxPlyMap.find(idxx);
        if (x != idxPlyMap.end()) {
#ifdef _FELICITY_CHESS_
            result.result = ResultType::draw;
            result.reason = ReasonType::repetition;
#else
            auto repeatLen = int(idxPlyMap.size()) - x->second + 1;
            if (repeatLen >= 4) {
                result = board.ruleRepetition(repeatLen);

                if (result.result != rootResultType) {
                    result.result = ResultType::noresult;
                }
            }
#endif
        }

        if (!result.isNone()) {
            p.first = result;
            p.second.push_back(b.first);
        } else {
            auto qCnt = board._getLastHistPointer()->cap.isEmpty() ? quietCnt + 1 : 1;

            idxPlyMap[idxx] = int(idxPlyMap.size());
            auto v = getBestLine(board, rootResultType, idxPlyMap, qCnt);
            idxPlyMap.erase(idxx);

            /// Result::operator>= of Felicity Egtb: a smaller result type is a better one for white
            if (v.first.result == rootResultType
                && (p.first.isNone()
                    || static_cast<int>(v.first.result) <= static_cast<int>(p.first.result))) {
                p.first = v.first;
                p.second.push_back(b.first);
                p.second.insert(p.second.end(), v.second.begin(), v.second.end());
            }
        }
        board.takeBack();
        if (!p.first.isNone()) { //} && p.second.size() <= 1) {
            break;
        }
    }

    return p;
}
