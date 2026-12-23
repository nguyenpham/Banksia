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
#include <chrono>

#include <cctype>

#include "base.h"

using namespace banksia;

Piece Piece::emptyPiece(0, Side::none);
Move Move::illegalMove(-1, -1);
MoveFull MoveFull::illegalMove(-1, -1);

void BoardData::pieceList_setupAll()
{
    pieceList_reset((int*)pieceList);

    for (size_t i = 0; i < pieces.size(); ++i) {
        auto p = _getPiece(i);
        _setPiece(i, p);
    }
}

void BoardData::pieceList_reset(int* pieceList)
{
    for (auto i = 0; i < 16; i++) {
        pieceList[i] = pieceList[16 + i] = -1;
    }
}

bool BoardData::pieceList_setEmpty(int* pieceList, int pos)
{
    for (auto sd = 0; sd < 2; sd++) {
        if (pieceList_setEmpty(pieceList, pos, sd)) {
            return true;
        }
    }
    return false;
}

bool BoardData::pieceList_setEmpty(int* pieceList, int pos, int sd)
{
    int d = sd == 0 ? 0 : 16;
    for (auto i = 0; i < 16; i++) {
        if (pieceList[i + d] == pos) {
            pieceList[i + d] = -1;
            return true;
        }
    }

    return false;
}

bool BoardData::pieceList_isDraw() const
{
    return pieceList_isDraw((const int*)pieceList);
}


bool BoardData::pieceList_hasPos(const int* pieceList, int pos)
{
    for (auto i = 0; i < 16; i++) {
        if (pieceList[i] == pos || pieceList[i + 16] == pos) return true;
    }
    return false;
}

bool BoardData::pieceList_hasPos(const int* pieceList, int pos, Side side)
{
    for (auto i = 0, d = side == Side::black ? 0 : 16; i < 16; i++) {
        if (pieceList[i + d] == pos) return true;
    }
    return false;
}

