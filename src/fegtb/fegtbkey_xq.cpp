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

#include <iostream>
#include <mutex>
#include <vector>

#include "fegtb.h"
#include "fegtbkey.h"
#include "base/comm.h"


#ifdef _FELICITY_XQ_

using namespace fegtb;
using namespace banksia;

namespace fegtb {

    [[maybe_unused]] const int blackElephantPosWOMiddle[6] = { 2, 6, 18, 26, 38, 42 };
    [[maybe_unused]] const int blackElephantCombineWOMiddle[21]
            = { 2 << 8,       2 << 8 | 6,   2 << 8 | 18,  2 << 8 | 26, 2 << 8 | 38,  2 << 8 | 42,
                6 << 8,       6 << 8 | 18,  6 << 8 | 26,  6 << 8 | 38, 6 << 8 | 42,  18 << 8,
                18 << 8 | 26, 18 << 8 | 38, 18 << 8 | 42, 26 << 8,     26 << 8 | 38, 26 << 8 | 42,
                38 << 8,      38 << 8 | 42, 42 << 8 };


    extern const int egtbPieceListStartIdxByType[8];
    extern const PieceType egtbPieceListIdxToType[16];

    const int egtbPieceListStartIdxByType[8] = { -1, 0, 1, 3, 5, 7, 9, 11 };


} // namespace

extern const int egtbOrderPieceValue[8];

/// Order: Rook, Cannon, Horse, Pawn, Advisor, Elephant
const int egtbOrderPieceValue[8] = { -1, 10000, 3, 1, 2000, 500, 100, 10 };


extern const PieceTypeXq egtbPieceListIdxToType[16];
extern const int pieceValForOrdering[7];
const int pieceValForOrdering[7] = { 0, 0, 0, 50, 20, 5, 1 };

static const int a_pos[] = { 3, 5, 13, 21, 23 };
static const int e_pos[] = { 2, 6, 18, 22, 26, 38, 42 };

static const int tbkey_k[9] = { 3, 4, 5, 12, 13, 14, 21, 22, 23 };
static int tbkey_ka[40];
static int tbkey_kb[62];
static int tbkey_kaa[70];
static int tbkey_kab[275];
static int tbkey_kbb[183];
static int tbkey_kaab[480];
static int tbkey_kabb[810];
static int tbkey_kaabb[1410];

/// Direct lookup for getKey_defence(): the index of a defender key in its sorted
/// table, by the squares of the King, both Advisors and both Elephants (code 0 = no piece), instead of a binary
/// search of up to 1,410 entries for every position. 9 x 6 x 6 x 8 x 8 cells, -1 where no key exists. Built from
/// the same tables, so it returns exactly what bSearch returns (checked for every combination by
/// EgtbKey::selfTestDefenceKeys(), `fegtbxq -selftest`).
static int16_t defenceIdx[9 * 6 * 6 * 8 * 8];
static int8_t defKingCode[64], defAdvisorCode[64], defElephantCode[64];

static inline int defenceCell(int key)
{
    auto k = defKingCode[key & 63], e1 = defElephantCode[key >> 6 & 63], e2 = defElephantCode[key >> 12 & 63];
    auto a1 = defAdvisorCode[key >> 18 & 63], a2 = defAdvisorCode[key >> 24 & 63];
    if ((k | e1 | e2 | a1 | a2) < 0) {
        return -1;
    }
    return (((k * 6 + a1) * 6 + a2) * 8 + e1) * 8 + e2;
}

static int tbkey_xx_half[EGTB_SIZE_XX_HALF];
static int tbkey_xx_full[EGTB_SIZE_XX];

static int tbkey_pp[EGTB_SIZE_PP_HALF];
static int tbkey_pp_full[EGTB_SIZE_PP];

/// Direct lookup for the keys of two identical pieces: the index of
/// pos0 << 8 | pos1 in each sorted table above, by pos0 * 90 + pos1, -1 where there is none, instead of
/// bSearch() over up to 4,005 keys. Built from the same tables, so the answers are the same
/// (EgtbKey::selfTestDefenceKeys() checks every pair)
static int16_t pairIdx_xx_half[90 * 90], pairIdx_xx_full[90 * 90], pairIdx_pp[90 * 90], pairIdx_pp_full[90 * 90];

static void createPairLookup(int16_t* table, const int* keys, int sz)
{
    for (auto i = 0; i < 90 * 90; i++) table[i] = -1;
    for (auto i = 0; i < sz; i++) {
        auto p0 = keys[i] >> 8, p1 = keys[i] & 0xff;
        assert(p0 >= 0 && p0 < 90 && p1 >= 0 && p1 < 90 && table[p0 * 90 + p1] < 0);
        table[p0 * 90 + p1] = static_cast<int16_t>(i);
    }
}

static inline int pairLookup(const int16_t* table, const int* keys, int sz, int pos0, int pos1)
{
    if (static_cast<unsigned>(pos0) < 90 && static_cast<unsigned>(pos1) < 90) {
        return table[pos0 * 90 + pos1];
    }
    return bSearch(keys, sz, pos0 << 8 | pos1); /// not a square: as before
}


// clang-format off
const int egtbHalfBoard_PosToIdx[90] = {
    0,  1, 2, 3,  4,  3, 2, 1, 0,
    5,  6, 7, 8,  9,  8, 7, 6, 5,
    10,11,12,13, 14, 13,12,11,10,
    15,16,17,18, 19, 18,17,16,15,
    20,21,22,23, 24, 23,22,21,20,

    25,26,27,28, 29, 28,27,26,25,
    30,31,32,33, 34, 33,32,31,30,
    35,36,37,38, 39, 38,37,36,35,
    40,41,42,43, 44, 43,42,41,40,
    45,46,47,48, 49, 48,47,46,45
};

static int halfBoard_IdxToPos[] = {
    0, 1, 2, 3, 4,     // 5, 6, 7, 8,
    9,10,11,12,13,     //14,15,16,17,
    18,19,20,21,22,    //23,24,25,26,
    27,28,29,30,31,    //32,33,34,35,
    36,37,38,39,40,    //41,42,43,44,

    45,46,47,48,49,    //50,51,52,53,
    54,55,56,57,58,    //59,60,61,62,
    63,64,65,66,67,    //68,69,70,71,
    72,73,74,75,76,    //77,78,79,80,
    81,82,83,84,85,    //86,87,88,89
};

