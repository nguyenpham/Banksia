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

#ifndef FEGTB_FEGTBFILE_H
#define FEGTB_FEGTBFILE_H

#include <assert.h>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <list>
#include <memory>
#include <mutex>
#include <vector>

#include "fegtb.h"
#include "fegtbio.h"


namespace fegtb {

    const int EGTB_HEADER_SIZE = 128;
    const int EGTB_ID_MAIN = 556682;

    const int EGTB_ID_MAIN2 = 556683;

    const int EGTB_PROP_SIDE_BLACK = (1 << 0);
    const int EGTB_PROP_SIDE_WHITE = (1 << 1);

    const int EGTB_PROP_COMPRESSED = (1 << 2);
    const int EGTB_PROP_2BYTES = (1 << 3);

    const int EGTB_PROP_LARGE_COMPRESSTABLE_B = (1 << 4);
    const int EGTB_PROP_LARGE_COMPRESSTABLE_W = (1 << 5);

    const int EGTB_PROP_COMPRESS_OPTIMIZED = (1 << 8);
    const int EGTB_PROP_NEW = (1 << 9);


    const int EGTB_SIZE_COMPRESS_BLOCK = 4 * 1024;

    /// Set when the cells of illegal positions hold any value (chosen to compress well) instead of
    /// TB_ILLEGAL: the prober tells an illegal position by the board, the side not to move in check
    const int EGTB_PROP_ILLEGAL_DONTCARE = (1 << 10);

    /// One-side cut with rebuild exceptions (Felicity EGTB docs/RebuildExceptions.md): the file holds one side; the other
    /// side's scores are rebuilt by a one-ply search (EgtbDb::getScoreOnePly), and the positions where that
    /// rebuild is not the true value (xiangqi: positions inside a perpetual cycle, which their children cannot
    /// tell from positions leading into it) are listed in a table at the END of the file, after the compressed
    /// data. A prober without this bit ignores the table (the data's place comes from the block table, not
    /// from the file size) and gives the rebuilt values
    const int EGTB_PROP_REBUILD_EXCEPTIONS = (1 << 11);

    /// The table: payload, then a trailer of EGTB_EXCEPTIONS_TRAILER bytes, little endian:
    ///   u32 magic EGTB_EXCEPTIONS_MAGIC ("FXEX"), u32 version 1, u64 count, u64 payload bytes,
    ///   u8 LZMA props byte (lc/lp/pb), u8 the rebuilt side (0 black, 1 white), 6 bytes 0.
    /// The payload is LZMA (the props byte above) of `count` u64 words, delta coded: word i is
    /// e[i] - e[i-1] (e[-1] = 0), e = key << 16 | (u16)score, sorted by key (keys of the file's index, in its order)
    const u32 EGTB_EXCEPTIONS_MAGIC = 0x58455846;
    const int EGTB_EXCEPTIONS_TRAILER = 32;

    /// Chess: the order of the piece groups in the index, in EgtbFileHeader::order.
    /// 0 is the order of the name. Otherwise bit 15 is set and bits 3j..3j+2 hold, for place j after
    /// the king pair, the place of that group in the name (groups only, kings not counted)
    inline int chessOrderGroup(int order, int j) { return (order >> (3 * j)) & 7; }
    inline bool isChessOrderValid(int order, int groupCnt)
    {
        if (!(order & 0x8000) || groupCnt < 1 || groupCnt > 5 || (order & 0x7fff) >> (3 * groupCnt)) {
            return false;
        }
        auto seen = 0;
        for (auto j = 0; j < groupCnt; j++) {
            auto g = chessOrderGroup(order, j);
            if (g >= groupCnt || (seen >> g) & 1) {
                return false;
            }
            seen |= 1 << g;
        }
        return true;
    }

    /// Memory per side that EgtbFile may spend on decompressed blocks when it does not hold the
    /// whole endgame (EgtbMemMode::tiny). Decoding a block costs about 60 us (LZMA), so a probe
    /// that finds its block here is far cheaper; the cache pays for probes that stay in an area or
    /// come back to it. 256 KB per side is 64 blocks of a 1-byte endgame, and slots are allocated
    /// only for the endgames actually probed. EgtbFile::setBlockCacheBytes() changes it - give a
    /// host that probes heavily more, or 0 to keep a single block as before.
    const int EGTB_BLOCK_CACHE_BYTES = 1024 * 1024;