bool BoardData::pieceList_hasDoublePos(const int* pieceList)
{
    for (auto d = 0; d < 17; d += 16) {
        for (auto i = 0; i < 16; i++) {
            if (pieceList[i + d] >= 0) {
                for (auto j = i + 1; j < 16; j++) {
                    if (pieceList[i + d] == pieceList[j + d]) {
                        std::cerr << "Double pos in pieceList i=" << i << ", j=" << j << ", d=" << d
                                  << ", pos=" << pieceList[i + d] << std::endl;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool BoardCore::fromOriginPosition() const
{
    return startFen.empty();
}

std::string BoardCore::getStartingFen() const
{
    return getStartingFen(moveFormat);
}

std::string BoardCore::getStartingFen(const MoveFormat&) const
{
    return startFen;
}

int BoardCore::currentFullMoveCnt() const
{
    auto n = static_cast<int>(histList.size());
    /// who moved first: the side to move now after an even number of plies, the other after an odd
    auto startBlack = (n % 2 == 0) == (side == Side::black) ? 1 : 0;
    return std::max(1, fen_fullMoveCnt) + (n + startBlack) / 2;
}

std::string BoardCore::getFen(bool enpassantLegal, bool horizontalFlip) const
{
    return getFen(enpassantLegal, horizontalFlip, moveFormat);
}

std::string BoardCore::getFen(bool enpassantLegal, int halfCount, int fullMoveCount,
                              bool horizontalFlip) const
{
    return getFen(enpassantLegal, halfCount, fullMoveCount, horizontalFlip, moveFormat);
}

std::string BoardCore::getEPD(bool enpassantLegal, bool withRecords, bool horizontalFlip) const
{
    return getEPD(enpassantLegal, withRecords, horizontalFlip, moveFormat);
}

std::string BoardCore::getEPD(bool enpassantLegal, bool withRecords, const Hist& hist,
                              bool horizontalFlip) const
{
    return getEPD(enpassantLegal, withRecords, hist, horizontalFlip, moveFormat);
}

std::map<std::string, std::string> BoardCore::getEPDMap(bool enpassantLegal, const Hist& hist,
                                                        bool horizontalFlip) const
{
    return getEPDMap(enpassantLegal, hist, horizontalFlip, moveFormat);
}


std::string BoardCore::getFen(bool enpassantLegal, bool horizontalFlip, const MoveFormat& mf) const
{
    auto k = currentFullMoveCnt();
    return getFen(enpassantLegal, quietCnt, k, horizontalFlip, mf);
}

std::string BoardCore::getEPD(bool enpassantLegal, bool withRecords, bool horizontalFlip,
                              const MoveFormat& mf) const
{
    auto hist = histList.empty() ? Hist() : getLastHist();
    return getEPD(enpassantLegal, withRecords, hist, horizontalFlip, mf);
}

std::string BoardCore::getEPD(bool enpassantLegal, bool withRecords, const Hist& hist, bool horizontalFlip,
                              const MoveFormat& mf) const
{
    auto str = getFen(enpassantLegal, -1, -1, horizontalFlip, mf);

    if (withRecords) {
        auto k = currentFullMoveCnt();

        // hmvc halfmove clock, fmvn fullmove number
        str += " hmvc " + std::to_string(quietCnt) + "; fmvn " + std::to_string(k) + ";";

        if (!hist.esVec.empty()) {
            auto es = hist.esVec.begin();
            str += es->toEPDString();
        }

        if (!hist.comment.empty()) {
            str += "c0 \"" + hist.comment + "\";";
        }
    }

    return str;
}

std::map<std::string, std::string> BoardCore::getEPDMap(bool enpassantLegal, const Hist& hist,
                                                        bool horizontalFlip, const MoveFormat& mf) const
{
    std::map<std::string, std::string> theMap;

    theMap["epd"] = getFen(enpassantLegal, -1, -1, horizontalFlip, mf);

    auto k = currentFullMoveCnt();

    // hmvc halfmove clock, fmvn fullmove number
    theMap["hmvc"] = std::to_string(quietCnt);
    theMap["fmvn"] = std::to_string(k);

    if (!hist.esVec.empty()) {
        auto es = hist.esVec.front();
        es.addToEPDMap(theMap);
    }

    if (!hist.comment.empty()) {
        theMap["c0"] = hist.comment;
    }

    return theMap;
}

std::string BoardCore::EPDMap2String(const std::map<std::string, std::string>& theMap)
{
    std::string s;
    auto epdIt = theMap.find("epd");
    if (epdIt != theMap.end()) {
        s = epdIt->second;

        for (auto&& it : theMap) {
            if (it.first != "epd") {
                s += " " + it.first + " ";
                if (it.first == "id" || it.first == "c0" || it.first == "c1") {
                    s += "\"" + it.second + "\";";
                } else {
                    s += it.second + ";";
                }
            }
        }
    }

    return s;
}

void BoardCore::setFen(const std::string& fen)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _setFen(fen);
}

MoveFull BoardCore::createFullMove(int from, int dest, int promotion) const
{
    MoveFull move(from, dest, promotion);
    if (isPositionValid(from)) {
        move.piece = _getPiece(from);
    }
    return move;
}

std::string BoardCore::getUciPositionString(const Move& pondermove, const MoveFormat& mf,
                                           bool forceFen) const
{
    const auto jieqiFen = variant == ChessVariant::jieqi;

    std::string str = "position ";
    if (fromOriginPosition()) {
        str += (forceFen || jieqiFen) ? "fen " + banksia::getOriginFen(variant)
                                      : "startpos";
    } else {
        str += "fen " + getStartingFen(mf);
    }

    if (!histList.empty()) {
        str += " moves";
        for (auto&& hist : histList) {
            str += " " + toString_coordinate(hist.move, mf);
        }
    }

    if (pondermove.isValid()) {
        if (histList.empty()) {
            str += " moves";
        }
        str += " " + toString(pondermove, mf);
    }
    return str;
}

/// Xiangqi only: a jieqi game cannot be replayed from its moves alone (what each covered piece turned out
/// to be is not in the move), so jieqi keeps the full move list.
std::string BoardCore::getUcciPositionString(const Move& pondermove, const MoveFormat& mf, BoardCore* scratch) const
{
    auto last = -1;
    for (auto i = static_cast<int>(histList.size()) - 1; i >= 0; --i) {
        if (!histList[i].cap.isEmpty()) {
            last = i;
            break;
        }
    }

    if (last < 0 || !scratch || variant != ChessVariant::xq || scratch->variant != variant) {
        return getUciPositionString(pondermove, mf, true);
    }

    if (!scratch->newGame(fromOriginPosition() ? std::string() : getStartingFen())) {
        return getUciPositionString(pondermove, mf, true);
    }
    for (auto i = 0; i <= last; ++i) {
        scratch->make(histList[i].move);
    }

    std::string str = "position fen " + scratch->getFen(false, false, mf);
    const auto n = static_cast<int>(histList.size());
    if (last + 1 < n || pondermove.isValid()) {
        str += " moves";
    }
    for (auto i = last + 1; i < n; ++i) {
        str += " " + toString_coordinate(histList[i].move, mf);
    }
    if (pondermove.isValid()) {
        str += " " + toString(pondermove, mf);
    }
    return str;
}

Move BoardCore::moveFromString_coordinate(const std::string& moveString, const MoveFormat& mf) const
{
    if (moveString.length() < 4) return Move::illegalMove;

    int from = coordinateStringToPos(moveString, mf);
    auto str = moveString.substr(coordinateFromLength(from, mf));
    int dest = coordinateStringToPos(str, mf);

    if (!isPositionValid(from) || !isPositionValid(dest)) {
        return Move::illegalMove;
        ;
    }

    auto promotion = EMPTY;
    if (moveString.length() > 4) {
        char ch = moveString.at(4);
        if (ch == '=' && moveString.length() > 5) ch = moveString.at(5);
        if (ch >= 'A' && ch <= 'Z') {
            ch += 'a' - 'A';
        }
        auto t = charactorToPieceType(ch);
        if (Move::isValidPromotion(t)) promotion = t;
    }

    return Move(from, dest, promotion);
}

bool BoardCore::newGame(std::string fen)
{
    return newGame(fen, std::vector<Hist>(), false);
}

bool BoardCore::_newGame(std::string fen)
{
    return _newGame(fen, std::vector<Hist>(), false);
}

bool BoardCore::newGame(std::string fen, const std::vector<Hist>& startMoves, bool createSanString)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    return _newGame(fen, startMoves, createSanString);
}

bool BoardCore::checkMake(const Hist& hist, bool createSanString)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    return _checkMake(hist, createSanString);
}

void BoardCore::_insertHist(const Hist& hist, int atIdx)
{
    if (atIdx >= static_cast<int>(histList.size())) {
        [[maybe_unused]] auto b = _checkMake(hist, true);
        assert(b);
    } else {
        histList.insert(histList.begin() + atIdx, hist);
    }
}

bool BoardCore::_checkMake(const Hist& hist, bool createSanString)
{
    if (_quickCheckMake(hist.move.from, hist.move.dest, hist.move.promotion, createSanString)) {
        auto lastHist = _getLastHistPointer();
        assert(lastHist);
        lastHist->comment = hist.comment;
        lastHist->esVec = hist.esVec;

        if (lastHist->sanString.empty()) {
            lastHist->sanString = hist.sanString;
        }

        return true;
    }

    return false;
}


int BoardCore::_removeHistList(int atPly, int n)
{
    assert(atPly > 0 && static_cast<size_t>(atPly) < histList.size() && n > 0);

    auto cnt = 0;
    auto p = histList.begin() + atPly;

    for (auto i = 0; i < n && histList.size() > static_cast<size_t>(atPly); ++i) {
        histList.erase(p);
        cnt++;
    }

    assert(cnt == n);
    return cnt;
}

bool BoardCore::_newGame(std::string fen, const std::vector<Hist>& startMoves, bool createSanString)
{
    histList.clear();
    firstComment.clear();
    result.reset();

    auto goodFen = _setFen(fen);

    assert(_isHashKeyValid());

    for (auto&& hist : startMoves) {
        _checkMake(hist, createSanString);
    }


    return goodFen && isValid();
}

void BoardCore::_clear()
{
    for (auto&& piece : pieces) {
        piece.setEmpty();
    }
}

void BoardCore::_setFen_basic_2ndpart(const std::vector<std::string>& vec)
{
    side = Side::white;
    if (vec.size() >= 2) {
        auto str = vec.at(1);
        side = str.length() > 0 && str.at(0) == 'w' ? Side::white : Side::black;
    }

    /// Halfmove clock
    quietCnt = 0;
    if (vec.size() >= 5) {
        auto str = vec.at(4);
        try {
            auto k = std::stoi(str);
            if (k >= 0 && k <= 1000) {
                quietCnt = k;
            }
        } catch (const std::exception&) {
        }
    }
    fen_quietCnt = quietCnt;

    /// full move
    fen_fullMoveCnt = 1;
    if (vec.size() >= 6) {
        try {
            auto str = vec.at(5);
            auto k = std::stoi(str);
            if (k >= 1 && k <= 2000) {
                fen_fullMoveCnt = k;
            }
        } catch (const std::exception&) {
        }
    }
}

void BoardCore::setupPieceIndexes()
{
    int idxs[] = { 0, 0 };
    for (auto&& piece : pieces) {
        if (piece.isEmpty()) continue;
        piece.idx = idxs[static_cast<int>(piece.side)]++;
    }
}


bool BoardCore::isHashKeyValid()
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    return _isHashKeyValid();
}

bool BoardCore::_isHashKeyValid()
{
    auto hk = initHashKey();
    if (hashKey == hk) {
        return true;
    }
    std::cout << "BoardCore::isHashKeyValid, hashKey:" << hashKey << ", hk: " << hk << std::endl;
    printOut("BoardCore::isHashKeyValid, INVALID");
    return false;
}

void BoardCore::setHashKey(u64 key)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    hashKey = key;
}

void BoardCore::setupPlyCounters()
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _setupPlyCounters();
}

