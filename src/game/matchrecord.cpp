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

#include "matchrecord.h"

#include <algorithm>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "mng/tourmng.h"
#include "mng/configmng.h"


#ifdef _CHESS_
#include "chess/chess.h"
#endif

#ifdef _XIANGQI_
#include "xq/xq.h"
#endif

extern banksia::TourMng tourMng;

namespace {
    /// A record's moves in coordinates with their computing info, as the resume
    /// files store them. No board is at hand, so the move is written by this
    /// build's own variant family.
    std::string coordinateMoveList(const std::vector<banksia::Hist>& moves)
    {
        return banksia::BoardCore::toMoveListString(
                moves, banksia::Notation::algebraic_coordinate, banksia::moveFormat_wiki, 10000, -1, true, true, 3,
                [](const banksia::MoveFull& move, banksia::Notation, const banksia::MoveFormat& mf) {
#ifdef _CHESS_
                    (void)mf;
                    return banksia::ChessBoard::moveString_coordinate(move);
#else
                    return banksia::XqBoard::moveString_coordinate(move, mf);
#endif
                });
    }
} // namespace

using namespace banksia;

MatchRecord::MatchRecord(const std::string& name0, const std::string& name1, bool swap, int timerId0,
                         int timerId1)
{
    auto sd = swap ? B : W;
    playernames[sd] = name0;
    playernames[1 - sd] = name1;
    timerIds[sd] = timerId0;
    timerIds[1 - sd] = timerId1;

    checkGPUHuman();
}


void MatchRecord::checkGPUHuman()
{
    gpu = false;
    for (auto sd = 0; sd < 2; sd++) {
        auto config = banksia::configMng.get(playernames[sd]);
        if (config) {
            if (config->gpu) {
                gpu = true;
                break;
            }
            if (config->isHuman()) {
                human = true;
                break;
            }
        }
    }
}


bool MatchRecord::isValid() const
{
    return !playernames[0].empty() && !playernames[1].empty();
}

bool MatchRecord::isCorrupted() const
{
    return gameLen && gameLen != static_cast<int>(gameMoves.size());
}

bool MatchRecord::isTimeout() const
{
    return state == MatchState::completed && result.reason == banksia::ReasonType::timeout;
}

bool MatchRecord::isCrashed() const
{
    return state == MatchState::completed && result.reason == banksia::ReasonType::crash;
}

void MatchRecord::compactGameMoves()
{
    for (auto&& h : gameMoves) {
        h.esVec.clear();
        h.esVec.shrink_to_fit();
        h.fenString.clear();
        h.fenString.shrink_to_fit();
        h.comment.clear();
        h.comment.shrink_to_fit();
    }
}

void MatchRecord::releaseFinishedGameData(bool keepOpening)
{
    /// swap, not clear: clear() keeps the capacity, which is the whole cost.
    std::vector<Hist>().swap(gameMoves);
#ifdef BANKSIA_SLIM_RECORD
    rare.reset(); /// the JSON cache and the ECO string, both regenerable
#else
    std::string().swap(jsonString); /// a cache, regenerated on demand
    std::string().swap(ecoString);  /// set with the opening, read by nobody after
#endif
    gameLen = 0;

    /// TourMng::createOpenings() skips any record marked openingReleased, so a later game of
    /// the pair gets a new opening from the book instead of an empty one. Only
    /// BookSelectType::allone still needs the completed records' copy. The opening itself stays
    /// in OpeningPool, shared; the record only lets go of its index.
    if (!keepOpening) {
        openingIdx = 0;
        openingReleased = true;
    }
}

/// from, dest and promotion each fit a byte: a board has at most 90 squares.
uint32_t OpeningPool::packMove(const Move& m)
{
    return static_cast<uint32_t>(m.from & 0xff) | (static_cast<uint32_t>(m.dest & 0xff) << 8)
           | (static_cast<uint32_t>(m.promotion & 0xff) << 16);
}

