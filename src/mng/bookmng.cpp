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
#include <iostream>
#include "base/rng.h"
#include "bookmng.h"
#include "game/game.h"


using namespace banksia;

/////////////////////////////////////////
static const char* bookSelectTypeNames[] = { "allnew", "allnewsequence", "allone", "none", nullptr };

BookSelectType BookMng::string2BookSelectType(const std::string& name)
{
    for (auto i = 0; bookSelectTypeNames[i]; i++) {
        if (name == bookSelectTypeNames[i]) {
            return static_cast<BookSelectType>(i);
        }
    }
    return BookSelectType::none;
}

std::string BookMng::bookSelectType2String(BookSelectType type)
{
    auto t = static_cast<int>(type);
    if (t < 0 || t >= static_cast<int>(BookSelectType::none)) t = static_cast<int>(BookSelectType::none);
    return bookSelectTypeNames[t];
}


static const char* bookPairSelectTypeNames[] = { "none", "one", "one2games", nullptr };

BookPairSelectType BookMng::string2BookPairSelectType(const std::string& name)
{
    for (auto i = 0; bookPairSelectTypeNames[i]; i++) {
        if (name == bookPairSelectTypeNames[i]) {
            return static_cast<BookPairSelectType>(i);
        }
    }
    return BookPairSelectType::none;
}

std::string BookMng::bookPairSelectType2String(BookPairSelectType type)
{
    auto t = static_cast<int>(type);
    if (t < 0 || t >= static_cast<int>(BookPairSelectType::max))
        t = static_cast<int>(BookPairSelectType::none);
    return bookPairSelectTypeNames[t];
}


std::function<Book*(BookType)> BookMng::createBook = nullptr;
std::function<Book*(const std::string&)> BookMng::createBookByPath = nullptr;

BookMng::BookMng() { }

BookMng::~BookMng()
{
    for (auto&& it : bookMap) {
        for (auto&& book : it.second) {
            delete book;
        }
    }

    bookMap.clear();
}

bool BookMng::isEmpty(ChessVariant variant) const
{
    auto it = bookMap.find(variant);
    if (it != bookMap.end() && !it->second.empty()) {
        for (auto&& book : it->second) {
            if (!book->isEmpty()) {
                return false;
            }
        }
    }
    return true;
}

size_t BookMng::size(ChessVariant variant) const
{
    size_t sz = 0;
    auto it = bookMap.find(variant);
    if (it != bookMap.end()) {
        for (auto&& book : it->second) {
            sz += book->size();
        }
    }
    return sz;
}

bool BookMng::isValid() const
{
    for (auto&& it : bookMap) {
        for (auto&& book : it.second) {
            if (!book || !book->isValid() || book->variant != it.first) {
                return false;
            }
        }
    }
    return true;
}

std::string BookMng::toString() const
{
    std::ostringstream stringStream;
    [[maybe_unused]] size_t sz = 0, cnt = 0;
    for (auto&& it : bookMap) {
        for (auto&& book : it.second) {
            sz += book->size();
            cnt++;
            stringStream << cnt << ") " << book->toString() << "\n";
        }
    }
    stringStream
            << "Cnt: " << cnt
            << std::endl;
    return stringStream.str();
}

