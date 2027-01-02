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

#ifndef BANKSIA_BASE_BASE_H
#define BANKSIA_BASE_BASE_H

#include <stdio.h>
#include <set>
#include <unordered_map>
#include <mutex>      // std::mutex, std::lock_guard (used below; do not rely on transitive includes)

#include <iomanip> // for setfill, setw
#include <functional>

#include "comm.h"
#include "enginescore.h"


namespace banksia {

    ///////////////////////////////////


    class BoardData
    {
    public:
        /// defined values from the start: a board shown before newGame() had a random side to move, and an
        /// engine asked to analyse it ended the program (Banksia GUI, animated GIF window, 2026-12-30)
        Side side = Side::none;

        int status = 0;
        Result result;

        int repetitionThreatHold = 2; // 2 + 1 itself = 3 times
        bool xqRepetitionFofeiteForLastMoveOnly = false;
        int quietCnt = 0, fen_quietCnt = 0, fen_fullMoveCnt = 1;
        u64 hashKey = 0;

        std::string startFen;

        mutable std::mutex dataMutex;

        int pieceList[2][16];

        ChessVariant variant;

    protected:
        std::vector<Piece> pieces;
        std::vector<Hist> histList;

        std::string firstComment;

    public:
        void reset()
        {
            for (auto&& p : pieces) {
                p.setEmpty();
            }

            histList.clear();
            quietCnt = 0;
            result.result = ResultType::noresult;
            pieceList_reset((int*)pieceList);
        }


        virtual void _clone(const BoardData* oboard)
        {
            pieces = oboard->pieces;
            assert(pieces.size() == oboard->pieces.size());
            side = oboard->side;
            status = oboard->status;
            histList = oboard->histList;
            result = oboard->result;
            variant = oboard->variant;

            repetitionThreatHold = oboard->repetitionThreatHold;
            quietCnt = oboard->quietCnt;
            fen_quietCnt = oboard->fen_quietCnt;
            fen_fullMoveCnt = oboard->fen_fullMoveCnt;
            hashKey = oboard->hashKey;
            startFen = oboard->startFen;
            firstComment = oboard->firstComment;

            memcpy(pieceList, oboard->pieceList, sizeof(pieceList));
            assert(hashKey == oboard->hashKey);
        }


        int getHistListSize() const { return static_cast<int>(histList.size()); }

        void histListClear()
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            histList.clear();
        }