Move OpeningPool::unpackMove(uint32_t k)
{
    return Move(static_cast<int>(k & 0xff), static_cast<int>((k >> 8) & 0xff), static_cast<int>((k >> 16) & 0xff));
}

namespace {
    /// The pool behind OpeningPool. The moves of every opening sit end to end in
    /// one arena; an entry is where they start, how many, and which FEN (FENs
    /// are interned separately: EPD books and chess960 have few). Deduplication
    /// goes through a hash of the content, checked in full.
    struct OpeningEntry
    {
        uint32_t fenIdx, movesOffset, moveCount, ecoIdx;
    };

    struct OpeningStore
    {
        std::mutex mutex;
        std::vector<OpeningEntry> entries { OpeningEntry { 0, 0, 0, 0 } }; /// 0 = no opening
        std::vector<uint32_t> arena;
        std::vector<std::string> fens { std::string() };
        std::unordered_map<std::string, uint32_t> fenIdxMap { { std::string(), 0 } };
        std::unordered_multimap<uint64_t, uint32_t> byHash;
        std::vector<std::string> ecos { std::string() };
        std::unordered_map<std::string, uint32_t> ecoIdxMap { { std::string(), 0 } };
    };

    /// Created on first use and never destroyed, like the other two stores
    /// here: the global TourMng outlives function-local statics, and its
    /// destructor deletes records (operator delete, below) -- a destroyed
    /// store crashed every run on exit.
    OpeningStore& openingStore()
    {
        static auto store = new OpeningStore;
        return *store;
    }

    uint64_t openingHash(uint32_t fenIdx, const std::vector<uint32_t>& moves)
    {
        uint64_t h = 1469598103934665603ULL ^ fenIdx; /// FNV-1a over the words
        for (auto k : moves) {
            h = (h ^ k) * 1099511628211ULL;
        }
        return (h ^ moves.size()) * 1099511628211ULL;
    }

    /// Chunks of records. Freed records go on a free list and are reused; chunks
    /// are not returned (the next tournament reuses them).
    struct RecordArena
    {
        std::mutex mutex;
        std::vector<std::unique_ptr<unsigned char[]>> chunks;
        void* freeList = nullptr;
        size_t usedInLastChunk = 0;
        static const size_t chunkRecords = 4096;
    };

    RecordArena& recordArena()
    {
        static auto arena = new RecordArena;
        return *arena;
    }
}

uint32_t OpeningPool::add(const std::string& fen, const std::vector<uint32_t>& packedMoves)
{
    if (fen.empty() && packedMoves.empty()) {
        return 0;
    }

    auto& st = openingStore();
    std::lock_guard<std::mutex> lock(st.mutex);

    uint32_t fenIdx;
    auto fit = st.fenIdxMap.find(fen);
    if (fit != st.fenIdxMap.end()) {
        fenIdx = fit->second;
    } else {
        fenIdx = static_cast<uint32_t>(st.fens.size());
        st.fens.push_back(fen);
        st.fenIdxMap.emplace(fen, fenIdx);
    }

    const auto h = openingHash(fenIdx, packedMoves);
    auto range = st.byHash.equal_range(h);
    for (auto it = range.first; it != range.second; ++it) {
        const auto& e = st.entries[it->second];
        if (e.fenIdx == fenIdx && e.moveCount == packedMoves.size()
            && std::equal(packedMoves.begin(), packedMoves.end(), st.arena.begin() + e.movesOffset)) {
            return it->second;
        }
    }

    const auto idx = static_cast<uint32_t>(st.entries.size());
    st.entries.push_back(OpeningEntry { fenIdx, static_cast<uint32_t>(st.arena.size()),
                                        static_cast<uint32_t>(packedMoves.size()), 0 });
    st.arena.insert(st.arena.end(), packedMoves.begin(), packedMoves.end());
    st.byHash.emplace(h, idx);
    return idx;
}

