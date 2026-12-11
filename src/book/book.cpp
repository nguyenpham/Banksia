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

#include <memory>
#include <iostream>
#include "base/rng.h"
#include <sstream>
#include <fstream>

#include "book.h"
#include "game/game.h"


using namespace banksia;

extern const std::vector<std::string> bookTypeExtensionNames;

/// epd, pgn, polyglot, obs, mrbk, online, egtb, none
const std::vector<std::string> bookTypeExtensionNames { ".epd",  ".pgn",    ".bin",  ".obs.db3",
                                                        ".mrbk", ".online", ".egtb", ".none" };

static const char* bookTypeNames[]
        = { "epd", "pgn", "polyglot", "obs", "mrbk", "online", "egtb", "none", nullptr };


void FenMoves::setup(const std::string& _fen, const std::string& _moveString)
{
    if (fen == _fen && moveString == _moveString) {
        return;
    }
    fen = _fen;
    moveString = _moveString;
    if (!moveString.empty()) {
        auto flag = ParseMoveListFlag_quick_check | ParseMoveListFlag_discardComment;
        std::string problem;
        auto r = BookPgn::moveString2Record(variant, fen, moveString, flag, &problem);
        if (!problem.empty()) {
            std::cerr << "Warning: opening moves \"" << moveString << "\" ignored: " << problem << std::endl;
        }
        moves = r.moves;
    }
}

void FenMoves::generateOpenings(std::string& fenString, std::vector<Hist>& moveVec) const
{
    if (fen.empty()) {
        moveVec = moves;
        return;
    }

    if (moves.empty()) {
        fenString = fen;
        return;
    }

    if (rand() & 1) {
        fenString = fen;
    } else {
        moveVec = moves;
    }
}

bool FenMoves::isEqual(const FenMoves& other) const
{
    if (fen != other.fen || moves.size() != other.moves.size()) {
        return false;
    }

    for (size_t i = 0; i < moves.size(); ++i) {
        if (moves.at(i).move != other.moves.at(i).move) {
            return false;
        }
    }
    return true;
}

BookType Book::string2BookType(const std::string& name)
{
    for (auto i = 0; bookTypeNames[i]; i++) {
        if (name == bookTypeNames[i]) {
            return static_cast<BookType>(i);
        }
    }
    return BookType::none;
}

std::string Book::bookType2String(BookType type)
{
    auto t = static_cast<int>(type);
    if (t < 0 || t >= static_cast<int>(BookType::none)) t = static_cast<int>(BookType::none);
    return bookTypeNames[t];
}


bool Book::load(const Json::Value& obj)
{
    auto s = "type";
    if (!obj.isMember(s)) {
        return false;
    }
    type = string2BookType(obj[s].asString());

    s = "path";
    if (!obj.isMember(s)) {
        return false;
    }
    path = obj[s].asString();

    s = "variant";
    if (obj.isMember(s)) {
        variant = string2ChessVariant(obj[s].asString());
    } else {
        variant = chessVariant;
    }

    s = "name";
    if (obj.isMember(s)) {
        name = obj[s].asString();
    } else {
        name = getFileName(path);
    }

    s = "maxply";
    entryMaxply = obj.isMember(s) && obj[s].isInt() ? obj[s].asInt() : -1;

    s = "top100";
    entryTop100 = obj.isMember(s) && obj[s].isInt() ? obj[s].asInt() : -1;

    s = "mode";
    mode = obj.isMember(s) && obj[s].isBool() ? obj[s].asBool() : false;

    s = "bubble";
    bubbleMode = obj.isMember(s) && obj[s].isBool() ? obj[s].asBool() : true;

    s = "white";
    white = obj.isMember(s) && obj[s].isBool() ? obj[s].asBool() : false;

    s = "black";
    black = obj.isMember(s) && obj[s].isBool() ? obj[s].asBool() : false;

    return true;
}

Json::Value Book::saveToJson() const
{
    Json::Value obj;
    obj["type"] = bookType2String(type);
    obj["name"] = name;
    obj["path"] = path;

    obj["mode"] = mode;
    obj["white"] = white;
    obj["black"] = black;
    obj["bubble"] = bubbleMode;

    obj["variant"] = chessVariant2String(variant);

    return obj;
}


std::string Book::toString() const
{
    return name + ", " + bookType2String(type) + ", " + chessVariant2String(variant) + ", " + path;
}

bool Book::reportMissingFile(const std::string& path)
{
    if (path.empty() || banksia::fileExists(path)) {
        return false;
    }
    std::cerr << "Error: cannot open the opening book " << path
              << ": no such file. The games start without it." << std::endl;
    return true;
}

void Book::loadData()
{
    loadData(path);

    bookStatus = isEmpty() ? BookStatus::BookStatus_bad : BookStatus::BookStatus_ok;
}

bool Book::isWorkable(banksia::Side side, int /*pieceCnt*/) const
{
    return mode && bookStatus == BookStatus::BookStatus_ok
           && ((white && side == banksia::Side::white) || (black && side == banksia::Side::black));
}

Move Book::probe(Game* game, bool forBestMove, const BookParam& bookParam)
{
    std::vector<BookMove> vec;
    auto move = probe(game->board, vec, bookParam, true, forBestMove);

    game->probeMap_set(this, vec);
    return move;
}

void Book::probe(Game* game, bool forBestMove, const BookParam& bookParam,
                 std::function<void(Move)> gotMoveCallback)
{
    std::vector<BookMove> vec;
    auto move = probe(game->board, vec, bookParam, true, forBestMove);
    game->probeMap_set(this, vec);

    if (gotMoveCallback) {
        gotMoveCallback(move);
    }
}

///////////////////////////////////////////////////////////////
void BookEpd::releaseData()
{
    if (path.empty()) {
        return;
    }
    std::vector<std::string>().swap(stringVec);
    std::vector<std::string>().swap(randomStringVec);
    readData = false;
}

