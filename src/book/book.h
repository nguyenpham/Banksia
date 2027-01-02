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

#ifndef BANKSIA_BOOK_BOOK_H
#define BANKSIA_BOOK_BOOK_H

#include <algorithm>
#include <stdio.h>
#include <mutex>
#include <functional>
#include <set>

#include "base/base.h"


#include "base/rng.h"

namespace banksia {

    enum class BookSelectType { allnew, allnewsequence, allone, none };

    enum class BookPairSelectType { none, one, one2games, max };

    enum class BookType { epd, pgn, polyglot, oobs, mrbk, online, egtb, none };

    enum class BookStatus { BookStatus_unknow, BookStatus_ok, BookStatus_bad };

    const int GenerateOpenings_base_depth = 5;

    class BookMove
    {
    public:
        int bookIdNumber = 0, recordId = 0;
        u64 key[2] = { 0, 0 };
        bool active = false, flipped = false;
        std::string comment;
        Hist hist;

        /// for online

        /// for obs
        int win = 0, draw = 0, loss = 0;
        std::string epdString;
    };

    class Game;

    class FenMoves
    {
    public:
        ChessVariant variant = ChessVariant::none;
        std::string fen, moveString, ecoString;
        std::vector<Hist> moves;

        bool isEmpty() const { return fen.empty() && moves.empty(); }
        bool isValid() const { return variant >= ChessVariant::xq && variant < ChessVariant::none; }

        void setup(const std::string& _fen, const std::string& _moveString);
        void generateOpenings(std::string& fenString, std::vector<Hist>& moves) const;

        bool isEqual(const FenMoves&) const;

        bool operator==(const FenMoves& other) const { return isEqual(other); }

        bool load(const Json::Value& obj)
        {
            auto s = "variant";
            if (obj.isMember(s)) {
                variant = string2ChessVariant(obj[s].asString());
            } else {
                variant = chessVariant;
            }

            std::string _fen, _moveString;
            s = "fen";
            if (obj.isMember(s)) {
                _fen = obj[s].asString();
            }
            s = "moves";
            if (obj.isMember(s)) {
                _moveString = obj[s].asString();
            }
            setup(_fen, _moveString);

            return true;
        }

        Json::Value saveToJson() const
        {
            Json::Value obj;
            obj["variant"] = chessVariant2String(variant);
            if (!fen.empty()) {
                obj["fen"] = fen;
            }
            if (!moveString.empty()) {
                obj["moves"] = moveString;
            }
            return obj;
        }
    };

    /// A line of an EPD or PGN opening book that was left out when the book was read: a position
    /// no game can reach, or a game with an illegal move
    class BookIssue
    {
    public:
        int lineNo = 0;      /// in the file, from 1
        std::string text;    /// the EPD line, or which game of a PGN file
        std::string reason;  /// what is wrong with it
    };

    class BookParam
    {
    public:
        int maxply = 20, top100 = 10;
        int factor_win = 1, factor_draw = 0, factor_loss = -1;

        /// How many of a position's book moves (best first) a walk chooses
        /// among: top100 percent of them, rounded UP, at least the best one.
        /// Rounding down made a narrow book give one
        /// line whatever the setting: komodo.bin starts with two moves, and
        /// 60% of 2 = 1.2 became 1, so 'top100 60' played 1.e4 c5 2.Nf3 d6 in
        /// every game of a tournament.
        int topMoveCount(int moveCount) const
        {
            if (moveCount <= 0) return 0;
            auto k = (static_cast<long long>(moveCount) * std::max(0, top100) + 99) / 100;
            return static_cast<int>(std::clamp<long long>(k, 1, moveCount));
        }
    };

    ///////////////////////////////////////
    class Book : public Jsonable
    {
    public:
        static BookType string2BookType(const std::string& name);
        /// True, with an error on stderr, when an opening book's file is not there. A PGN book that did
        /// not exist was taken without a word and every game started from the start position.
        static bool reportMissingFile(const std::string& path);
        static std::string bookType2String(BookType type);