void OpeningPool::get(uint32_t idx, std::string& fen, std::vector<uint32_t>& packedMoves)
{
    auto& st = openingStore();
    std::lock_guard<std::mutex> lock(st.mutex);
    fen.clear();
    packedMoves.clear();
    if (idx == 0 || idx >= st.entries.size()) {
        return;
    }
    const auto& e = st.entries[idx];
    fen = st.fens[e.fenIdx];
    packedMoves.assign(st.arena.begin() + e.movesOffset, st.arena.begin() + e.movesOffset + e.moveCount);
}

std::string OpeningPool::getFen(uint32_t idx)
{
    auto& st = openingStore();
    std::lock_guard<std::mutex> lock(st.mutex);
    return idx > 0 && idx < st.entries.size() ? st.fens[st.entries[idx].fenIdx] : std::string();
}

void OpeningPool::setEco(uint32_t idx, const std::string& eco)
{
    if (idx == 0 || eco.empty()) {
        return;
    }
    auto& st = openingStore();
    std::lock_guard<std::mutex> lock(st.mutex);
    if (idx >= st.entries.size() || st.entries[idx].ecoIdx != 0) {
        return; /// the first one given stays: the same moves have the same ECO
    }
    auto it = st.ecoIdxMap.find(eco);
    if (it == st.ecoIdxMap.end()) {
        it = st.ecoIdxMap.emplace(eco, static_cast<uint32_t>(st.ecos.size())).first;
        st.ecos.push_back(eco);
    }
    st.entries[idx].ecoIdx = it->second;
}

std::string OpeningPool::getEco(uint32_t idx)
{
    auto& st = openingStore();
    std::lock_guard<std::mutex> lock(st.mutex);
    return idx > 0 && idx < st.entries.size() ? st.ecos[st.entries[idx].ecoIdx] : std::string();
}

size_t OpeningPool::getMoveCount(uint32_t idx)
{
    auto& st = openingStore();
    std::lock_guard<std::mutex> lock(st.mutex);
    return idx > 0 && idx < st.entries.size() ? st.entries[idx].moveCount : 0;
}

size_t OpeningPool::size()
{
    auto& st = openingStore();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.entries.size();
}

/// Names: an unordered_set's elements never move, so a pointer to one stays
/// valid for the life of the process.
const std::string* PlayerName::intern(const std::string& s)
{
    if (s.empty()) {
        return emptyName();
    }
    /// Never destroyed: records, deleted by the global TourMng's destructor,
    /// may outlive a function-local static.
    static auto mutex = new std::mutex;
    static auto names = new std::unordered_set<std::string>;
    std::lock_guard<std::mutex> lock(*mutex);
    return &*names->insert(s).first;
}

const std::string* PlayerName::emptyName()
{
    static const auto empty = new std::string; /// never destroyed, as above
    return empty;
}

void* MatchRecord::operator new(std::size_t size)
{
    if (size != sizeof(MatchRecord)) {
        return ::operator new(size);
    }
    auto& a = recordArena();
    std::lock_guard<std::mutex> lock(a.mutex);
    if (a.freeList) {
        auto p = a.freeList;
        a.freeList = *static_cast<void**>(p);
        return p;
    }
    if (a.chunks.empty() || a.usedInLastChunk == RecordArena::chunkRecords) {
        a.chunks.emplace_back(new unsigned char[sizeof(MatchRecord) * RecordArena::chunkRecords]);
        a.usedInLastChunk = 0;
    }
    return a.chunks.back().get() + sizeof(MatchRecord) * a.usedInLastChunk++;
}

void MatchRecord::operator delete(void* ptr, std::size_t size)
{
    if (!ptr) {
        return;
    }
    if (size != sizeof(MatchRecord)) {
        ::operator delete(ptr);
        return;
    }
    auto& a = recordArena();
    std::lock_guard<std::mutex> lock(a.mutex);
    *static_cast<void**>(ptr) = a.freeList;
    a.freeList = ptr;
}

void MatchRecord::setOpening(const std::string& fen, const std::vector<Hist>& moves)
{
    std::vector<uint32_t> vec;
    vec.reserve(moves.size());
    for (auto&& h : moves) {
        vec.push_back(OpeningPool::packMove(h.move));
    }
    openingIdx = OpeningPool::add(fen, vec);
}