static const int pawnPosToIdx[90] = {
    0, 1, 2, 3,   4,  5, 6, 7, 8,
    9,10,11,12,  13, 14,15,16,17,
    18,19,20,21, 22, 23,24,25,26,
    27,28,29,30, 31, 32,33,34,35,
    36,37,38,39, 40, 41,42,43,44,

    45,-1,46,-1, 47, -1,48,-1,49,
    50,-1,51,-1, 52, -1,53,-1,54,
    -1,-1,-1,-1, -1, -1,-1,-1,-1,
    -1,-1,-1,-1, -1, -1,-1,-1,-1,
    -1,-1,-1,-1, -1, -1,-1,-1,-1
};

static const int pawnIdxToPos[90] = {
    0, 1, 2, 3,   4,  5, 6, 7, 8,
    9,10,11,12,  13, 14,15,16,17,
    18,19,20,21, 22, 23,24,25,26,
    27,28,29,30, 31, 32,33,34,35,
    36,37,38,39, 40, 41,42,43,44,

    45,47,49,51, 53, 54,56,58,60,
    62,-1,-1,-1, -1, -1,-1,-1,-1,
    -1,-1,-1,-1, -1, -1,-1,-1,-1,
    -1,-1,-1,-1, -1, -1,-1,-1,-1,
    -1,-1,-1,-1, -1, -1,-1,-1,-1
};

static const int halfBoard_PawnPosToIdx[90] = {
    0, 1, 2, 3,  4,  3, 2, 1, 0,
    5, 6, 7, 8,  9,  8, 7, 6, 5,
    10,11,12,13, 14, 13,12,11,10,
    15,16,17,18, 19, 18,17,16,15,
    20,21,22,23, 24, 23,22,21,20,

    25,-1,26,-1, 27, -1,26,-1,25,
    28,-1,29,-1, 30, -1,29,-1,28,
    -1,-1,-1,-1, -1, -1,-1,-1,-1,
    -1,-1,-1,-1, -1, -1,-1,-1,-1,
    -1,-1,-1,-1, -1, -1,-1,-1,-1
};

static int halfBoard_PawnIdxToPos[] = {
     0, 1, 2, 3, 4,     // 5, 6, 7, 8,
     9,10,11,12,13,     //14,15,16,17,
    18,19,20,21,22,     //23,24,25,26,
    27,28,29,30,31,     //32,33,34,35,
    36,37,38,39,40,     //41,42,43,44,

    45,  47,    49,
    54,  56,    58,
    -1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,
};

std::map<int, int>& EgtbKey::pppPos2KeyMap() { static std::map<int, int> m; return m; }
int EgtbKey::pppKeyToPos[EGTB_SIZE_PPP_HALF];


static int pppSearchKey(int pos0, int pos1, int pos2)
{
    auto x0 = std::min(pos0, std::min(pos1, pos2));
    auto x2 = std::max(pos0, std::max(pos1, pos2));
    auto x1 = pos0 != x0 && pos0 != x2 ? pos0 : pos1 != x0 && pos1 != x2 ? pos1 : pos2;

    auto ppp = x0 << 16 | x1 << 8 | x2;
    return ppp;
}


void EgtbKey::createPawnKeys()
{
    auto pppIdx = 0;

    [[maybe_unused]] auto k = 0, previousppp = -1;
    for (auto i = 0;; i++) {
        auto p0 = halfBoard_PawnIdxToPos[i];
        if (p0 < 0) {
            break;
        }

        auto x0 = XqBoard::xqflip(p0, FlipMode::horizontal);

        auto r = BoardCore::getRow(p0), c0 = BoardCore::getColumn(p0), f4 = 4 - c0;

        for (int p1 = p0 + 1; p1 <= 62; p1++) {
            if (pawnPosToIdx[p1] < 0) { // || (p0 > 44 && p1 - p0 == 9)) {
                continue;
            }
            auto c1 = BoardCore::getColumn(p1), r1 = BoardCore::getRow(p1);
            if ((r == r1 && f4 < abs(c1 - 4)) || (f4 == 0 && c1 > 4)) {
                continue;
            }

            auto x1 = XqBoard::xqflip(p1, FlipMode::horizontal);

            tbkey_pp[k] = p0 << 8 | p1;
            k++;

            if (p0 > 44 && p1 - p0 == 9) {
                continue;
            }

            for (auto p2 = p1 + 1; p2 <= 62; p2++) {
                if (pawnPosToIdx[p2] < 0 || (p0 > 44 && p2 - p0 == 9) || (p1 > 44 && p2 - p1 == 9)) {
                    continue;
                }

                auto x2 = XqBoard::xqflip(p2, FlipMode::horizontal);

                auto ppp = p0 << 16 | p1 << 8 | p2;
                auto yyy = pppSearchKey(x0, x1, x2);

                auto a = pppPos2KeyMap().find(ppp);
                if (a == pppPos2KeyMap().end()) {
                    a = pppPos2KeyMap().find(yyy);
                }

                if (a == pppPos2KeyMap().end()) {
                    previousppp = ppp;
                    pppPos2KeyMap()[ppp] = pppIdx;

                    if (ppp != yyy) {
                        pppPos2KeyMap()[yyy] = pppIdx | static_cast<int>(FlipMode::horizontal) << 24;
                    }

                    pppKeyToPos[pppIdx] = ppp;
                    pppIdx++;
                }
            }
        }
    }

    auto ppIdx = 0;
    for (auto i = 0; i < 9 * 7; i++) {
        if (halfBoard_PawnPosToIdx[i] < 0) {
            continue;
        }
        for (int j = i + 1; j < 9 * 7; j++) {
            if (halfBoard_PawnPosToIdx[j] < 0) {
                continue;
            }
            tbkey_pp_full[ppIdx++] = i << 8 | j;
        }
    }
}

