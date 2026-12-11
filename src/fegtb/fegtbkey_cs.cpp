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

#include <mutex>

#include "fegtb.h"
#include "fegtbkey.h"
#include "base/comm.h"

using namespace fegtb;
using namespace banksia;


#ifdef _FELICITY_CHESS_

namespace fegtb {

};


/// Flip board into 1/8
// clang-format off
static const int tb_flipMode[64] = {
    0, 0, 0, 0, 1, 1, 1, 1,
    3, 0, 0, 0, 1, 1, 1, 7,
    3, 3, 0, 0, 1, 1, 7, 7,
    3, 3, 3, 0, 1, 7, 7, 7,
    5, 5, 5, 2, 6, 4, 4, 4,
    5, 5, 2, 2, 6, 6, 4, 4,
    5, 2, 2, 2, 6, 6, 6, 4,
    2, 2, 2, 2, 6, 6, 6, 6
};
// clang-format on

static int *tb_xx, *tb_xxx, *tb_xxxx;
static int *tb_pp, *tb_ppp, *tb_pppp;

#if _LARGE_CHESS_
static i64* tb_xxxxx;
static i64 *tb_ppppp, *tb_pppppp;
#endif

static const int tb_kIdxToPos[10] = { 0, 1, 2, 3, 9, 10, 11, 18, 19, 27 };


static void createFastTables();

/// Builds the key tables. Safe to call more than once and from several threads: a host may call it
/// itself (the generator and Banksia GUI do) and EgtbDb calls it too, since probing without it
/// returns wrong scores.
void EgtbKey::initOnce()
{
    static std::once_flag flag;
    std::call_once(flag, []() {
        createKingKeys();
        createXXKeys();
        createFastTables();
    });
}


std::unordered_map<int, int>& EgtbKey::tb_kk_2_map() { static std::unordered_map<int, int> m; return m; }
std::unordered_map<int, int>& EgtbKey::tb_kk_2_key_map() { static std::unordered_map<int, int> m; return m; }
std::unordered_map<int, int>& EgtbKey::tb_kk_8_map() { static std::unordered_map<int, int> m; return m; }
std::unordered_map<int, int>& EgtbKey::tb_kk_8_key_map() { static std::unordered_map<int, int> m; return m; }

void EgtbKey::createKingKeys()
{
    assert(tb_kk_8_map().empty());
    auto x = 0;

    for (size_t i = 0; i < sizeof(tb_kIdxToPos) / sizeof(int); i++) {
        auto k0 = tb_kIdxToPos[i]; /// white King
        auto r0 = banksia::BoardCore::getRow(k0), f0 = banksia::BoardCore::getColumn(k0);
        for (auto k1 = 0; k1 < 64; k1++) { /// black King
            if (k0 == k1
                || (abs(banksia::BoardCore::getRow(k1) - r0) <= 1
                    && abs(banksia::BoardCore::getColumn(k1) - f0) <= 1) /// can capture other King
                || (r0 == f0 && banksia::BoardCore::getRow(k1) > banksia::BoardCore::getColumn(k1))) {
                continue;
            }

            auto kk = k0 << 8 | k1;
            tb_kk_8_map()[kk] = x;
            tb_kk_8_key_map()[x] = kk;
            x++;
        }
    }
    assert(x == EGTB_SIZE_KK8);
    assert(tb_kk_8_map().size() == EGTB_SIZE_KK8);
    assert(tb_kk_8_map().size() == tb_kk_8_key_map().size());

    x = 0;

    for (auto k0 = 0; k0 < 64; k0++) {
        auto f0 = banksia::BoardCore::getColumn(k0);
        if (f0 > 3) {
            continue;
        }
        auto r0 = banksia::BoardCore::getRow(k0);

        for (auto k1 = 0; k1 < 64; k1++) {
            if (k0 == k1
                || (abs(banksia::BoardCore::getRow(k1) - r0) <= 1
                    && abs(banksia::BoardCore::getColumn(k1) - f0) <= 1)) {
                continue;
            }

            auto kk = k0 << 8 | k1;
            tb_kk_2_map()[kk] = x;
            tb_kk_2_key_map()[x] = kk;
            x++;
        }
    }
    assert(x == EGTB_SIZE_KK2);
    assert(tb_kk_2_map().size() == EGTB_SIZE_KK2);
    assert(tb_kk_2_map().size() == tb_kk_2_key_map().size());
}