void MatchRecord::setOpening(const std::string& fen, const std::vector<uint32_t>& packedMoves)
{
    openingIdx = OpeningPool::add(fen, packedMoves);
}

std::string MatchRecord::getStartFen() const
{
    return OpeningPool::getFen(openingIdx);
}

size_t MatchRecord::getStartMoveCount() const
{
    return OpeningPool::getMoveCount(openingIdx);
}

std::vector<Hist> MatchRecord::getStartMoves() const
{
    std::string fen;
    std::vector<uint32_t> packed;
    OpeningPool::get(openingIdx, fen, packed);

    std::vector<Hist> vec;
    vec.reserve(packed.size());
    for (auto k : packed) {
        auto m = OpeningPool::unpackMove(k);
        Hist hist;
        hist.move = banksia::MoveFull(m.from, m.dest, m.promotion);
        vec.push_back(hist);
    }
    return vec;
}

std::string MatchRecord::startMovesString() const
{
    std::string fen;
    std::vector<uint32_t> packed;
    OpeningPool::get(openingIdx, fen, packed);

    std::string str;
    for (auto k : packed) {
        auto m = OpeningPool::unpackMove(k);
        std::string s;
        if (isChessFamily(chessVariant)) {
#ifdef _CHESS_
            s = ChessBoard::moveString_coordinate(m);
#endif
        } else {
#ifdef _XIANGQI_
            s = XqBoard::moveString_coordinate(m, moveFormat_wiki);
#endif
        }

        str += s + " ";
    }
    return str;
}

std::string MatchRecord::getEcoString() const
{
#ifdef BANKSIA_SLIM_RECORD
    return OpeningPool::getEco(openingIdx);
#else
    return ecoString;
#endif
}

void MatchRecord::setEcoString(const std::string& s)
{
    /// With the opening, once; call after setOpening().
    OpeningPool::setEco(openingIdx, s);
#ifndef BANKSIA_SLIM_RECORD
    ecoString = s;
#endif
}

std::string MatchRecord::getJsonString()
{
#ifdef BANKSIA_SLIM_RECORD
    if (rare.get().jsonString.empty()) {
        updateJsonString();
    }
    return rare.get().jsonString;
#else
    if (jsonString.empty()) {
        updateJsonString();
    }
    return jsonString;
#endif
}

void MatchRecord::invalidateJsonString()
{
#ifdef BANKSIA_SLIM_RECORD
    if (rare.isSet()) {
        rare->jsonString.clear();
    }
#else
    jsonString.clear();
#endif
}

void MatchRecord::updateJsonString()
{
    auto s = saveToJson().toStyledString();
    trim(s);
#ifdef BANKSIA_SLIM_RECORD
    rare->jsonString = s;
#else
    jsonString = s;
#endif
}

/// '|' separates the fields of a compact line; nothing else needs escaping
/// (the line is written as a JSON string, which escapes the rest).
static std::string escapeCompactField(const std::string& s)
{
    std::string r;
    r.reserve(s.size());
    for (auto ch : s) {
        if (ch == '%') {
            r += "%25";
        } else if (ch == '|') {
            r += "%7C";
        } else {
            r += ch;
        }
    }
    return r;
}

static std::string unescapeCompactField(const std::string& s)
{
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto code = s.substr(i + 1, 2);
            if (code == "25") {
                r += '%';
                i += 2;
                continue;
            }
            if (code == "7C") {
                r += '|';
                i += 2;
                continue;
            }
        }
        r += s[i];
    }
    return r;
}

const char* MatchRecord::compactLineFormat()
{
    return "gameIdx|black|white|result|reason|round|pairId:pairOrder|timerIds|gameLen|startFen|startMoves|gameMoves|reason "
           "comment";
}