    /// ...and how much all endgames together may spend on it. An endgame whose blocks all fit is
    /// then as fast as loading it whole, without paying that memory for endgames nobody probes;
    /// the cap keeps a database of hundreds of endgames from adding up. When it is used up, the
    /// endgames probed later keep a single block.
    const i64 EGTB_BLOCK_CACHE_BUDGET = 64LL * 1024 * 1024;

    /// Slots (decoded blocks) every side probed from many threads gets even when the budget above is used
    /// up (EgtbFile::getScoreTiny), so threads wait only when they need the same block: 256 x 4 KB = 1 MB a side
    const i64 EGTB_FAST_MIN_SLOTS = 256;

    /// Data files kept open at once (EgtbFile::setMaxOpenFiles): well under the 512 streams of the
    /// Windows C runtime and the 256 descriptors macOS gives an app, leaving room for the host's own
    const int EGTB_MAX_OPEN_FILES = 128;
    const int EGTB_SMART_MODE_THRESHOLD = 120L * 1024 * 1024L;


    class EgtbIdxRecord
    {
    public:
        EgtbIdx idx;
        i64 mult;
        banksia::Side side;
        i64 factor;
    };


    class EgtbFileHeader
    {
    private:
        //*********** HEADER DATA, total size should >= EGTB_HEADER_SIZE
        u32 signature;
        u32 property;
        u8 dtm_max;
        u8 blockLog;   /// log2 of the bytes per compressed block, 0 = EGTB_SIZE_COMPRESS_BLOCK
        u8 lzmaProps;  /// 1 + the LZMA lc/lp/pb byte of the blocks, 0 = EGTB_LZMA_PROPS
        [[maybe_unused]] u8 notused[11];

        u16 order;

        char name[20], copyright[COPYRIGHT_BUFSZ];
        /// with the first 8 bytes of `reserver`: the 128-bit checksum of fegtbchecksum.h, zero = none
        [[maybe_unused]] i64 checksum;
        [[maybe_unused]] char reserver[80];
        //*********** END OF HEADER DATA **********

    public:
        void reset()
        {
            memset(&signature, 0, headerSize());
            signature = EGTB_ID_MAIN;
        }

        char* getData() { return (char*)&signature; }
        void resetSignature() { signature = EGTB_ID_MAIN; }
        u32 getSignature() const { return signature; }
        void setSignature(u32 sig) { signature = sig; }

        std::string getCopyright() const
        {
            return std::string(copyright, strnlen(copyright, sizeof(copyright)));
        }

        bool fromBuffer(const char* buffer)
        {
            memcpy(&signature, buffer, EGTB_HEADER_SIZE);
            return isValid();
        }

        bool isValid() const { return signature == EGTB_ID_MAIN || signature == EGTB_ID_MAIN2; }

        bool isSide(banksia::Side side) const
        {
            auto bit = side == banksia::Side::black ? EGTB_PROP_SIDE_BLACK : EGTB_PROP_SIDE_WHITE;
            return property & bit;
        }

        void addSide(banksia::Side side)
        {
            auto bit = side == banksia::Side::black ? EGTB_PROP_SIDE_BLACK : EGTB_PROP_SIDE_WHITE;
            property |= bit;
        }

        void setOnlySide(banksia::Side side)
        {
            auto bit = side == banksia::Side::black ? EGTB_PROP_SIDE_BLACK : EGTB_PROP_SIDE_WHITE;

            property &= ~(EGTB_PROP_SIDE_BLACK | EGTB_PROP_SIDE_WHITE);
            property |= bit;
        }

        int headerSize() const { return EGTB_HEADER_SIZE; }

        /// where fegtbchecksum.h keeps the checksum: the persisted header ends 16 bytes after it
        static void checkLayout()
        {
            static_assert(offsetof(EgtbFileHeader, checksum) == 112 && offsetof(EgtbFileHeader, reserver) == 120);
        }

        int getProperty() const { return property; }
        void setProperty(int prop) { property = prop; }
        void addProperty(int prop) { property |= prop; }