/// What is wrong with a position as the start of a game, empty if nothing. Reading as a board of
/// the variant (isFenValid) is not enough: a position whose side NOT to move is in check -- in
/// xiangqi that includes the two Kings facing each other on an open file -- cannot arise in a game,
/// and the side to move then captures the King
static std::string positionProblem(BoardCore* board, const std::string& fen)
{
    if (!board) {
        return "";
    }
    if (!board->isFenValid(fen)) {
        return "not a position of this variant";
    }
    board->setFen(fen);
    if (!board->isValid()) {
        return "not a valid position (pieces, squares or counts)";
    }
    if (board->isIncheck(BoardCore::getXSide(board->side))) {
        return "the side not to move is in check";
    }
    return "";
}

static bool isPlayablePosition(BoardCore* board, const std::string& fen)
{
    return board && positionProblem(board, fen).empty();
}

void Book::reportIssues() const
{
    if (issues.empty()) {
        return;
    }
    std::cerr << "Warning: opening book " << path << ": ignored " << issues.size()
              << " illegal line(s):" << std::endl;
    auto n = 0;
    for (auto&& issue : issues) {
        if (++n > 20) {
            std::cerr << "  ... and " << issues.size() - 20 << " more" << std::endl;
            break;
        }
        std::cerr << "  line " << issue.lineNo << ": " << issue.text << " -- " << issue.reason << std::endl;
    }
}

void BookEpd::loadData(const std::string& _path)
{
    if (path == _path && readData) return;
    path = _path;
    stringVec.clear();
    issues.clear();
    if (reportMissingFile(path)) {
        readData = true;
        return;
    }

    /// Only positions a game can start from are kept; the rest are listed in issues
    auto board = std::unique_ptr<BoardCore>(Game::createBoard(variant));
    auto lineNo = 0;
    for (auto&& str : readTextFileToArray(path)) {
        lineNo++;
        auto line = str;
        trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        auto problem = positionProblem(board.get(), line);
        if (!problem.empty()) {
            issues.push_back(BookIssue { lineNo, line, problem });
            continue;
        }
        stringVec.push_back(line);
    }
    readData = true;
    reportIssues();
}

void BookEpd::createRandomClone()
{
    randomStringVec = stringVec;
    rngShuffle(std::begin(randomStringVec), std::end(randomStringVec));
}


bool BookEpd::isEmpty() const
{
    return stringVec.empty();
}

size_t BookEpd::size() const
{
    return stringVec.size();
}

bool BookEpd::getOpeningLine(ChessVariant variant, std::string& fenString, std::vector<Hist>& moves,
                             const BookParam& /*bookParam*/, int sequenceIdx, bool random) const
{
    fenString.clear();
    moves.clear();

    const std::vector<std::string>& vec = random ? randomStringVec : stringVec;

    if (!vec.empty()) {
        if (sequenceIdx < 0) {
            sequenceIdx = rand();
        }
        auto k = static_cast<size_t>(sequenceIdx) % stringVec.size();

        /// an illegal line is skipped: the next one of the book is taken instead
        auto board = std::unique_ptr<BoardCore>(Game::createBoard(variant));
        for (size_t i = 0; i < vec.size(); i++) {
            auto str = vec.at((k + i) % vec.size());
            trim(str);
            if (isPlayablePosition(board.get(), str)) {
                fenString = board->getFen(false);
                return true;
            }
        }
    }
    return false;
}


std::vector<FenMoves> BookEpd::generateOpenings(size_t count, const BookParam&) const
{
    assert(count);
    std::vector<FenMoves> vec;

    /// Read the shuffled clone that BookMng::shuffleBooks() built, not the file
    /// order. Using stringVec here meant a tournament always took the FIRST
    /// `count` positions of the book, in file order, no matter what
    /// openings.base.seed said or whether the book had been shuffled at all --
    /// so every run of a given size saw the same handful of openings and the
    /// rest of the book was never played.
    const std::vector<std::string>& source = randomStringVec.empty() ? stringVec : randomStringVec;

    /// Every line was taken as a position, unchecked. An EPD book is also what
    /// an unrecognised extension falls back to, so pointing -book at a binary
    /// file -- or at a format this build cannot read -- fed the tournament
    /// whatever the parser could scrape out of the bytes. Measured: 4 KB of
    /// random data produced the "position" 8/8/1P6/8/8/8/8/8, a board with one
    /// pawn and no kings, and two engines then played a game from it. Nothing
    /// warned, and the run printed a standings table like any other.
    auto board = std::unique_ptr<BoardCore>(Game::createBoard(variant));

    auto rejected = 0;
    for (auto&& str : source) {
        auto line = str;
        trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }

        /// a legal position, not only a readable one (see isPlayablePosition)
        if (board && !isPlayablePosition(board.get(), line)) {
            rejected++;
            continue;
        }

        FenMoves f;
        f.fen = line;
        vec.push_back(f);
        if (vec.size() >= count) {
            break;
        }
    }

    if (vec.empty() && banksia::fileExists(path)) { /// a missing file was reported by loadData
        std::cerr << "Error: no usable position in the opening book " << path << " (" << rejected
                  << " line(s) rejected). "
                  << "Is it really an EPD/FEN position list?" << std::endl;
    } else if (rejected) {
        std::cerr << "Warning: opening book " << path << ": ignored " << rejected
                  << " line(s) that are not valid positions." << std::endl;
    }

    return vec;
}

/////////////////////////////////
bool BookPgn::isEmpty() const
{
    return lines.empty();
}

size_t BookPgn::size() const
{
    return lines.size();
}

/// The idx-th move (from 0) of a PGN move text, for a report: comments, variations, move numbers,
/// NAGs and the result left out. Empty if there are not so many.
static std::string pgnMoveToken(const std::string& moveText, size_t idx)
{
    std::string clean;
    auto depth = 0;
    for (size_t i = 0; i < moveText.size(); i++) {
        auto ch = moveText[i];
        if (ch == '{') {
            auto e = moveText.find('}', i);
            i = e == std::string::npos ? moveText.size() : e;
            clean += ' ';
            continue;
        }
        if (ch == ';') {
            auto e = moveText.find('\n', i);
            i = e == std::string::npos ? moveText.size() : e;
            clean += ' ';
            continue;
        }
        if (ch == '(') depth++;
        else if (ch == ')') { if (depth) depth--; clean += ' '; continue; }
        clean += depth ? ' ' : ch;
    }

    std::istringstream ss(clean);
    std::string tok;
    size_t k = 0;
    while (ss >> tok) {
        /// "12." "12..." "12.e4"
        auto p = tok.find_first_not_of("0123456789");
        if (p != std::string::npos && p > 0 && tok[p] == '.') {
            auto q = tok.find_first_not_of('.', p);
            tok = q == std::string::npos ? std::string() : tok.substr(q);
        }
        if (tok.empty() || tok[0] == '$' || tok == "*" || tok == "1-0" || tok == "0-1" || tok == "1/2-1/2"
            || tok.find_first_not_of("0123456789.") == std::string::npos) {
            continue;
        }
        if (k++ == idx) {
            return tok;
        }
    }
    return "";
}