/// The same fields, with the same values, as saveToJson() -- read back through
/// load(), so the two forms load identically. Formatted directly rather than
/// through a Json::Value: at a million records, building one object per game
/// made each save take ~20 s, all of it under the
/// record-list lock. The self-test (clitest.cpp, testCompactRecord) checks that
/// a record round-trips to the same saveToJson().
std::string MatchRecord::openingTableEntry() const
{
    return escapeCompactField(getStartFen()) + "|" + startMovesString();
}

std::string MatchRecord::toCompactLine(int blackIdx, int whiteIdx, int openingRef) const
{
    std::string s;
    const auto fen = getStartFen();
    s.reserve(96 + getStartMoveCount() * 6 + fen.size());

    s += std::to_string(gameIdx);
    s += '|';
    /// playernames[0] (Black) first, as compactLineFormat says
    s += std::to_string(blackIdx);
    s += '|';
    s += std::to_string(whiteIdx);
    s += '|';
    s += escapeCompactField(resultType2String(result.result));
    s += '|';
    s += escapeCompactField(reasonType2String(result.reason));
    s += '|';
    s += std::to_string(round);
    s += '|';
    s += std::to_string(pairId);
    /// "pairId:pairOrder". An older banksia reads the field with atoi() and
    /// stops at the colon, so it still loads the file.
    s += ':';
    s += std::to_string(pairOrder);
    s += '|';
    if (timerIds[0] >= 0 && timerIds[0] < TimeControllerRecord::MaxMultiTimeControl && timerIds[1] >= 0
        && timerIds[1] < TimeControllerRecord::MaxMultiTimeControl) {
        s += std::to_string(timerIds[B]);
        s += ' ';
        s += std::to_string(timerIds[W]);
    }
    s += '|';
    s += std::to_string(gameLen ? gameLen : static_cast<int>(gameMoves.size()));
    s += '|';
    if (openingRef >= 0) {
        s += "|@";
        s += std::to_string(openingRef);
    } else {
        s += escapeCompactField(fen);
        s += '|';
        s += startMovesString(); /// coordinates and spaces only
    }
    s += '|';
    if (!gameMoves.empty()) {
        s += escapeCompactField(coordinateMoveList(gameMoves));
    }
    s += '|';
    s += escapeCompactField(result.comment);
    return s;
}

bool MatchRecord::loadCompactLine(BoardCore* workingBoard, const std::string& line,
                                  const std::vector<std::string>& players,
                                  const std::vector<std::string>* openings, std::vector<uint32_t>* resolved)
{
    std::vector<std::string> f;
    size_t start = 0;
    while (true) {
        auto k = line.find('|', start);
        if (k == std::string::npos) {
            f.push_back(line.substr(start));
            break;
        }
        f.push_back(line.substr(start, k - start));
        start = k + 1;
    }
    if (f.size() != 13) {
        return false;
    }

    auto player = [&players](const std::string& s) -> std::string {
        auto k = std::atoi(s.c_str());
        return k >= 0 && k < static_cast<int>(players.size()) ? players[k] : std::string();
    };

    Json::Value obj, names;
    names.append(player(f[1]));
    names.append(player(f[2]));
    obj["players"] = names;
    obj["gameIdx"] = std::atoi(f[0].c_str());
    obj["result"] = unescapeCompactField(f[3]);
    obj["reason"] = unescapeCompactField(f[4]);
    obj["round"] = std::atoi(f[5].c_str());
    obj["pairId"] = std::atoi(f[6].c_str());
    if (auto colon = f[6].find(':'); colon != std::string::npos) {
        obj["pairOrder"] = std::atoi(f[6].c_str() + colon + 1);
    }
    auto sp = f[7].find(' ');
    if (sp != std::string::npos) {
        Json::Value list;
        list.append(std::atoi(f[7].substr(0, sp).c_str()));
        list.append(std::atoi(f[7].substr(sp + 1).c_str()));
        obj["timerIds"] = list;
    }
    obj["gameLen"] = std::atoi(f[8].c_str());

    /// "@k": the opening is entry k of the file's table. Already resolved: leave
    /// the opening fields out of the object and set the index after loading.
    int ref = -1;
    uint32_t known = 0;
    if (f[9].empty() && !f[10].empty() && f[10][0] == '@') {
        ref = std::atoi(f[10].c_str() + 1);
        if (!openings || ref < 0 || ref >= static_cast<int>(openings->size())) {
            return false;
        }
        if (resolved && ref < static_cast<int>(resolved->size())) {
            known = (*resolved)[ref];
        }
        f[9].clear();
        f[10].clear();
        if (!known) {
            const auto& entry = (*openings)[ref];
            auto bar = entry.find('|');
            f[9] = entry.substr(0, bar);
            f[10] = bar == std::string::npos ? std::string() : entry.substr(bar + 1);
        }
    }

    const char* keys[] = { "startFen", "startMoves", "gameMoves", "reason comment" };
    for (auto i = 0; i < 4; i++) {
        if (!f[9 + i].empty()) {
            obj[keys[i]] = unescapeCompactField(f[9 + i]);
        }
    }
    if (!load(workingBoard, obj)) {
        return false;
    }

    if (ref >= 0) {
        if (known) {
            openingIdx = known;
            needOpening = false;
            openingReleased = false;
        } else if (resolved) {
            if (resolved->size() < openings->size()) {
                resolved->resize(openings->size(), 0);
            }
            (*resolved)[ref] = openingIdx;
        }
    }
    return true;
}