void EgtbKey::createXXKeys()
{
    tb_xx = new int[EGTB_SIZE_XX];
    tb_xxx = new int[EGTB_SIZE_XXX];
    tb_xxxx = new int[EGTB_SIZE_XXXX];

    i64 k0 = 0, k1 = 0, k2 = 0;

#if _LARGE_CHESS_
    tb_xxxxx = new int[EGTB_SIZE_XXXXX];
    i64 k3 = 0;
#endif


    for (auto i0 = 0; i0 < 64; i0++) {
        for (auto i1 = i0 + 1; i1 < 64; i1++) {
            tb_xx[k0++] = i0 << 8 | i1;
            for (auto i2 = i1 + 1; i2 < 64; i2++) {
                tb_xxx[k1++] = i0 << 16 | i1 << 8 | i2;
                for (auto i3 = i2 + 1; i3 < 64; i3++) {
                    tb_xxxx[k2++] = i0 << 24 | i1 << 16 | i2 << 8 | i3;
#if _LARGE_CHESS_
                    for (auto i4 = i3 + 1; i4 < 64; i4++) {
                        tb_xxxxx[k3++] = i0 << 32 | i1 << 24 | i2 << 16 | i3 << 8 | i4;
                    }
#endif
                }
            }
        }
    }

    /// Pawns
    tb_pp = new int[EGTB_SIZE_PP];
    tb_ppp = new int[EGTB_SIZE_PPP];
    tb_pppp = new int[EGTB_SIZE_PPPP];

#if _LARGE_CHESS_
    k3 = 0;
#endif

    k0 = k1 = k2 = 0;

    for (auto i0 = 8; i0 < 56; i0++) {
        for (auto i1 = i0 + 1; i1 < 56; i1++) {
            tb_pp[k0++] = i0 << 8 | i1;
            for (auto i2 = i1 + 1; i2 < 56; i2++) {
                tb_ppp[k1++] = i0 << 16 | i1 << 8 | i2;
                for (auto i3 = i2 + 1; i3 < 56; i3++) {
                    tb_pppp[k2++] = i0 << 24 | i1 << 16 | i2 << 8 | i3;
#if _LARGE_CHESS_
                    for (auto i4 = i3 + 1; i4 < 56; i4++) {
                        tb_ppppp[k3++] = i0 << 32 | i1 << 24 | i2 << 16 | i3 << 8 | i4;
                        for (auto i5 = i4 + 1; i5 < 56; i5++) {
                            tb_ppppp[k4++] = i0 << 40 | i1 << 32 | i2 << 24 | i3 << 16 | i4 << 8 | i5;
                        }
                    }
#endif
                }
            }
        }
    }
}

int EgtbKey::getKey_x(int pos0)
{
    return pos0;
}

int EgtbKey::getKey_xx(int pos0, int pos1)
{
    auto p0 = std::min(pos0, pos1);
    auto p1 = std::max(pos0, pos1);

    auto x = p0 << 8 | p1;

    return bSearch(tb_xx, EGTB_SIZE_XX, x);
}

int EgtbKey::getKey_xxx(int pos0, int pos1, int pos2)
{
    int p[3] = { pos0, pos1, pos2 };
    sort_tbkeys(p, 3);

    auto x = p[0] << 16 | p[1] << 8 | p[2];
    return bSearch(tb_xxx, EGTB_SIZE_XXX, x);
}

int EgtbKey::getKey_xxxx(int pos0, int pos1, int pos2, int pos3)
{
    int p[4] = { pos0, pos1, pos2, pos3 };
    sort_tbkeys(p, 4);

    auto x = p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
    return bSearch(tb_xxxx, EGTB_SIZE_XXXX, x);
}


int EgtbKey::getKey_p(int pos0)
{
    assert(pos0 >= 8 && pos0 < 56);
    return pos0 - 8;
}

int EgtbKey::getKey_pp(int pos0, int pos1)
{
    auto p0 = std::min(pos0, pos1);
    auto p1 = std::max(pos0, pos1);

    auto x = p0 << 8 | p1;
    return bSearch(tb_pp, EGTB_SIZE_PP, x);
}

int EgtbKey::getKey_ppp(int pos0, int pos1, int pos2)
{
    int p[3] = { pos0, pos1, pos2 };
    sort_tbkeys(p, 3);
    auto x = p[0] << 16 | p[1] << 8 | p[2];
    return bSearch(tb_ppp, EGTB_SIZE_PPP, x);
}