BookPgn::BookRecord BookPgn::moveString2Record(ChessVariant variant, const std::string& fen,
                                               const std::string& moveString, int flag, std::string* problem)
{
    BookPgn::BookRecord record;
    auto notation = Notation::san; //::algebraic_coordinate;
    const MoveFormat mf;

    /// The FEN must be a position a game can start from (positionProblem); it was not checked at all
    if (!fen.empty()) {
        auto board = std::unique_ptr<BoardCore>(Game::createBoard(variant));
        auto p = positionProblem(board.get(), fen);
        if (!p.empty()) {
            if (problem) *problem = "[FEN \"" + fen + "\"]: " + p;
            return record;
        }
    }

    record.fen = fen;
    if (!moveString.empty()) {
        auto board = Game::createBoard(variant);
        board->newGame(fen);

        PgnRecord pgnRecord;
        pgnRecord.moveString = moveString;
        pgnRecord.fenText = fen;

        board->fromMoveList(pgnRecord, notation, mf, flag);

        /// A move that is illegal (or cannot be read) ended the game there, and the moves before it
        /// were kept as the book line, silently. Now the whole game is left out and reported.
        if (board->parseMoveErrorCnt > 0) {
            if (problem) {
                auto n = board->getHistListSize();
                auto tok = pgnMoveToken(moveString, n);
                *problem = "ply " + std::to_string(n + 1) + (tok.empty() ? "" : " (" + tok + ")")
                         + " is illegal or unreadable in " + board->getFen(false);
            }
            delete board;
            return BookRecord();
        }

        if (board->getHistListSize()) {
            record.moves = board->getHistList();
            record.lastHashKey = board->key();
        }
        delete board;
    }
    return record;
}

bool BookPgn::addPgnMoves(const std::string& fen, const std::string& moveString,
                          const std::string& originText, int flag, int lineNo, const std::string& gameName)
{
    if ((!fen.empty() || !moveString.empty()) && (variant != ChessVariant::chess960 || !fen.empty())) {
        std::string problem;
        auto r = moveString2Record(variant, fen, moveString, flag, &problem);
        if (!problem.empty()) {
            issues.push_back(BookIssue { lineNo, gameName, problem });
            return false;
        }
        if (!r.isEmpty()) {
            r.originText = originText;
            lines.push_back(r);
            return true;
        }
    }
    return false;
}

void BookPgn::releaseData()
{
    if (path.empty()) {
        return;
    }
    std::vector<BookRecord>().swap(lines);
    std::vector<BookRecord>().swap(randomLines);
    readData = false;
}

void BookPgn::loadData(const std::string& _path)
{
    if (path == _path && readData) return;
    path = _path;
    readData = true;

    lines.clear();
    issues.clear();
    if (reportMissingFile(path)) {
        return;
    }
    auto vec = readTextFileToArray(path);

    try {
        loadVecData(vec, false);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }
    reportIssues();
}

void BookPgn::loadVecData(const std::vector<std::string>& vec, bool keepFullText, int flag)
{
    std::string fen, moveText, originText;

    /// where each game starts and its players, to say which game an issue is about
    auto lineNo = 0, startLine = 0, gameCnt = 0;
    std::string whiteName, blackName;
    auto tagValue = [](const std::string& s) {
        auto list = splitString(s, '"');
        return list.size() >= 2 ? list.at(1) : std::string();
    };
    auto flush = [&]() {
        if (fen.empty() && moveText.empty()) {
            return; /// nothing read yet: the headers before the moves keep their start line
        }
        gameCnt++;
        auto name = "game " + std::to_string(gameCnt);
        if (!whiteName.empty() || !blackName.empty()) {
            name += " (" + whiteName + " - " + blackName + ")";
        }
        addPgnMoves(fen, moveText, originText, flag, startLine, name);
        moveText.clear();
        fen.clear();
        originText.clear();
        whiteName.clear();
        blackName.clear();
        startLine = 0;
    };

    for (auto&& s : vec) {
        lineNo++;
        if (s.find("[") != std::string::npos && s.find("{") == std::string::npos) {
            /// a new game: [Event, or [FEN since some PGN is missing tag Event
            auto p = s.find("[Event");
            auto isFen = s.find("[FEN") != std::string::npos;
            /// A tag after move text starts the next game too: files without [Event (eco.pgn has only
            /// [ECO / [Opening) were read as ONE game and refused as broken
            const auto first = s.find_first_not_of(" \t");
            const auto tagAfterMoves = first != std::string::npos && s[first] == '['
                    && moveText.find_first_not_of(" \t\r\n") != std::string::npos;
            if (isFen || tagAfterMoves || (p != std::string::npos && !isalpha(s.at(p + 6)))) {
                flush();
                if (!isFen) {
                    originText.clear();
                }
            }
            if (startLine == 0) {
                startLine = lineNo;
            }
            if (s.find("[White \"") != std::string::npos) {
                whiteName = tagValue(s);
            } else if (s.find("[Black \"") != std::string::npos) {
                blackName = tagValue(s);
            } else if (isFen) {
                fen = tagValue(s);
            }

            if (keepFullText) {
                originText += s + "\n";
            }
            continue;
        }

        if (startLine == 0) {
            startLine = lineNo;
        }
        moveText += " " + s;
        if (keepFullText) {
            originText += s + "\n";
        }
    }
    flush();
}

void BookPgn::createRandomClone()
{
    randomLines = lines;
    rngShuffle(std::begin(randomLines), std::end(randomLines));
}