void MatchRecord::reset4Reuse()
{
    state = MatchState::none;
    prop = 0;
    gameLen = 0;
    result.reset();
    gameMoves.clear();
#ifdef BANKSIA_SLIM_RECORD
    rare.reset();
#else
    jsonString.clear();
#endif
}

std::string MatchRecord::toString() const
{
    std::ostringstream stringStream;
    stringStream << "names: " << playernames[0] << ", " << playernames[1]
                 << ", status: " << static_cast<int>(state) << ", round: " << round;
    return stringStream.str();
}

bool MatchRecord::load(BoardCore* workingBoard, const Json::Value& obj)
{
    assert(workingBoard);

    auto array = obj["players"];
    if (!array.isArray() || array.size() < 2) {
        return false;
    }
    playernames[0] = array[0].isString() ? array[0].asString() : "";
    playernames[1] = array[1].isString() ? array[1].asString() : "";

    /// A record must have at least one player: a bye record legitimately has an
    /// empty name -- and it is index 0, Black's (the bye player is White,
    /// TourMngData::pairingMatchList), so testing index 0 alone dropped every bye
    /// from a resumed tournament.
    if (playernames[0].empty() && playernames[1].empty()) {
        return false;
    }

    std::string startFen;
    std::vector<uint32_t> startMoves;
    if (obj.isMember("startFen")) {
        startFen = obj["startFen"].asString();
        if (!startFen.empty()) {
            needOpening = false;
        }
    }

    if (obj.isMember("startMoves")) {
        auto str = obj["startMoves"].asString();
        if (!str.empty()) {
            std::vector<Move> moveList;
#ifdef _BANKSIA_
            if (isChessFamily(workingBoard->variant)) {
                moveList = ChessBoard::coordinateString2Moves(str);
            }
#endif

#ifdef _XIANGQI_
            if (isXqFamily(workingBoard->variant)) {
                moveList = XqBoard::coordinateString2Moves(str, moveFormat_wiki);
            }
#endif
            startMoves.reserve(moveList.size());
            for (auto&& m : moveList) {
                startMoves.push_back(OpeningPool::packMove(m));
            }
            if (!startMoves.empty()) {
                needOpening = false;
            }
        }
    }

    setOpening(startFen, startMoves);

    timerIds[0] = timerIds[1] = -1;
    if (obj.isMember("timerIds")) {
        auto array = obj["timerIds"];
        if (array.size() >= 2) {
            for (auto sd = 0; sd < 2; sd++) {
                timerIds[sd] = array[sd].asInt();
            }

            if (timerIds[0] < 0 || timerIds[0] >= TimeControllerRecord::MaxMultiTimeControl || timerIds[1] < 0
                || timerIds[1] >= TimeControllerRecord::MaxMultiTimeControl) {
                timerIds[0] = timerIds[1] = -1;
            }
        }
    }

    gameMoves.clear();

    gameIdx = obj["gameIdx"].asInt();
    round = obj["round"].asInt();
    pairId = obj["pairId"].asInt();
    /// -1: a file written before pairOrder was saved; the loader works it out
    /// (TourMng::straightLoadMatchRecords()).
    pairOrder = obj.isMember("pairOrder") ? obj["pairOrder"].asInt() : -1;
    /// Keep the generator above anything a resumed tournament brings back.
    noteUniqueIdInUse(pairId);

    gameLen = obj.isMember("gameLen") ? obj["gameLen"].asInt() : 0;

    if (obj.isMember("gameMoves")) {
        auto str = obj["gameMoves"].asString();
        if (!str.empty()) {
            workingBoard->newGame(startFen);

            PgnRecord pgnRecord;
            pgnRecord.moveString = str;
            pgnRecord.fenText = startFen;
            auto r = workingBoard->fromMoveList(pgnRecord, Notation::algebraic_coordinate, moveFormat_wiki);
            auto moveCount = workingBoard->getHistListSize();
            gameMoves = workingBoard->getHistList();

            /// Stats are added by the owner (TourMng::loadMatchRecords) —
            /// doing it here too double-counted them, and polluted the live
            /// tournament stats whenever another component (tour editor,
            /// backups) loaded records from a file

            auto len = static_cast<int>(gameMoves.size());
            /// data corrupted
            if (!r && len < moveCount && (gameLen == 0 || gameLen == len)) {
                gameLen = moveCount;
            }
        }
    }

    auto s = obj["result"].asString();
    result.result = string2ResultType(s);
    s = obj["reason"].asString();
    result.reason = string2ReasonType(s);

    s = "reason comment";
    if (obj.isMember(s)) {
        result.comment = obj[s].asString();
    }

    if (result.reason == ReasonType::extracomment && result.comment.empty()) {
        result.comment = s;
    }

    s = "reason comment";
    if (obj.isMember(s)) {
        auto d = obj[s];
        if (d.isString()) {
            result.comment = d.asString();
        }
    }

    state = result.result == ResultType::noresult ? MatchState::none : MatchState::completed;

    /// A finished game saved after its opening was released: it needs none, and
    /// must not be taken as another game's opening source.
    if (state == MatchState::completed && startFen.empty() && startMoves.empty()) {
        needOpening = false;
        openingReleased = true;
    }

    checkGPUHuman();
    return true;
}