void BoardCore::_setupPlyCounters()
{
    auto ply = std::max(0, fen_fullMoveCnt - 1) * 2;
    if (startFen.find(" b") != std::string::npos) {
        ply++;
    }

    for (auto&& hist : histList) {
        hist.plyCounter = ply++;
    }
}


bool BoardCore::equalMoveLists(const BoardCore* oBoard, bool embeded) const
{
    assert(oBoard && startFen == oBoard->startFen);

    auto n0 = histList.size(), n1 = oBoard->histList.size();
    if (n0 != n1 && !embeded) {
        return false;
    }

    auto n = std::min(n0, n1);
    for (size_t i = 0; i < n; ++i) {
        if (histList.at(i).move != oBoard->histList.at(i).move) {
            return false;
        }
    }

    return true;
}
bool BoardCore::isLegalMove(int from, int dest, int promotion)
{
    if (!MoveFull::isValid(from, dest)) {
        return false;
    }

    std::lock_guard<std::mutex> dolock(dataMutex);
    return _isLegalMove(from, dest, promotion);
}

bool BoardCore::_isLegalMove(int from, int dest, int promotion)
{
    auto piece = _getPiece(from), cap = _getPiece(dest);

    if (piece.isEmpty() || piece.side != side
        || (piece.side == cap.side && !canMoveOntoOwnPiece(piece, cap))
        || (promotion > KING && !Move::isValidPromotion(promotion))) {
        return false;
    }

    std::vector<MoveFull> moveList;
    _genLegal(moveList, piece.side, from, dest, promotion);
    return !moveList.empty();
}

void BoardCore::gen(std::vector<MoveFull>& moveList, Side attackerSide) const
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _gen(moveList, attackerSide);
}

std::vector<MoveFull> BoardCore::gen(Side attackerSide) const
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    return _gen(attackerSide);
}

void BoardCore::_gen(std::vector<MoveFull>& moves, Side side) const
{
    _gen(moves, side, -1);
}

std::vector<MoveFull> BoardCore::_gen(Side side) const
{
    std::vector<MoveFull> moves;
    _gen(moves, side, -1);
    return moves;
}

void BoardCore::genLegalOnly(std::vector<MoveFull>& moveList, Side attackerSide)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _genLegalOnly(moveList, attackerSide);
}

void BoardCore::_genLegalOnly(std::vector<MoveFull>& moveList, Side attackerSide)
{
    _gen(moveList, attackerSide);

    std::vector<MoveFull> moves;
    Hist hist;
    for (auto&& move : moveList) {
        _make(move, hist);
        if (!_isIncheck(attackerSide)) {
            moves.push_back(move);
        }
        _takeBack(hist);
    }
    moveList = moves;
}

void BoardCore::genLegal(std::vector<MoveFull>& moves, Side side, int from, int dest, int promotion)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _genLegal(moves, side, from, dest, promotion);
}

void BoardCore::_genLegal(std::vector<MoveFull>& moves, Side side, int from, int dest, int promotion)
{
    std::vector<MoveFull> moveList;
    _gen(moveList, side);

    Hist hist;

    /// Only when the caller named one: see movesCarryPromotion().
    auto matchPromotion = movesCarryPromotion();

    for (auto&& move : moveList) {
        if ((from >= 0 && move.from != from) || (dest >= 0 && move.dest != dest)
            || (matchPromotion && promotion > KING && promotion != move.promotion)) {
            continue;
        }

        _make(move, hist);
        if (!_isIncheck(side)) {
            moves.push_back(move);
        }
        _takeBack(hist);
    }
}


bool BoardCore::checkMake(int from, int dest, int promotion)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    return _checkMake(from, dest, promotion);
}

bool BoardCore::isIncheck(Side beingAttackedSide) const
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    return _isIncheck(beingAttackedSide);
}

bool BoardCore::_quickCheck_rook(int from, int dest, bool checkMiddle) const
{
    // same row
    if (getRow(from) == getRow(dest)) {
        if (checkMiddle) {
            auto d = from < dest ? +1 : -1;
            for (auto i = from + d, step = 0; i != dest; i += d, step++) {
                assert(step < 8);
                if (!_isEmpty(i)) {
                    return false;
                }
            }
        }
        return true;
    }

    if (getColumn(from) != getColumn(dest)) {
        return false;
    }

    // same file
    if (checkMiddle) {
        auto c = columnCount();
        auto d = from < dest ? c : -c;
        for (auto i = from + d, step = 0; i != dest; i += d, step++) {
            assert(step < 8);
            if (!_isEmpty(i)) {
                return false;
            }
        }
    }

    return true;
}

int BoardCore::findKing(Side side) const
{
    for (auto pos = 0; pos < int(pieces.size()); ++pos) {
        if (_isPiece(pos, KING, side)) {
            return pos;
        }
    }
    return -1;
}

void BoardCore::make(const MoveFull& move)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _make(move);
}

void BoardCore::takeBack()
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _takeBack();
}

void BoardCore::make(const MoveFull& move, Hist& hist)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _make(move, hist);
}

void BoardCore::takeBack(const Hist& hist)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    _takeBack(hist);
}

void BoardCore::flipSide()
{
    side = xSide(side);
    hashKey ^= xorSideHashKey();
}

void BoardCore::_make(const MoveFull& move)
{
    Hist hist;
    _make(move, hist);
    histList.push_back(hist);

    flipSide();
}