bool BookPgn::getOpeningLine(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                             const BookParam& bookParam, int sequenceIdx, bool random) const
{
    fenString.clear();
    moves.clear();

    auto& vec = random ? randomLines : lines;

    if (!vec.empty()) {
        if (sequenceIdx < 0) {
            sequenceIdx = rand();
        }
        auto k = static_cast<size_t>(sequenceIdx) % lines.size();
        auto r = vec.at(k);
        if (!r.isEmpty()) {
            fenString = r.fen;
            moves = r.moves;
            /// maxply <= 0 means no limit (a tour.json may set 0); resize(-1)
            /// would throw.
            if (bookParam.maxply > 0 && static_cast<int>(moves.size()) > bookParam.maxply) {
                moves.resize(bookParam.maxply);
            }
            return true;
        }
    }
    return false;
}


std::vector<FenMoves> BookPgn::generateOpenings(size_t count, const BookParam& bookParam) const
{
    assert(count);
    std::vector<FenMoves> vec;

    /// The shuffled clone, for the same reason as BookEpd above.
    const std::vector<BookRecord>& source = randomLines.empty() ? lines : randomLines;

    for (auto&& r : source) {
        if (!r.isValid()) {
            continue;
        }

        FenMoves f;
        f.fen = r.fen;
        f.moves = r.moves;
        /// Store only the plies a game will play
        if (bookParam.maxply > 0 && f.moves.size() > static_cast<size_t>(bookParam.maxply)) {
            f.moves.resize(bookParam.maxply);
        }
        vec.push_back(f);
        if (vec.size() >= count) {
            break;
        }
    }

    return vec;
}

///////////////////////////////////
#ifdef _CHESS_

BookPolyglotItem::BookPolyglotItem() { }

BookPolyglotItem::BookPolyglotItem(uint64_t _key, int from, int dest, int promotion, int castled,
                                   uint16_t _weight, u32 _learn)
{
    Move m(from, dest, promotion);
    key = _key;
    weight = _weight;
    learn = _learn;
    move = fromMove(m, castled, ChessVariant::standard);
}

Move BookPolyglotItem::getMove(const BoardCore* board) const
{
    if (isChessFamily(board->variant)) {
        auto df = move & 0x7, dr = move >> 3 & 0x7;
        auto dest = (7 - dr) * 8 + df;

        auto f = move >> 6 & 0x7, r = move >> 9 & 0x7;
        auto from = (7 - r) * 8 + f;

        // castling moves
        if (board && board->variant == ChessVariant::standard && dr == r && (from == 4 || from == 60)
            && (df == 0 || df == 7) && board->getPiece(from).type == KING) {
            dest = dest == 0 ? 2 : dest == 7 ? 6 : dest == 56 ? 58 : 62;
        }

        auto p = move >> 12 & 0x7; /// 3 bits
        /// none 0, knight 1, bishop 2, rook 3, queen 4
        auto promotion = p == 0 ? EMPTY : (6 - p);
        return Move(from, dest, promotion);
    }

    auto from = move & 0x7f, dest = move >> 7 & 0x7f;

    auto promotion = EMPTY; //p == 0 ? EMPTY : (6 - p);
    return Move(from, dest, promotion);
}

u16 BookPolyglotItem::fromMove(const Hist& hist, ChessVariant variant)
{
    return fromMove(hist.move, hist.castled, variant);
}

u16 BookPolyglotItem::fromMove(const Move& move, bool castled, ChessVariant variant)
{
    auto from = move.from;
    auto dest = move.dest;
    auto promotion = move.promotion;

    if (isChessFamily(variant)) {
        if (castled && (from == 4 || from == 60) && abs(from - dest) == 2) {
            dest = dest == 2 ? 0 : dest == 6 ? 7 : dest == 58 ? 56 : 63;
        }

        auto f = dest & 0x7, r = dest >> 3 & 0x7;
        auto pdest = (7 - r) * 8 + f;

        f = from & 0x7;
        r = from >> 3 & 0x7;
        auto pfrom = (7 - r) * 8 + f;

        auto p = promotion == EMPTY ? 0 : (6 - promotion);
        return pdest | pfrom << 6 | p << 12;
    }

    assert(from >= 0 && from < 90 && dest >= 0 && dest < 90);
    return from | dest << 7; // | p << 14;
}


void BookPolyglotItem::convertToLittleEndian()
{
    key = (key >> 56) | ((key << 40) & 0x00FF000000000000UL) | ((key << 24) & 0x0000FF0000000000UL)
          | ((key << 8) & 0x000000FF00000000UL) | ((key >> 8) & 0x00000000FF000000UL)
          | ((key >> 24) & 0x0000000000FF0000UL) | ((key >> 40) & 0x000000000000FF00UL) | (key << 56);

    move = (move >> 8) | (move << 8);
    weight = (weight >> 8) | (weight << 8);

    learn = (learn >> 24) | ((learn << 8) & 0x00FF0000) | ((learn >> 8) & 0x0000FF00) | (learn << 24);
}

std::string BookPolyglotItem::toString() const
{
    std::ostringstream stringStream;
    return stringStream.str();
}

BookPolyglot::BookPolyglot(std::vector<BookPolyglotItem>& bookVec) : Book(BookType::polyglot)
{
    std::sort(bookVec.begin(), bookVec.end(),
              [](const banksia::BookPolyglotItem& a, const banksia::BookPolyglotItem& b) {
                  return a.key < b.key || (a.key == b.key && a.weight > b.weight);
              });

    itemCnt = bookVec.size();
    items = (BookPolyglotItem*)bookVec.data();
    readData = true;
    name = "EcoBook";
    path = ":/ecobook.bin";
    hasWDL = true;
}

BookPolyglot::~BookPolyglot()
{
    clear();
}

void BookPolyglot::clear()
{
    if (items && alloced) {
        free(items);
    }

    items = nullptr;
    itemCnt = 0;
}

bool BookPolyglot::isEmpty() const
{
    return items == nullptr || itemCnt == 0;
}

size_t BookPolyglot::size() const
{
    return size_t(itemCnt);
}

void BookPolyglot::releaseData()
{
    if (path.empty()) {
        return;
    }
    clear();
    readData = false;
}

