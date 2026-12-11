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

#ifndef BANKSIA_MNG_BOOKMNG_H
#define BANKSIA_MNG_BOOKMNG_H

#include <stdio.h>
#include <functional>
#include <mutex>

#include "book/book.h"

namespace banksia {

    class Game;

    class BookMng : public Jsonable
    {
    public:
        BookMng();
        virtual ~BookMng();

        virtual bool isValid() const override;
        virtual std::string toString() const override;
        virtual const char* className() const override { return "Book"; }

        virtual bool load(const Json::Value& obj) override;
        /// The variant of a book whose json names none, when not the program's: a tournament sets
        /// its own before its books are read (TourMng::parseJsonAfterLoading). In Banksia GUI and
        /// MoonRiver the program's variant stays chess / xiangqi during a jieqi tournament, so such
        /// a book was filed as xiangqi and never consulted. none: the program's.
        ChessVariant loadVariant = ChessVariant::none;
        virtual Json::Value saveToJson() const override;

        void initForTour();

        void generateOpenings_init(ChessVariant, size_t count, size_t skip = 0);
        /// Free the list generateOpenings_init() built. Every opening in it is a
        /// vector<Hist>; the next init builds a new list anyway.
        void generateOpenings_release();
        /// Every book's data (Book::releaseData()); returns how many books let go.
        int releaseBookData();
        void generateOpenings_next(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                                   std::string& ecoString);
        bool generateOpenings_isValid() const;


        static BookSelectType string2BookSelectType(const std::string& name);
        static std::string bookSelectType2String(BookSelectType type);

        static BookPairSelectType string2BookPairSelectType(const std::string& name);
        static std::string bookPairSelectType2String(BookPairSelectType type);

        bool isEmpty(ChessVariant variant) const;
        size_t size(ChessVariant variant) const;

        BookSelectType getBookSelectType() const { return bookSelectType; }
        void setBookSelectType(BookSelectType type) { bookSelectType = type; }

        BookPairSelectType getBookPairSelectType() const { return bookPairSelectType; }
        void setBookPairSelectType(BookPairSelectType type) { bookPairSelectType = type; }

        Move probe(Game* game, bool forBestMove);
        void probe(Game* game);
        void probe(Game* game, bool forBestMove, std::function<void(Move)> gotMoveCallback);
        void probe(BoardCore*, std::function<void(u64, const std::vector<BookMove>&)>);

        int bookCnt(ChessVariant variant) const;
        Book* bookAt(ChessVariant variant, size_t idx);
        Book* bookWithName(ChessVariant variant, const std::string& name);

        Book* getBook(const std::string&);

        static Book* loadBook(ChessVariant variant, const std::string& path, const std::string& pass);
        bool add(ChessVariant variant, const std::string& path, const std::string& pass);

        bool existPath(ChessVariant variant, const std::string& path);

        int count() const;

        bool add(Book* book);
        bool removeAt(ChessVariant variant, size_t idx);
        bool remove(ChessVariant variant, const std::string& name);
        bool removeByPath(const std::string& path);


        bool hasBook(const std::string& path) const;


        static std::function<Book*(BookType)> createBook;
        static std::function<Book*(const std::string&)> createBookByPath;

        virtual void loadData(ChessVariant variant);

        void reorder(ChessVariant variant, int row0, int row1);

        bool isReady() const { return ready; }

        void sortMoves(const BoardCore& board, Notation notation, std::vector<BookMove>& bookMoveVec, int col,
                       bool asc);
        void shuffleBooks();

        Json::Value bookJsonObj;


        std::map<ChessVariant, FenMoves> fenMoveMap;

        int seed = -1;
        BookParam bookParam;

        bool mode = true;
        mutable bool modified = false;

        BookSelectType bookSelectType = BookSelectType::allnew;
        BookPairSelectType bookPairSelectType = BookPairSelectType::none;


        std::string getAllBookFileNames(ChessVariant variant) const;

        /// True when at least one enabled book is configured for this variant.
        bool hasAnyBook(ChessVariant variant) const;

    private:
        bool loadSingle(const Json::Value& obj);

        std::map<ChessVariant, std::vector<Book*>> bookMap;
        /// The books are probed on engines' and
        /// tournaments' threads (probe, getRandomBook) while the GUI adds, removes, reorders or
        /// reloads them (Settings, Opening books): a book removed in the middle of a probe was freed
        /// under it (a crash in SQLite in the stress test). Every function that changes bookMap or
        /// is called from another thread holds this; recursive because probe() calls back into the
        /// game, and load() into add().
        mutable std::recursive_mutex bookMapMutex;

        int queryCnt = 0; //, lastPairIdx = 1;
        std::string theFenString;
        std::vector<Hist> theMoves;

        bool ready = false;

        std::vector<FenMoves> generatedOpeningList;
        size_t generatedOpeningIdx;

        std::mutex sortMutex;
        int sortingCol;
        bool sortingAsc;
        const BoardCore* sortBoard;
        Notation sortNotation;
    };

} // namespace banksia

#endif /* BANKSIA_MNG_BOOKMNG_H */