int EgtbKey::getKey_pppp(int pos0, int pos1, int pos2, int pos3)
{
    int p[4] = { pos0, pos1, pos2, pos3 };
    sort_tbkeys(p, 4);

    auto x = p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
    return bSearch(tb_pppp, EGTB_SIZE_PPPP, x);
}

int EgtbKey::setupBoard_x(BoardCore& board, int key, PieceType type, Side side) const
{
    if (type == PieceType::pawn) {
        key += 8;
    }

    if (!board.isEmpty(key)) {
        return -1;
    }

    auto piece = Piece(static_cast<int>(type), side);
    board.setPiece(key, piece);
    return key;
}

std::vector<int> EgtbKey::setupBoard_xx(BoardCore& board, int key, PieceType type, Side side) const
{
    int xx;

    if (type != PieceType::pawn) {
        xx = tb_xx[key];
    } else {
        assert(key < EGTB_SIZE_PP);
        xx = tb_pp[key];
    }

    auto pos0 = xx >> 8, pos1 = xx & 0xff;

    if (!board.isEmpty(pos0) || !board.isEmpty(pos1)) {
        return std::vector<int>();
    }

    auto piece = Piece(static_cast<int>(type), side);
    board.setPiece(pos0, piece);
    board.setPiece(pos1, piece);
    return std::vector<int> { pos0, pos1 };
}

std::vector<int> EgtbKey::setupBoard_xxx(BoardCore& board, int key, PieceType type, Side side) const
{
    int xx;
    if (type != PieceType::pawn) {
        xx = tb_xxx[key];
    } else {
        assert(key >= 0 && key < EGTB_SIZE_PPP);
        xx = tb_ppp[key];
    }
    auto pos0 = xx >> 16, pos1 = (xx >> 8) & 0xff, pos2 = xx & 0xff;

    if (!board.isEmpty(pos0) || !board.isEmpty(pos1) || !board.isEmpty(pos2)) {
        return std::vector<int>();
    }

    auto piece = Piece(static_cast<int>(type), side);
    board.setPiece(pos0, piece);
    board.setPiece(pos1, piece);
    board.setPiece(pos2, piece);

    return std::vector<int> { pos0, pos1, pos2 };
}

std::vector<int> EgtbKey::setupBoard_xxxx(BoardCore& board, int key, PieceType type, Side side) const
{
    int xx;
    if (type != PieceType::pawn) {
        xx = tb_xxxx[key];
    } else {
        assert(key >= 0 && key < EGTB_SIZE_PPPP);
        xx = tb_pppp[key];
    }

    auto pos0 = xx >> 24, pos1 = (xx >> 16) & 0xff, pos2 = (xx >> 8) & 0xff, pos3 = xx & 0xff;

    if (!board.isEmpty(pos0) || !board.isEmpty(pos1) || !board.isEmpty(pos2) || !board.isEmpty(pos3)) {
        return std::vector<int>();
    }

    auto piece = Piece(static_cast<int>(type), side);
    board.setPiece(pos0, piece);
    board.setPiece(pos1, piece);
    board.setPiece(pos2, piece);
    board.setPiece(pos3, piece);

    return std::vector<int> { pos0, pos1, pos2, pos3 };
}

/// Tables of the fast key, giving by direct lookup the numbers of the kings' maps and of the
/// groups of 2-4 pieces in tb_xx..tb_pppp:
///   sqFlip[mode][pos]        ChessBoard::csFlip(pos, mode) for the 8 modes
///   kkKey2/kkKey8[k0<<6|k1]  the index of a pair of kings in tb_kk_2_map()/tb_kk_8_map(), -1 if none
///   combCum[set][r][v]       sum of C(n-1-u, r-1) for u < v (n = 64 pieces, 48 pawns): the rank of
///                            a sorted group in tb_xx..tb_pppp is a sum of differences of these
static u8 sqFlip[8][64];
static i16 kkKey2[64 * 64], kkKey8[64 * 64];
static int combCum[2][5][65];