void BookPolyglot::loadData(const std::string& _path)
{
    assert(sizeof(BookPolyglotItem) == 16);

    if (path == _path && readData) return;
    path = _path;
    readData = true;

    clear();

    if (reportMissingFile(path)) {
        return;
    }

    if (path.empty()) {
        std::cerr << "Error: book empty. Cannot load book " << path << std::endl;
        return;
    }

    auto fileSize = banksia::getFileSize(path);
    itemCnt = fileSize / static_cast<i64>(sizeof(BookPolyglotItem));
    if (itemCnt <= 0) {
        std::cerr << "Error: book empty. Cannot load book " << path << std::endl;
        return;
    }


    std::ifstream ifs(path, std::ios::binary | std::ios::ate);

    if (!ifs.is_open()) {
        return;
    }

    memallocCnt = itemCnt + 512;
    items = (BookPolyglotItem*)malloc(memallocCnt * static_cast<i64>(sizeof(BookPolyglotItem)) + 64);
    alloced = true;

    if (!items) {
        std::cerr << "Error: out of memory. Cannot load book " << path << std::endl;
        return;
    }

    ifs.seekg(0, std::ios::beg);
    i64 l = itemCnt * sizeof(BookPolyglotItem);
    ifs.read((char*)items, l);

    for (i64 i = 0; i < itemCnt; i++) {
        items[i].convertToLittleEndian();
    }

    ifs.close();


    hasWDL = true;
    for (i64 i = 0, m = std::min<i64>(itemCnt, 200); i < m; i++) {
        if ((items[i].learn & POLYGLOT_LEARN_MASK) != POLYGLOT_LEARN_SIGN) {
            hasWDL = false;
            break;
        }
    }
}

bool BookPolyglot::isValid() const
{
    if (!Book::isValid()) {
        return false;
    }

    if (items) {
        u64 preKey = 0;
        for (i64 i = 0; i < itemCnt; i++) {
            if (preKey > items[i].key) {
                return false;
            }
            preKey = items[i].key;
        }
    }

    return true;
}

i64 BookPolyglot::binarySearch(u64 key) const
{
    i64 first = 0, last = itemCnt - 1;

    while (first <= last) {
        auto middle = (first + last) / 2;
        if (items[middle].key == key) {
            for (; middle > 0 && items[middle - 1].key == key; middle--) { }
            return middle;
        }

        if (items[middle].key > key) {
            last = middle - 1;
        } else {
            first = middle + 1;
        }
    }
    return -1;
}

// sort if the list is not in correct order
std::vector<BookPolyglotItem> BookPolyglot::search(u64 key) const
{
    std::vector<BookPolyglotItem> vec;

    auto k = binarySearch(key);
    if (k >= 0) {
        u16 weight = 0xffff;

        for (auto i = 0; k < i64(itemCnt) && items[k].key == key; k++, i++) {
            auto item = items[k];
            auto ok = weight >= item.weight;
            if (ok) {
                vec.push_back(item);
                weight = item.weight;
            } else {
                assert(i > 0);
                for (auto j = i - 1; j >= 0; j--) {
                    if (j == 0 || vec.at(j - 1).weight > item.weight) {
                        vec.insert(vec.begin() + j, item);
                        break;
                    }
                }
                weight = vec.back().weight;
            }
        }
    }

    return vec;
}


std::vector<int> BookPolyglot::searchForIdx(u64 key) const
{
    std::vector<int> vec;

    auto k = binarySearch(key);
    if (k >= 0) {
        for (auto i = 0; k < i64(itemCnt) && items[k].key == key; k++, i++) {
            vec.push_back(k);
        }
    }
    return vec;
}

BookPolyglotItem* BookPolyglot::search(u64 key, u16 move) const
{
    auto k = binarySearch(key);
    if (k >= 0) {
        for (auto p = items + k; k < i64(itemCnt) && items[k].key == key; k++, p++) {
            if (p->move == move) {
                return p;
            }
        }
    }
    return nullptr;
}

BookPolyglotItem* BookPolyglot::search(const Hist& hist) const
{
    u16 move16 = BookPolyglotItem::fromMove(hist, ChessVariant::standard);
    return search(hist.hashKey, move16);
}

bool BookPolyglot::getOpeningLine(ChessVariant variant, std::string& fenString, std::vector<Hist>& moveList,
                                  const BookParam& bookParam, int /*sequenceIdx*/, bool /*random*/) const
{
    auto board = Game::createBoard(variant);
    board->newGame();

    // fenString & moveList may not be empty since they are from other opening getting
    fenString.clear();
    moveList.clear();

    while (moveList.size() < static_cast<size_t>(bookParam.maxply)) {
        auto vec = search(board->key());
        if (vec.empty()) break;

        auto k = bookParam.topMoveCount(int(vec.size()));
        assert(k >= 0 && k <= int(vec.size()));
        auto idx = 0;
        if (k > 1) {
            idx = static_cast<int>(rngIndex(k));
            assert(idx < static_cast<int>(vec.size()));
        }

        auto move = vec.at(idx).getMove(board);
        if (!board->_checkMake(move.from, move.dest, move.promotion)) break;
        moveList.push_back(board->getLastHist());
    }

    delete board;
    return true;
}

void BookPolyglot::probe(BoardCore* board, std::function<void(u64, const std::vector<BookMove>&)> cb)
{
    BookParam bookParam;
    bookParam.maxply = 10000;
    bookParam.top100 = 100;

    std::vector<BookMove> bookMoveVec;

    auto hk = board->key();
    probe(board, bookMoveVec, bookParam, false, false);
    cb(hk, bookMoveVec);
}