bool BookMng::load(const Json::Value& obj)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    bookJsonObj = obj;
    modified = false;

    auto r = false;

    auto s = "base";
    if (obj.isMember(s)) {
        auto base = obj[s];

        s = "mode";
        mode = !base.isMember(s) || base[s].asBool();

        s = "select type";
        if (base.isMember(s) && base[s].isString()) {
            auto str = base[s].asString();
            /// Version 3 wrote pairing into "select type" ("samepair"), and
            /// "same2gamepair" was documented the same way. Both parsed as none,
            /// which silently skipped opening sharing altogether. Read them as
            /// the pair select type they meant; an explicit one below still wins.
            if (str == "samepair" || str == "same2gamepair") {
                bookSelectType = BookSelectType::allnew;
                bookPairSelectType
                        = str == "samepair" ? BookPairSelectType::one : BookPairSelectType::one2games;
            } else {
                bookSelectType = string2BookSelectType(str);
            }
        }

        s = "pair select type";
        if (base.isMember(s) && base[s].isString()) {
            auto str = base[s].asString();
            bookPairSelectType = string2BookPairSelectType(str);
        }

        s = "fen-moves";
        if (base.isMember(s) && base[s].isArray()) {
            auto array = base[s];
            for (Json::Value::const_iterator it = array.begin(); it != array.end(); ++it) {
                FenMoves fm;
                fm.load(*it);
                if (!fm.isEmpty() && fm.isValid()) {
                    fenMoveMap[fm.variant] = fm;
                }
            }
        }


        s = "seed";
        if (base.isMember(s) && base[s].isInt()) {
            seed = base[s].asInt();
        }

        s = "maxply";
        if (base.isMember(s) && base[s].isInt()) {
            bookParam.maxply = base[s].asInt();
        }

        s = "top100";
        if (base.isMember(s) && base[s].isInt()) {
            bookParam.top100 = base[s].asInt();
        }

        s = "winfactor";
        if (base.isMember(s) && base[s].isInt()) {
            bookParam.factor_win = base[s].asInt();
        }
        s = "drawfactor";
        if (base.isMember(s) && base[s].isInt()) {
            bookParam.factor_draw = base[s].asInt();
        }
        s = "lossfactor";
        if (base.isMember(s) && base[s].isInt()) {
            bookParam.factor_loss = base[s].asInt();
        }
    }

    s = "books";
    if (obj.isMember(s) && obj[s].isArray()) {
        auto array = obj[s];
        for (Json::Value::const_iterator it = array.begin(); it != array.end(); ++it) {
            r = loadSingle(*it) || r;
        }
    }

    return r;
}

Json::Value BookMng::saveToJson() const
{
    modified = false;

    Json::Value obj, base, books;

    base["mode"] = mode;

    base["select type"] = bookSelectType2String(bookSelectType);
    base["pair select type"] = bookPairSelectType2String(bookPairSelectType);

    if (!fenMoveMap.empty()) {
        Json::Value array;
        auto cnt = 0;
        for (auto&& it : fenMoveMap) {
            if (!it.second.isEmpty() && it.second.isValid()) {
                auto v = it.second.saveToJson();
                array.append(v);
                cnt++;
            }
        }
        if (cnt) {
            base["fen-moves"] = array;
        }
    }

    base["seed"] = seed;
    base["maxply"] = bookParam.maxply;
    base["top100"] = bookParam.top100;

    base["winfactor"] = bookParam.factor_win;
    base["drawfactor"] = bookParam.factor_draw;
    base["lossfactor"] = bookParam.factor_loss;

    obj["base"] = base;

    for (auto&& it : bookMap) {
        for (auto&& book : it.second) {
            if (book->type != BookType::egtb) { // egtb will be added by separated record
                auto v = book->saveToJson();
                books.append(v);
            }
        }
    }

    obj["books"] = books;
    return obj;
}


bool BookMng::loadSingle(const Json::Value& obj)
{
    if (!obj.isMember("type") || !obj.isMember("path")) {
        return false;
    }

    auto typeStr = obj["type"].asString();
    auto type = Book::string2BookType(typeStr);

    if (type == BookType::none) {
        std::cerr << "Error: does not support yet book type " << typeStr << std::endl;
    } else {
        Book* book = nullptr;
        switch (type) {
            case BookType::epd:
                book = new BookEpd;
                break;
            case BookType::pgn:
                book = new BookPgn;
                break;

#ifdef _CHESS_
            case BookType::polyglot:
                book = new BookPolyglot;
                break;
#endif

#ifdef _XIANGQI_
            case BookType::mrbk:
                book = new BookXqPolyglot;
                break;
#endif

            default:
                if (createBook != nullptr) {
                    book = (createBook)(type);
                }
                if (!book) return false;
        }

        if (book) {
            book->load(obj);
            if (!obj.isMember("variant") && loadVariant != ChessVariant::none) {
                book->variant = loadVariant;
            }
            if (!add(book)) {
                delete book;
            }
        }

        return true;
    }

    return false;
}