void BoardCore::_takeBack()
{
    if (histList.empty()) {
        return;
    }

    auto hist = histList.back();
    histList.pop_back();

    _takeBack(hist);
    side = xSide(side);
}

std::chrono::milliseconds::rep now()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
}


Move BoardCore::flip(const Move& move, FlipMode flipMode) const
{
    auto m = move;
    m.from = int8_t(flip(m.from, flipMode));
    m.dest = int8_t(flip(m.dest, flipMode));
    return m;
}

MoveFull BoardCore::flip(const MoveFull& move, FlipMode flipMode) const
{
    auto m = move;
    m.from = int8_t(flip(m.from, flipMode));
    m.dest = int8_t(flip(m.dest, flipMode));
    return m;
}

/// flipflip_x[oMode] is the mode of applying oMode, then x:
///     flip(flip(pos, oMode), x) == flip(pos, flipflip_x[oMode])
#ifdef _CHESS_
/// Chess has the 8 modes of the square board (none, horizontal, vertical, flipVH, flipHV, rotate90,
/// rotate, rotate270, the order of the enum)
static const FlipMode flipflip_h[]
        = { FlipMode::horizontal, FlipMode::none, FlipMode::rotate, FlipMode::rotate90,
            FlipMode::rotate270, FlipMode::flipVH, FlipMode::vertical, FlipMode::flipHV };
static const FlipMode flipflip_v[]
        = { FlipMode::vertical, FlipMode::rotate, FlipMode::none, FlipMode::rotate270,
            FlipMode::rotate90, FlipMode::flipHV, FlipMode::horizontal, FlipMode::flipVH };
static const FlipMode flipflip_r[]
        = { FlipMode::rotate, FlipMode::vertical, FlipMode::horizontal, FlipMode::flipHV,
            FlipMode::flipVH, FlipMode::rotate270, FlipMode::none, FlipMode::rotate90 };
static const FlipMode flipflip_vh[]
        = { FlipMode::flipVH, FlipMode::rotate270, FlipMode::rotate90, FlipMode::none,
            FlipMode::rotate, FlipMode::vertical, FlipMode::flipHV, FlipMode::horizontal };
static const FlipMode flipflip_hv[]
        = { FlipMode::flipHV, FlipMode::rotate90, FlipMode::rotate270, FlipMode::rotate,
            FlipMode::none, FlipMode::horizontal, FlipMode::flipVH, FlipMode::vertical };
static const FlipMode flipflip_r90[]
        = { FlipMode::rotate90, FlipMode::flipHV, FlipMode::flipVH, FlipMode::horizontal,
            FlipMode::vertical, FlipMode::rotate, FlipMode::rotate270, FlipMode::none };
static const FlipMode flipflip_r270[]
        = { FlipMode::rotate270, FlipMode::flipVH, FlipMode::flipHV, FlipMode::vertical,
            FlipMode::horizontal, FlipMode::none, FlipMode::rotate90, FlipMode::rotate };
#else
static const FlipMode flipflip_h[]
        = { FlipMode::horizontal, FlipMode::none, FlipMode::rotate, FlipMode::vertical };
static const FlipMode flipflip_v[]
        = { FlipMode::vertical, FlipMode::rotate, FlipMode::none, FlipMode::horizontal };
static const FlipMode flipflip_r[]
        = { FlipMode::rotate, FlipMode::vertical, FlipMode::horizontal, FlipMode::none };
#endif

FlipMode BoardCore::flip(FlipMode oMode, FlipMode flipMode)
{
    const auto k = static_cast<int>(oMode);
    switch (flipMode) {
        case FlipMode::none:
            break;
        case FlipMode::horizontal:
            return flipflip_h[k];
        case FlipMode::vertical:
            return flipflip_v[k];
        case FlipMode::rotate:
            return flipflip_r[k];
#ifdef _CHESS_
        case FlipMode::flipVH:
            return flipflip_vh[k];
        case FlipMode::flipHV:
            return flipflip_hv[k];
        case FlipMode::rotate90:
            return flipflip_r90[k];
        case FlipMode::rotate270:
            return flipflip_r270[k];
#else
        default:
            break;
#endif
    }
    return oMode;
}

std::string BoardCore::toString(const MoveFull& move)
{
    return toString(move, moveFormat);
}

std::string BoardCore::toString(const Hist& hist, Notation notation) const
{
    return toString(hist, notation, moveFormat);
}

std::string BoardCore::toString(const Move& move)
{
    return toString(move, moveFormat);
}

std::string BoardCore::toString(const Hist& hist, Notation notation, const MoveFormat& mf) const
{
    switch (notation) {
        case Notation::san:
            return toString_san(hist, mf);
        case Notation::lan:
            return toString_lan(hist);
        case Notation::algebraic_coordinate:
            return toString_coordinate(hist.move, mf);
        default:
            break;
    }
    return toString_traditional(hist.move, notation, mf);
}

std::string BoardCore::toString_coordinate(const MoveFull& move) const
{
    return toString_coordinate(move, moveFormat);
}

std::string BoardCore::toString_coordinate(const MoveFull& move, const MoveFormat& mf) const
{
    return toString(move, mf);
}

std::string BoardCore::toString_traditional(const MoveFull& move, Notation, const MoveFormat& mf) const
{
    assert(false);
    return toString(move, mf);
}

std::string BoardCore::toString_san(const Hist& hist) const
{
    return hist.sanString;
}

std::string BoardCore::toString_lan(const Hist& hist) const
{
    return toString_lan(hist.move, variant);
}

std::string BoardCore::toString_lan(const MoveFull& move, ChessVariant variant)
{
    std::string str;

    auto isChess = isChessFamily(variant);
    /// a piece's letter from its own variant's table: xiangqi pieces were named by the chess table, so a
    /// cannon (type 5, the chess knight) was written "Nh2e2"
    auto letter = [&](int type) {
        auto ch = isChess ? chessPieceType2Char(type) : xqPieceType2Char(type, banksia::moveFormat);
        return static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    };
    if ((isChess && move.piece.type != PAWNSTD) || (!isChess && move.piece.type != PAWNXQ)) {
        str += letter(move.piece.type);
    }

    if (isChess) {
        str += chessPosToCoordinateString(move.from) + chessPosToCoordinateString(move.dest);
    } else {
        str += xqPosToCoordinateString(move.from, banksia::moveFormat)
               + xqPosToCoordinateString(move.dest, banksia::moveFormat);
    }

    if (move.promotion) {
        str += "=";
        str += isChess ? chessPieceType2Char(move.promotion) : xqPieceType2Char(move.promotion, banksia::moveFormat);
    }
    return str;
}