        /// Must not be virtual: the header is copied from/to files starting at its first data member
        int getOrder() const { return order; }
        void setOrder(int ord) { order = ord; }

        std::string getName() const { return std::string(name, strnlen(name, sizeof(name))); }
        int getDtm_max() const { return dtm_max; }
        void setDtm_max(int m) { dtm_max = m; }

        int getCompressBlockSize() const { return blockLog ? 1 << blockLog : EGTB_SIZE_COMPRESS_BLOCK; }
        int getBlockLog() const { return blockLog; }
        void setBlockLog(int v) { blockLog = static_cast<u8>(v); }
        /// lc/lp/pb as one byte, (pb * 5 + lp) * 9 + lc, 0..224; 0 is a valid value, hence the + 1
        int getLzmaProps() const { return lzmaProps ? lzmaProps - 1 : EGTB_LZMA_PROPS; }
        void setLzmaProps(int v) { lzmaProps = static_cast<u8>(v == EGTB_LZMA_PROPS ? 0 : v + 1); }

#ifdef _WIN32
        void setName(const std::string& s) { strncpy_s(name, sizeof(name), s.c_str(), _TRUNCATE); }
        void setCopyright(const std::string& s)
        {
            strncpy_s(copyright, sizeof(copyright), s.c_str(), _TRUNCATE);
        }
#else
        /// always keep a terminating zero
        void setName(const std::string& s)
        {
            memset(name, 0, sizeof(name));
            strncpy(name, s.c_str(), sizeof(name) - 1);
        }
        void setCopyright(const std::string& s)
        {
            memset(copyright, 0, sizeof(copyright));
            strncpy(copyright, s.c_str(), sizeof(copyright) - 1);
        }
#endif
    };


    /*
 * EgtbFile
 */
    class EgtbFile
    {
    public:
        EgtbFile(const std::string& name = "", int order = 0);
        virtual ~EgtbFile();

        /// Buffers are owned by raw pointers, copying would free them twice
        EgtbFile(const EgtbFile&) = delete;
        EgtbFile& operator=(const EgtbFile&) = delete;

        static EgtbType getExtensionType(const std::string& path);
        EgtbType getEgtbType() const { return egtbType; }

        void setPath(const std::string& path, banksia::Side side);
        std::string getPath(banksia::Side side) const;

        std::string getName() const { return egtbName; }

        virtual void removeBuffers();
        static u64 computeSize(const std::string& name);

        virtual int getCompressBlockSize() const
        {
            return header ? header->getCompressBlockSize() : EGTB_SIZE_COMPRESS_BLOCK;
        }

        virtual int getCompresseBlockCount() const
        {
            auto sz = getSize();
            if (isTwoBytes()) sz += sz;
            return (int)((sz + getCompressBlockSize() - 1) / getCompressBlockSize());
        }

        bool isCompressed() const { return header->getProperty() & EGTB_PROP_COMPRESSED; }

        /// the cells of illegal positions are not TB_ILLEGAL: only a probe by board can tell them
        bool isIllegalDontCare() const
        {
            return header && (header->getProperty() & EGTB_PROP_ILLEGAL_DONTCARE) != 0;
        }

        i64 setupIdxComputing(const std::string& name, int order);

        i64 getSize() const { return size; }
        EgtbLoadStatus getLoadStatus() const { return loadStatus; }
        EgtbFileHeader* getHeader() { return header; }
        const EgtbFileHeader* getHeader() const { return header; }
        bool isBothArmed() const { return bothArmed; }
        u32 getMaterialsign() const { return materialsign; }

        static u64 parseAttr(const std::string& name, EgtbIdxRecord* egtbIdxRecordArray, int* pieceCount,
                             u16 order);


        virtual void checkToLoadHeaderAndTables(banksia::Side side);
        virtual bool forceLoadHeaderAndTable(banksia::Side side);

        static const char* egtbFileExtensions[];

        /// Memory for decompressed blocks in the modes that do not hold the whole endgame: per side
        /// of one endgame, and for all endgames together. 0 keeps one block per side, as before.
        /// Both apply to caches created afterwards, so set them before probing.
        static void setBlockCacheBytes(int bytesPerSide);
        static int getBlockCacheBytes();
        static void setBlockCacheBudget(i64 bytes);
        static i64 getBlockCacheBudget();
        static i64 getBlockCacheUsed();