static void createFastTables()
{
    for (auto m = 0; m < 8; m++) {
        for (auto pos = 0; pos < 64; pos++) {
            sqFlip[m][pos] = static_cast<u8>(ChessBoard::csFlip(pos, static_cast<FlipMode>(m)));
        }
    }

    for (auto i = 0; i < 64 * 64; i++) {
        kkKey2[i] = kkKey8[i] = -1;
    }
    for (auto&& it : EgtbKey::tb_kk_2_map()) {
        kkKey2[(it.first >> 8) << 6 | (it.first & 0xff)] = static_cast<i16>(it.second);
    }
    for (auto&& it : EgtbKey::tb_kk_8_map()) {
        kkKey8[(it.first >> 8) << 6 | (it.first & 0xff)] = static_cast<i16>(it.second);
    }

    for (auto set = 0; set < 2; set++) {
        auto n = set ? 48 : 64;
        for (auto r = 1; r <= 4; r++) {
            combCum[set][r][0] = 0;
            for (auto v = 0; v < 64; v++) {
                /// C(n-1-v, r-1), 0 when n-1-v < r-1
                i64 c = 0;
                auto m = n - 1 - v;
                if (m >= r - 1) {
                    c = 1;
                    for (auto j = 0; j < r - 1; j++) {
                        c = c * (m - j) / (j + 1);
                    }
                }
                combCum[set][r][v + 1] = combCum[set][r][v] + static_cast<int>(c);
            }
        }
    }

#ifndef NDEBUG
    /// the ranks must be the positions in the arrays the generator and setupBoard use
    for (auto set = 0; set < 2; set++) {
        auto base = set ? 8 : 0;
        const int* arrs[3] = { set ? tb_pp : tb_xx, set ? tb_ppp : tb_xxx, set ? tb_pppp : tb_xxxx };
        const int sizes[3] = { set ? EGTB_SIZE_PP : EGTB_SIZE_XX, set ? EGTB_SIZE_PPP : EGTB_SIZE_XXX,
                               set ? EGTB_SIZE_PPPP : EGTB_SIZE_XXXX };
        for (auto k = 2; k <= 4; k++) {
            for (auto i = 0; i < sizes[k - 2]; i++) {
                auto x = arrs[k - 2][i], r = 0, prev = 0;
                for (auto j = 0; j < k; j++) {
                    auto p = ((x >> (8 * (k - 1 - j))) & 0xff) - base;
                    r += combCum[set][k - j][p] - combCum[set][k - j][prev];
                    prev = p + 1;
                }
                assert(r == i);
            }
        }
    }
#endif
}

/// The rank of k sorted squares (0..n-1) in the lexicographic order of tb_xx..tb_pppp
static inline int combRank(const int (*cum)[65], const int* p, int k)
{
    auto r = 0, prev = 0;
    for (auto j = 0; j < k; j++) {
        r += cum[k - j][p[j]] - cum[k - j][prev];
        prev = p[j] + 1;
    }
    return r;
}