Eco BoardCore::commentEco()
{
    for (int64_t n = histList.size(), i = n; i > 0; i--) {
        auto h = i == n ? hashKey : histList.at(i).hashKey;
        auto eco = getEco(h);
        if (eco.isEmpty()) {
            continue;
        }

        {
            auto& hist = histList[i - 1];
            auto ecoString = eco.toBriefString();

            if (hist.comment.find(ecoString) == std::string::npos) {
                hist.comment += ecoString;
            }
        }

        // Clear all ECOs which are commented before
        for (i -= 2; i >= 0; --i) {
            auto& hist = histList[i];
            if (hist.comment.size() < 5) continue;
            auto p = hist.comment.find(": ");
            if (p != 3) continue;
            auto s = hist.comment.substr(0, 3);

            if (isEcoName(s)) {
                hist.comment = "";
            }
        }
        return eco;
    }
    return Eco();
}

std::vector<HistBasic> BoardCore::_parsePv(const std::string& pvString, bool isCoordinateOnly,
                                           const MoveFormat& mf)
{
    auto vec = banksia::splitString(pvString, ' ');

    std::vector<HistBasic> pvhist;

    for (auto&& s : vec) {
        if (s.empty()) continue;
        auto move = moveFromString_coordinate(s, mf);
        if (!isValid(move) && !isCoordinateOnly) {
            move = moveFromString_san(s, mf);
        }

        if (!isValid(move) || !_checkMake(move.from, move.dest, move.promotion)) {
            break;
        }
        pvhist.push_back(histList.back());
    }

    return pvhist;
}


/// A comment's text as it may stand between "{" and "}": a PGN comment ends at the first "}" and
/// cannot hold another "{" (PGN standard 5). Comments read from other files sometimes do ("e4
/// {trumpets blaring"): written as they were, the rest of the game
static std::string pgnCommentText(std::string s)
{
    for (auto&& ch : s) {
        if (ch == '{') ch = '(';
        else if (ch == '}') ch = ')';
    }
    return s;
}

std::string BoardCore::toMoveListString(Notation notation, int itemPerLine, int fullMoveCnt,
                                        bool withComputingInfo, bool pawnUnit, int precision) const
{
    return toMoveListString(notation, moveFormat, itemPerLine, fullMoveCnt, withComputingInfo, pawnUnit,
                            precision);
}

std::string BoardCore::toMoveListString(Notation notation, const MoveFormat& mf, int itemPerLine,
                                        int fullMoveCnt, bool withComputingInfo, bool pawnUnit,
                                        int precision) const
{
    return toMoveListString(histList, notation, mf, itemPerLine, fullMoveCnt, withComputingInfo, pawnUnit,
                            precision, [this](const MoveFull& move, Notation n, const MoveFormat& f) {
                                switch (n) {
                                    case Notation::lan:
                                        return toString_lan(move, variant);
                                    case Notation::algebraic_coordinate:
                                        return toString_coordinate(move, f);
                                    default:
                                        /// chess has no traditional notation: its board writes coordinates
                                        return toString_traditional(move, n, f);
                                }
                            });
}


std::string BoardCore::toMoveListString(const std::vector<Hist>& histList, Notation notation,
                                        const MoveFormat& mf, int itemPerLine, int fullMoveCnt,
                                        bool withComputingInfo, bool pawnUnit, int precision,
                                        const MoveStringFunc& moveString)
{
    std::string str;

    auto c = 0;
    for (size_t i = 0, n = histList.size(); i < n; i++) {
        auto hist = histList.at(i);

        if (c) str += " ";

        auto moveCounter = fullMoveCnt > 0 && (i == 0 || hist.move.piece.side == Side::white);
        if (moveCounter) {
            str += std::to_string(fullMoveCnt + static_cast<int>(i + 1) / 2) + ".";
            if (hist.move.piece.side == Side::black) {
                str += "..";
            }
        }

        switch (notation) {
            case Notation::san:
                str += hist.sanString;
                break;

            default:
                str += moveString(hist.move, notation, mf);
                break;
        }

        // Comment
        auto haveComment = false;
        if (withComputingInfo) {
            auto s = hist.computingString(pawnUnit, false, precision);
            if (!s.empty()) {
                haveComment = true;
                str += " {" + s;
            }
        }

        if (!hist.comment.empty()) {
            str += (haveComment ? "; " : " {");

            haveComment = true;
            str += pgnCommentText(hist.comment);
        }

        if (haveComment) {
            str += "} ";
        }

        c++;
        if (itemPerLine > 0 && !moveCounter && c + 1 >= itemPerLine) {
            c = 0;
            str += "\n";
        }
    }

    return str;
}


std::string BoardCore::toPgn(const PgnRecord* record) const
{
    std::string headString, eventString, resultString, moveText;
    auto haveFEN = false;

    if (record) {
        for (auto&& it : record->tags) {
            auto tag = it.first, ss = it.second;
            std::string value;
            for (auto ch : ss) {
                if (ch == '"' || ch == '\\') {
                    value += '\\';
                }
                value += ch;
            }
            auto s = "[" + tag + " \"" + value + "\"]\n";

            if (tag == "Event") {
                eventString = s;
            } else {
                headString += s;
                if (tag == "FEN") haveFEN = true;
                if (tag == "Result") resultString = ss;
            }
        }

        moveText = record->moveText ? record->moveText : record->moveString;
    }

    if (eventString.empty()) {
        eventString = "[Event \"\"]\n";
    }

    if (resultString.empty()) {
        resultString = "*";
        headString += "[Result \"*\"]\n";
    }

    std::ostringstream stringStream;
    stringStream << eventString << headString;

    if (variant == ChessVariant::chess960 || variant == ChessVariant::jieqi) {
        stringStream << "[Variant \"" << banksia::chessVariant2String(variant) << "\"]\n";
    }

    if (!haveFEN && !startFen.empty()) {
        stringStream << "[FEN \"" << startFen << "\"]\n[SetUp \"1\"]\n";
    }

    stringStream << "\n";

    auto parsed = false;
    if (moveText.empty()) {
        parsed = true;
        moveText = toMoveListString(Notation::san, moveFormat, 8, 1, true);
    }

    if (!firstComment.empty()) {
        stringStream << "{" << pgnCommentText(firstComment) << "}\n";
    }
    stringStream << moveText;

    if (parsed && !resultString.empty()) {
        stringStream << " " << resultString;
    }

    return stringStream.str();
}