        std::vector<Hist> getHistList() const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            return histList;
        }

        void copyHistListTo(std::vector<Hist>& toHistList) const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            toHistList = histList;
            assert(toHistList.size() == histList.size());
        }

        bool isEngineScoreValid() const
        {
            for (auto&& hist : histList) {
                if (!hist.isEngineScoreValid()) return false;
            }
            return true;
        }

        void updateLastHist(const Hist& h)
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            if (!histList.empty()) {
                auto sanString = histList.back().sanString;
                histList.back() = h;
                if (h.sanString.empty()) {
                    histList.back().sanString = sanString;
                }
            }
        }

        Hist getLastHist() const { return getHistAt(static_cast<int>(histList.size()) - 1); }

        Hist _getLastHist() const { return _getHistAt(static_cast<int>(histList.size()) - 1); }

        Hist getHistAt(int idx) const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            return _getHistAt(idx);
        }

        Hist _getHistAt(int idx) const
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? histList.at(idx) : Hist();
        }

        Hist* _getLastHistPointer() { return _getHistPointerAt(static_cast<int>(histList.size()) - 1); }

        const Hist* _getLastHistPointer() const
        {
            return _getHistPointerAt(static_cast<int>(histList.size()) - 1);
        }

        Hist* _getHistPointerAt(int idx)
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? &histList[idx] : nullptr;
        }

        const Hist* _getHistPointerAt(int idx) const
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? &histList[idx] : nullptr;
        }

        bool _removeHist(int atIdx)
        {
            if (atIdx >= 0 && atIdx < static_cast<int>(histList.size())) {
                histList.erase(histList.begin() + atIdx);
                return true;
            }
            return false;
        }

        MoveFull getMoveAt(int idx) const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            return _getMoveAt(idx);
        }
        MoveFull _getMoveAt(int idx) const
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? histList.at(idx).move : MoveFull();
        }

        void setFirstComment(const std::string& comment) { firstComment = comment; }

        std::string getFirstComment() const { return firstComment; }

        bool hasComments() const
        {
            if (!firstComment.empty()) {
                return true;
            }
            for (auto&& hist : histList) {
                if (!hist.comment.empty()) {
                    return true;
                }
            }
            return false;
        }

        /// low word is #computer info, high word is #comment
        int hist_countInfo() const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            auto k = 0;
            for (auto&& hist : histList) {
                k += hist.countInfo();
            }
            return k;
        }

        bool hist_removeAllInfo(bool compInfo, bool comment)
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            auto cnt = 0;

            if (comment && !firstComment.empty()) {
                firstComment = "";
                cnt++;
            }
            for (auto&& hist : histList) {
                if (hist.removeInfo(compInfo, comment)) {
                    cnt++;
                }
            }
            return cnt;
        }

        int size() const { return int(pieces.size()); }

        virtual bool isPositionValid(int pos) const { return pos >= 0 && pos < int(pieces.size()); }

        virtual void _setPiece(int pos, Piece piece) = 0;

        Piece getPiece(int pos) const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            return _getPiece(pos);
        }

        std::vector<Piece> getAllPieces() const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            return pieces;
        }

        std::vector<Piece> _getAllPieces() const { return pieces; }

        Piece _getPiece(int pos) const
        {
            assert(isPositionValid(pos));
            return pieces.at(size_t(pos));
        }

        bool isEmpty(int pos) const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            return _isEmpty(pos);
        }
        bool _isEmpty(int pos) const
        {
            assert(isPositionValid(pos));
            return pieces[size_t(pos)].type == EMPTY;
        }
        bool _isEmpty() const
        {
            for (auto&& piece : pieces) {
                if (!piece.isEmpty()) return false;
            }
            return true;
        }

        bool isPiece(int pos, int type, Side side) const
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            return _isPiece(pos, type, side);
        }

        bool _isPiece(int pos, int type, Side side) const
        {
            /// castling rights of a damaged or half edited position ask for squares that do not exist: no piece there
            if (!isPositionValid(pos)) return false;
            auto p = pieces[size_t(pos)];
            return p.type == type && p.side == side;
        }

        virtual u64 key() const { return hashKey; }

        virtual void clone(const BoardData* oboard)
        {
            std::lock_guard<std::mutex> dolocko(oboard->dataMutex);
            std::lock_guard<std::mutex> dolock(dataMutex);
            _clone(oboard);
        }

        int getTotalPieceCount() const
        {
            auto cnt = 0;
            for (auto&& p : pieces) {
                if (!p.isEmpty()) cnt++;
            }
            return cnt;
        }


        static void pieceList_reset(int* pieceList);
        bool pieceList_isDraw() const;

        void pieceList_setupAll();

    protected:
        static bool pieceList_setEmpty(int* pieceList, int pos);
        static bool pieceList_setEmpty(int* pieceList, int pos, int sd);
        static bool pieceList_hasPos(const int* pieceList, int pos);
        static bool pieceList_hasPos(const int* pieceList, int pos, Side side);
        static bool pieceList_hasDoublePos(const int* pieceList);

        virtual bool pieceList_make(const Hist& hist) = 0;
        virtual bool pieceList_takeback(const Hist& hist) = 0;

        virtual bool pieceList_setEmpty(int* pieceList, int pos, int type, Side side) = 0;
        virtual bool pieceList_setPiece(int* pieceList, int pos, int type, Side side) = 0;
        virtual bool pieceList_isValid() const = 0;
        virtual bool pieceList_isDraw(const int* pieceList) const = 0;
    };

    /////////////////////////

    enum ParseMoveListFlag {
        ParseMoveListFlag_quick_check = 1 << 0,
        ParseMoveListFlag_create_san = 1 << 1,
        ParseMoveListFlag_create_fen = 1 << 2,

        ParseMoveListFlag_discardComment = 1 << 4,
        ParseMoveListFlag_smartComment = 1 << 5,

        ParseMoveListFlag_move_size_1_byte = 1 << 7, // for the 2nd function one only

        ParseMoveListFlag_ignore_high_levels = 1 << 8, // for the 2nd function one only

    };

    class PgnRecord
    {
    public:
        int32_t gameID = -1, eventID = -1, siteID = -1, whiteID = -1, blackID = -1;
        int errCnt = 0;
        std::unordered_map<std::string, std::string> tags;
        std::string fenText, result, moveString, errString;
        const char* moveText = nullptr;
        banksia::ChessVariant variant;
    };

    /////////////////////////
    class BoardCore : public BoardData, public Obj
    {
    public:
        BoardCore() { }
        virtual ~BoardCore() { }

        using Obj::isValid;

        bool isValid(const Move& move) const
        {
            return move.isValid() && isPositionValid(move.from) && isPositionValid(move.dest);
        }
        bool isValid(const MoveFull& move) const
        {
            Move m = move;
            return isValid(m);
        }


        static int columnCount() { return COLUMN_COUNT; }
        static int rankCount() { return ROW_COUNT; }

        static int getColumn(int pos)
        {
            assert(pos >= 0 && pos < BOARD_SZ);
            return pos % COLUMN_COUNT;
        }

        static int getRow(int pos)
        {
            assert(pos >= 0 && pos < BOARD_SZ);
            return pos / COLUMN_COUNT;
        }

        void setPiece(int pos, Piece piece)
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            _setPiece(pos, piece);
        }

        virtual void _setPiece(int pos, Piece piece) override
        {
            assert(isPositionValid(pos));
            pieces[size_t(pos)] = piece;

            pieceList_setPiece((int*)pieceList, pos, piece.type, piece.side);
        }

        void setEmpty(int pos)
        {
            std::lock_guard<std::mutex> dolock(dataMutex);
            _setEmpty(pos);
        }

        void _setEmpty(int pos)
        {
            assert(isPositionValid(pos));
            pieces[size_t(pos)].setEmpty();
        }

        static Side xSide(Side side) { return side == Side::white ? Side::black : Side::white; }

        static Side getXSide(Side side) { return xSide(side); }

        using Obj::toString;
        virtual std::string toString(const Piece&) const = 0;

        virtual std::string toString(const MoveFull&);
        virtual std::string toString(const Move&);

        virtual std::string toString(const MoveFull&, const MoveFormat&) const = 0;
        virtual std::string toString(const Move&, const MoveFormat&) const = 0;

        virtual std::string toString(const Hist& hist, Notation) const;
        virtual std::string toString(const Hist& hist, Notation, const MoveFormat&) const;
        virtual std::string toString_coordinate(const MoveFull&) const;
        virtual std::string toString_coordinate(const MoveFull&, const MoveFormat&) const;

        virtual std::string toString_traditional(const MoveFull& move, Notation notation,
                                                 const MoveFormat&) const;
        virtual std::string toString_san(const Hist& hist) const;
        virtual std::string toString_san(const Hist& hist, const MoveFormat&) const = 0;

        virtual std::string toString_lan(const Hist& hist) const;
        static std::string toString_lan(const MoveFull&, ChessVariant);

        Move flip(const Move& move, FlipMode flipMode) const;
        MoveFull flip(const MoveFull& move, FlipMode flipMode) const;
        static FlipMode flip(FlipMode oMode, FlipMode flipMode);

        virtual int flip(int pos, FlipMode flipMode) const = 0;
        virtual void flip(FlipMode flipMode);

        virtual void flipPieceColors();

        virtual void createFullMoves(std::vector<MoveFull>& moveList, MoveFull m) const = 0;

        virtual bool canLocatePiece(int type, Side side, int pos) const = 0;
        virtual int attackerCnt() const = 0;
        virtual bool hasAttackers() const = 0;

        /// Variant rules the shared code asks about.
        /// Stalemate loses (xiangqi family) rather than draws (chess family).
        virtual bool stalemateLoses() const { return false; }
        /// Flipping vertically/rotating also swaps the sides of the men (xiangqi family),
        /// so the flipped game is a real game and its history can be replayed.
        virtual bool flipSwapsSides() const { return false; }
        /// Moves carry a promotion that tells them apart (chess promotions, jieqi
        /// revelations), so a legality query naming one must match it.
        virtual bool movesCarryPromotion() const { return false; }
        /// A move may land on a man of its own side (chess960 castling: king takes rook).
        virtual bool canMoveOntoOwnPiece(const Piece& /*piece*/, const Piece& /*target*/) const { return false; }
        /// A pawn move: it ends the quiet stretch draw adjudication looks for (chess).
        virtual bool isPawnMove(const MoveFull&) const { return false; }
        virtual void setupPieceCount() { }

        virtual bool isValidPromotion(int promotion, Side side) const = 0;

        int getQuietCnt() const { return quietCnt; }
        void setQuietCnt(int k) { quietCnt = k; }

        int getFullMoveCnt() const { return fen_fullMoveCnt; }
        /// the full-move number of the position shown: the starting FEN's, plus one for each move of
        /// Black played since
        int currentFullMoveCnt() const;
        void setFullMoveCnt(int k) { fen_fullMoveCnt = k; }

        virtual bool sameContent(BoardCore*) const;

        virtual bool isValueSmaller(int type0, int type1) const = 0;


        static std::set<ChessVariant> detectVariantFromFENString(const std::string&);

        int getAttackerCount() const
        {
            if (isChessFamily(variant)) {
                return getTotalPieceCount();
            }
            auto cnt = 0;
            for (auto&& p : pieces) {
                if (p.type >= ROOKXQ) {
                    cnt++;
                }
            }
            return cnt;
        }


        void setFen(const std::string& fen);
        virtual bool _setFen(const std::string& fen) = 0;
        virtual void _setFenComplete() = 0;

        virtual bool isFenValid(const std::string& fen) const = 0;

        // enpassantLegal: true = cound enpassant only if the rival can capture the enpassant Pawn
        virtual std::string getFen(bool enpassantLegal = false, bool horizontalFlip = false) const;
        virtual std::string getFen(bool enpassantLegal, int halfCount, int fullMoveCount,
                                   bool horizontalFlip) const;

        virtual std::string getEPD(bool enpassantLegal, bool withRecords, bool horizontalFlip = false) const;
        virtual std::string getEPD(bool enpassantLegal, bool withRecords, const Hist&,
                                   bool horizontalFlip = false) const;
        std::map<std::string, std::string> getEPDMap(bool enpassantLegal, const Hist&,
                                                     bool horizontalFlip) const;

        virtual std::string getFen(bool enpassantLegal, bool horizontalFlip, const MoveFormat&) const;
        virtual std::string getFen(bool enpassantLegal, int halfCount, int fullMoveCount, bool horizontalFlip,
                                   const MoveFormat&) const = 0;

        virtual std::string getEPD(bool enpassantLegal, bool withRecords, bool horizontalFlip,
                                   const MoveFormat&) const;
        virtual std::string getEPD(bool enpassantLegal, bool withRecords, const Hist&, bool horizontalFlip,
                                   const MoveFormat&) const;
        std::map<std::string, std::string> getEPDMap(bool enpassantLegal, const Hist&, bool horizontalFlip,
                                                     const MoveFormat&) const;
        static std::string EPDMap2String(const std::map<std::string, std::string>&);

        virtual u64 initHashKey() const = 0;

        bool isHashKeyValid();
        bool _isHashKeyValid();

        void setHashKey(u64 key);

        void setupPlyCounters();
        void _setupPlyCounters();


        bool fromOriginPosition() const;
        virtual std::string getStartingFen() const;
        virtual std::string getStartingFen(const MoveFormat&) const;
        std::string getUciPositionString(const Move& pondermove = Move::illegalMove,
                                         const MoveFormat& = MoveFormat(),
                                         bool forceFen = false) const;
        /// UCCI (xiangqi): the position after the last capture as a FEN, then only the moves played
        /// since. scratch is an empty board of the same variant to replay the game on (the caller
        /// owns it); without one, or for jieqi, this is getUciPositionString(pondermove, mf, true).
        std::string getUcciPositionString(const Move& pondermove, const MoveFormat& mf, BoardCore* scratch) const;

        bool newGame(std::string fen = "");
        virtual bool _newGame(std::string fen = "");

        bool newGame(std::string fen, const std::vector<Hist>& startMoves, bool createSanString);
        virtual bool _newGame(std::string fen, const std::vector<Hist>& startMoves, bool createSanString);

        void _clear();

        MoveFull createFullMove(int from, int dest, int promote) const;
        virtual int charactorToPieceType(char ch) const = 0;
        virtual bool isLegalMove(int from, int dest, int promotion = EMPTY);
        virtual bool _isLegalMove(int from, int dest, int promotion = EMPTY);

        virtual Move moveFromString_coordinate(const std::string& moveString, const MoveFormat&) const;
        /// Characters of the from-square in a coordinate move ("e2" = 2); xiangqi's
        /// "rank from 1" format writes the tenth rank with two digits.
        virtual size_t coordinateFromLength(int /*from*/, const MoveFormat&) const { return 2; }
        virtual Move moveFromString_san(const std::string&, const MoveFormat&) = 0;
        virtual Move moveFromString_xq(const std::string&, const MoveFormat&) { return Move::illegalMove; }

        virtual Result rule();
        virtual Result ruleRepetition(int repeatLen) = 0;

        virtual Result adjudicationDraw(bool oneSide, int minPly, int plyRange, int scoreRange) const;
        virtual Result adjudicationScoreResign(bool oneSide, int plyRange, int scoreRange) const;

        virtual int getRawMaterialScore() const = 0;

        void genLegalOnly(std::vector<MoveFull>& moveList, Side attackerSide);
        void genLegal(std::vector<MoveFull>& moves, Side side, int from = -1, int dest = -1,
                      int promotion = EMPTY);
        bool isIncheck(Side beingAttackedSide) const;

        void gen(std::vector<MoveFull>& moveList, Side attackerSide) const;
        std::vector<MoveFull> gen(Side attackerSide) const;

        virtual void _gen(std::vector<MoveFull>& moveList, Side attackerSide) const;
        virtual std::vector<MoveFull> _gen(Side attackerSide) const;
        virtual void _gen(std::vector<MoveFull>& moveList, Side attackerSide, int pieceType) const = 0;
        virtual void _genLegalOnly(std::vector<MoveFull>& moveList, Side attackerSide);
        virtual void _genLegal(std::vector<MoveFull>& moves, Side side, int from = -1, int dest = -1,
                               int promotion = EMPTY);

        virtual bool _isIncheck(Side beingAttackedSide) const = 0;

        bool checkMake(int from, int dest, int promotion);
        virtual bool _checkMake(int from, int dest, int promotion) = 0;
        bool checkMake(const Hist& hist, bool createSanString);
        bool _checkMake(const Hist& hist, bool createSanString);

        void _insertHist(const Hist& hist, int atIdx);

        int _removeHistList(int atPly, int n);

        virtual bool _quickCheckMake(int from, int dest, int promotion, bool createSanString) = 0;
        virtual bool _quickCheck_rook(int from, int dest, bool checkMiddle) const;

        int parseMoveErrorCnt = 0;
        virtual bool fromMoveList(const PgnRecord& record, Notation, const MoveFormat&,
                                  int flag = ParseMoveListFlag_quick_check | ParseMoveListFlag_create_san);
        virtual bool fromMoveList(const PgnRecord& record, Notation,
                                  int flag = ParseMoveListFlag_quick_check | ParseMoveListFlag_create_san);

        std::vector<HistBasic> _parsePv(const std::string& pvString, bool isCoordinateOnly,
                                        const MoveFormat&);


        virtual Result probeEgtb(int maxPieces, bool& tberror) const = 0;
        virtual std::vector<MoveFull> probeEgtbAll() const;

        virtual std::string toMoveListString(Notation, int itemPerLine = 10000000, int fullMoveCnt = -1,
                                             bool withComputingInfo = false, bool pawnUnit = false,
                                             int precision = 1) const;
        virtual std::string toMoveListString(Notation, const MoveFormat&, int itemPerLine = 10000000,
                                             int fullMoveCnt = -1, bool withComputingInfo = false,
                                             bool pawnUnit = false, int precision = 1) const;
        /// A move list from histList, each move written by moveString(move, notation, mf)
        /// for every notation but SAN (which is stored in the Hist). The member forms pass
        /// this board's own toString_*(); a caller with no board passes its variant's.
        using MoveStringFunc = std::function<std::string(const MoveFull&, Notation, const MoveFormat&)>;
        static std::string toMoveListString(const std::vector<Hist>& histList, Notation, const MoveFormat&,
                                            int itemPerLine, int fullMoveCnt, bool withComputingInfo,
                                            bool pawnUnit, int precision, const MoveStringFunc& moveString);

        virtual std::string toPgn(const PgnRecord*) const;


        virtual char pieceType2Char(int pieceType) const = 0;
        virtual int coordinateStringToPos(const std::string& str, const MoveFormat&) const = 0;
        virtual std::string posToCoordinateString(int pos, const MoveFormat&) const = 0;

        void make(const MoveFull& move);
        void takeBack();

        virtual void _make(const MoveFull& move);
        virtual void _takeBack();

        void make(const MoveFull& move, Hist& hist);
        void takeBack(const Hist& hist);

        virtual void _make(const MoveFull& move, Hist& hist) = 0;
        virtual void _takeBack(const Hist& hist) = 0;
        void flipSide();

        virtual int findKing(Side side) const;


        bool equalMoveLists(const BoardCore*, bool embeded) const;

        virtual Eco getEco(u64 key) const = 0;
        virtual bool isEcoName(const std::string name) const = 0;

        virtual std::string getEcoBriefString(u64 key) const;


        virtual Eco getLastEco() const;
        virtual Eco commentEco();


        virtual int see(const Move&) const = 0;

        // low 2 bytes is for black, hi for white
        virtual int materials() const = 0;


    protected:
        virtual bool createSanStringForLastMove(const MoveFormat&) = 0;
        void _setFen_basic_2ndpart(const std::vector<std::string>& vec);

        void setupPieceIndexes();

        virtual u64 xorHashKey(int pos) const = 0;
        virtual u64 xorSideHashKey() const = 0;


        virtual bool _fromMoveList(const PgnRecord& record, Notation, MoveFormat, int flag, int startIdx,
                                   const std::vector<std::string>& moveStringVec,
                                   const std::map<size_t, std::string>& commentMap);

        /// Variant hooks of the PGN move-text parser (fromMoveList, _fromMoveList).
        /// A character, besides letters, digits and SAN's "=+", that belongs to a move.
        virtual bool isMoveTextChar(char /*ch*/) const { return false; }
        /// Settle what the move list itself says about its format (xiangqi: ranks from 0 or 1).
        virtual void detectMoveFormat(const std::vector<std::string>& /*moveStringVec*/, MoveFormat&) { }
        /// A parsed move the variant cannot accept even though from/dest are on the board.
        virtual bool isParsedMoveValid(const Move&) const { return true; }
    };


} // namespace banksia

#endif /* board_hpp */