static void createXXKeys()
{
    auto k = 0;
    for (auto i = 0; i < 50; i++) {
        auto p0 = halfBoard_IdxToPos[i];
        auto r = BoardCore::getRow(p0), f4 = 4 - BoardCore::getColumn(p0);

        for (auto p1 = p0 + 1; p1 < 90; p1++) {
            auto c = BoardCore::getColumn(p1);
            if ((r == BoardCore::getRow(p1) && f4 < abs(c - 4)) || (f4 == 0 && c > 4)) {
                continue;
            }

            tbkey_xx_half[k++] = p0 << 8 | p1;
        }
    }

    k = 0;
    for (auto p0 = 0; p0 < 90; p0++) {
        for (auto p1 = p0 + 1; p1 < 90; p1++) {
            tbkey_xx_full[k++] = p0 << 8 | p1;
        }
    }
}

int EgtbKey::getKey_pp(int pos0, int pos1) const
{
    auto r0 = BoardCore::getRow(pos0), r1 = BoardCore::getRow(pos1);

    if (r0 > r1 || (r0 == r1 && abs(BoardCore::getColumn(pos0) - 4) < abs(BoardCore::getColumn(pos1) - 4))) {
        int x = pos0;
        pos0 = pos1;
        pos1 = x;
    }

    auto c0 = BoardCore::getColumn(pos0);
    if (c0 > 4 || (c0 == 4 && BoardCore::getColumn(pos1) > 4)) {
        pos0 = XqBoard::xqflip(pos0, FlipMode::horizontal);
        pos1 = XqBoard::xqflip(pos1, FlipMode::horizontal);
    }

    return pairLookup(pairIdx_pp, tbkey_pp, int(sizeof(tbkey_pp) / sizeof(int)), pos0, pos1);
}

int EgtbKey::getKey_pp_full(int pos0, int pos1) const
{
    if (pos0 > pos1) {
        std::swap(pos0, pos1);
    }

    auto key = pairLookup(pairIdx_pp_full, tbkey_pp_full, EGTB_SIZE_PP, pos0, pos1);
    assert(key >= 0 && key < EGTB_SIZE_PP);
    return key;
}

int EgtbKey::getKeyFlip_ppp(int pos0, int pos1, int pos2) const
{
    assert(pos0 >= 0 && pos1 >= 0 && pos2 >= 0);
    auto ppp = pppSearchKey(pos0, pos1, pos2);

    auto it = pppPos2KeyMap().find(ppp);
    return it == pppPos2KeyMap().end() ? -1 : it->second;
}

int EgtbKey::getKeyFlip_ppp_full(int /*pos0*/, int /*pos1*/, int /*pos2*/) const
{
    assert(false);
    return 0;
}

int EgtbKey::getKey_xx(int pos0, int pos1)
{
    auto r0 = BoardCore::getRow(pos0), r1 = BoardCore::getRow(pos1);

    if (r0 > r1 || (r0 == r1 && abs(BoardCore::getColumn(pos0) - 4) < abs(BoardCore::getColumn(pos1) - 4))) {
        std::swap(pos0, pos1);
    }

    auto c0 = BoardCore::getColumn(pos0);
    if (c0 > 4 || (c0 == 4 && BoardCore::getColumn(pos1) > 4)) {
        pos0 = XqBoard::xqflip(pos0, FlipMode::horizontal);
        pos1 = XqBoard::xqflip(pos1, FlipMode::horizontal);
    }

    return pairLookup(pairIdx_xx_half, tbkey_xx_half, EGTB_SIZE_XX_HALF, pos0, pos1);
}

int EgtbKey::getKey_xx_full(int pos0, int pos1)
{
    if (pos0 > pos1) {
        std::swap(pos0, pos1);
    }

    return pairLookup(pairIdx_xx_full, tbkey_xx_full, EGTB_SIZE_XX, pos0, pos1);
}

/// above half / black view
int EgtbKey::getKey_defence(int k, int a1, int a2, int e1, int e2, FlipMode flipMode)
{
    if (a1 < 0 && a2 > 0) {
        a1 = a2;
        a2 = -1;
    }
    if (e1 < 0 && e2 > 0) {
        e1 = e2;
        e2 = -1;
    }

    auto key = XqBoard::xqflip(k, flipMode);
    e1 = XqBoard::xqflip(e1, flipMode);
    e2 = XqBoard::xqflip(e2, flipMode);

    assert(key < 45 && e1 < 45 && e2 < 45);

    const int* array;
    int sz;

    if (a1 > 0) {
        a1 = XqBoard::xqflip(a1, flipMode);

        if (a2 > 0) {
            a2 = XqBoard::xqflip(a2, flipMode);
            key |= a1 < a2 ? (a1 << 18 | a2 << 24) : (a2 << 18 | a1 << 24);
            if (e1 > 0) {
                if (e2 > 0) {
                    array = tbkey_kaabb;
                    sz = sizeof(tbkey_kaabb) / sizeof(int);
                } else {
                    array = tbkey_kaab;
                    sz = sizeof(tbkey_kaab) / sizeof(int);
                }
            } else {
                array = tbkey_kaa;
                sz = sizeof(tbkey_kaa) / sizeof(int);
            }
        } else {
            key |= a1 << 18;

            if (e1 > 0) {
                if (e2 > 0) {
                    array = tbkey_kabb;
                    sz = sizeof(tbkey_kabb) / sizeof(int);
                } else {
                    array = tbkey_kab;
                    sz = sizeof(tbkey_kab) / sizeof(int);
                }
            } else {
                array = tbkey_ka;
                sz = sizeof(tbkey_ka) / sizeof(int);
            }
        }
    } else {
        if (e1 > 0) {
            if (e2 > 0) {
                array = tbkey_kbb;
                sz = sizeof(tbkey_kbb) / sizeof(int);
            } else {
                array = tbkey_kb;
                sz = sizeof(tbkey_kb) / sizeof(int);
            }
        } else {
            array = tbkey_k;
            sz = sizeof(tbkey_k) / sizeof(int);
        }
    }

    assert(a1 < 45 && a2 < 45);

    if (e1 > 0) {
        if (e2 > 0) {
            key |= e1 < e2 ? (e1 << 6 | e2 << 12) : (e2 << 6 | e1 << 12);
        } else {
            key |= e1 << 6;
        }
    }

    auto cell = defenceCell(key);
    auto r = cell < 0 ? -1 : int(defenceIdx[cell]);
    assert(r == bSearch(array, sz, key));
    (void)array; (void)sz;
    return r;
}