Json::Value MatchRecord::saveToJson() const
{
    Json::Value obj;

    Json::Value players;
    players.append(playernames[0].str());
    players.append(playernames[1].str());
    obj["players"] = players;

    const auto startFen = getStartFen();
    if (!startFen.empty()) {
        obj["startFen"] = startFen;
    }

    if (getStartMoveCount() > 0) {
        obj["startMoves"] = startMovesString();
    }
    if (!gameMoves.empty()) {
        auto str = coordinateMoveList(gameMoves);
        obj["gameMoves"] = str;
    }

    if (timerIds[0] >= 0 && timerIds[0] < TimeControllerRecord::MaxMultiTimeControl && timerIds[1] >= 0
        && timerIds[1] < TimeControllerRecord::MaxMultiTimeControl) {
        Json::Value list;
        list.append(timerIds[B]);
        list.append(timerIds[W]);
        obj["timerIds"] = list;
    }

    obj["result"] = resultType2String(result.result);
    obj["reason"] = reasonType2String(result.reason);
    if (!result.comment.empty()) {
        obj["reason comment"] = result.comment;
    }
    obj["gameIdx"] = gameIdx;
    obj["round"] = round;
    obj["pairId"] = pairId;
    obj["pairOrder"] = pairOrder;

    /// it gameLen has value, use it instead of gameMove's length, thus we aware about the data is corrupted
    auto len = gameLen ? gameLen : static_cast<int>(gameMoves.size());
    obj["gameLen"] = len;

    return obj;
}