Move BookPolyglot::probe(const BoardCore* board, std::vector<BookMove>& bookMoveVec,
                         const BookParam& bookParam, bool /*flip*/, bool forBestMove)
{
    bookMoveVec.clear();

    auto bestMove = Move::illegalMove;

    if (mode && itemCnt > 0 && (bookParam.maxply <= 0 || board->getHistListSize() < bookParam.maxply)) {
        auto key = board->key();
        auto vec = search(key);

        if (!vec.empty()) {
            auto cb = Game::createBoard(board);

            if (forBestMove) {
                // check later
                auto sz = static_cast<int>(vec.size());
                auto k = bookParam.topMoveCount(sz);
                assert(k >= 0 && k <= int(vec.size()));
                auto idx = k == 0 ? 0 : rngIndex(k);

                auto move = vec[size_t(idx)].getMove(board);
                if (cb->_checkMake(move.from, move.dest, move.promotion)) {
                    delete cb;
                    return move;
                }
            } else {
                auto bestScore = -1;

                for (auto&& item : vec) {
                    auto m = item.getMove(board);
                    if (cb->_checkMake(m.from, m.dest, m.promotion)) {
                        BookMove bm;
                        bm.bookIdNumber = idNumber;
                        bm.recordId = -1;
                        bm.active = true;
                        bm.key[0] = key;
                        bm.hist = cb->getLastHist();
                        bm.hist.move.score = item.weight;

                        // WARNING: usage of item.learn
                        if (item.learn > 0) {
                            bm.win = (item.learn >> 8) & 0xff;
                            bm.loss = item.learn & 0xff;
                            bm.draw = 100 - bm.win - bm.loss;
                        }
                        bookMoveVec.push_back(bm);
                        if (item.weight > static_cast<uint32_t>(bestScore)) {
                            bestScore = item.weight;
                            bestMove = m;
                        }
                        cb->takeBack();
                    }
                }
            }
            delete cb;
        }
    }
    return bestMove;
}


std::vector<FenMoves> BookPolyglot::generateOpenings(size_t count, const BookParam& bookParam) const
{
    assert(count);
    std::vector<FenMoves> fmvec;

    auto board = Game::createBoard(variant);
    board->newGame();

    _generateOpenings(bookParam, fmvec, board);

    if (bookParam.maxply > GenerateOpenings_base_depth) {
        std::vector<FenMoves> fmvec2;
        std::set<u64> lastHKSet;

        for (auto noprogress = 0; noprogress < 5;) {
            auto sz = fmvec2.size();
            for (auto&& fm : fmvec) {
                board->newGame();
                for (auto&& h : fm.moves) {
                    assert(!search(board->key()).empty());
                    if (!board->_quickCheckMake(h.move.from, h.move.dest, h.move.promotion, false)) {
                        break;
                    }
                }

                _generateOpenings(bookParam, board);

                auto l = board->getHistListSize();
                if (l <= GenerateOpenings_base_depth || bookParam.maxply - l > 2
                    || lastHKSet.find(board->key()) != lastHKSet.end()) {
                    continue;
                }

                lastHKSet.insert(board->key());

                FenMoves fm2;
                fm2.moves = board->getHistList();
                fm2.ecoString = board->getLastEco().toBriefString();
                fmvec2.push_back(fm2);
            }

            if (fmvec2.size() >= count) {
                break;
            }

            if (fmvec2.size() != sz) {
                noprogress = 0;
            } else {
                noprogress++;
            }
        }

        fmvec = fmvec2;
    }

    delete board;

    std::cout << "BookPolyglot generateOpenings sz: " << fmvec.size() << ", count: " << count << std::endl;
    /// A book with few lines gave a whole tournament few openings, silently: the
    /// first stress test played one opening 2,450 times
    if (!fmvec.empty() && fmvec.size() * 4 < count) {
        std::cerr << "Warning: the opening book gave only " << fmvec.size() << " different opening"
                  << (fmvec.size() == 1 ? "" : "s") << " for " << count
                  << " games; each will be played about " << count / fmvec.size()
                  << " times. Raise 'top100' or 'maxply', or use a wider book." << std::endl;
    }
    return fmvec;
}

void BookPolyglot::_generateOpenings(const BookParam& bookParam, std::vector<FenMoves>& fmvec,
                                     BoardCore* board) const
{
    auto sz = board->getHistListSize();
    if (sz < GenerateOpenings_base_depth && (bookParam.maxply == 0 || sz < bookParam.maxply)) {
        auto vec = search(board->key());
        if (!vec.empty()) {
            size_t k = static_cast<size_t>(bookParam.topMoveCount(static_cast<int>(vec.size())));

            for (size_t i = 0; i < k; i++) {
                auto move = vec.at(i).getMove(board);
                if (board->_quickCheckMake(move.from, move.dest, move.promotion, false)) {
                    _generateOpenings(bookParam, fmvec, board);
                    board->takeBack();
                }
            }
            return;
        }
    }

    if (!sz) {
        return;
    }
    FenMoves fm;
    fm.moves = board->getHistList();
    fm.ecoString = board->getLastEco().toBriefString();
    fmvec.push_back(fm);
}


void BookPolyglot::_generateOpenings(const BookParam& bookParam, BoardCore* board) const
{
    auto sz = board->getHistListSize();

    if (sz >= bookParam.maxply) {
        return;
    }

    auto vec = search(board->key());
    if (vec.empty()) {
        return;
    }

    size_t k = static_cast<size_t>(bookParam.topMoveCount(static_cast<int>(vec.size())));

    auto i = k <= 1 ? 0 : (rand() % k);
    auto move = vec.at(i).getMove(board);
    if (board->_quickCheckMake(move.from, move.dest, move.promotion, false)) {
        _generateOpenings(bookParam, board);
    }
}

#endif //#ifdef _CHESS_


///////////////////////////////////
#ifdef _XIANGQI_

/// A book move on a board. Jieqi needs the full check: _quickCheckMake() neither checks how a
/// covered man moves nor draws what it turns out to be (a book stores no reveal), so a jieqi
/// line made with it went wrong at its first covered man.
static bool xqBookMake(BoardCore* board, const Move& move)
{
    return board->variant == ChessVariant::jieqi
                   ? board->_checkMake(move.from, move.dest, move.promotion)
                   : board->_quickCheckMake(move.from, move.dest, move.promotion, false);
}

BookXqPolyglotItem::BookXqPolyglotItem() { }

BookXqPolyglotItem::BookXqPolyglotItem(uint64_t _key, int from, int dest, int promotion, u32 _weight)
{
    Move m(from, dest, promotion);
    key = _key;
    weight = _weight;
    learn = 0;
    move = fromMove(m);
}

Move BookXqPolyglotItem::getMove(const BoardCore* /*board*/) const
{
    auto from = move & 0x7f, dest = move >> 7 & 0x7f;
    auto promotion = EMPTY; //p == 0 ? EMPTY : (6 - p);
    return Move(from, dest, promotion);
}

u16 BookXqPolyglotItem::fromMove(const Hist& hist)
{
    return fromMove(hist.move);
}