/// the old way, kept for the self-test
static int defenceKeyBySearch(int k, int a1, int a2, int e1, int e2, FlipMode flipMode);

static void createDefenderLookup()
{
    for (auto& c : defKingCode) c = -1;
    for (auto& c : defAdvisorCode) c = -1;
    for (auto& c : defElephantCode) c = -1;
    defAdvisorCode[0] = defElephantCode[0] = 0; /// field 0: no piece (no Advisor or Elephant stands on 0)
    for (auto i = 0; i < 9; i++) defKingCode[tbkey_k[i]] = static_cast<int8_t>(i);
    for (auto i = 0; i < 5; i++) defAdvisorCode[a_pos[i]] = static_cast<int8_t>(i + 1);
    for (auto i = 0; i < 7; i++) defElephantCode[e_pos[i]] = static_cast<int8_t>(i + 1);
    for (auto& v : defenceIdx) v = -1;

    const int* arrays[] = { tbkey_k, tbkey_ka, tbkey_kb, tbkey_kaa, tbkey_kab, tbkey_kbb, tbkey_kaab, tbkey_kabb, tbkey_kaabb };
    const int sizes[] = { 9, 40, 62, 70, 275, 183, 480, 810, 1410 };
    for (auto t = 0; t < 9; t++) {
        for (auto i = 0; i < sizes[t]; i++) {
            auto cell = defenceCell(arrays[t][i]);
            assert(cell >= 0 && defenceIdx[cell] < 0); /// every key has its own cell
            defenceIdx[cell] = static_cast<int16_t>(i);
        }
    }
}

static void createDefenderKeys()
{
    auto ka = 0, ke = 0, kaa = 0, kae = 0, kee = 0, kaee = 0, kaae = 0, kaaee = 0;
    for (auto i = 0; i < 9; i++) {
        auto k = tbkey_k[i];

        /// A, AB, AA
        for (auto i0 = 0; i0 < 5; i0++) {
            auto a0 = a_pos[i0];
            if (a0 == k) {
                continue;
            }

            /// A
            auto t = k | a0 << 18;
            tbkey_ka[ka++] = t;

            /// AB
            for (auto j0 = 0; j0 < 7; j0++) {
                auto e0 = e_pos[j0];
                if (e0 == k) {
                    continue;
                }

                t = k | a0 << 18 | e0 << 6;
                tbkey_kab[kae++] = t;

                /// ABB
                for (auto j1 = j0 + 1; j1 < 7; j1++) {
                    auto e1 = e_pos[j1];
                    if (e1 == k) {
                        continue;
                    }

                    tbkey_kabb[kaee++] = k | a0 << 18 | e0 << 6 | e1 << 12;
                }
            }

            /// AA
            for (auto i1 = i0 + 1; i1 < 5; i1++) {
                auto a1 = a_pos[i1];
                if (a1 == k) {
                    continue;
                }

                t = k | a0 << 18 | a1 << 24;
                tbkey_kaa[kaa++] = t;

                /// AAB,  AABB
                for (auto j0 = 0; j0 < 7; j0++) {
                    auto e0 = e_pos[j0];
                    if (e0 == k) {
                        continue;
                    }

                    auto t = k | a0 << 18 | a1 << 24 | e0 << 6;
                    tbkey_kaab[kaae++] = t;

                    /// AABB
                    for (auto j1 = j0 + 1; j1 < 7; j1++) {
                        auto e1 = e_pos[j1];
                        if (e1 == k) {
                            continue;
                        }

                        auto idx = k | a0 << 18 | a1 << 24 | e0 << 6 | e1 << 12;
                        tbkey_kaabb[kaaee++] = idx;
                    }
                }
            }
        }

        // B & BB
        for (auto j0 = 0; j0 < 7; j0++) {
            auto e0 = e_pos[j0];
            if (e0 == k) {
                continue;
            }

            tbkey_kb[ke++] = k | e0 << 6;

            for (auto j1 = j0 + 1; j1 < 7; j1++) {
                auto e1 = e_pos[j1];
                if (e1 == k) {
                    continue;
                }

                tbkey_kbb[kee++] = k | e0 << 6 | e1 << 12;
            }
        }
    }

    sort_tbkeys(tbkey_ka, sizeof(tbkey_ka) / sizeof(int));
    sort_tbkeys(tbkey_kb, sizeof(tbkey_kb) / sizeof(int));
    sort_tbkeys(tbkey_kaa, sizeof(tbkey_kaa) / sizeof(int));
    sort_tbkeys(tbkey_kab, sizeof(tbkey_kab) / sizeof(int));

    sort_tbkeys(tbkey_kbb, sizeof(tbkey_kbb) / sizeof(int));
    sort_tbkeys(tbkey_kabb, sizeof(tbkey_kabb) / sizeof(int));
    sort_tbkeys(tbkey_kaab, sizeof(tbkey_kaab) / sizeof(int));
    sort_tbkeys(tbkey_kaabb, sizeof(tbkey_kaabb) / sizeof(int));
}