        Book(BookType t, bool hasWDL = false) : type(t), hasWDL(hasWDL) { variant = chessVariant; }
        virtual ~Book() { }

        virtual bool isEmpty() const = 0;
        virtual size_t size() const = 0;
        virtual std::vector<FenMoves> generateOpenings(size_t /*count*/, const BookParam&) const
        {
            return std::vector<FenMoves>();
        }

        virtual bool getOpeningLine(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                                    const BookParam&, int sequenceIdx, bool random) const = 0;
        virtual void shuffleBook() { }

        virtual bool isValid() const { return !name.empty() && !path.empty(); }

        bool isStatusOk() const { return bookStatus == BookStatus::BookStatus_ok; }

        virtual Move probe(const BoardCore*, std::vector<BookMove>&, const BookParam&, bool /*flip*/,
                           bool /*forBestMove*/)
        {
            return Move::illegalMove;
        }

        virtual Move probe(Game* game, bool forBestMove, const BookParam&);
        virtual void probe(Game* game, bool forBestMove, const BookParam&, std::function<void(Move)>);

        virtual void probe(BoardCore* board, std::function<void(u64, const std::vector<BookMove>&)> cb)
        {
            cb(board->key(), std::vector<BookMove>());
        }

        virtual void stop() { working = false; }

        virtual bool isWorkable(banksia::Side, int pieceCnt) const;
        virtual void loadData();
        virtual void loadData(const std::string& path) = 0;

        /// Free what loadData() read, keeping the path: the next loadData()
        /// reads the file again. For console tournaments that no longer need
        /// the book once every game has its opening
        virtual void releaseData() { }

        virtual std::string toString() const;

        /// The lines loadData() left out (EPD and PGN books); reportIssues() prints them
        std::vector<BookIssue> issues;
        void reportIssues() const;


        BookType type;
        std::string name, path;

        /// From this book's own entry
        int entryMaxply = -1, entryTop100 = -1;
        ChessVariant variant;
        BookStatus bookStatus = BookStatus::BookStatus_unknow;
        bool mode = true, hasWDL = false;
        bool white, black, readData = false;

        virtual bool load(const Json::Value& obj);
        virtual Json::Value saveToJson() const;

        int idNumber = std::rand();
        bool bubbleMode = true;
        bool working = false;
    };

    class BookEpd : public Book
    {
    public:
        BookEpd() : Book(BookType::epd) { }
        BookEpd(const std::vector<std::string>& stringVec) : Book(BookType::epd), stringVec(stringVec) { }
        virtual ~BookEpd() override { }

        virtual const char* className() const override { return "BookEdp"; }
        bool isEmpty() const override;
        size_t size() const override;

        virtual bool getOpeningLine(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                                    const BookParam&, int sequenceIdx, bool random) const override;

        void loadData(const std::string& path) override;
        void releaseData() override;


        virtual void shuffleBook() override { createRandomClone(); }
        virtual std::vector<FenMoves> generateOpenings(size_t count, const BookParam&) const override;

    private:
        void createRandomClone();

        std::vector<std::string> stringVec;
        std::vector<std::string> randomStringVec;
    };

    class BookPgn : public Book
    {
    public:
        class BookRecord
        {
        public:
            std::string fen, originText;
            std::vector<Hist> moves;
            u64 lastHashKey = 0;

            bool isEmpty() const { return fen.empty() && moves.empty(); }

            bool isEqual(const BookRecord& o) const
            {
                assert(isValid() && o.isValid());

                if (lastHashKey != o.lastHashKey) {
                    return false;
                }

                for (size_t i = 0; i < moves.size(); ++i) {
                    if (moves.at(i).hashKey != o.moves.at(i).hashKey) {
                        return false;
                    }
                }
                return true;
            }
            bool hasSameLastPos(const BookRecord& o) const
            {
                assert(isValid() && o.isValid());
                return lastHashKey == o.lastHashKey;
            }