u16 BookXqPolyglotItem::fromMove(const Move& move)
{
    auto from = move.from;
    auto dest = move.dest;

    assert(from >= 0 && from < 90 && dest >= 0 && dest < 90);
    return from | dest << 7; // | p << 14;
}


std::string BookXqPolyglotItem::toString() const
{
    std::ostringstream stringStream;
    return stringStream.str();
}

BookXqPolyglot::~BookXqPolyglot()
{
    clear();
}

void BookXqPolyglot::clear()
{
    if (items) {
        free(items);
        items = nullptr;
    }
    itemCnt = 0;
}

bool BookXqPolyglot::isEmpty() const
{
    return items == nullptr || itemCnt == 0;
}

size_t BookXqPolyglot::size() const
{
    return size_t(itemCnt);
}

void BookXqPolyglot::releaseData()
{
    if (path.empty()) {
        return;
    }
    clear();
    readData = false;
}

void BookXqPolyglot::loadData(const std::string& _path)
{
    assert(sizeof(BookXqPolyglotItem) == 16);

    if (path == _path && readData) return;
    path = _path;
    readData = true;
    itemCnt = 0;

    clear();

    if (reportMissingFile(path)) {
        return;
    }

    if (path.empty()) {
        std::cerr << "Error: book empty. Cannot load book " << path << std::endl;
        return;
    }

    auto fileSize = banksia::getFileSize(path);
    if (fileSize <= BookXqPolyglotHeader_size) {
        return;
    }

    std::ifstream ifs(path, std::ios::binary);

    ifs.seekg(0, std::ios::beg);
    ifs.read((char*)&header, BookXqPolyglotHeader_size);

    /// A xiangqi book in a jieqi tournament (or the other way round) never matches a position:
    /// every key differs from the first move on. Say so, rather than play on as if there were
    /// no book (the header's variation byte, docs/mrbk-format.md §2.1). A board
    /// with no variant set (a viewer) reads any book.
    if (header.isValid() && (variant == ChessVariant::xq || variant == ChessVariant::jieqi)
        && header.variation != variationOf(variant)) {
        std::cerr << "Error: the opening book " << path << " is a " << (header.variation == 1 ? "jieqi" : "xiangqi")
                  << " book, not " << chessVariant2String(variant) << "; not used" << std::endl;
        return;
    }

    if (header.isValid()) {
        itemCnt = (fileSize - BookXqPolyglotHeader_size) / static_cast<i64>(sizeof(BookXqPolyglotItem));
    }

    if (itemCnt == 0) {
        std::cerr << "Error: book empty. Cannot load book " << path << std::endl;
        return;
    }

    memallocCnt = itemCnt + 512;
    items = (BookXqPolyglotItem*)malloc(memallocCnt * static_cast<i64>(sizeof(BookXqPolyglotItem)) + 64);

    if (!items) {
        std::cerr << "Error: out of memory. Cannot load book " << path << std::endl;
        return;
    }

    ifs.seekg(BookXqPolyglotHeader_size, std::ios::beg);

    auto l = itemCnt * static_cast<i64>(sizeof(BookXqPolyglotItem));
    ifs.read((char*)items, l);

    ifs.close();
}

bool BookXqPolyglot::isValid() const
{
    if (!Book::isValid() || !header.isValid()) {
        return false;
    }

    if (items) {
        u64 preKey = 0;
        for (i64 i = 0; i < itemCnt; i++) {
            if (preKey > items[i].key) {
                return false;
            }
            preKey = items[i].key;
        }
    }

    return true;
}

i64 BookXqPolyglot::binarySearch(u64 key) const
{
    i64 first = 0, last = itemCnt - 1;

    while (first <= last) {
        auto middle = (first + last) / 2;
        if (items[middle].key == key) {
            for (; middle > 0 && items[middle - 1].key == key; middle--) { }
            return middle;
        }

        if (items[middle].key > key) {
            last = middle - 1;
        } else {
            first = middle + 1;
        }
    }
    return -1;
}

// sort if the list is not in correct order
std::vector<BookXqPolyglotItem> BookXqPolyglot::search(u64 key) const
{
    std::vector<BookXqPolyglotItem> vec;

    auto k = binarySearch(key);
    if (k >= 0) {
        /// u32, as BookXqPolyglotItem::weight is (the chess Polyglot reader's u16
        /// is right for its u16 weights). This was u16 0xffff: a move heavier than
        /// 65535 (2 per win + 1 per draw -- the start position's main move in a
        /// 128k-game book) looked out of order even as the first item, nothing was
        /// inserted, and vec.back() on the empty vector crashed
        u32 weight = 0xffffffff;

        for (auto i = 0; k < i64(itemCnt) && items[k].key == key; k++, i++) {
            auto item = items[k];
            auto ok = weight >= item.weight;
            if (ok) {
                vec.push_back(item);
                weight = item.weight;
            } else {
                assert(i > 0);
                for (auto j = i - 1; j >= 0; j--) {
                    if (j == 0 || vec.at(j - 1).weight > item.weight) {
                        vec.insert(vec.begin() + j, item);
                        break;
                    }
                }
                weight = vec.back().weight;
            }
        }
    }

    return vec;
}

bool BookXqPolyglot::getOpeningLine(ChessVariant variant, std::string& fenString, std::vector<Hist>& moveList,
                                    const BookParam& bookParam, int /*sequenceIdx*/, bool /*random*/) const
{
    auto board = Game::createBoard(variant);
    board->newGame();

    /// fenString & moveList may not be empty since they are from other opening getting
    fenString.clear();
    moveList.clear();

    while (moveList.size() < static_cast<size_t>(bookParam.maxply)) {
        auto vec = search(board->key());
        if (vec.empty()) break;

        auto k = bookParam.topMoveCount(int(vec.size()));
        assert(k >= 0 && k <= int(vec.size()));
        auto idx = 0;
        if (k > 1) {
            idx = static_cast<int>(rngIndex(k));
            assert(idx < static_cast<int>(vec.size()));
        }

        auto move = vec.at(idx).getMove(board);
        if (!board->_checkMake(move.from, move.dest, move.promotion)) break;
        moveList.push_back(board->getLastHist());
    }

    delete board;
    return true;
}