Move BookMng::probe(Game* game, bool forBestMove)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    if (game && game->board) {
        auto it = bookMap.find(game->board->variant);
        if (it != bookMap.end()) {
            for (auto&& book : it->second) {
                if (book->mode) {
                    assert(book && book->variant == game->board->variant);
                    auto move = book->probe(game, forBestMove, bookParam);
                    if (forBestMove && move.isValid()) {
                        return move;
                    }
                }
            }
        }
    }
    return Move::illegalMove;
}

void BookMng::probe(BoardCore* board, std::function<void(u64, const std::vector<BookMove>&)> cb)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    if (!board || !cb) {
        return;
    }

    auto it = bookMap.find(board->variant);
    if (it != bookMap.end() && !it->second.empty()) {
        auto pieceCnt = board->getTotalPieceCount();

        for (auto&& book : it->second) {
            if (book->isWorkable(board->side, pieceCnt)) {
                assert(book && book->variant == board->variant);
                book->probe(board, cb);
            }
        }
    }
}


/// Both human and engine uses this function, forBestMove is true for engines, false for human
void BookMng::probe(Game* game, bool forBestMove, std::function<void(Move)> gotMoveCallback)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex);
    if ((mode || !forBestMove) && game && game->board && game->board->isValid()
    ) {
        auto it = bookMap.find(game->board->variant);
        if (it != bookMap.end() && !it->second.empty()) {
            auto attackerCnt = game->board->getAttackerCount();
            if (forBestMove) {
                std::vector<Book*> vec;
                for (auto&& book : it->second) {
                    if (book->isWorkable(game->board->side, attackerCnt)) {
                        vec.push_back(book);
                    }
                }

                if (!vec.empty()) {
                    auto k = 0;
                    /// take random a book
                    if (vec.size() > 1) {
                        k = rngIndex(vec.size());
                    }
                    auto book = vec.at(k);
                    assert(book && book->variant == game->board->variant);
                    book->probe(game, forBestMove, bookParam, gotMoveCallback);
                    return;
                }
            } else {
                /// probe all books for data/bubbles
                for (auto&& book : it->second) {
                    if (book->isWorkable(game->board->side, attackerCnt)) {
                        assert(book && book->variant == game->board->variant);
                        book->probe(game, false, bookParam, nullptr);
                    }
                }
            }
        }
    }

    if (gotMoveCallback) {
        gotMoveCallback(Move::illegalMove);
    }
}

void BookMng::probe(Game* game)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    game->probeMap_clear();
    if (game && game->board) {
        auto it = bookMap.find(game->board->variant);
        if (it != bookMap.end()) {
            for (auto&& book : it->second) {
                if (book->mode) {
                    book->probe(game, false, bookParam);
                }
            }
        }
    }
}


int BookMng::bookCnt(ChessVariant variant) const
{
    auto it = bookMap.find(variant);
    return it != bookMap.end() ? int(it->second.size()) : 0;
}

Book* BookMng::bookAt(ChessVariant variant, size_t idx)
{
    auto it = bookMap.find(variant);
    return (it != bookMap.end() && idx >= 0 && idx < it->second.size()) ? it->second.at(idx) : nullptr;
}

Book* BookMng::bookWithName(ChessVariant variant, const std::string& name)
{
    auto it = bookMap.find(variant);
    if (it != bookMap.end()) {
        for (auto&& book : it->second) {
            if (book->name == name) return book;
        }
    }
    return nullptr;
}

bool BookMng::existPath(ChessVariant variant, const std::string& path)
{
    auto it = bookMap.find(variant);
    if (it != bookMap.end()) {
        for (auto&& book : it->second) {
            if (book->path == path) {
                return true;
            }
        }
    }
    return false;
}