/// getKey_defence() as it was before the direct table: the same key, then bSearch in the sorted table
static int defenceKeyBySearch(int k, int a1, int a2, int e1, int e2, FlipMode flipMode)
{
    if (a1 < 0 && a2 > 0) { a1 = a2; a2 = -1; }
    if (e1 < 0 && e2 > 0) { e1 = e2; e2 = -1; }
    auto key = XqBoard::xqflip(k, flipMode);
    e1 = XqBoard::xqflip(e1, flipMode);
    e2 = XqBoard::xqflip(e2, flipMode);
    const int* array; int sz;
    if (a1 > 0) {
        a1 = XqBoard::xqflip(a1, flipMode);
        if (a2 > 0) {
            a2 = XqBoard::xqflip(a2, flipMode);
            key |= a1 < a2 ? (a1 << 18 | a2 << 24) : (a2 << 18 | a1 << 24);
            if (e1 > 0) { if (e2 > 0) { array = tbkey_kaabb; sz = 1410; } else { array = tbkey_kaab; sz = 480; } }
            else { array = tbkey_kaa; sz = 70; }
        } else {
            key |= a1 << 18;
            if (e1 > 0) { if (e2 > 0) { array = tbkey_kabb; sz = 810; } else { array = tbkey_kab; sz = 275; } }
            else { array = tbkey_ka; sz = 40; }
        }
    } else {
        if (e1 > 0) { if (e2 > 0) { array = tbkey_kbb; sz = 183; } else { array = tbkey_kb; sz = 62; } }
        else { array = tbkey_k; sz = 9; }
    }
    if (e1 > 0) {
        if (e2 > 0) key |= e1 < e2 ? (e1 << 6 | e2 << 12) : (e2 << 6 | e1 << 12);
        else key |= e1 << 6;
    }
    return bSearch(array, sz, key);
}

/// Every King square of the half board, every Advisor and Elephant square or none, both orders, no flip and the
/// horizontal flip: the direct table against the binary search. Returns the number of differences.
i64 EgtbKey::selfTestDefenceKeys()
{
    initOnce();
    i64 n = 0, bad = 0;
    std::vector<int> as = { -1 }, es = { -1 };
    for (auto p : a_pos) as.push_back(p);
    for (auto p : e_pos) es.push_back(p);
    for (auto p : { 0, 1, 4, 9, 30, 44 }) { as.push_back(p); es.push_back(p); } /// squares no defender may hold
    for (auto f : { FlipMode::none, FlipMode::horizontal }) {
        for (auto k = 0; k < 45; k++) {
            auto kk = XqBoard::xqflip(k, f);
            if (kk < 0 || kk >= 45) continue;
            for (auto a1 : as) for (auto a2 : as) for (auto e1 : es) for (auto e2 : es) {
                auto fa1 = XqBoard::xqflip(a1, f), fa2 = XqBoard::xqflip(a2, f);
                auto fe1 = XqBoard::xqflip(e1, f), fe2 = XqBoard::xqflip(e2, f);
                if (fa1 >= 45 || fa2 >= 45 || fe1 >= 45 || fe2 >= 45) continue;
                n++;
                auto x = defenceKeyBySearch(k, a1, a2, e1, e2, f);
                auto y = getKey_defence(k, a1, a2, e1, e2, f);
                if (x != y && bad++ < 10) {
                    std::cout << "defence key differs: k=" << k << " a=" << a1 << "," << a2 << " e=" << e1 << "," << e2
                              << " flip=" << static_cast<int>(f) << ": search " << x << ", table " << y << std::endl;
                }
            }
        }
    }
    std::cout << "selfTestDefenceKeys: " << n << " combinations, " << bad << " differences" << std::endl;

    struct T { const char* name; const int16_t* table; const int* keys; int sz; };
    const T tables[] = { { "xx_half", pairIdx_xx_half, tbkey_xx_half, EGTB_SIZE_XX_HALF },
                         { "xx_full", pairIdx_xx_full, tbkey_xx_full, EGTB_SIZE_XX },
                         { "pp", pairIdx_pp, tbkey_pp, int(sizeof(tbkey_pp) / sizeof(int)) },
                         { "pp_full", pairIdx_pp_full, tbkey_pp_full, EGTB_SIZE_PP } };
    i64 pn = 0, pbad = 0;
    for (auto&& t : tables) {
        for (auto i = 1; i < t.sz; i++) {
            if (t.keys[i - 1] >= t.keys[i]) { std::cout << t.name << " is not sorted" << std::endl; pbad++; }
        }
        for (auto p0 = 0; p0 < 90; p0++) for (auto p1 = 0; p1 < 90; p1++) {
            pn++;
            auto x = bSearch(t.keys, t.sz, p0 << 8 | p1), y = pairLookup(t.table, t.keys, t.sz, p0, p1);
            if (x != y && pbad++ < 10) {
                std::cout << "pair key differs: " << t.name << " " << p0 << "," << p1 << ": search " << x << ", table " << y << std::endl;
            }
        }
    }
    std::cout << "selfTest pair keys: " << pn << " pairs, " << pbad << " differences" << std::endl;
    return bad + pbad;
}

/// Builds the key tables. Safe to call more than once and from several threads: a host may call it
/// itself (the generator and Banksia GUI do) and EgtbDb calls it too, since probing without it
/// returns wrong scores (a won position reads as "illegal").
void EgtbKey::initOnce()
{
    static std::once_flag flag;
    std::call_once(flag, []() {
        createDefenderKeys();
        createDefenderLookup();
        createPawnKeys();
        createXXKeys();
        createPairLookup(pairIdx_xx_half, tbkey_xx_half, EGTB_SIZE_XX_HALF);
        createPairLookup(pairIdx_xx_full, tbkey_xx_full, EGTB_SIZE_XX);
        createPairLookup(pairIdx_pp, tbkey_pp, int(sizeof(tbkey_pp) / sizeof(int)));
        createPairLookup(pairIdx_pp_full, tbkey_pp_full, EGTB_SIZE_PP);
    });
}