void BoardCore::flip(FlipMode flipMode)
{
    if (flipMode == FlipMode::none) {
        return;
    }

    std::vector<Hist> hlist;
    const auto keepHistory = flipSwapsSides();
    if (keepHistory) {
        hlist = histList;
        while (!histList.empty()) {
            _takeBack();
        }
    } else {
        histList.clear();
    }

    switch (flipMode) {
        case FlipMode::none:
            return;
        case FlipMode::horizontal: {
            auto mr = size() / columnCount();
            auto halfc = columnCount() / 2;
            for (auto r = 0; r < mr; r++) {
                auto pos = r * columnCount();
                for (auto f = 0; f < halfc; f++) {
                    std::swap(pieces[pos + f], pieces[pos + columnCount() - 1 - f]);
                }
            }
            break;
        }

        case FlipMode::vertical:
        case FlipMode::rotate: {
            auto sz = size();
            auto halfsz = sz / 2;
            auto mr = sz / columnCount();
            auto changeSide = flipSwapsSides();
            for (auto r0 = 0; r0 < halfsz; r0++) {
                auto r1 = flipMode == FlipMode::vertical
                                  ? (mr - 1 - r0 / columnCount()) * columnCount() + r0 % columnCount()
                                  : sz - 1 - r0;

                assert(r0 < halfsz && halfsz <= r1);
                std::swap(pieces[r0], pieces[r1]);

                if (changeSide) {
                    if (!pieces[r0].isEmpty()) {
                        pieces[r0].side = xSide(pieces[r0].side);
                    }
                    if (!pieces[r1].isEmpty()) {
                        pieces[r1].side = xSide(pieces[r1].side);
                    }
                }
            }

            if (changeSide) {
                side = xSide(side);
            }
        }

        default:
            break;
    }

    pieceList_setupAll();

    _setFenComplete();

    if (!startFen.empty()) {
        startFen = getFen();
    }

    for (auto&& h : hlist) {
        auto m = flip(h.move, flipMode);
        [[maybe_unused]] auto ok = _quickCheckMake(m.from, m.dest, m.promotion, false);
        assert(ok);
        if (!ok) {
            /// Should not happen for a xiangqi flip, and losing the rest of the
            /// history is better than leaving the board mid-replay.
            break;
        }
    }
}


void BoardCore::flipPieceColors()
{
    for (auto&& piece : pieces) {
        if (piece.isEmpty()) {
            continue;
        }

        piece.side = xSide(piece.side);
    }

    side = xSide(side);
    setupPieceCount();
    hashKey = initHashKey();
}

#define HAVE_COMMENT_BIT (1 << 7)
#define BOARD_MAX_MEMLEN 0x3fff


bool BoardCore::sameContent(BoardCore* board) const
{
    auto same = false;
    if (board && variant == board->variant && histList.size() == board->histList.size()
        && getStartingFen(moveFormat) == board->getStartingFen(moveFormat)) {
        same = true;
        for (size_t i = 0; i < board->histList.size(); i++) {
            auto hist0 = histList.at(i);
            auto hist1 = board->histList.at(i);
            if (hist0.move != hist1.move) {
                same = false;
                break;
            }
        }
    }
    return same;
}

/// Check mate, 50 moves rule
Result BoardCore::rule()
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    assert(_isHashKeyValid());
    Result result;

    /// 50 moves
    if (quietCnt >= 50 * 2) {
        result.result = ResultType::draw;
        result.reason = ReasonType::fiftymoves;
        return result;
    }

    /// Mated or stalemate
    auto haveLegalMove = false;
    std::vector<MoveFull> moveList;
    _gen(moveList, side);
    for (auto&& move : moveList) {
        Hist hist;
        _make(move, hist);
        haveLegalMove = !_isIncheck(side);
        _takeBack(hist);
        if (haveLegalMove) break;
    }

    if (!haveLegalMove) {
        if (_isIncheck(side)) {
            result.result = side == Side::white ? ResultType::loss : ResultType::win;
            result.reason = ReasonType::mate;
        } else if (stalemateLoses()) {
            result.result = side == Side::white ? ResultType::loss : ResultType::win;
            result.reason = ReasonType::stalemate;
        } else {
            result.result = ResultType::draw;
            result.reason = ReasonType::stalemate;
        }
        return result;
    }

    if (quietCnt < repetitionThreatHold * 4) {
        return result;
    }

    auto cnt = 0;
    auto i = int(histList.size()), k = i - quietCnt;
    for (i -= 2; i >= 0 && i >= k; i -= 2) {
        auto hist = histList.at(i);
        if (hist.hashKey == hashKey) {
            cnt++;
            if (cnt >= repetitionThreatHold) {
                auto repeatLen = int(histList.size()) - i;
                return ruleRepetition(repeatLen);
            }
        }
    }

    return result;
}


Result BoardCore::adjudicationDraw(bool oneSide, int minPly, int plyRange, int scoreRange) const
{
    Result result;
    assert(result.isNone());

    auto len = static_cast<int>(histList.size());
    if (len >= minPly && len > plyRange) {
        auto draw = true;
        for (int i = 0, k = len - 1; i < plyRange && k >= 0; i++, k--) {
            bool theSide = (i & 1) == 0;
            if (oneSide && !theSide) {
                continue;
            }

            auto hist = histList.at(k);
            EngineScore es;
            if (!hist.esVec.empty()) {
                es = hist.esVec.front();
            }
            if (es.mating || !hist.cap.isEmpty() || isPawnMove(hist.move)
                || std::abs(es.score) > scoreRange) { // ScoreNull > 9
                draw = false;
                break;
            }
        }

        if (draw) {
            result.result = ResultType::draw;
            result.reason = ReasonType::adjudication_score;
        }
    }

    return result;
}


