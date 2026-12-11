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

#include <string>
#include <vector>
#include <algorithm>
#include <thread>
#include <cstring>

#include "fegtb.h"

/// for compression
#include "3rdparty/lzma/7zTypes.h"
#include "3rdparty/lzma/LzmaDec.h"


/*
 * Library functions
 */

namespace fegtb {

    bool egtbVerbose = false;

    std::string getFileName(const std::string& path)
    {
        auto pos = path.find_last_of("/\\");
        std::string str = pos != std::string::npos ? path.substr(pos + 1) : path;
        pos = str.find_last_of(".");
        if (pos != std::string::npos) {
            str = str.substr(0, pos);
        }
        return str;
    }

    std::string getVersion()
    {
        char buf[10];
        snprintf(buf, sizeof(buf), "%d.%02d", EGTB_VERSION >> 8, EGTB_VERSION & 0xff);
        return buf;
    }


    /// Directory listing comes from the core (base/fileutil.cpp) rather than a private copy
    std::vector<std::string> listdir(std::string dirname)
    {
        return banksia::listdir(dirname);
    }

    static void* _allocForLzma(ISzAllocPtr, size_t size)
    {
        return malloc(size);
    }
    static void _freeForLzma(ISzAllocPtr, void* addr)
    {
        free(addr);
    }
    static ISzAlloc _szAllocForLzma = { _allocForLzma, _freeForLzma };

    /// lc/lp/pb, then the dictionary size (16 MB) of the encoder, little endian
    int decompress(char* dst, int uncompresslen, const char* src, int slen, int lzmaProps)
    {
        const Byte lzmaPropData[5] = { static_cast<Byte>(lzmaProps), 0, 0, 0, 1 };
        SizeT srcLen = slen, dstLen = uncompresslen;
        ELzmaStatus lzmaStatus;

        SRes res = LzmaDecode((Byte*)dst, &dstLen, (const Byte*)src, &srcLen, lzmaPropData, LZMA_PROPS_SIZE,
                              LZMA_FINISH_ANY, &lzmaStatus, &_szAllocForLzma);
        return res == SZ_OK ? (int)dstLen : -1;
    }

    int egtbLoadThreads = 1;

    /// The blocks of [from, to) (block i holds bytes i * blocksize.. of dest). Block sizes come from
    /// the table: its items are the END offsets of the blocks in src. True if every block decodes to
    /// exactly its size; only well-formed data is decoded here, broken data goes to the serial loop
    static bool decompressBlockRange(int from, int to, int blocksize, const u8* blocktable, int blockTableItemSize,
                                     char* dest, i64 uncompressedlen, const char* src, i64 slen, int lzmaProps)
    {
        i64 prevEnd = from == 0 ? 0 : EgtbFile::getBlockTableItem(blocktable, blockTableItemSize, from - 1);
        for (auto i = from; i < to; i++) {
            auto uncompressed = false;
            auto blockEnd = EgtbFile::getBlockTableItem(blocktable, blockTableItemSize, i, &uncompressed);
            auto blocksz = blockEnd - prevEnd;
            auto s = src + prevEnd;
            prevEnd = blockEnd;

            auto ofs = (i64)i * blocksize;
            auto left = uncompressedlen - ofs;
            if (blocksz <= 0 || blockEnd > slen || left <= 0) {
                return false;
            }
            auto curBlockSize = (int)std::min<i64>(left, (i64)blocksize);
            if (uncompressed) {
                if (blocksz != curBlockSize) {
                    return false;
                }
                memcpy(dest + ofs, s, blocksz);
            } else if (decompress(dest + ofs, curBlockSize, s, (int)blocksz, lzmaProps) != curBlockSize) {
                return false;
            }
        }
        return true;
    }

    i64 decompressAllBlocks(int blocksize, int blocknum, const u8* blocktable, int blockTableItemSize,
                            char* dest, i64 uncompressedlen, const char* src, i64 slen, int lzmaProps)
    {
        assert(blockTableItemSize == 4 || blockTableItemSize == 5);

        /// Several threads, each a run of whole blocks (egtbLoadThreads). Every block has its own
        /// place in dest (i * blocksize), so the threads never touch the same bytes and the result
        /// is the one of the loop below. Anything unusual (a short or broken block) is left to that
        /// loop, which then decides as it always did
        if (egtbLoadThreads > 1 && blocknum >= 64 && (i64)blocknum * blocksize >= uncompressedlen) {
            auto n = std::min(egtbLoadThreads, blocknum / 16);
            std::vector<std::thread> threads;
            std::vector<char> ok(n, 0);
            for (auto t = 0; t < n; t++) {
                auto from = (int)((i64)blocknum * t / n), to = (int)((i64)blocknum * (t + 1) / n);
                threads.emplace_back([=, &ok]() {
                    ok[t] = decompressBlockRange(from, to, blocksize, blocktable, blockTableItemSize,
                                                 dest, uncompressedlen, src, slen, lzmaProps);
                });
            }
            for (auto&& th : threads) {
                th.join();
            }
            if (std::all_of(ok.begin(), ok.end(), [](char c) { return c != 0; })) {
                return uncompressedlen;
            }
        }

        auto* s = src;
        auto p = dest;

        i64 prevEnd = 0;
        for (auto i = 0; i < blocknum; i++) {
            auto uncompressed = false;
            auto blockEnd = EgtbFile::getBlockTableItem(blocktable, blockTableItemSize, i, &uncompressed);
            auto blocksz = blockEnd - prevEnd;
            prevEnd = blockEnd;

            auto left = uncompressedlen - (i64)(p - dest);
            if (blocksz <= 0 || blockEnd > slen || left <= 0) {
                return -1;
            }
            auto curBlockSize = (int)std::min<i64>(left, (i64)blocksize);

            if (uncompressed) {
                if (blocksz > curBlockSize) {
                    return -1;
                }
                memcpy(p, s, blocksz);
                p += blocksz;
            } else {
                auto originSz = decompress((char*)p, curBlockSize, s, (int)blocksz, lzmaProps);
                if (originSz != curBlockSize) {
                    return -1;
                }
                p += originSz;
            }
            s += blocksz;
        }

        return (i64)(p - dest);
    }
}