/// Convert board into key
EgtbKeyRec EgtbKey::getKey(const EgtbBoard& board, const EgtbIdxRecord* egtbIdxRecord, u32 order)
{
    (void)order;
    EgtbKeyRec rec;

    /// Check which side for left hand side (stronger side)
    int mat[] = { 0, 0 }, strongmat[] = { 0, 0 };

    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 1; i < 16; i++) {
            auto pos = board.pieceList[sd][i];
            if (pos >= 0) {
                auto piece = board.getPiece(pos);
                auto v = egtbOrderPieceValue[static_cast<int>(piece.type)];
                mat[sd] += v;
                if (piece.type >= ROOKXQ) {
                    strongmat[sd] += v;
                }
            }
        }
    }

    auto strongSd = W;
    auto flipMode = FlipMode::none;
    if (strongmat[B] > strongmat[W] || (strongmat[B] == strongmat[W] && mat[B] > mat[W])) {
        strongSd = B;
        flipMode = FlipMode::rotate;
    }

    rec.flipSide = strongSd == B;

    /// Detect flipMode
    for (auto i = 0, found = 0; !found; i++) {
        auto attr = egtbIdxRecord[i].idx;
        if (attr == EGTB_IDX_NONE) {
            break;
        }

        auto side = egtbIdxRecord[i].side;
        if (rec.flipSide) {
            side = BoardCore::getXSide(side);
        }
        auto sd = static_cast<int>(side);

        switch (attr) {
            case EGTB_IDX_R_HALF:
            case EGTB_IDX_C_HALF:
            case EGTB_IDX_N_HALF:
            case EGTB_IDX_P_HALF: {
                auto c = ROOKXQ + attr - EGTB_IDX_R_HALF;

                auto d = egtbPieceListStartIdxByType[c];

                for (auto t = 0, n = c == PAWNXQ ? 5 : 2; t < n; t++) {
                    auto pos = board.pieceList[sd][d + t];
                    if (pos < 0) {
                        continue;
                    }
                    assert(static_cast<int>(board.getPiece(pos).type) == c);
                    found = 1;
                    pos = XqBoard::xqflip(pos, flipMode);
                    assert(board.isPositionValid(pos));
                    if (BoardCore::getColumn(pos) > 4) {
                        flipMode = BoardCore::flip(flipMode, FlipMode::horizontal);
                    }
                }

                break;
            }

            case EGTB_IDX_RR_HALF:
            case EGTB_IDX_CC_HALF:
            case EGTB_IDX_NN_HALF:
            case EGTB_IDX_PP_HALF: {
                auto c = ROOKXQ + attr - EGTB_IDX_RR_HALF;

                auto d = egtbPieceListStartIdxByType[c];

                auto pos0 = -1, pos1 = -1;
                for (auto t = 0, n = c == PAWNXQ ? 5 : 2; t < n; t++) {
                    auto pos = board.pieceList[sd][d + t];
                    if (pos < 0) {
                        continue;
                    }
                    assert(board.isPositionValid(pos));
                    assert(static_cast<int>(board.getPiece(pos).type) == c);
                    pos = XqBoard::xqflip(pos, flipMode);
                    if (pos0 < 0)
                        pos0 = pos;
                    else {
                        pos1 = pos;
                        break;
                    }
                }

                assert(board.isPositionValid(pos0) && board.isPositionValid(pos1));

                auto r0 = BoardCore::getRow(pos0), r1 = BoardCore::getRow(pos1);
                auto f0 = BoardCore::getColumn(pos0), f1 = BoardCore::getColumn(pos1);

                if (r0 == r1) {
                    auto a0 = abs(f0 - 4), a1 = abs(f1 - 4);
                    if (a0 < a1 || (a0 == a1 && f1 < 4)) {
                        f0 = f1;
                    }
                } else if (f0 == 4 || (f1 != 4 && r0 > r1)) {
                    f0 = f1;
                }

                if (f0 > 4) {
                    flipMode = BoardCore::flip(flipMode, FlipMode::horizontal);
                }
                break;
            }

            default:
                break;
        }
    }


    /// Calculate key
    i64 key = 0;

    for (auto i = 0;; i++) {
        auto attr = egtbIdxRecord[i].idx;
        if (attr == EGTB_IDX_NONE) {
            break;
        }
        auto mul = egtbIdxRecord[i].mult;
        auto side = egtbIdxRecord[i].side;
        if (rec.flipSide) {
            side = BoardCore::getXSide(side);
        }
        const auto sd = static_cast<int>(side);

        switch (attr) {
            case EGTB_IDX_DK:
            case EGTB_IDX_DA:
            case EGTB_IDX_DB:
            case EGTB_IDX_DAA:
            case EGTB_IDX_DBB:
            case EGTB_IDX_DAB:
            case EGTB_IDX_DAAB:
            case EGTB_IDX_DABB:
            case EGTB_IDX_DAABB: {
                /// King
                auto king = board.pieceList[sd][0];
                assert(board.isPositionValid(king));

                auto d = egtbPieceListStartIdxByType[ADVISOR];

                /// Advisors, Elephants
                auto a0 = board.pieceList[sd][d];
                auto a1 = board.pieceList[sd][d + 1];
                auto e0 = board.pieceList[sd][d + 2];
                auto e1 = board.pieceList[sd][d + 3];

                auto dFlip = sd != strongSd ? flipMode : BoardCore::flip(flipMode, FlipMode::rotate);

                auto h = getKey_defence(king, a0, a1, e0, e1, dFlip);
                assert(h >= 0);
                key += h * mul;
                break;
            }

            case EGTB_IDX_R_HALF:
            case EGTB_IDX_C_HALF:
            case EGTB_IDX_N_HALF:
            case EGTB_IDX_P_HALF:

            case EGTB_IDX_R_FULL:
            case EGTB_IDX_C_FULL:
            case EGTB_IDX_N_FULL:
            case EGTB_IDX_P_FULL: {
                auto isHalf = attr < EGTB_IDX_R_FULL;
                auto c = attr - (isHalf ? EGTB_IDX_R_HALF : EGTB_IDX_R_FULL) + ROOKXQ;

                auto d = egtbPieceListStartIdxByType[c];

                for (auto t = 0, n = c == PAWNXQ ? 5 : 2; t < n; t++) {
                    auto pos = board.pieceList[sd][d + t];
                    if (pos < 0) {
                        continue;
                    }
                    assert(static_cast<int>(board.getPiece(pos).type) == c);

                    pos = XqBoard::xqflip(pos, flipMode);
                    assert(pos >= 0 && pos < 90);

                    i64 h;
                    if (c == PAWNXQ) {
                        if ((side == Side::black && flipMode < FlipMode::vertical)
                            || (side == Side::white && flipMode >= FlipMode::vertical)) {
                            pos = 89 - pos;
                        }
                        h = isHalf ? halfBoard_PawnPosToIdx[pos] : pawnPosToIdx[pos];
                        assert(h >= 0);
                    } else {
                        h = isHalf ? egtbHalfBoard_PosToIdx[pos] : pos;
                    }

                    key += h * mul;
                    break;
                }
                break;
            }

            case EGTB_IDX_RR_HALF:
            case EGTB_IDX_RR_FULL:
            case EGTB_IDX_CC_HALF:
            case EGTB_IDX_CC_FULL:
            case EGTB_IDX_NN_HALF:
            case EGTB_IDX_NN_FULL:
            case EGTB_IDX_PP_HALF:
            case EGTB_IDX_PP_FULL: {
                auto isHalf = attr < EGTB_IDX_RR_FULL;

                int c = attr - (isHalf ? EGTB_IDX_RR_HALF : EGTB_IDX_RR_FULL) + ROOKXQ;

                auto type = static_cast<PieceType>(c);
                assert(type >= PieceType::rook && type <= PieceType::pawn);

                auto d = egtbPieceListStartIdxByType[c];

                auto pos0 = -1, pos1 = -1;

                for (auto t = 0, n = type == PieceType::pawn ? 5 : 2; t < n; t++) {
                    auto pos = board.pieceList[sd][d + t];
                    if (pos < 0) {
                        continue;
                    }
                    assert(board.getPiece(pos).type == static_cast<int>(type));
                    pos = XqBoard::xqflip(pos, flipMode);
                    assert(pos >= 0 && pos < 90);
                    if (pos0 < 0)
                        pos0 = pos;
                    else {
                        pos1 = pos;
                        break;
                    }
                }

                assert(pos0 >= 0 && pos1 >= 0);

                i64 h = 0;

                if (type == PieceType::pawn) {
                    if ((side == Side::black && flipMode < FlipMode::vertical)
                        || (side == Side::white && flipMode >= FlipMode::vertical)) {
                        pos0 = 89 - pos0;
                        pos1 = 89 - pos1;
                    }

                    h = isHalf ? egtbKey.getKey_pp(pos0, pos1) : egtbKey.getKey_pp_full(pos0, pos1);
                } else {
                    h = isHalf ? EgtbKey::getKey_xx(pos0, pos1) : EgtbKey::getKey_xx_full(pos0, pos1);
                }
                key += h * mul;
                break;
            }

            case EGTB_IDX_PPP_HALF:
            case EGTB_IDX_PPP_FULL: {
                auto d = egtbPieceListStartIdxByType[PAWNXQ];

                auto k = 0;
                int pawns[3] = { 0, 0, 0 };

                for (auto t = 0, n = 5; t < n; t++) {
                    auto pos = board.pieceList[sd][d + t];
                    if (pos < 0) {
                        continue;
                    }
                    assert(board.getPiece(pos).type == PAWNXQ);
                    pos = XqBoard::xqflip(pos, flipMode);
                    assert(pos >= 0 && pos < 90);
                    pawns[k++] = pos;
                    if (k >= 3) {
                        break;
                    }
                }
                assert(k == 3);

                if ((side == Side::black && flipMode < FlipMode::vertical)
                    || (side == Side::white && flipMode >= FlipMode::vertical)) {
                    pawns[0] = 89 - pawns[0];
                    pawns[1] = 89 - pawns[1];
                    pawns[2] = 89 - pawns[2];
                }

                auto h = attr == EGTB_IDX_PPP_HALF
                                 ? egtbKey.getKeyFlip_ppp(pawns[0], pawns[1], pawns[2])
                                 : egtbKey.getKeyFlip_ppp_full(pawns[0], pawns[1], pawns[2]);
                key += h * mul;

                break;
            }

            default:
                assert(false);
        } /// switch (attr)

    } /// for i

    assert(key >= 0);
    rec.key = key;

    return rec;
}