/// Warning: the current side is not computer side we consider
Result BoardCore::adjudicationScoreResign(bool oneSide, int plyRange, int scoreRange) const
{
    assert(scoreRange < 0);
    Result result;

    auto len = static_cast<int>(histList.size());
    if (scoreRange < 0 && plyRange > 0 && len >= plyRange) {
        auto resign = true;
        for (auto i = 0; i < len; i++) {
            bool theSide = (i & 1) == 0;
            if (oneSide && !theSide) {
                continue;
            }
            auto hist = histList.at(histList.size() - i - 1);
            EngineScore es;
            if (!hist.esVec.empty()) {
                es = hist.esVec.front();
            }

            if (es.score == ScoreNull
                || (es.mating && ((theSide && es.score > 0) || (!theSide && !oneSide && es.score < 0)))
                || (theSide && !es.mating && es.score > scoreRange)
                || (!theSide && !oneSide && !es.mating && es.score < -scoreRange)) {
                resign = false;
                break;
            }

            if (theSide) {
                plyRange--;
                if (plyRange <= 0) {
                    break;
                }
            }
        }

        if (resign && plyRange <= 0) {
            result.result
                    = side == Side::white ? ResultType::win : ResultType::loss; // board->side = opposite
            result.reason = ReasonType::adjudication_score;
        }
    }

    return result;
}


void smartFilterComment(std::string& comment)
{
    auto p = comment.find("[%clk");
    if (p != std::string::npos) {
        auto q = comment.find(']', p + 6);

        if (p <= 2 && q >= comment.size() - 2) {
            comment.clear();
        } else {
            std::string s;

            if (p > 2) {
                s = comment.substr(0, p - 1);
            }


            if (q < comment.size() - 2) {
                s += comment.substr(q + 1);
            }

            banksia::trim(s);
            comment = s;
        }
    }
}

bool BoardCore::fromMoveList(const PgnRecord& record, Notation notation, int flag)
{
    return fromMoveList(record, notation, moveFormat, flag);
}

bool BoardCore::fromMoveList(const PgnRecord& record, Notation notation, const MoveFormat& mf, int flag)
{
    std::lock_guard<std::mutex> dolock(dataMutex);
    parseMoveErrorCnt = 0;

    enum class State { none, move, comment, comment_variation, commentRestOfLine, evalsym, counter };

    auto st = State::none;

    std::vector<std::string> moveStringVec;
    std::map<size_t, std::string> commentMap;

    std::string moveString, comment, esym, variation_as_comment;

    auto ok = true;
    auto variation_as_comment_level = 0;
    auto variationInBrace = false;
    char ch = 0, prevch = 0;

    const char* p = record.moveText ? record.moveText : record.moveString.c_str();
    for (size_t i = 0, len = strlen(p); i < len && ok; i++) {
        prevch = ch;
        ch = p[i];

        switch (st) {
            case State::none:
                if (isalpha(ch)) { // ch < 128 to avoid some Unicode
                    moveString = ch;
                    st = State::move;
                } else if (ch == '!' || ch == '?') {
                    esym = ch;
                    st = State::evalsym;
                } else if (ch == '{') {
                    // comments by semicolon or escape mechanism % in the header,
                    comment.clear();
                    st = State::comment;
                } else if (ch == ';' || (ch == '%' && (i == 0 || prevch == '\r' || prevch == '\n'))) {
                    // comments by semicolon or escape mechanism % in the header,
                    comment.clear();
                    st = State::commentRestOfLine;
                } else if (ch == '(') {
                    /// Variations are skipped, not stored: a tournament plays
                    /// one line per game and has nothing to do with the
                    /// alternatives an annotator wrote beside it.
                    variation_as_comment_level = 1;
                    variationInBrace = false;
                    comment.clear();
                    st = State::comment_variation;
                } else if (ch == ')') {
                    /// A stray closing bracket: the opening one, and the
                    /// variation behind it, were consumed above.
                } else if (isdigit(ch)) {
                    st = State::counter;
                }
                break;

            case State::move:
                if (isalnum(ch) || ch == '=' || ch == '+' || (ch == '-' && (prevch == 'O' || prevch == '0'))
                    || isMoveTextChar(ch)) { // O-O
                    moveString += ch;
                } else {
                    // 17. Qd4 gxf1=Q+
                    if (moveString.length() < 2 || moveString.length() > 8) {
                        ok = false;
                        if (len - i > 20) {
                            parseMoveErrorCnt++;
                        }
                        break;
                    }

                    moveStringVec.push_back(moveString);
                    moveString.clear();

                    i--;
                    st = State::none;
                }

                break;

            case State::evalsym:
                /// ?!, !! and the rest are annotations for a reader, not
                /// information a tournament acts on. Consume them and move on.
                if (ch == '!' || ch == '?') {
                    break;
                }

                i--;
                st = State::none;
                break;


            case State::comment_variation:
                if (variation_as_comment_level) {
                    /// Brackets inside a comment of the variation, "{(11.a3!?)}", are text
                    if (variationInBrace) {
                        if (ch == '}') {
                            variationInBrace = false;
                        }
                    } else if (ch == '{') {
                        variationInBrace = true;
                    } else if (ch == '(') {
                        variation_as_comment_level++;
                        break;
                    } else if (ch == ')') {
                        variation_as_comment_level--;
                        if (variation_as_comment_level == 0) {
                            st = State::none;
                            break;
                        }
                    }
                }
            case State::commentRestOfLine:
            case State::comment:
                if ((st == State::comment && ch == '}')
                    || (st == State::comment_variation && variation_as_comment_level == 0)
                    || (st == State::commentRestOfLine && (ch == '\n' || ch == '\r'))) {
                    comment = rtrim(comment);

                    if (flag & ParseMoveListFlag_smartComment) {
                        smartFilterComment(comment);
                    }
                    if ((flag & ParseMoveListFlag_discardComment) == 0 && !comment.empty()) {
                        auto k = moveStringVec.size();
                        auto it = commentMap.find(k);
                        if (it != commentMap.end()) {
                            comment = it->second + " " + comment;
                        }

                        commentMap[k] = comment;
                        comment.clear();
                    }
                    st = State::none;
                    break;
                }

                if ((flag & ParseMoveListFlag_discardComment) == 0) {
                    if (!comment.empty() || ch < 0 || ch > ' ') { // trim left
                        // remove new line charators in the middle
                        if (ch == '\r' || ch == '\n') {
                            ch = ' ';
                            if (prevch == ' ') {
                                break;
                            }
                        }
                        comment += ch;
                    }
                }
                break;


            case State::counter:
                if (isalnum(ch)) {
                    break;
                }
                if (ch != '.') { // && ch != ')') {
                    i--;
                }

                st = State::none;
                break;

                //            default:
        }
    }

    if (moveString.size() > 1 && moveString.size() < 10) {
        moveStringVec.push_back(moveString);
    }

    if (!comment.empty()) {
        commentMap[moveStringVec.size()] = comment;
    }

    _fromMoveList(record, notation, mf, flag, 0, moveStringVec, commentMap);
    // first comments
    {
        firstComment.clear();
        auto it = commentMap.find(0);
        if (it != commentMap.end()) {
            firstComment = it->second;
        }
    }

    return true;
}


