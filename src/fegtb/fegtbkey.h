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

#ifndef FEGTB_FEGTBKEY_H
#define FEGTB_FEGTBKEY_H

#include <map>
#include <unordered_map>

#include "fegtb.h"

namespace fegtb {

    class EgtbKeyRec
    {
    public:
        i64 key;
        bool flipSide;
    };

#ifdef _FELICITY_CHESS_
    class EgtbKey
    {
    public:
        EgtbKey();

        static EgtbKeyRec getKey(const EgtbBoard& board, const EgtbIdxRecord* egtbIdxRecord, u32 order);

        /// return position of piece
        int setupBoard_x(banksia::BoardCore& board, int pos, banksia::PieceType type,
                         banksia::Side side) const;
        std::vector<int> setupBoard_xx(banksia::BoardCore& board, int key, banksia::PieceType type,
                                       banksia::Side side) const;

        std::vector<int> setupBoard_xxx(banksia::BoardCore& board, int key, banksia::PieceType type,
                                        banksia::Side side) const;
        std::vector<int> setupBoard_xxxx(banksia::BoardCore& board, int key, banksia::PieceType type,
                                         banksia::Side side) const;

        /// Built on first use, not static members: initOnce() is called by the EgtbDb constructor,
        /// and a global EgtbDb in another file may be constructed before the static members of this
        static std::unordered_map<int, int>& tb_kk_2_map();
        static std::unordered_map<int, int>& tb_kk_2_key_map();
        static std::unordered_map<int, int>& tb_kk_8_map();
        static std::unordered_map<int, int>& tb_kk_8_key_map();

        static void initOnce();

    private:
        static int getKey_x(int pos0);
        static int getKey_xx(int p0, int p1);
        static int getKey_xxx(int p0, int p1, int p2);
        static int getKey_xxxx(int p0, int p1, int p2, int p3);

        static int getKey_p(int p0);
        static int getKey_pp(int p0, int p1);
        static int getKey_ppp(int p0, int p1, int p2);
        static int getKey_pppp(int p0, int p1, int p2, int p3);


        static void createXXKeys();
        static void createKingKeys();
    };

#endif // _FELICITY_CHESS_

#ifdef _FELICITY_XQ_
    class EgtbKey
    {
    public:
        EgtbKey();

        static EgtbKeyRec getKey(const EgtbBoard& board, const EgtbIdxRecord* egtbIdxRecord, u32 order);

        static int getKey_defence(int k, int a1, int a2, int e1, int e2, banksia::FlipMode flipMode);
        /// the direct defender table against the old binary search, every combination; returns the differences
        static i64 selfTestDefenceKeys();

        bool setupBoard_twoStrongPieces(EgtbBoard& board, int attr, int key, banksia::Side side,
                                        banksia::FlipMode flip);
        bool setupBoard_oneStrongPiece(EgtbBoard& board, int attr, int key, banksia::Side side,
                                       banksia::FlipMode flip);
        bool setupBoard_defence(EgtbBoard& board, int attr, int idx, banksia::Side side,
                                banksia::FlipMode flip);

        bool setupBoard_x(banksia::XqBoard& board, int key, banksia::PieceType type,
                          banksia::Side side) const;

        static void initOnce();

    private:
        int getKey_pp(int p0, int p1) const;
        int getKey_pp_full(int p0, int p1) const;
        int getKeyFlip_ppp(int pos0, int pos1, int pos2) const;
        int getKeyFlip_ppp_full(int pos0, int pos1, int pos2) const;

        static int getKey_xx(int p0, int p1);
        static int getKey_xx_full(int p0, int p1);

        static void createPawnKeys();

        static std::map<int, int>& pppPos2KeyMap(); /// built on first use, see tb_kk_2_map()
        static int pppKeyToPos[EGTB_SIZE_PPP_HALF];
    };

#endif

    extern EgtbKey egtbKey;

    /// Sorted-array search and sort over tablebase key arrays.
    int bSearch(const int* array, int sz, int key);
    void sort_tbkeys(int* tbkeys, int sz);

} /// namespace fegtb

#endif
