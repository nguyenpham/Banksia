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
#include <algorithm>
#include "compplayer.h"

#ifdef _CHESS_
#include "chess/chess.h"
#endif

#ifdef _XIANGQI_
#include "xq/xq.h"
#endif

using namespace banksia;

void EvalRecord::clear()
{
    engineScoreList.clear();
    specialValueMap.clear();
    engineStringList.clear();
}


bool EvalRecord::hasTbhits() const
{
    for (auto&& es : engineScoreList) {
        if (es.tbhits > 0) {
            return true;
        }
    }
    return false;
}

bool EvalRecord::hasWDL() const
{
    for (auto&& es : engineScoreList) {
        if (!es.wdl.empty()) {
            return true;
        }
    }
    return false;
}

bool EvalRecord::hasMultiPV() const
{
    for (auto&& es : engineScoreList) {
        if (es.multipv > 1) {
            return true;
        }
    }
    return false;
}

bool EvalRecord::hasNNUE() const
{
    for (auto&& es : engineScoreList) {
        if (es.nnuehits > 0) {
            return true;
        }
    }
    return false;
}

bool EvalRecord::hasMovesLeft() const
{
    for (auto&& es : engineScoreList) {
        if (es.movesleft >= 0) {
            return true;
        }
    }
    return false;
}

void EvalRecord::addScore(const EngineScore& es, bool statusLine)
{
    /// Stockfish's "info depth 30 currmove ..." comes before the lines of depth 30: the line of depth 29
    /// was listed again as one of depth 30 (2026-12-25, ported from banksiagui, its docs/engine-info.md §7).
    /// An engine that never sent a PV keeps its rows of depth and nodes.
    if (statusLine && !es.pv.empty()
        && (engineScoreList.empty() || engineScoreList.front().depth != es.depth
            || engineScoreList.front().multipv != es.multipv)) {
        return;
    }

    if (engineScoreList.empty() || engineScoreList.front().depth != es.depth
        || engineScoreList.front().multipv != es.multipv) {
        if (!engineScoreList.empty() && engineScoreList.front().empty()) {
            engineScoreList.erase(engineScoreList.begin());
        }
        engineScoreList.insert(engineScoreList.begin(), es);
    } else {
        engineScoreList.front().merge(es);
    }
}


const int maxStringListCnt = 100;

bool EvalRecord::addString(const std::string& str)
{
    /// Don't add if the string is existent already
    /// This one from Stockfish experience with a lot of string "NNUE evaluation using nn-3475407dc199.nnue enabled"
    for (auto&& s : engineStringList) {
        if (s == str) {
            return false;
        }
    }

    while (engineStringList.size() >= maxStringListCnt) {
        for (auto i = 0; i < 5; i++) {
            engineStringList.erase(engineStringList.begin());
        }
    }
    engineStringList.push_back(str);
    return true;
}

CompPlayer::~CompPlayer()
{
    if (pvBoard) {
        delete pvBoard;
        pvBoard = nullptr;
    }
}