EgtbKeyRec EgtbKey::getKey(const EgtbBoard& board, const EgtbIdxRecord* egtbIdxRecord, u32 /*order*/)
{
    EgtbKeyRec rec;

    /// The squares of the pieces by side and type, in piece-list order, from one pass over the lists.
    /// At most 4 of a type per side are indexed
    int sq[2][8][4], cnt[2][8] = {};
    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 1; i < 16; i++) {
            auto pos = board.pieceList[sd][i];
            if (pos >= 0) {
                auto t = static_cast<int>(board.getPiece(pos).type);
                if (cnt[sd][t] < 4) {
                    sq[sd][t][cnt[sd][t]++] = pos;
                }
            }
        }
    }

    /// Check which side for left hand side (stronger side)
    {
        auto sd = W;
        for (auto i = QUEEN; i <= PAWNSTD; i++) {
            if (cnt[0][i] != cnt[1][i]) {
                if (cnt[W][i] < cnt[B][i]) {
                    sd = B;
                }
                break;
            }
        }
        rec.flipSide = sd == B;
    }

    auto flipMode = FlipMode::none;

    /// Calculate key
    i64 key = 0;
    int placed[16], placedCnt = 0;

    for (auto i = 0;; i++) {
        auto attr = egtbIdxRecord[i].idx;
        if (attr == EGTB_IDX_NONE) {
            break;
        }
        auto mul = egtbIdxRecord[i].mult;
        assert(mul > 0);
        auto side = egtbIdxRecord[i].side;
        assert(side == Side::white || side == Side::black);
        if (rec.flipSide) {
            side = banksia::BoardCore::getXSide(side);
        }
        const auto sd = static_cast<int>(side);
        auto xsd = 1 - sd;

        switch (attr) {
            case EGTB_IDX_KK_2:
            case EGTB_IDX_KK_8: {
                assert(flipMode == FlipMode::none);
                auto pos0 = board.pieceList[sd][0];
                auto pos1 = board.pieceList[xsd][0];
                assert(pos0 >= 0 && pos1 >= 0);

                if (rec.flipSide) {
                    pos0 = sqFlip[static_cast<int>(FlipMode::vertical)][pos0];
                    pos1 = sqFlip[static_cast<int>(FlipMode::vertical)][pos1];
                    flipMode = FlipMode::vertical;
                }

                int subKey;
                if (attr == EGTB_IDX_KK_2) {
                    if (pos0 % 8 > 3) {
                        pos0 = sqFlip[static_cast<int>(FlipMode::horizontal)][pos0];
                        pos1 = sqFlip[static_cast<int>(FlipMode::horizontal)][pos1];
                        flipMode = banksia::BoardCore::flip(flipMode, FlipMode::horizontal);
                    }
                    subKey = kkKey2[pos0 << 6 | pos1];
                } else {
                    if (auto flip = tb_flipMode[pos0]) {
                        pos0 = sqFlip[flip][pos0];
                        pos1 = sqFlip[flip][pos1];
                        flipMode = banksia::BoardCore::flip(flipMode, static_cast<FlipMode>(flip));
                    }

                    if (pos0 / 8 == pos0 % 8 && pos1 / 8 > pos1 % 8) {
                        pos1 = sqFlip[static_cast<int>(FlipMode::flipVH)][pos1];
                        flipMode = banksia::BoardCore::flip(flipMode, FlipMode::flipVH);
                    }
                    subKey = kkKey8[pos0 << 6 | pos1];
                }

                /// kings next to each other have no index
                if (subKey < 0) {
                    rec.key = -1;
                    return rec;
                }

                placed[placedCnt++] = pos0;
                placed[placedCnt++] = pos1;
                key += subKey * mul;
                break;
            }

            case EGTB_IDX_Q:
            case EGTB_IDX_R:
            case EGTB_IDX_B:
            case EGTB_IDX_N:
            case EGTB_IDX_P: {
                auto type = attr - EGTB_IDX_Q + QUEEN;
                if (cnt[sd][type] == 0) {
                    break;
                }
                int pos = sqFlip[static_cast<int>(flipMode)][sq[sd][type][0]];

                int subKey;
                if (type != PAWNSTD) {
                    subKey = pos;
                    for (auto j = 0; j < placedCnt; j++) {
                        subKey -= placed[j] < pos;
                    }
                    assert(egtbIdxRecord[i].factor == 64 - placedCnt);
                    assert(subKey >= 0 && subKey < egtbIdxRecord[i].factor);
                } else {
                    subKey = EgtbKey::getKey_p(pos);
                }
                placed[placedCnt++] = pos;
                key += subKey * mul;
                break;
            }

            default: {
                int n, type;
                if (attr >= EGTB_IDX_QQ && attr <= EGTB_IDX_PP) {
                    n = 2;
                    type = attr - EGTB_IDX_QQ + QUEEN;
                } else if (attr >= EGTB_IDX_QQQ && attr <= EGTB_IDX_PPP) {
                    n = 3;
                    type = attr - EGTB_IDX_QQQ + QUEEN;
                } else if (attr >= EGTB_IDX_QQQQ && attr <= EGTB_IDX_PPPP) {
                    n = 4;
                    type = attr - EGTB_IDX_QQQQ + QUEEN;
                } else {
                    assert(false);
                    break;
                }
                if (cnt[sd][type] < n) {
                    break;
                }

                /// flipped, then insertion-sorted (2-4 elements)
                auto base = type == PAWNSTD ? 8 : 0;
                int p[4];
                for (auto j = 0; j < n; j++) {
                    int v = sqFlip[static_cast<int>(flipMode)][sq[sd][type][j]];
                    placed[placedCnt++] = v;
                    v -= base;
                    auto k = j;
                    for (; k > 0 && p[k - 1] > v; k--) {
                        p[k] = p[k - 1];
                    }
                    p[k] = v;
                }

                key += combRank(combCum[type == PAWNSTD ? 1 : 0], p, n) * mul;
                break;
            }
        }
        assert(key >= 0);
    }

    assert(key >= 0);
    rec.key = key;

    return rec;
}

#endif /// _FELICITY_CHESS_