        /// Data files kept open at once, over all endgames (EGTB_MAX_OPEN_FILES by default, at
        /// least 2); the ones not used for longest are closed past it
        static void setMaxOpenFiles(int n);
        static int getMaxOpenFiles();
        static int getOpenFileCount();

        int getScore(i64 idx, banksia::Side side, bool useLock = true);
        /// the stored value: EGTB_SCORE_DRAW_120 (xiangqi) as it is, not read as a draw
        int getScoreRaw(i64 idx, banksia::Side side, bool useLock = true);
#ifdef _FELICITY_XQ_
        /// getScore() gives EGTB_SCORE_DRAW_120 as stored instead of EGTB_SCORE_DRAW
        static bool keepDraw120;
#endif
        int getScore(const EgtbBoard& board, banksia::Side side, bool useLock = true);

        bool preload(const std::string& _path, EgtbMemMode memMode, EgtbLoadMode loadMode);
        bool loadHeaderAndTable(const std::string& path);
        void merge(EgtbFile& otherEgtbFile);


        bool isDataReady(i64 pos, banksia::Side side) const
        {
            int sd = static_cast<int>(side);
            return pos >= startpos[sd] && pos < endpos[sd] && pBuf[sd];
        }

        bool setupBoard(EgtbBoard& board, i64 idx, banksia::FlipMode flip, banksia::Side firstSide) const;

        bool showBoard(const std::string& msg, i64 idx, banksia::Side side = banksia::Side::white,
                       banksia::FlipMode flipMode = banksia::FlipMode::none) const;

        virtual EgtbKeyRec getIdx(const EgtbBoard& board) const;

        int getAttackerCount() const { return attackerCount; }

        EgtbMemMode getMemMode() const { return memMode; }

        /// Hold the whole endgame from the next probe on (EgtbMemMode::all): the buffers are freed
        /// and the endgame is read again, whole, when it is probed next. Probes of a whole endgame
        /// take no lock, those of a tiny one take its side lock for every probe. The generator uses
        /// it for its big sub-endgames when memory allows. Not while other threads probe this endgame.
        void holdWhole()
        {
            if (memMode != EgtbMemMode::all) {
                removeBuffers();
                memMode = EgtbMemMode::all;
            }
        }

        bool isTwoBytes() const { return (header->getProperty() & EGTB_PROP_2BYTES) != 0; }

        /// One-side cut with rebuild exceptions (EGTB_PROP_REBUILD_EXCEPTIONS)
        bool hasRebuildExceptions() const
        {
            return header && (header->getProperty() & EGTB_PROP_REBUILD_EXCEPTIONS) != 0;
        }
        /// The true score of the rebuilt side at `key` when it is one of the exceptions. The table is read on
        /// the first call (thread safe); false if the key is not listed, or the table cannot be read (then the
        /// rebuilt value stands, as for a prober that does not know the table, and egtbVerbose says why)
        bool getRebuildException(i64 key, int& score);
        /// how many exceptions the table lists (reads it), -1 if it cannot be read
        i64 getRebuildExceptionCount();

        virtual int cellToScore(char cell);
        /// the score of a cell read at (idx, side): cellToScore, except for a generator whose cells may send a
        /// score elsewhere (codebook cells with an overflow table, fegtbgen/egtbgenfile.h)
        virtual int cellToScoreAt(char cell, i64 idx, banksia::Side side) { (void)idx; (void)side; return cellToScore(cell); }
        static int _cellToScore(char cell);

        static bool pickBestFromRivalScore(int& bestScore, int score, bool rule120 = true);
        static bool isSmallerScore(int score0, int score1);
        static int revertScore(int score, int inc = 1, bool rule120 = true);
        static std::string explainScore(int score);
        static bool matchChilrenScore(int score, int chilrenScore);

#ifdef _FELICITY_XQ_
        static bool isPerpetualScore(int score);
        static bool isPerpetualForwardScore(int score);
        static bool isPerpetualScoreOver120(int score);

#endif