bool EgtbKey::setupBoard_x(XqBoard& board, int pos, PieceType type, Side side) const
{
    if (!board.isEmpty(pos)) {
        return false;
    }

    board.setPiece(pos, Piece(static_cast<int>(type), side));
    return true;
}

bool EgtbKey::setupBoard_defence(EgtbBoard& board, int attr, int idx, Side side, FlipMode flipMode)
{
    auto flip = flipMode;
    if (side == Side::white) {
        flip = BoardCore::flip(flip, FlipMode::rotate);
    }

    const int* array;
    int sz;

    switch (attr) {
        case EGTB_IDX_DK:
            array = tbkey_k;
            sz = sizeof(tbkey_k) / sizeof(int);
            break;

        case EGTB_IDX_DA:
            array = tbkey_ka;
            sz = sizeof(tbkey_ka) / sizeof(int);
            break;
        case EGTB_IDX_DB:
            array = tbkey_kb;
            sz = sizeof(tbkey_kb) / sizeof(int);
            break;

        case EGTB_IDX_DAA:
            array = tbkey_kaa;
            sz = sizeof(tbkey_kaa) / sizeof(int);
            break;

        case EGTB_IDX_DBB:
            array = tbkey_kbb;
            sz = sizeof(tbkey_kbb) / sizeof(int);
            break;

        case EGTB_IDX_DAB:
            array = tbkey_kab;
            sz = sizeof(tbkey_kab) / sizeof(int);
            break;


        case EGTB_IDX_DAAB:
            array = tbkey_kaab;
            sz = sizeof(tbkey_kaab) / sizeof(int);
            break;

        case EGTB_IDX_DABB:
            array = tbkey_kabb;
            sz = sizeof(tbkey_kabb) / sizeof(int);
            break;
        case EGTB_IDX_DAABB:
            array = tbkey_kaabb;
            sz = sizeof(tbkey_kaabb) / sizeof(int);
            break;

        default:
            return false;
    }

    if (idx < 0 || idx >= (int)sz) {
        return false;
    }
    auto key = array[idx];

    auto k = key & 0x3f;
    if (k <= 0) {
        return false;
    }


    auto e1 = (key >> 6) & 0x3f;
    auto e2 = (key >> 12) & 0x3f;

    /// advisor
    auto a1 = (key >> 18) & 0x3f;
    auto a2 = (key >> 24) & 0x3f;

    /// Black Defenders may be pushed over a White piece
    k = XqBoard::xqflip(k, flip);
    if (!setupBoard_x(board, k, PieceType::king, side)) {
        return false;
    }

    if (a1 > 0) {
        a1 = XqBoard::xqflip(a1, flip);
        if (!setupBoard_x(board, a1, PieceType::advisor, side)) {
            return false;
        }

        if (a2 > 0) {
            a2 = XqBoard::xqflip(a2, flip);
            if (!setupBoard_x(board, a2, PieceType::advisor, side)) {
                return false;
            }
        }
    }

    /// elephant
    if (e1 > 0) {
        e1 = XqBoard::xqflip(e1, flip);
        if (!setupBoard_x(board, e1, PieceType::elephant, side)) {
            return false;
        }

        if (e2 > 0) {
            e2 = XqBoard::xqflip(e2, flip);
            if (!setupBoard_x(board, e2, PieceType::elephant, side)) {
                return false;
            }
        }
    }

    return true;
}