int BookMng::count() const
{
    auto cnt = 0;
    for (auto&& tt : bookMap) {
        cnt += tt.second.size();
    }
    return cnt;
}

bool BookMng::removeAt(ChessVariant variant, size_t idx)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    auto it = bookMap.find(variant);
    if (it != bookMap.end() && idx >= 0 && idx < it->second.size()) {
        auto tt = it->second.begin() + idx;
        delete (*tt);
        it->second.erase(tt);
        assert(isValid());
        return true;
    }
    return false;
}

bool BookMng::remove(ChessVariant variant, const std::string& name)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    auto tt = bookMap.find(variant);
    if (tt != bookMap.end()) {
        for (auto it = tt->second.begin(); it != tt->second.end(); ++it) {
            if ((*it)->name == name) {
                delete (*it);
                tt->second.erase(it);
                assert(isValid());
                return true;
            }
        }
    }
    return false;
}

bool BookMng::removeByPath(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    auto cnt = 0;
    for (auto&& tt : bookMap) {
        for (auto it = tt.second.begin(); it != tt.second.end(); ++it) {
            if ((*it)->path == path) {
                delete (*it);
                tt.second.erase(it);
                assert(isValid());
                cnt++;
                break;
            }
        }
    }

    return cnt > 0;
}

void BookMng::reorder(ChessVariant variant, int row0, int row1)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    auto it = bookMap.find(variant);
    if (it != bookMap.end() && row0 != row1 && row0 >= 0 && static_cast<size_t>(row0) < it->second.size()
        && row1 >= 0 && static_cast<size_t>(row1) < it->second.size()) {
        std::swap(it->second[row0], it->second[row1]);
    }
}

Book* BookMng::loadBook(ChessVariant variant, const std::string& path, const std::string& /*pass*/)
{
    auto s = path;
    toLower(s);

    Book* book = nullptr;
#ifdef _CHESS_
    if (s.find(".bin") != std::string::npos) {
        book = new BookPolyglot;
    } else
#endif
            if (s.find(".epd") != std::string::npos) {
        book = new BookEpd;
    } else if (s.find(".pgn") != std::string::npos) {
        book = new BookPgn;
    }
#ifdef _XIANGQI_
    else if (s.find(".mrbk") != std::string::npos) {
        book = new BookXqPolyglot;
    }
#endif
    else if (createBookByPath != nullptr) {
        book = (createBookByPath)(path);
    }

    if (book) {
        book->mode = book->white = book->black = book->bubbleMode = true;
        book->path = path;
        book->name = getFileName(path);
        book->variant = variant;
        book->loadData();

        if (book->isValid() && !book->isEmpty()) {
            book->bookStatus = BookStatus::BookStatus_ok;
        } else {
            delete book;
            book = nullptr;
        }
    }

    return book;
}


bool BookMng::add(ChessVariant variant, const std::string& path, const std::string& pass)
{
    if (!path.empty()) {
        auto book = loadBook(variant, path, pass);
        if (book && add(book)) {
            return true;
        }
        if (book) {
            delete book;
        }
    }
    return false;
}

bool BookMng::add(Book* book)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    assert(book);
    if (!book || !book->isValid()) {
        return false;
    }

    auto it = bookMap.find(book->variant);
    if (it == bookMap.end()) {
        bookMap[book->variant] = std::vector<Book*> { book };
        return true;
    }

    for (auto&& b : it->second) {
        if (b->name == book->name || b->path == book->path) {
            return false;
        }
    }
    it->second.push_back(book);
    assert(isValid());
    return true;
}

Book* BookMng::getBook(const std::string& path)
{
    if (!path.empty()) {
        for (auto&& it : bookMap) {
            for (auto&& b : it.second) {
                if (b->path == path) {
                    return b;
                }
            }
        }
    }
    return nullptr;
}