/// Take back on the board only, thus don't use _takeBack() but _takeBack(hist) and xchange the side

bool BoardCore::_fromMoveList(const PgnRecord&, Notation notation, MoveFormat mf, int flag,

                              int startIdx, const std::vector<std::string>& moveStringVec,
                              const std::map<size_t, std::string>& commentMap)
{
    assert(pieceList_isValid());

    detectMoveFormat(moveStringVec, mf);

    for ([[maybe_unused]] size_t i = startIdx, coordinateCnt = 0; i < moveStringVec.size(); i++) {
        auto ss = moveStringVec.at(i);
        assert(!ss.empty());

        /// Ignore string with $ such as $10 (from Lichess games)
        if (ss.at(0) == '$' && ss.length() > 1 && std::isdigit(ss.at(1))) {
            continue;
        }


        Move move = Move::illegalMove;

        if (notation == Notation::san) {
            move = moveFromString_san(ss, mf);
        }
        if (!isValid(move)) { /// the xiangqi notations; illegalMove for other variants
            move = moveFromString_xq(ss, mf);
        }
        if (!isValid(move)) {
            move = moveFromString_coordinate(ss, mf);

            if (notation == Notation::san && move != Move::illegalMove) {
                coordinateCnt++;
            }
        }

        if (!isValid(move)) { // move == Move::illegalMove) {
            parseMoveErrorCnt++;
            return false;
        }

        if (!isParsedMoveValid(move)) {
            parseMoveErrorCnt++;
            return false;
        }

        /// Parse comment before making move for parsing pv
        auto hasComment = false;

        Hist tmphist;
        if (!commentMap.empty()) {
            auto it = commentMap.find(i + 1);
            if (it != commentMap.end()) {
                tmphist.comment = it->second;
                hasComment = true;
            }
        }

        std::string fenString;
        if (flag & ParseMoveListFlag_create_fen) {
            fenString = getFen(false);
        }

        /// Making move
        if (flag & ParseMoveListFlag_quick_check) {
            if (!_quickCheckMake(move.from, move.dest, move.promotion,
                                 (flag & ParseMoveListFlag_create_san))) {
                parseMoveErrorCnt++;
                return false;
            }
        } else {
            if (!_checkMake(move.from, move.dest, move.promotion)) {
                parseMoveErrorCnt++;
                return false;
            }
        }

        assert(!histList.empty());
        if (hasComment) {
            histList.back().comment = tmphist.comment;
            histList.back().esVec = tmphist.esVec;
        }

        if (flag & ParseMoveListFlag_create_fen) {
            histList.back().fenString = fenString;
        }
    }

    return true;
}


// Detect if it is correct FEN and variant
std::set<ChessVariant> BoardCore::detectVariantFromFENString(const std::string& fenString)
{
    std::set<ChessVariant> theSet;

    auto vec = splitString(fenString, ' ');
    auto sz = vec.size();
    if (!sz) return theSet;

    std::vector<char> board;
    [[maybe_unused]] auto slashCnt = 0, jieqiCnt = 0, errCnt = 0;
    for (auto ch : vec.at(0)) {
        /// a jieqi FEN lists the men taken after the last rank, "…/X3KA3[B1R1r1c2] b": not squares
        if (ch == '[') {
            break;
        }
        if (ch == '/') {
            slashCnt++;
        } else {
            if (std::isalpha(ch)) {
                board.push_back(ch);
                if (ch == 'X' || ch == 'x') jieqiCnt++;
            } else if (std::isdigit(ch)) {
                int k = ch - '0';
                for (auto i = 0; i < k; ++i)
                    board.push_back(' ');
            } else {
                errCnt++;
                if (errCnt > 3) return theSet;
            }
        }
    }

    // not FEN or not known variant
    auto boardsz = board.size();
    if (slashCnt < 4 || (boardsz != 64 && boardsz != 90)) {
        return theSet;
    }


    if (boardsz == 64) {
        // Check castling
        if (sz >= 3 && vec.at(2) != "-") {
            auto s = vec.at(2);

            [[maybe_unused]] auto stdCnt = 0;
            for (auto&& ch : s) {
                [[maybe_unused]] auto v = ChessVariant::standard;
                if (std::isalpha(ch)) {
                    switch (ch) {
                        case 'K':
                            if (board.at(60) != 'K' || board.at(63) != 'R') {
                                theSet.insert(ChessVariant::chess960);
                                return theSet;
                            }
                            stdCnt++;
                            break;
                        case 'Q':
                            if (board.at(60) != 'K' || board.at(56) != 'R') {
                                theSet.insert(ChessVariant::chess960);
                                return theSet;
                            }
                            stdCnt++;
                            break;
                        case 'k':
                            if (board.at(4) != 'k' || board.at(7) != 'r') {
                                theSet.insert(ChessVariant::chess960);
                                return theSet;
                            }
                            stdCnt++;
                            break;
                        case 'q':
                            if (board.at(4) != 'k' || board.at(0) != 'r') {
                                theSet.insert(ChessVariant::chess960);
                                return theSet;
                            }
                            stdCnt++;
                            break;
                        default:
                            theSet.insert(ChessVariant::chess960);
                            return theSet;
                    }
                }
            }
        }

        // Not enough info, both should be OK
        theSet.insert(ChessVariant::standard);
        theSet.insert(ChessVariant::chess960);
        return theSet;
    }

#ifdef _JIEQI_
    theSet.insert(jieqiCnt ? ChessVariant::jieqi : ChessVariant::xq);
#else
    theSet.insert(ChessVariant::xq);
#endif
    return theSet;
}


std::string BoardCore::getEcoBriefString(u64 key) const
{
    return getEco(key).toBriefString();
}


Eco BoardCore::getLastEco() const
{
    Eco eco;
    for (auto&& hist : histList) {
        auto e = getEco(hist.hashKey);
        if (!e.isEmpty()) {
            eco = e;
        }
    }

    /// hist.hashKey is the key before its move, so the position after the last move is the board's
    /// own one
    if (!histList.empty()) {
        auto e = getEco(hashKey);
        if (!e.isEmpty()) {
            eco = e;
        }
    }

    return eco;
}


std::vector<MoveFull> BoardCore::probeEgtbAll() const
{
    return std::vector<MoveFull>();
}