void BookXqPolyglot::probe(BoardCore* board, std::function<void(u64, const std::vector<BookMove>&)> cb)
{
    BookParam bookParam;
    bookParam.maxply = 10000;
    bookParam.top100 = 100;

    std::vector<BookMove> bookMoveVec;

    auto hk = board->key();
    probe(board, bookMoveVec, bookParam, false, false);
    cb(hk, bookMoveVec);
}

Move BookXqPolyglot::probe(const BoardCore* board, std::vector<BookMove>& bookMoveVec,
                           const BookParam& bookParam, bool /*flip*/, bool forBestMove)
{
    bookMoveVec.clear();

    auto bestMove = Move::illegalMove;

    if (mode && itemCnt > 0 && (bookParam.maxply <= 0 || board->getHistListSize() < bookParam.maxply)) {
        auto key = board->key();
        auto vec = search(key);

        if (!vec.empty()) {
            auto cb = Game::createBoard(board);

            if (forBestMove) {
                // check later
                auto sz = static_cast<int>(vec.size());
                auto k = bookParam.topMoveCount(sz);
                assert(k >= 0 && k <= int(vec.size()));
                auto idx = k == 0 ? 0 : rngIndex(k);

                auto move = vec[size_t(idx)].getMove(board);
                if (cb->_checkMake(move.from, move.dest, move.promotion)) {
                    delete cb;
                    return move;
                }
            } else {
                auto bestScore = -1;

                for (auto&& item : vec) {
                    auto m = item.getMove(board);
                    if (cb->_checkMake(m.from, m.dest, m.promotion)) {
                        BookMove bm;
                        bm.bookIdNumber = idNumber;
                        bm.recordId = -1;
                        bm.active = true;
                        bm.key[0] = key;
                        bm.hist = cb->getLastHist();
                        bm.hist.move.score = item.weight;
                        bookMoveVec.push_back(bm);
                        if (item.weight > static_cast<uint32_t>(bestScore)) {
                            bestScore = item.weight;
                            bestMove = m;
                        }
                        cb->takeBack();
                    }
                }
            }
            delete cb;
        }
    }
    return bestMove;
}

/// Generate opening lines for a tournament
std::vector<FenMoves> BookXqPolyglot::generateOpenings(size_t count, const BookParam& bookParam) const
{
    assert(count);
    std::vector<FenMoves> fmvec;

    auto board = Game::createBoard(variant);
    board->newGame();

    _generateOpenings(bookParam, fmvec, board);

    if (bookParam.maxply > GenerateOpenings_base_depth) {
        std::vector<FenMoves> fmvec2;
        std::set<u64> lastHKSet;

        for (auto noprogress = 0; noprogress < 5;) {
            auto sz = fmvec2.size();
            for (auto&& fm : fmvec) {
                board->newGame(); // xq-polyglot always starts from origin
                for (auto&& h : fm.moves) {
                    assert(!search(board->key()).empty());
                    if (!xqBookMake(board, h.move)) {
                        break;
                    }
                }

                _generateOpenings(bookParam, board);

                /// Jieqi lines end where the book does, long before maxply: every reveal is a
                /// chance branch, so few positions deep in the game have enough games. A line
                /// kept only within 2 plies of maxply left no opening at all.
                auto l = board->getHistListSize();
                const auto shortOk = board->variant == ChessVariant::jieqi;
                if (l <= GenerateOpenings_base_depth || (!shortOk && bookParam.maxply - l > 2)
                    || lastHKSet.find(board->key()) != lastHKSet.end()) {
                    continue;
                }

                lastHKSet.insert(board->key());

                FenMoves fm2;
                fm2.moves = board->getHistList();
                fm2.ecoString = board->getLastEco().ecoString;
                fmvec2.push_back(fm2);
            }

            if (fmvec2.size() >= count) {
                break;
            }

            if (fmvec2.size() != sz) {
                noprogress = 0;
            } else {
                noprogress++;
            }
        }

        fmvec = fmvec2;
    }

    delete board;

    std::cout << "BookXqPolyglot generateOpenings sz: " << fmvec.size() << ", count: " << count << std::endl;
    /// A book with few lines gave a whole tournament few openings, silently: the
    /// first stress test played one opening 2,450 times
    if (!fmvec.empty() && fmvec.size() * 4 < count) {
        std::cerr << "Warning: the opening book gave only " << fmvec.size() << " different opening"
                  << (fmvec.size() == 1 ? "" : "s") << " for " << count
                  << " games; each will be played about " << count / fmvec.size()
                  << " times. Raise 'top100' or 'maxply', or use a wider book." << std::endl;
    }
    return fmvec;
}

void BookXqPolyglot::_generateOpenings(const BookParam& bookParam, std::vector<FenMoves>& fmvec,
                                       BoardCore* board) const
{
    auto sz = board->getHistListSize();
    if (sz < GenerateOpenings_base_depth && (bookParam.maxply == 0 || sz < bookParam.maxply)) {
        auto vec = search(board->key());
        if (!vec.empty()) {
            size_t k = static_cast<size_t>(bookParam.topMoveCount(static_cast<int>(vec.size())));

            for (size_t i = 0; i < k; i++) {
                auto move = vec.at(i).getMove(board);
                if (xqBookMake(board, move)) {
                    _generateOpenings(bookParam, fmvec, board);
                    board->takeBack();
                }
            }
            return;
        }
    }

    if (!sz) {
        return;
    }
    FenMoves fm;
    fm.moves = board->getHistList();
    fm.ecoString = board->getLastEco().ecoString;
    fmvec.push_back(fm);
}


void BookXqPolyglot::_generateOpenings(const BookParam& bookParam, BoardCore* board) const
{
    auto sz = board->getHistListSize();

    if (sz >= bookParam.maxply) {
        return;
    }

    auto vec = search(board->key());
    if (vec.empty()) {
        return;
    }

    size_t k = static_cast<size_t>(bookParam.topMoveCount(static_cast<int>(vec.size())));

    auto i = k <= 1 ? 0 : (rand() % k);
    auto move = vec.at(i).getMove(board);
    if (xqBookMake(board, move)) {
        _generateOpenings(bookParam, board);
    }
}

#endif //#ifdef _CHESS_