            bool isValid() const { return (!fen.empty() || !moves.empty()) && lastHashKey > 0; }
        };

        BookPgn() : Book(BookType::pgn) { }
        virtual ~BookPgn() override { }

        virtual const char* className() const override { return "BookPgn"; }

        bool isEmpty() const override;
        size_t size() const override;

        virtual bool getOpeningLine(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                                    const BookParam&, int sequenceIdx, bool random) const override;
        virtual void shuffleBook() override { createRandomClone(); }


        void loadData(const std::string& path) override;
        void releaseData() override;
        void loadVecData(const std::vector<std::string>&, bool keepFullText,
                         int flag = ParseMoveListFlag_quick_check | ParseMoveListFlag_discardComment);

        /// problem (if given) is set to what is wrong when the FEN or a move is illegal; the record
        /// is then empty
        static BookRecord moveString2Record(ChessVariant, const std::string& fen, const std::string& movestr,
                                            int flag, std::string* problem = nullptr);


        virtual std::vector<FenMoves> generateOpenings(size_t count, const BookParam&) const override;

        std::vector<BookRecord> lines;

        bool addPgnMoves(const std::string& fen, const std::string& moveString, const std::string& originText,
                         int flag, int lineNo = 0, const std::string& gameName = "");
        void createRandomClone();

        std::vector<BookRecord> randomLines;
    };

#ifdef _CHESS_
    //////////////////////////////////////////////////////////////////
    // Sort: by key then weight

#define POLYGLOT_LEARN_MASK 0xff000000
#define POLYGLOT_LEARN_SIGN (123 << 24)

    class BookPolyglotItem
    {
    public:
        BookPolyglotItem();
        BookPolyglotItem(uint64_t, int from, int dest, int promotion, int castled, uint16_t weight,
                         u32 learn = 0);
        BookPolyglotItem(uint64_t key, u16 move, u16 weight, u32 learn)
            : key(key), move(move), weight(weight), learn(learn)
        {
        }

        Move getMove(const BoardCore* board) const;
        static u16 fromMove(const Hist& hist, ChessVariant);
        static u16 fromMove(const Move& move, bool castled, ChessVariant);

        void convertToLittleEndian();
        std::string toString() const;
        /// The mover's win and loss in % (first, second), -1 when the learn field has none.
        /// BookMaker::add2Polyglot writes win << 8 | loss; read them in that order
        std::pair<int, int> getWL() const
        {
            std::pair<int, int> p;
            if ((learn & POLYGLOT_LEARN_MASK) == POLYGLOT_LEARN_SIGN) {
                p.first = learn >> 8 & 0xff;
                p.second = learn & 0xff;
            } else {
                p.first = p.second = -1;
            }
            return p;
        }

        u64 key;
        u16 move;
        u16 weight;
        u32 learn;
    };


    class BookPolyglot : public Book
    {
    public:
        BookPolyglot() : Book(BookType::polyglot) { }
        BookPolyglot(std::vector<BookPolyglotItem>& bookVec);


        virtual ~BookPolyglot() override;

        void clear();

        virtual const char* className() const override { return "BookPolyglot"; }
        virtual bool isValid() const override;

        bool isEmpty() const override;
        size_t size() const override;

        virtual bool getOpeningLine(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                                    const BookParam&, int sequenceIdx, bool random) const override;
        void loadData(const std::string& path) override;
        void releaseData() override;

        std::vector<BookPolyglotItem> search(u64 key) const;
        std::vector<int> searchForIdx(u64 key) const;
        BookPolyglotItem* search(u64 key, u16 move) const;
        BookPolyglotItem* search(const Hist&) const;

        virtual Move probe(const BoardCore* board, std::vector<BookMove>& vec, const BookParam&, bool flip,
                           bool forBestMove) override;
        virtual void probe(BoardCore*, std::function<void(u64, const std::vector<BookMove>&)>) override;


        i64 binarySearch(u64 key) const;

        virtual std::vector<FenMoves> generateOpenings(size_t count, const BookParam&) const override;