std::string CompPlayer::getSpecialString(Notation notation, const MoveFormat& mf) const
{
    (void)mf;

    /// Snapshot under esMutex instead of reading the live member.
    ///
    /// This runs on the GUI thread while the engine's reader thread is updating
    /// es. Several of the fields read below (ponderHist.sanString, currMove,
    /// currMoveHist.sanString) are std::strings, so an unsynchronised read could
    /// copy a buffer that the writer had just freed. Reading a single consistent
    /// snapshot also stops the string being built from a mix of two updates.
    const EngineScore es = getEs();

    std::string str;
    if (es.hashusage >= 0) {
        str += "hashfull: " + std::to_string(es.hashusage / 10) + "%";
    }
    if (es.ponderhitrate >= 0) {
        if (!str.empty()) str += ", ";
        str += "ponderhits: " + std::to_string(es.ponderhitrate) + "%";

        if (es.ponderHist.get().move.isValid()) {
            std::string s;
            if (banksia::isChessFamily(board->variant)) {
#ifdef _CHESS_
                s = banksia::ChessBoard::hist2String(es.ponderHist, notation);
#endif
            } else {
#ifdef _XIANGQI_
                s = banksia::XqBoard::hist2String(es.ponderHist, notation, mf);
#endif
            }

            if (!s.empty()) {
                str += ", pondering move: " + s;
            }
        }
    }

    for (auto&& w : getSpecialValueMap()) {
        if (!str.empty()) str += ", ";
        str += w.first + ": " + w.second;
    }

    if (es.hasWDL()) {
        if (!str.empty()) str += ", ";
        str += "wdl: " + std::to_string(es.stats_win) + " " + std::to_string(es.stats_draw) + " "
               + std::to_string(es.stats_loss);
    }
    if (es.hasNNUE()) {
        if (!str.empty()) str += ", ";
        str += "nnue: " + std::to_string(es.nnuehits);
    }
    if (es.hasMovesLeft()) {
        if (!str.empty()) str += ", ";
        str += "movesleft: " + std::to_string(es.movesleft);
    }

    if (!es.currMove.empty()) {
        if (!str.empty()) str += ", ";

        auto b = true;
        if (es.currMoveHist.get().move.isValid() && es.currMoveHist.get().move.piece.isValid()) {
#ifdef _CHESS_
            if (banksia::isChessFamily(variant)) {
                str += "currmove: " + banksia::ChessBoard::hist2String(es.currMoveHist, notation);
                b = false;
            }
#endif

#ifdef _XIANGQI_
            if (banksia::isXqFamily(variant)) {
                str += "currmove: " + banksia::XqBoard::hist2String(es.currMoveHist, notation, mf);
                b = false;
            }
#endif
        }
        if (b) {
            str += "currmove: " + es.currMove;
        }
    }

    return str;
}

std::vector<EngineScore> CompPlayer::getEngineScoreList(int) const
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    return evalRecord.engineScoreList;
}

int CompPlayer::getEngineScoreListSize(int) const
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    return static_cast<int>(evalRecord.engineScoreList.size());
}

EngineScore CompPlayer::getEngineScore(int idx, int) const
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    auto sz = evalRecord.engineScoreList.size();
    return idx >= 0 && idx < static_cast<int>(sz) ? evalRecord.engineScoreList.at(idx) : EngineScore();
}


std::map<std::string, std::string> CompPlayer::getSpecialValueMap() const
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    return evalRecord.specialValueMap;
}

void CompPlayer::logScore(EngineScoreType est, int idx)
{
    if (gameCallback) {
        gameCallback->engineScore(gameCallback->game, idNumber, est, idx);
    }
}

void CompPlayer::addScore(EngineScore& _es, bool doLog, bool statusLine)
{
    if (_es.depth <= 0) {
        return;
    }

    _es.idNumber = idNumber;
    {
        std::lock_guard<std::mutex> dolock(evalRecordMutex);
        evalRecord.addScore(_es, statusLine);
    }

    if (doLog) {
        logScore(EngineScoreType::standard, -1);
    }
}


std::vector<std::string> CompPlayer::getStringList() const
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    return evalRecord.engineStringList;
}

int CompPlayer::getStringListSize() const
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    return static_cast<int>(evalRecord.engineStringList.size());
}

bool CompPlayer::addString(const std::string& str)
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    return evalRecord.addString(str);
}

void CompPlayer::cloneEvalRecordTo(EvalRecord& toEvalRecord) const
{
    std::lock_guard<std::mutex> dolock(evalRecordMutex);
    toEvalRecord = evalRecord;
}

void CompPlayer::resetScoreList()
{
    {
        std::lock_guard<std::mutex> dolock(evalRecordMutex);
        evalRecord.engineScoreList.clear();
    }
    /// under esMutex, as every write of parseInfo: the members may be reset from another
    /// thread while the engine's thread parses lines into es. Not nested in evalRecordMutex:
    /// no lock order to keep.
    {
        std::lock_guard<std::mutex> dolock(esMutex);
        es.reset();
    }
}