bool EgtbKey::setupBoard_oneStrongPiece(EgtbBoard& board, int attr, int key, banksia::Side side,
                                        FlipMode flip)
{
    auto pos = key;
    PieceType type;
    switch (attr) {
        case EGTB_IDX_R_HALF:
            pos = halfBoard_IdxToPos[key];
        case EGTB_IDX_R_FULL:
            type = PieceType::rook;
            break;

        case EGTB_IDX_C_HALF:
            pos = halfBoard_IdxToPos[key];
        case EGTB_IDX_C_FULL:
            type = PieceType::cannon;
            break;

        case EGTB_IDX_N_HALF:
            pos = halfBoard_IdxToPos[key];
        case EGTB_IDX_N_FULL:
            type = PieceType::horse;
            break;

        case EGTB_IDX_P_HALF:
            pos = halfBoard_PawnIdxToPos[key];
            type = PieceType::pawn;
            break;

        case EGTB_IDX_P_FULL:
            pos = pawnIdxToPos[key];
            type = PieceType::pawn;
            break;

        default:
            assert(false);
            return false;
    }

    pos = XqBoard::xqflip(pos, flip);

    if (type == PieceType::pawn && side == Side::black) {
        pos = 89 - pos;
    }
    return setupBoard_x(board, pos, type, side);
}

bool EgtbKey::setupBoard_twoStrongPieces(EgtbBoard& board, int attr, int key, Side side, FlipMode flip)
{
    auto pos0 = -1, pos1 = -1, pos2 = -1;
    PieceType type, second;
    switch (attr) {
        case EGTB_IDX_RR_HALF:
        case EGTB_IDX_RR_FULL:
            type = PieceType::rook;
            second = PieceType::rook;
            break;

        case EGTB_IDX_CC_HALF:
        case EGTB_IDX_CC_FULL:
            type = PieceType::cannon;
            second = PieceType::cannon;
            break;

        case EGTB_IDX_NN_HALF:
        case EGTB_IDX_NN_FULL:
            type = PieceType::horse;
            second = PieceType::horse;
            break;

        case EGTB_IDX_PP_HALF:
        case EGTB_IDX_PP_FULL:
        case EGTB_IDX_PPP_HALF:
        case EGTB_IDX_PPP_FULL:
            type = PieceType::pawn;
            second = PieceType::pawn;
            break;

        default:
            second = type = PieceType::empty;
            break;
    }

    switch (attr) {
        case EGTB_IDX_RR_HALF:
        case EGTB_IDX_CC_HALF:
        case EGTB_IDX_NN_HALF: {
            auto x = tbkey_xx_half[key];
            pos0 = x >> 8;
            pos1 = x & 0xff;
            break;
        }

        case EGTB_IDX_RR_FULL:
        case EGTB_IDX_CC_FULL:
        case EGTB_IDX_NN_FULL: {
            assert(key >= 0 && key < EGTB_SIZE_XX);
            auto x = tbkey_xx_full[key];
            pos0 = x >> 8;
            pos1 = x & 0xff;
            break;
        }

        case EGTB_IDX_PP_HALF: {
            auto x = tbkey_pp[key];
            pos0 = x >> 8;
            pos1 = x & 0xff;

            if (side == Side::black) {
                pos0 = 89 - pos0;
                pos1 = 89 - pos1;
            }
            break;
        }

        case EGTB_IDX_PP_FULL: {
            auto x = tbkey_pp_full[key];
            pos0 = x >> 8;
            pos1 = x & 0xff;
            if (side == Side::black) {
                pos0 = 89 - pos0;
                pos1 = 89 - pos1;
            }
            assert(pos0 < pos1 && pos0 >= 0 && pos0 < 90 && pos1 >= 0 && pos1 < 90);
            break;
        }

        case EGTB_IDX_PPP_HALF: {
            auto ppp = pppKeyToPos[key];
            pos0 = ppp & 0xff;
            pos1 = (ppp >> 8) & 0xff;
            pos2 = (ppp >> 16) & 0xff;
            pos2 = XqBoard::xqflip(pos2, flip);
            if (side == Side::black) {
                pos0 = 89 - pos0;
                pos1 = 89 - pos1;
                pos2 = 89 - pos2;
            }
            break;
        }

        default: {
            auto idx0 = key / EGTB_SIZE_X;
            pos0 = halfBoard_IdxToPos[idx0];
            pos1 = key % EGTB_SIZE_X;

            if (pos0 == pos1) {
                return false;
            }
            break;
        }
    }

    assert(pos0 >= 0 && pos0 < pos1 && pos1 < 90);

    pos0 = XqBoard::xqflip(pos0, flip);
    pos1 = XqBoard::xqflip(pos1, flip);

    if (!setupBoard_x(board, pos0, type, side) || !setupBoard_x(board, pos1, second, side)) {
        return false;
    }

    return pos2 < 0 || setupBoard_x(board, pos2, PieceType::pawn, side);
}

#endif /// _FELICITY_XQ_