    protected:
        EgtbFileHeader* header = nullptr;
        bool bothArmed = false;
        u32 materialsign = 0;
        i64 size = 0;
        i64 startpos[2] = { 0, 0 }, endpos[2] = { 0, 0 };
        std::mutex mtx, sdmtx[2];

        /// the rebuild exceptions, read once (Felicity EGTB docs/RebuildExceptions.md): sorted words key << 16 | (u16)score
        std::mutex exceptMtx;
        std::atomic<int> exceptState { 0 }; /// 0 not read yet, 1 read, 2 cannot be read
        std::vector<u64> rebuildExceptions;
        bool loadRebuildExceptions();

        u32 pieceCount[2][10] = { };
        int attackerCount = 0;
        char* pBuf[2] = { nullptr, nullptr };
        u8* compressBlockTables[2] = { nullptr, nullptr };
        char* pCompressBuf[2] = { nullptr, nullptr }; /// one per side, sides are locked by different mutexes

        /// A cache of decompressed blocks, for the memory modes that do not hold the whole endgame.
        ///
        /// Direct-mapped: a block lives in slot `blockIdx % slots`, so a lookup is one compare and
        /// needs no bookkeeping. pBuf[sd], startpos[sd] and endpos[sd] point at the slot in use, so
        /// everything that reads the data (getCell, getScoreNoLock, isDataReady) is unchanged.
        struct BlockCacheSlot
        {
            char* buf = nullptr;
            i64 startpos = 0, endpos = 0; /// index range held in buf; startpos == endpos means empty
        };

        std::vector<BlockCacheSlot> blockCache[2];
        i64 blockCacheTaken[2] = { 0, 0 }; /// what this file took from the shared budget, per side

        static int blockCacheBytes;                  /// per side; EGTB_BLOCK_CACHE_BYTES by default
        static i64 blockCacheBudget;                 /// for all endgames together
        static std::atomic<i64> blockCacheUsed;      /// of that budget

        /// Probes of a tiny endgame from many threads (getScore with useLock). The single lock of a side
        /// (sdmtx) made every probe wait for the block decode of every other thread: 32 generator threads
        /// used 3-5 cores. This cache has one lock per slot (a decoded block), so threads wait only when they
        /// need the same block; the data file is locked just for the short seek + read of the compressed
        /// bytes (sdmtx), the LZMA decode runs outside it. Separate from blockCache above (which the
        /// single-thread paths still use), so the two never touch the same buffers. Same budget and size
        /// rules (blockCacheBytes / blockCacheBudget); a slot holds one block (its compressed-block size in bytes).
        /// Used for compressed 2-byte endgames (all the xiangqi 1-1 ones).
        struct FastSlot
        {
            std::mutex m;
            char* buf = nullptr;
            i64 startpos = 0, endpos = 0; /// index range held in buf; startpos == endpos means empty
        };
        std::unique_ptr<FastSlot[]> fastCache[2];
        i64 fastSlotCount[2] = { 0, 0 };
        i64 fastTaken[2] = { 0, 0 };           /// taken from blockCacheUsed
        std::atomic<bool> fastReady[2] = { { false }, { false } };
        int getScoreTiny(i64 idx, banksia::Side side);
        bool fastLoadBlock(FastSlot& slot, i64 blockIdx, banksia::Side side);
        void fastRemove();

        /// The data file of each side, kept open between block reads. Opening and closing it for
        /// every block cost far more than the decompression it was there for (measured: 75 us per
        /// block read, of which the decompression is a few us). Guarded by sdmtx[side], like the
        /// cache; closed by removeBuffers().
        std::ifstream blockFile[2];

        /// The same data file for reads at an offset from many threads with no lock (EgtbPosFile), used by
        /// fastLoadBlock. Opened on the first block read of a side (posState: 0 not tried, 1 open, 2 not used)
        /// and kept until removeBuffers(); at most maxOpenFiles of them over all endgames (posOpenCount),
        /// past that a side keeps the locked blockFile path
        EgtbPosFile posFile[2];
        std::atomic<int> posState[2] = { { 0 }, { 0 } };
        static std::atomic<int> posOpenCount;