void BookMng::initForTour()
{
    queryCnt = 0;

    /// One generator for everything a tournament decides by chance -- openings,
    /// shuffles, pairing, and book move selection -- so `openings.base.seed`
    /// reproduces a whole run rather than one corner of it. seedRng picks and
    /// records a seed of its own when the configured one is negative.
    /// rngIndex() draws without modulo bias.
    seedRng(seed);

    if (banksiaVerbose) {
        std::cout << "Random seed: " << currentRngSeed()
                  << (seed >= 0 ? " (from the tournament file)"
                                : " (generated; set openings.base.seed to reproduce this run)")
                  << std::endl;
    }
}

void BookMng::shuffleBooks()
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    /// allnewsequence is "every game a new opening, in the book's own order", so its books
    /// must not be shuffled. They always were, which made it the same as allnew.
    if (bookSelectType == BookSelectType::allnewsequence) {
        return;
    }
    for (auto&& it : bookMap) {
        for (auto&& book : it.second) {
            book->shuffleBook();
        }
    }
}

// mainly for tournaments

void BookMng::generateOpenings_init(ChessVariant variant, size_t count, size_t skip)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    assert(count > 0);

    /// Openings for games added after the start -- a Swiss or knockout round,
    /// a knockout tie-break -- must not repeat openings already played. Ask for
    /// enough to step past the `skip` already handed out, then drop those.
    const size_t total = count + skip;
    generatedOpeningList.clear();
    generatedOpeningIdx = 0;

    //
    auto it = bookMap.find(variant);
    if (it == bookMap.end() || it->second.empty()) {
        return;
    }

    std::vector<std::vector<FenMoves>> vecList;

    for (auto&& book : it->second) {
        if (!book->mode) {
            continue;
        }
        if (!book->readData) {
            book->loadData();
        }
        /// A book's own maxply/top100 win over the tournament-wide values: the CLI
        /// writes them into the book entry (`-book ... top100=20`).
        auto param = bookParam;
        if (book->entryMaxply > 0) param.maxply = book->entryMaxply;
        if (book->entryTop100 > 0) param.top100 = book->entryTop100;

        auto vec = book->generateOpenings(total, param);
        if (vec.empty()) {
            continue;
        }
        vecList.push_back(std::move(vec));
    }

    if (vecList.empty()) {
        return;
    }

    if (vecList.size() == 1) {
        generatedOpeningList = std::move(vecList.front());
    } else {
        std::vector<size_t> idxVec;

        for (size_t i = 0; i < vecList.size(); ++i) {
            idxVec.push_back(0);
        }

        auto changed = false;
        do {
            changed = false;
            for (size_t i = 0; i < vecList.size(); ++i) {
                auto k = idxVec[i];
                if (k < vecList.at(i).size()) {
                    changed = true;
                    generatedOpeningList.push_back(vecList.at(i).at(k));
                    idxVec[i] = k + 1;
                    if (generatedOpeningList.size() >= total) {
                        changed = false; /// to quite the while
                        break;
                    }
                }
            }
        } while (changed);
    }

    assert(generateOpenings_isValid());

    /// Step past what was handed out before, wrapping round a book smaller than
    /// the tournament, then keep the next `count`.
    if (skip > 0 && !generatedOpeningList.empty()) {
        const auto start = skip % generatedOpeningList.size();
        std::rotate(generatedOpeningList.begin(), generatedOpeningList.begin() + start,
                    generatedOpeningList.end());
    }

    while (generatedOpeningList.size() > count) {
        generatedOpeningList.erase(generatedOpeningList.begin() + count);
    }

    if (bookSelectType == BookSelectType::allnew) {
        rngShuffle(std::begin(generatedOpeningList), std::end(generatedOpeningList));
    }

    assert(generateOpenings_isValid());
}

int BookMng::releaseBookData()
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    auto cnt = 0;
    for (auto&& it : bookMap) {
        for (auto&& book : it.second) {
            if (book && book->readData) {
                book->releaseData();
                if (!book->readData) {
                    cnt++;
                }
            }
        }
    }
    return cnt;
}