        BookPolyglotItem* get(int idx) { return items && idx >= 0 && idx < itemCnt ? items + idx : nullptr; }


    private:
        void _generateOpenings(const BookParam&, std::vector<FenMoves>&, BoardCore*) const;
        void _generateOpenings(const BookParam&, BoardCore*) const;


        i64 itemCnt = 0, memallocCnt = 0;
        bool alloced = false;
        BookPolyglotItem* items = nullptr;
    };
#endif //#ifdef _CHESS_


#ifdef _XIANGQI_
    //////////////////////////////////////////////////////////////////
    /// Sort: by key then weight
    class BookXqPolyglotItem
    {
    public:
        BookXqPolyglotItem();
        BookXqPolyglotItem(uint64_t, int from, int dest, int promotion, u32 weight);

        Move getMove(const BoardCore* board) const;
        static u16 fromMove(const Hist& hist);
        static u16 fromMove(const Move& move);

        std::string toString() const;

        u64 key;
        u16 move;
        u16 learn;
        u32 weight;
    };

    const int BookXqPolyglotHeader_size = 128;
    const uint16_t BookXqPolyglotHeader_signature = 21356;

    struct BookXqPolyglotHeader
    {
        /// 32 bytes
        uint16_t signature;
        uint8_t variation = 0; // 0 xq, 1 jieqi
        uint8_t reservers0 = 0;
        uint8_t reservers1[28]; // fill unused by 0

        /// the rest, will use first 96
        char info_copyright[128]; // fill unused by 0

        BookXqPolyglotHeader() { reset(); }

        void reset()
        {
            signature = BookXqPolyglotHeader_signature;
            variation = 0;
            reservers0 = 0;
            memset(reservers1, 0, sizeof(reservers1));
            memset(info_copyright, 0, sizeof(info_copyright));
        }

        bool isValid() const { return signature == BookXqPolyglotHeader_signature; }

        void setDescription(const std::string& s)
        {
            auto len = std::min(s.length() + 1, sizeof(info_copyright) - 1);
            memcpy(info_copyright, s.c_str(), len);
            info_copyright[95] = 0;
        }
    };

    class BookXqPolyglot : public Book
    {
    public:
        BookXqPolyglot() : Book(BookType::mrbk) { }

        virtual ~BookXqPolyglot() override;

        void clear();

        virtual const char* className() const override { return "BookXqPolyglot"; }
        virtual bool isValid() const override;

        bool isEmpty() const override;
        size_t size() const override;

        virtual bool getOpeningLine(ChessVariant, std::string& fenString, std::vector<Hist>& moves,
                                    const BookParam&, int sequenceIdx, bool random) const override;
        void loadData(const std::string& path) override;
        void releaseData() override;

        std::vector<BookXqPolyglotItem> search(u64 key) const;

        virtual Move probe(const BoardCore* board, std::vector<BookMove>& vec, const BookParam&, bool flip,
                           bool forBestMove) override;
        virtual void probe(BoardCore*, std::function<void(u64, const std::vector<BookMove>&)>) override;


        i64 binarySearch(u64 key) const;

        /// The header's variation byte: 0 xiangqi, 1 jieqi (written by Banksia GUI and MoonRiver).
        /// loadData() refuses a book whose byte is not its own variant (xiangqi or jieqi).
        int getVariation() const { return header.variation; }
        static int variationOf(ChessVariant v) { return v == ChessVariant::jieqi ? 1 : 0; }

        virtual std::vector<FenMoves> generateOpenings(size_t count, const BookParam&) const override;


    private:
        void _generateOpenings(const BookParam&, std::vector<FenMoves>&, BoardCore*) const;
        void _generateOpenings(const BookParam&, BoardCore*) const;


        BookXqPolyglotHeader header;

        i64 itemCnt = 0, memallocCnt = 0;
        BookXqPolyglotItem* items = nullptr;
    };
#endif //#ifdef _XIANGQI_


} // namespace banksia


#endif /* BANKSIA_BOOK_BOOK_H */