        /// How many of those files may be open at once, over all endgames. Kept open for
        /// good, they ran out: the C runtime of Windows allows 512 streams, macOS gives an app 256
        /// descriptors, and the xiangqi set with two attackers has 2,200 files. Past the limit every
        /// open failed and the probe answered "missing" (MoonRiver showed nothing and adjudicated
        /// nothing). Now the least recently used handle of another file is closed first; it is
        /// opened again when that file needs a block.
        static int maxOpenFiles;
        static std::mutex openFilesMtx;
        static std::list<std::pair<EgtbFile*, int>> openFiles; /// (file, side), most recently used first

        /// blockFile[sd] is open (or about to be): put it first in openFiles, close others past the
        /// limit. The caller holds sdmtx[sd]; another file's side is closed only if its lock is free
        void openFiles_use(int sd);
        /// blockFile[sd] closed by its owner
        void openFiles_forget(int sd);

        /// true when pBuf[sd] points at a cache slot (which owns the memory) instead of its own buffer
        bool ownsCacheSlot(int sd, const char* p) const
        {
            if (!p) {
                return false;
            }
            for (auto&& slot : blockCache[sd]) {
                if (slot.buf == p) {
                    return true;
                }
            }
            return false;
        }


        std::string path[2];
        std::string lupath[2];

        std::atomic<EgtbLoadStatus> loadStatus {
            EgtbLoadStatus::none
        }; /// read without locking (double-checked)
        EgtbIdxRecord egtbIdxArray[16];
        EgtbMemMode memMode = EgtbMemMode::tiny;
        EgtbLoadMode loadMode = EgtbLoadMode::onrequest;
        std::string egtbName;
        EgtbType egtbType = EgtbType::dtm;

        void reset();

        virtual bool readHeader(std::ifstream& file)
        {
            char buffer[200];

            if (file.read(buffer, 128)) {
                auto b = false;
                if (header == nullptr) {
                    header = new EgtbFileHeader();
                    b = true;
                }
                if (header->fromBuffer(buffer)) {
                    return true;
                }

                if (b) {
                    delete header;
                    header = nullptr;
                }
            }
            return false;
        }

        virtual bool readCompressTable(std::ifstream& file, banksia::Side side);

        int getBlockTableItemSize(banksia::Side side) const
        {
            auto sd = static_cast<int>(side);
            return (header->getProperty() & (EGTB_PROP_LARGE_COMPRESSTABLE_B << sd)) != 0 ? 5 : 4;
        }

        i64 getBlockTableSize(banksia::Side side) const
        {
            i64 blockCnt = getCompresseBlockCount();
            return blockCnt * getBlockTableItemSize(side);
        }

    public:
        /// The end offset (in compressed data) and the uncompressed flag of a block, from 4 or 5 byte tables
        static i64 getBlockTableItem(const u8* table, int itemSize, i64 blockIdx,
                                     bool* uncompressed = nullptr)
        {
            const u8* p = table + blockIdx * itemSize;
            i64 v = 0;
            for (auto i = itemSize - 1; i >= 0; i--) { /// little endian
                v = (v << 8) | p[i];
            }
            if (itemSize == 4) {
                if (uncompressed) *uncompressed = (v & EGTB_UNCOMPRESS_BIT) != 0;
                return v & EGTB_SMALL_COMPRESS_SIZE;
            }
            if (uncompressed) *uncompressed = (v & EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE) != 0;
            return v & EGTB_LARGE_COMPRESS_SIZE;
        }

    protected:
        virtual bool isValidHeader() const { return header && header->isValid(); }

        bool readBuf(i64 startpos, banksia::Side side);

        bool createBuf(i64 len, banksia::Side side);
        i64 getBufItemCnt() const;
        i64 getBufSize() const
        {
            auto sz = getBufItemCnt();
            if (isTwoBytes()) sz += sz;
            return sz;
        }

        int getScoreNoLock(i64 idx, banksia::Side side);
        int getScoreNoLock(const EgtbBoard& board, banksia::Side side);

        char getCell(i64 idx, banksia::Side side);

        bool loadAllData(std::ifstream& file, banksia::Side side);
        bool readCompressedBlock(std::ifstream& file, i64 idx, banksia::Side side, char* pDest);
    };


} // namespace fegtb

#endif