void BookMng::generateOpenings_release()
{
    std::vector<FenMoves>().swap(generatedOpeningList);
    generatedOpeningIdx = 0;
}

bool BookMng::generateOpenings_isValid() const
{
    if (!generatedOpeningList.empty()) {
        for (size_t i = 0; i < generatedOpeningList.size(); ++i) {
            auto fm = generatedOpeningList.at(i);
            for (size_t j = i + 1; j < generatedOpeningList.size(); ++j) {
                if (fm == generatedOpeningList.at(j)) {
                    return false;
                }
            }
        }
    }

    return true;
}

void BookMng::generateOpenings_next(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                                    std::string& ecoString)
{
    if (generatedOpeningList.empty()) {
        return;
    }

    if (generatedOpeningList.size() <= generatedOpeningIdx) {
        generatedOpeningIdx = 0;
    }
    const auto& fm = generatedOpeningList.at(generatedOpeningIdx);

    fenString = fm.fen;
    moves = fm.moves;
    ecoString = fm.ecoString;

    generatedOpeningIdx++;
}

bool BookMng::hasBook(const std::string& path) const
{
    for (auto&& it : bookMap) {
        for (auto&& book : it.second) {
            if (book->path == path) {
                return true;
            }
        }
    }

    return false;
}


void BookMng::loadData(ChessVariant variant)
{
    std::lock_guard<std::recursive_mutex> bookLock(bookMapMutex); /// docs: bookmng.h bookMapMutex
    /// Seed before the early return below. A tournament with no opening book
    /// still makes random decisions -- shuffling players and games, Swiss
    /// pairing among equal scores -- and seeding only when a book happened to
    /// be configured left those unreproducible.
    initForTour();

    auto it = bookMap.find(variant);
    if (it == bookMap.end()) {
        return;
    }

    /// Only the books switched on. A disabled book was read too -- the 170 MB
    /// polyglot book of a tournament set to its EPD book, held for the whole run
    /// and nothing reads it: generateOpenings_init()
    /// skips it and loads an enabled one on demand.
    for (auto&& book : it->second) {
        if (book->mode) {
            book->loadData();
        }
    }

    ready = true;
}

void BookMng::sortMoves(const BoardCore& board, Notation notation, std::vector<BookMove>& bookMoveVec,
                        int col, bool asc)
{
    if (bookMoveVec.size() < 2 || !sortMutex.try_lock()) {
        return;
    }
    sortingCol = col;
    sortingAsc = asc;
    sortBoard = &board;
    sortNotation = notation;

    std::sort(bookMoveVec.begin(), bookMoveVec.end(), [this](const BookMove& lhs, const BookMove& rhs) {
        if (sortingCol == 0) {
            MoveFormat moveFormat;
            auto s0 = sortBoard->toString(lhs.hist, sortNotation, moveFormat);
            toLower(s0);
            auto s1 = sortBoard->toString(rhs.hist, sortNotation, moveFormat);
            toLower(s1);
            return sortingAsc ? s0 < s1 : s1 < s0;
        }
        return sortingAsc ? lhs.hist.move.score > rhs.hist.move.score
                          : (lhs.hist.move.score < rhs.hist.move.score);
    });

    sortMutex.unlock();
}


bool BookMng::hasAnyBook(ChessVariant variant) const
{
    if (!mode) {
        return false;
    }
    auto it = bookMap.find(variant);
    if (it == bookMap.end()) {
        return false;
    }
    for (auto&& book : it->second) {
        if (book && book->mode) {
            return true;
        }
    }
    return false;
}

std::string BookMng::getAllBookFileNames(ChessVariant variant) const
{
    std::string s;

    auto it = bookMap.find(variant);
    if (it != bookMap.end()) {
        for (auto&& book : it->second) {
            if (book->mode && !book->path.empty()) {
                auto fileName = banksia::getFileName(book->path);
                if (!fileName.empty()) {
                    if (!s.empty()) s += "; ";
                    s += fileName;
                }
            }
        }
    }

    return s;
}
