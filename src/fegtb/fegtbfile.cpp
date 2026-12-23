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

#include <fstream>
#include <iomanip>
#include <ctime>
#include <algorithm>
#include <iostream>
#include <thread>
#include <chrono>

#include "fegtb.h"
#include "fegtbfile.h"
#include "fegtbkey.h"
#include "fegtbio.h"

#include "base/comm.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

////////////////////////////////////////////////////////////////////////
/// EgtbPosFile (fegtbio.h): reads at an offset, from many threads, no lock
bool fegtb::EgtbPosFile::open(const std::string& path)
{
    close();
#ifdef _WIN32
    /// FILE_FLAG_OVERLAPPED: on a synchronous handle Windows serialises the calls on the file object
    auto h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    handle = reinterpret_cast<std::intptr_t>(h);
#else
    auto fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        return false;
    }
    handle = fd;
#endif
    return true;
}

void fegtb::EgtbPosFile::close()
{
    if (handle == invalidHandle) {
        return;
    }
#ifdef _WIN32
    CloseHandle(reinterpret_cast<HANDLE>(handle));
#else
    ::close(static_cast<int>(handle));
#endif
    handle = invalidHandle;
}

bool fegtb::EgtbPosFile::readAt(long long offset, char* data, long long len) const
{
    if (handle == invalidHandle || offset < 0 || len < 0) {
        return false;
    }
#ifdef _WIN32
    /// one event per thread, made once: an OVERLAPPED read with no event would wait on the file handle,
    /// which any other thread's read also signals
    struct Event {
        HANDLE h = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        ~Event() { if (h) CloseHandle(h); }
    };
    static thread_local Event ev;
    if (!ev.h) {
        return false;
    }
    for (long long done = 0; done < len;) {
        auto n = static_cast<DWORD>(std::min<long long>(len - done, 1LL << 30));
        OVERLAPPED ov{};
        auto pos = static_cast<unsigned long long>(offset + done);
        ov.Offset = static_cast<DWORD>(pos & 0xffffffffULL);
        ov.OffsetHigh = static_cast<DWORD>(pos >> 32);
        ov.hEvent = ev.h;
        ResetEvent(ev.h);
        DWORD got = 0;
        auto h = reinterpret_cast<HANDLE>(handle);
        if (!ReadFile(h, data + done, n, &got, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING || !GetOverlappedResult(h, &ov, &got, TRUE)) {
                return false;
            }
        }
        if (got == 0) {
            return false;
        }
        done += got;
    }
    return true;
#else
    for (long long done = 0; done < len;) {
        auto n = ::pread(static_cast<int>(handle), data + done, static_cast<size_t>(std::min<long long>(len - done, 1LL << 30)),
                         static_cast<off_t>(offset + done));
        if (n <= 0) {
            return false;
        }
        done += n;
    }
    return true;
#endif
}

std::atomic<int> fegtb::EgtbFile::posOpenCount{0};

using namespace fegtb;
using namespace banksia;


#ifdef _FELICITY_CHESS_
const char* EgtbFile::egtbFileExtensions[] = { ".fegtb", /// .dtm / main extension
                                               ".fegtb_tmp", /// .tmp / extension for temporary data
                                               nullptr };
#else

const char* EgtbFile::egtbFileExtensions[] = { ".fexq", /// .dtm / main extension
                                               ".fexq_tmp", /// .tmp / extension for temporary data
                                               nullptr };

#endif

//////////////////////////////////////////////////////////////////////
EgtbType EgtbFile::getExtensionType(const std::string& path)
{
    auto p = EgtbType::none;

    for (auto i = 0; egtbFileExtensions[i]; i++) {
        if (endsWith(path, egtbFileExtensions[i])) {
            p = static_cast<EgtbType>(i);
            break;
        }
    }
    return p;
}


//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////
EgtbFile::EgtbFile(const std::string& name, int order)
{
    reset();

    if (!name.empty()) {
        setupIdxComputing(name, order);
    }
}

EgtbFile::~EgtbFile()
{
    removeBuffers();

    if (header) {
        delete header;
        header = nullptr;
    }
}

void EgtbFile::reset()
{
    if (header) {
        header->reset();
    }

    path[0] = path[1] = "";
    startpos[0] = 0;
    endpos[0] = 0;
    startpos[1] = 0;
    endpos[1] = 0;
}

void EgtbFile::removeBuffers()
{
    for (auto i = 0; i < 2; i++) {
        fastRemove();
        if (pCompressBuf[i]) {
            free(pCompressBuf[i]);
            pCompressBuf[i] = nullptr;
        }

        /// the cache owns its blocks; pBuf may be pointing at one of them
        auto bufIsCacheSlot = ownsCacheSlot(i, pBuf[i]);
        for (auto&& slot : blockCache[i]) {
            if (slot.buf) {
                free(slot.buf);
                slot.buf = nullptr;
            }
        }
        blockCache[i].clear();
        if (blockCacheTaken[i] > 0) {
            blockCacheUsed -= blockCacheTaken[i];
            blockCacheTaken[i] = 0;
        }

        if (blockFile[i].is_open()) {
            blockFile[i].close();
            openFiles_forget(i);
        }
        blockFile[i].clear();
        if (posFile[i].isOpen()) {
            posFile[i].close();
            posOpenCount--;
        }
        posState[i] = 0;

        if (pBuf[i]) {
            if (!bufIsCacheSlot) {
                free(pBuf[i]);
            }
            pBuf[i] = nullptr;
        }
        startpos[i] = endpos[i] = 0;

        if (compressBlockTables[i]) {
            free(compressBlockTables[i]);
            compressBlockTables[i] = nullptr;
        }

        startpos[i] = endpos[i] = 0;
    }

    loadStatus = EgtbLoadStatus::none;
}

//////////////////////////////////////////////////////////////////////

void EgtbFile::setPath(const std::string& s, Side side)
{
    if (side != Side::white && side != Side::black) {
        auto ss = s;
        toLower(ss);
        side = (ss.find(".w.") != std::string::npos) ? Side::white : Side::black;
    }
    path[static_cast<int>(side)] = s;
}

std::string EgtbFile::getPath(Side side) const
{
    return path[static_cast<int>(side)];
}

//////////////////////////////////////////////////////////////////////
/// Rebuild exceptions of a one-side cut (EGTB_PROP_REBUILD_EXCEPTIONS, Felicity EGTB docs/RebuildExceptions.md)

static u64 readLE(const unsigned char* p, int n)
{
    u64 v = 0;
    for (auto i = n - 1; i >= 0; i--) {
        v = v << 8 | p[i];
    }
    return v;
}

bool EgtbFile::loadRebuildExceptions()
{
    auto fail = [&](const std::string& why) {
        if (egtbVerbose) {
            std::cerr << "Error: rebuild exceptions of " << egtbName << ": " << why << std::endl;
        }
        return false;
    };

    /// the table is in the file of the side kept
    std::string p;
    for (auto sd = 0; sd < 2 && p.empty(); sd++) {
        if (header->isSide(static_cast<Side>(sd))) {
            p = path[sd];
        }
    }
    if (p.empty()) {
        return fail("no file path");
    }
    std::ifstream file(p, std::ios::binary | std::ios::ate);
    if (!file) {
        return fail("cannot open " + p);
    }
    i64 fileSize = file.tellg();
    unsigned char t[EGTB_EXCEPTIONS_TRAILER];
    if (fileSize < EGTB_HEADER_SIZE + EGTB_EXCEPTIONS_TRAILER) {
        return fail("file too small");
    }
    file.seekg(fileSize - EGTB_EXCEPTIONS_TRAILER, std::ios::beg);
    if (!file.read((char*)t, EGTB_EXCEPTIONS_TRAILER)) {
        return fail("cannot read the trailer");
    }
    auto magic = (u32)readLE(t, 4), version = (u32)readLE(t + 4, 4);
    auto count = (i64)readLE(t + 8, 8), payload = (i64)readLE(t + 16, 8);
    int props = t[24];
    if (magic != EGTB_EXCEPTIONS_MAGIC || version != 1) {
        return fail("no table (magic/version)");
    }
    if (count < 0 || payload <= 0 || payload > fileSize - EGTB_HEADER_SIZE - EGTB_EXCEPTIONS_TRAILER
        || count > (i64)0x7fffffff / 8) {
        return fail("bad sizes");
    }

    std::vector<char> comp((size_t)payload);
    file.seekg(fileSize - EGTB_EXCEPTIONS_TRAILER - payload, std::ios::beg);
    if (!egtbRead(file, comp.data(), payload)) {
        return fail("cannot read the payload");
    }
    std::vector<unsigned char> raw((size_t)count * 8 + 16);
    if (count > 0) {
        auto n = decompress((char*)raw.data(), (int)(count * 8), comp.data(), (int)payload, props);
        if (n != count * 8) {
            return fail("cannot decompress");
        }
    }
    rebuildExceptions.resize((size_t)count);
    u64 e = 0;
    for (i64 i = 0; i < count; i++) {
        e += readLE(raw.data() + i * 8, 8);
        if (i > 0 && (e >> 16) <= (rebuildExceptions[(size_t)i - 1] >> 16)) {
            rebuildExceptions.clear();
            return fail("keys not sorted");
        }
        rebuildExceptions[(size_t)i] = e;
    }
    return true;
}

bool EgtbFile::getRebuildException(i64 key, int& score)
{
    if (!hasRebuildExceptions() || key < 0) {
        return false;
    }
    if (exceptState.load(std::memory_order_acquire) == 0) {
        std::lock_guard<std::mutex> lock(exceptMtx);
        if (exceptState.load(std::memory_order_relaxed) == 0) {
            exceptState.store(loadRebuildExceptions() ? 1 : 2, std::memory_order_release);
        }
    }
    if (exceptState.load(std::memory_order_acquire) != 1) {
        return false;
    }
    auto k = (u64)key << 16;
    auto it = std::lower_bound(rebuildExceptions.begin(), rebuildExceptions.end(), k);
    if (it == rebuildExceptions.end() || (*it >> 16) != (u64)key) {
        return false;
    }
    score = (int)(i16)(u16)(*it & 0xffff);
    return true;
}

i64 EgtbFile::getRebuildExceptionCount()
{
    int s;
    getRebuildException(0, s); /// reads the table
    return exceptState.load() == 1 ? (i64)rebuildExceptions.size() : -1;
}

bool EgtbFile::createBuf(i64 len, Side side)
{
    auto sd = static_cast<int>(side);

    pBuf[sd] = (char*)malloc((size_t)len + 16);
    startpos[sd] = 0;
    endpos[sd] = 0;
    return pBuf[sd];
}

int EgtbFile::blockCacheBytes = EGTB_BLOCK_CACHE_BYTES;
i64 EgtbFile::blockCacheBudget = EGTB_BLOCK_CACHE_BUDGET;
std::atomic<i64> EgtbFile::blockCacheUsed { 0 };

int EgtbFile::maxOpenFiles = EGTB_MAX_OPEN_FILES;
std::mutex EgtbFile::openFilesMtx;
std::list<std::pair<EgtbFile*, int>> EgtbFile::openFiles;

void EgtbFile::setMaxOpenFiles(int n)
{
    std::lock_guard<std::mutex> thelock(openFilesMtx);
    maxOpenFiles = std::max(2, n);
}

int EgtbFile::getMaxOpenFiles()
{
    return maxOpenFiles;
}

int EgtbFile::getOpenFileCount()
{
    std::lock_guard<std::mutex> thelock(openFilesMtx);
    return static_cast<int>(openFiles.size());
}

void EgtbFile::openFiles_use(int sd)
{
    std::lock_guard<std::mutex> thelock(openFilesMtx);
    const std::pair<EgtbFile*, int> me(this, sd);
    if (openFiles.empty() || openFiles.front() != me) {
        openFiles.remove(me);
        openFiles.push_front(me);
    }

    /// Close the least recently used handles of other files past the limit. Their side lock is only
    /// tried, never waited for: a thread reading that file keeps it, and this thread already holds its
    /// own side lock, so waiting could deadlock. If every one is busy the limit is passed for a while.
    for (auto it = openFiles.end(); static_cast<int>(openFiles.size()) > maxOpenFiles && it != openFiles.begin();) {
        --it;
        if (*it == me) {
            continue;
        }
        auto file = it->first;
        auto side = it->second;
        std::unique_lock<std::mutex> victimLock(file->sdmtx[side], std::try_to_lock);
        if (!victimLock.owns_lock()) {
            continue;
        }
        file->blockFile[side].close();
        file->blockFile[side].clear();
        it = openFiles.erase(it);
    }
}

void EgtbFile::openFiles_forget(int sd)
{
    std::lock_guard<std::mutex> thelock(openFilesMtx);
    openFiles.remove(std::make_pair(this, sd));
}

void EgtbFile::setBlockCacheBytes(int bytesPerSide)
{
    blockCacheBytes = std::max(0, bytesPerSide);
}

int EgtbFile::getBlockCacheBytes()
{
    return blockCacheBytes;
}

void EgtbFile::setBlockCacheBudget(i64 bytes)
{
    blockCacheBudget = std::max<i64>(0, bytes);
}

i64 EgtbFile::getBlockCacheBudget()
{
    return blockCacheBudget;
}

i64 EgtbFile::getBlockCacheUsed()
{
    return blockCacheUsed.load();
}

i64 EgtbFile::getBufItemCnt() const
{
    if (memMode == EgtbMemMode::tiny) {
        return getCompressBlockSize();
    }
    return getSize();
}

//////////////////////////////////////////////////////////////////////
// Preload files by loading their headers
//////////////////////////////////////////////////////////////////////
bool EgtbFile::preload(const std::string& path, EgtbMemMode _memMode, EgtbLoadMode _loadMode)
{
    /// file name is <name>.w.<ext> or <name>.b.<ext>. The name is needed for both load modes:
    /// loadHeaderAndTable() compares it with the one in the header
    auto theName = getFileName(path);
    if (theName.length() < 4) {
        return false;
    }
    toLower(theName);
    auto loadingSide = endsWith(theName, ".w") ? Side::white : Side::black;
    theName = theName.substr(0, theName.length() - 2); // remove .w, .b
    egtbName = theName;
    egtbType = EgtbType::dtm;

    /// the size is not known before loading, compute it from the name
    if (_memMode == EgtbMemMode::smart) {
        _memMode = computeSize(egtbName) < EGTB_SMART_MODE_THRESHOLD ? EgtbMemMode::all : EgtbMemMode::tiny;
    }

    memMode = _memMode;
    loadMode = _loadMode;

    loadStatus = EgtbLoadStatus::none;
    if (loadMode == EgtbLoadMode::onrequest) {
        setPath(path, loadingSide);
        return true;
    }

    auto r = loadHeaderAndTable(path);
    loadStatus = r ? EgtbLoadStatus::loaded : EgtbLoadStatus::error;
    return r;
}

/// Load all data if requested
bool EgtbFile::loadHeaderAndTable(const std::string& path)
{
    assert(path.size() > 6);
    std::ifstream file(path, std::ios::binary);

    auto r = false;
    if (file.is_open()) {
        /// if there are files for both sides, keep the side bits of the one loaded already
        u32 oldProperty = 0, oldFull = 0;
        /// the two sides share one header and one index, so they must agree on what the header
        /// says about the layout
        int oldLayout[4] = { -1, 0, 0, 0 };
        if (header != nullptr) {
            oldFull = header->getProperty();
            oldProperty = oldFull & (EGTB_PROP_SIDE_BLACK | EGTB_PROP_SIDE_WHITE);
            if (oldProperty) {
                oldLayout[0] = header->getOrder();
                oldLayout[1] = header->getBlockLog();
                oldLayout[2] = header->getLzmaProps();
                oldLayout[3] = header->getProperty() & EGTB_PROP_ILLEGAL_DONTCARE;
            }
        }
        auto loadingSide = Side::none;

        if (readHeader(file) && egtbName == header->getName()
            && (header->getBlockLog() == 0
                || (header->getBlockLog() >= 8 && header->getBlockLog() <= EGTB_MAX_BLOCK_LOG))
            && header->getLzmaProps() < 9 * 5 * 5
            && (oldLayout[0] < 0
                || (oldLayout[0] == header->getOrder() && oldLayout[1] == header->getBlockLog()
                    && oldLayout[2] == header->getLzmaProps()
                    && oldLayout[3] == (header->getProperty() & EGTB_PROP_ILLEGAL_DONTCARE)))) {
            header->addProperty(oldProperty);
            loadingSide = path.find(".w.") != std::string::npos ? Side::white : Side::black;
            /// The size of a side's block table items (4 or 5 bytes) is a bit of that side's own file
            /// (EGTB_PROP_LARGE_COMPRESSTABLE_B << side): keep the bit of a side loaded already, which the header
            /// just read (the other file's) does not have. Without it, a .w file with more than 2 GB of compressed
            /// data (5-byte items, 0x2e) whose .b (0xd) was loaded after it had its table read as 4-byte items:
            /// "broken compress table", every probe of that side missing (found verifying kraabbknaabb).
            /// Same for the rebuild-exception bit of a one-side cut
            if (oldProperty) {
                auto otherSd = 1 - static_cast<int>(loadingSide);
                u32 otherBit = (u32)EGTB_PROP_LARGE_COMPRESSTABLE_B << otherSd;
                if (oldProperty & (otherSd ? EGTB_PROP_SIDE_WHITE : EGTB_PROP_SIDE_BLACK)) {
                    header->setProperty(static_cast<int>(((u32)header->getProperty() & ~otherBit) | (oldFull & otherBit)));
                }
                header->addProperty(oldFull & EGTB_PROP_REBUILD_EXCEPTIONS);
            }

            egtbType = EgtbType::dtm;

            setPath(path, loadingSide);
            r = loadingSide != Side::none;

            if (r) {
                header->addSide(loadingSide);

                setupIdxComputing(getName(), header->getOrder());

                auto sd = static_cast<int>(loadingSide);
                startpos[sd] = endpos[sd] = 0;
            }
        }

        if (r && isCompressed()) {
            if (!readCompressTable(file, loadingSide)) {
                if (egtbVerbose) {
                    std::cerr << "Error: cannot read compress table" << path << std::endl;
                }
                return false;
            }
        }

        if (r && memMode == EgtbMemMode::all) {
            r = loadAllData(file, loadingSide);
        }
        file.close();
    }

    if (egtbVerbose && !r) {
        std::cerr << "Error: cannot read " << path << std::endl;
    }

    return r;
}


void EgtbFile::merge(EgtbFile& otherEgtbFile)
{
    for (auto sd = 0; sd < 2; sd++) {
        auto side = static_cast<Side>(sd);

        if (header == nullptr) {
            auto path = otherEgtbFile.getPath(side);
            if (!path.empty()) {
                setPath(path, side);
            }
            continue;
        }

        if (otherEgtbFile.header && otherEgtbFile.header->isSide(side)) {
            header->addSide(side);
            /// the item size of that side's block table is a bit of its own file's header (see loadHeaderAndTable)
            header->addProperty(otherEgtbFile.header->getProperty() & (EGTB_PROP_LARGE_COMPRESSTABLE_B << sd));
            setPath(otherEgtbFile.getPath(side), side);

            if (otherEgtbFile.compressBlockTables[sd]) {
                if (compressBlockTables[sd]) {
                    free(compressBlockTables[sd]);
                }
                /// take the ownership, otherwise both objects would free it
                compressBlockTables[sd] = otherEgtbFile.compressBlockTables[sd];
                otherEgtbFile.compressBlockTables[sd] = nullptr;
            }

            /// a pBuf pointing into the other object's block cache belongs to that cache, and the
            /// cache is freed with it; only a buffer of its own can be taken over
            if (pBuf[sd] == nullptr && otherEgtbFile.pBuf[sd] != nullptr
                && !otherEgtbFile.ownsCacheSlot(sd, otherEgtbFile.pBuf[sd])) {
                pBuf[sd] = otherEgtbFile.pBuf[sd];
                startpos[sd] = otherEgtbFile.startpos[sd];
                endpos[sd] = otherEgtbFile.endpos[sd];

                otherEgtbFile.pBuf[sd] = nullptr;
                otherEgtbFile.startpos[sd] = 0;
                otherEgtbFile.endpos[sd] = 0;
                otherEgtbFile.compressBlockTables[sd] = nullptr;
            }
        }
    }
}

bool EgtbFile::readCompressTable(std::ifstream& file, Side loadingSide)
{
    auto sd = static_cast<int>(loadingSide);
    assert(compressBlockTables[sd] == nullptr);

    auto blockTableSz = getBlockTableSize(loadingSide);
    compressBlockTables[sd] = (u8*)malloc(blockTableSz + 64);
    if (compressBlockTables[sd] == nullptr) {
        return false;
    }

    i64 seekpos = header->headerSize();
    file.seekg(seekpos, std::ios::beg);

    if (!file.read((char*)compressBlockTables[sd], blockTableSz)) {
        if (egtbVerbose) {
            std::cerr << "Error: cannot read compress table from path " << path[sd] << std::endl;
        }
        file.close();
        free(compressBlockTables[sd]);
        compressBlockTables[sd] = nullptr;
        return false;
    }
    return true;
}

bool EgtbFile::loadAllData(std::ifstream& file, Side side)
{
    assert(file.is_open());
    auto sd = static_cast<int>(side);

    startpos[sd] = endpos[sd] = 0;

    auto sz = getSize();
    auto bufSz = sz;
    if (isTwoBytes()) bufSz += bufSz;
    if (pBuf[sd]) {
        if (!ownsCacheSlot(sd, pBuf[sd])) { /// a cache slot is freed by removeBuffers, not here
            free(pBuf[sd]);
        }
        pBuf[sd] = nullptr;
    }
    if (!createBuf(bufSz, side)) {
        return false;
    }

    if (isCompressed()) {
        const auto compressBlockSz = getCompressBlockSize();
        auto blockCnt = (int)((bufSz + compressBlockSz - 1) / compressBlockSz);
        auto blockTableItemSize = getBlockTableItemSize(side);
        i64 blockTableSz = (i64)blockCnt * blockTableItemSize;

        if (compressBlockTables[sd] == nullptr) {
            return false;
        }
        i64 compDataSz = getBlockTableItem(compressBlockTables[sd], blockTableItemSize, blockCnt - 1);
        assert(compDataSz > 0 && compDataSz <= bufSz);

        char* tempBuf = compDataSz > 0 ? (char*)malloc(compDataSz + 64) : nullptr;

        assert(blockTableSz == getBlockTableSize(side));
        i64 seekpos = header->headerSize() + blockTableSz;
        file.seekg(seekpos, std::ios::beg);

        if (tempBuf && egtbRead(file, tempBuf, compDataSz)) { /// in pieces: one read over 2 GB fails (fegtbio.h)
            auto originSz
                    = decompressAllBlocks(compressBlockSz, blockCnt, compressBlockTables[sd], blockTableItemSize,
                                          (char*)pBuf[sd], bufSz, tempBuf, compDataSz, header->getLzmaProps());
            if (originSz == bufSz) {
                endpos[sd] = sz;
            } else if (egtbVerbose) {
                std::cerr << "Error: cannot decompress data of " << path[sd] << std::endl;
            }
        }

        if (tempBuf) {
            free(tempBuf);
        }
        free(compressBlockTables[sd]);
        compressBlockTables[sd] = nullptr;
    } else {
        i64 seekpos = header->headerSize();
        file.seekg(seekpos, std::ios::beg);

        if (egtbRead(file, pBuf[sd], bufSz)) {
            endpos[sd] = sz;
        }
    }

    return startpos[sd] < endpos[sd];
}


void EgtbFile::checkToLoadHeaderAndTables(Side side)
{
    auto sd = static_cast<int>(side);

    if (loadStatus != EgtbLoadStatus::none || (sd < 2 && path[sd].empty())) {
        return;
    }

    std::lock_guard<std::mutex> thelock(mtx);

    if (loadStatus != EgtbLoadStatus::none || (sd < 2 && path[sd].empty())) {
        return;
    }

    auto r = true;
    if (sd < 2) {
        assert(!path[sd].empty());
        r = loadHeaderAndTable(path[sd]);
    } else {
        /// One side only is normal for a one-side cut: EgtbDb rebuilds the other
        if ((path[0].empty() || path[1].empty()) && egtbVerbose) {
            std::cerr << "Note: one side only for " << getName() << std::endl;
        }
        /// load all available sides, it is an error if any of them fails
        auto cnt = 0;
        for (auto i = 1; i >= 0; i--) {
            if (!path[i].empty()) {
                cnt++;
                r = loadHeaderAndTable(path[i]) && r;
            }
        }
        r = r && cnt > 0;
    }

    loadStatus = r ? EgtbLoadStatus::loaded : EgtbLoadStatus::error;
}

bool EgtbFile::forceLoadHeaderAndTable(Side side)
{
    std::lock_guard<std::mutex> thelock(mtx);

    auto sd = static_cast<int>(side);
    bool r = !path[sd].empty() && loadHeaderAndTable(path[sd]);
    loadStatus = r ? EgtbLoadStatus::loaded : EgtbLoadStatus::error;
    return r;
}

bool EgtbFile::readBuf(i64 idx, Side side)
{
    auto sd = static_cast<int>(side);

    /// Not the whole endgame in memory: the block lives in one slot of the cache (direct-mapped),
    /// so either it is there or it is read into that slot. The caller holds sdmtx[sd]
    /// (EgtbFile::getScore), so one thread at a time touches the cache of a side.
    BlockCacheSlot* slot = nullptr;
    if (memMode != EgtbMemMode::all) {
        const auto bufItemCnt = getBufItemCnt();
        if (blockCache[sd].empty()) {
            auto bufSz = getBufSize();
            /// not "slots": Qt defines that as a macro, and this file is compiled into Qt
            /// applications (Banksia GUI, MoonRiver)
            auto slotCount = bufSz > 0 ? static_cast<i64>(blockCacheBytes) / bufSz : 0;
            /// never more blocks than the endgame has
            slotCount = std::min<i64>(slotCount, (getSize() + bufItemCnt - 1) / bufItemCnt);

            /// take the memory from the shared budget; what is left may be less than asked for
            if (slotCount > 1 && bufSz > 0) {
                auto want = slotCount * bufSz;
                auto used = blockCacheUsed.load();
                while (true) {
                    auto room = blockCacheBudget - used;
                    if (room <= 0) {
                        want = 0;
                        break;
                    }
                    want = std::min(want, room);
                    if (blockCacheUsed.compare_exchange_weak(used, used + want)) {
                        break;
                    }
                }
                blockCacheTaken[sd] = want;
                slotCount = want / bufSz;
            }

            blockCache[sd].resize(static_cast<size_t>(std::max<i64>(1, slotCount)));
        }

        auto blockIdx = bufItemCnt > 0 ? idx / bufItemCnt : 0;
        slot = &blockCache[sd][static_cast<size_t>(blockIdx % static_cast<i64>(blockCache[sd].size()))];

        if (slot->buf && idx >= slot->startpos && idx < slot->endpos) { /// already decompressed
            pBuf[sd] = slot->buf;
            startpos[sd] = slot->startpos;
            endpos[sd] = slot->endpos;
            return true;
        }

        if (!slot->buf) {
            slot->buf = (char*)malloc((size_t)getBufSize() + 16);
            if (!slot->buf) {
                return false;
            }
        }
        slot->startpos = slot->endpos = 0;
        pBuf[sd] = slot->buf;
        startpos[sd] = endpos[sd] = 0;
    } else if (!pBuf[sd]) {
        auto bufSz = getBufSize();
        if (!createBuf(bufSz, side)) {
            return false;
        }
    }

    auto r = false;

    /// The whole endgame is read once, so that path opens the file and lets it go again. Block
    /// reads keep the handle: opening the file per block was the real cost of a probe outside the
    /// cache, not the decompression.
    if (memMode == EgtbMemMode::all) {
        std::ifstream file(getPath(side), std::ios::binary);
        if (file) {
            r = loadAllData(file, side);
        }
        file.close();
        if (!r && egtbVerbose) {
            std::cerr << "Error: Cannot open file " << getPath(side) << std::endl;
        }
        return r;
    }

    if (!blockFile[sd].is_open()) {
        blockFile[sd].clear();
        blockFile[sd].open(getPath(side), std::ios::binary);
    } else {
        blockFile[sd].clear(); /// a previous failure must not stop the next read
    }
    if (blockFile[sd].is_open()) {
        openFiles_use(sd); /// may close the files used longest ago (maxOpenFiles)
    }

    auto& file = blockFile[sd];
    if (file) {
        if (isCompressed() && compressBlockTables[sd]) {
            r = readCompressedBlock(file, idx, side, (char*)pBuf[sd]);
        } else {
            auto bufCnt = std::min<i64>(getBufItemCnt(), getSize() - idx);

            auto beginIdx = (idx + bufCnt <= getSize()) ? idx : 0;
            auto x = beginIdx;

            auto bufsz = bufCnt;
            if (isTwoBytes()) {
                bufsz += bufsz;
                x += beginIdx;
            }

            i64 seekpos = header->headerSize() + x;
            file.seekg(seekpos, std::ios::beg);

            if (file.read(pBuf[sd], bufsz)) {
                startpos[sd] = beginIdx;
                endpos[sd] = beginIdx + bufCnt;
                r = true;
            }
        }
    }
    if (slot) {
        if (r) {
            /// readCompressedBlock (or the plain read above) set the range it filled in
            slot->startpos = startpos[sd];
            slot->endpos = endpos[sd];
        } else {
            /// keep a failed slot empty, so it is never read as data
            slot->startpos = slot->endpos = 0;
            startpos[sd] = endpos[sd] = 0;
        }
    }

    if (!r && egtbVerbose) {
        std::cerr << "Error: Cannot open file " << getPath(side) << std::endl;
    }

    return r;
}

bool EgtbFile::readCompressedBlock(std::ifstream& file, i64 idx, Side side, char* pDest)
{
    auto sd = static_cast<int>(side);
    auto blockTableItemSize = getBlockTableItemSize(side);
    auto blockTableSz = getBlockTableSize(side);

    /// compressBlockSz is in bytes, blockSize is in items
    const int compressBlockSz = getCompressBlockSize();
    const int blockSize = isTwoBytes() ? compressBlockSz / 2 : compressBlockSz;
    auto blockIdx = idx / blockSize;
    startpos[sd] = endpos[sd] = blockIdx * blockSize;

    auto table = compressBlockTables[sd];
    assert(table);

    auto uncompressed = false;
    i64 blockOffset = blockIdx == 0 ? 0 : getBlockTableItem(table, blockTableItemSize, blockIdx - 1);
    i64 blockEnd = getBlockTableItem(table, blockTableItemSize, blockIdx, &uncompressed);
    i64 compDataSz = blockEnd - blockOffset;

    if (compDataSz <= 0 || compDataSz > compressBlockSz) {
        if (egtbVerbose) {
            std::cerr << "Error: broken compress table of " << getPath(side) << std::endl;
        }
        return false;
    }

    i64 seekpos = header->headerSize() + blockTableSz + blockOffset;
    file.seekg(seekpos, std::ios::beg);

    if (!uncompressed) {
        if (pCompressBuf[sd] == nullptr) {
            /// a compressed block is never larger than an uncompressed one (in bytes)
            pCompressBuf[sd] = (char*)malloc(compressBlockSz + 64);
        }
        if (pCompressBuf[sd] && file.read(pCompressBuf[sd], compDataSz)) {
            auto m = getSize() - startpos[sd];
            if (isTwoBytes()) m += m;
            auto curBlockSize = (int)std::min<i64>(m, (i64)compressBlockSz);
            auto originSz = decompress(pDest, curBlockSize, pCompressBuf[sd], (int)compDataSz, header->getLzmaProps());
            if (originSz != curBlockSize) {
                if (egtbVerbose) {
                    std::cerr << "Error: cannot decompress a block of " << getPath(side) << std::endl;
                }
                return false;
            }
            endpos[sd] += isTwoBytes() ? originSz / 2 : originSz;
            return true;
        }
    } else if (file.read(pDest, compDataSz)) {
        endpos[sd] += isTwoBytes() ? compDataSz / 2 : compDataSz;
        return true;
    }

    if (egtbVerbose) {
        std::cerr << "Error: cannot read " << getPath(side) << std::endl;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////
// Get scores
//////////////////////////////////////////////////////////////////////

char EgtbFile::getCell(i64 idx, Side side)
{
    if (idx < 0 || idx >= getSize() || (!isDataReady(idx, side) && !readBuf(idx, side))) {
        return TB_MISSING;
    }

    auto sd = static_cast<int>(side);
    char ch = pBuf[sd][idx - startpos[sd]];
    return ch;
}

int EgtbFile::getScore(const EgtbBoard& board, Side side, bool useLock)
{
    /// the header may change the index (another piece order), so it comes before the key
    checkToLoadHeaderAndTables(Side::none);
    if (isIllegalDontCare() && board.isIncheck(BoardCore::getXSide(side))) {
        return EGTB_SCORE_ILLEGAL;
    }
    auto r = getIdx(board);
    if (r.flipSide) {
        side = BoardCore::getXSide(side);
    }
    return getScore(r.key, side, useLock);
}

void EgtbFile::fastRemove()
{
    for (auto sd = 0; sd < 2; sd++) {
        fastReady[sd] = false;
        if (fastCache[sd]) {
            for (i64 i = 0; i < fastSlotCount[sd]; i++) {
                if (fastCache[sd][i].buf) {
                    free(fastCache[sd][i].buf);
                }
            }
            fastCache[sd].reset();
        }
        fastSlotCount[sd] = 0;
        if (fastTaken[sd] > 0) {
            blockCacheUsed -= fastTaken[sd];
            fastTaken[sd] = 0;
        }
    }
}

/// A block of a tiny, compressed endgame (1 or 2 bytes a cell) into `slot` (its lock is held by the caller)
bool EgtbFile::fastLoadBlock(FastSlot& slot, i64 blockIdx, Side side)
{
    auto sd = static_cast<int>(side);
    const int compressBlockSz = getCompressBlockSize();
    const i64 es = isTwoBytes() ? 2 : 1;
    const i64 blockSize = compressBlockSz / es;
    auto blockTableItemSize = getBlockTableItemSize(side);
    auto blockTableSz = getBlockTableSize(side);
    auto table = compressBlockTables[sd];
    if (!table) {
        return false;
    }
    bool uncompressed = false;
    i64 blockOffset = blockIdx == 0 ? 0 : getBlockTableItem(table, blockTableItemSize, blockIdx - 1);
    i64 blockEnd = getBlockTableItem(table, blockTableItemSize, blockIdx, &uncompressed);
    i64 compDataSz = blockEnd - blockOffset;
    if (compDataSz <= 0 || compDataSz > compressBlockSz) {
        if (egtbVerbose) {
            std::cerr << "Error: broken compress table of " << getPath(side) << std::endl;
        }
        return false;
    }

    slot.startpos = slot.endpos = 0;
    if (!slot.buf) {
        slot.buf = (char*)malloc((size_t)compressBlockSz + 16);
        if (!slot.buf) {
            return false;
        }
    }

    static thread_local std::vector<char> compBuf;
    if (!uncompressed && compBuf.size() < (size_t)compressBlockSz + 64) {
        compBuf.resize((size_t)compressBlockSz + 64);
    }
    const i64 dataPos = header->headerSize() + blockTableSz + blockOffset;
    char* dest = uncompressed ? slot.buf : compBuf.data();
    /// the positional handle of the side, opened once (posState 0 -> 1, or 2 when the limit is reached)
    if (posState[sd].load(std::memory_order_acquire) == 0) {
        std::lock_guard<std::mutex> filelock(sdmtx[sd]);
        if (posState[sd].load(std::memory_order_relaxed) == 0) {
            auto ok = false;
            if (posOpenCount.fetch_add(1) < maxOpenFiles) {
                ok = posFile[sd].open(getPath(side));
            }
            if (!ok) {
                posOpenCount--;
            }
            posState[sd].store(ok ? 1 : 2, std::memory_order_release);
        }
    }
    if (posState[sd].load(std::memory_order_acquire) == 1) {
        if (!posFile[sd].readAt(dataPos, dest, compDataSz)) {
            if (egtbVerbose) {
                std::cerr << "Error: cannot read a block of " << getPath(side) << std::endl;
            }
            return false;
        }
    } else {
        /// the file handle is shared by the threads: only the seek + read of the compressed bytes is locked
        std::lock_guard<std::mutex> filelock(sdmtx[sd]);
        if (!blockFile[sd].is_open()) {
            blockFile[sd].clear();
            blockFile[sd].open(getPath(side), std::ios::binary);
        } else {
            blockFile[sd].clear();
        }
        if (!blockFile[sd].is_open()) {
            return false;
        }
        openFiles_use(sd);
        blockFile[sd].seekg(dataPos, std::ios::beg);
        if (!blockFile[sd].read(dest, compDataSz)) {
            blockFile[sd].clear();
            return false;
        }
    }

    i64 startIdx = blockIdx * blockSize;
    i64 items;
    if (uncompressed) {
        items = compDataSz / es;
    } else {
        i64 m = (getSize() - startIdx) * es;
        auto curBlockSize = (int)std::min<i64>(m, (i64)compressBlockSz);
        auto originSz = decompress(slot.buf, curBlockSize, compBuf.data(), (int)compDataSz, header->getLzmaProps());
        if (originSz != curBlockSize) {
            if (egtbVerbose) {
                std::cerr << "Error: cannot decompress a block of " << getPath(side) << std::endl;
            }
            return false;
        }
        items = originSz / es;
    }
    slot.startpos = startIdx;
    slot.endpos = startIdx + items;
    return true;
}

/// getScore for a tiny endgame (see FastSlot)
int EgtbFile::getScoreTiny(i64 idx, Side side)
{
    if (idx < 0 || idx >= getSize()) {
        return EGTB_SCORE_MISSING;
    }
    auto sd = static_cast<int>(side);
    const int compressBlockSz = getCompressBlockSize();
    const bool two = isTwoBytes();
    const i64 blockSize = compressBlockSz / (two ? 2 : 1);
    if (!fastReady[sd].load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> initlock(sdmtx[sd]);
        if (!fastReady[sd].load(std::memory_order_relaxed)) {
            auto blockCnt = (getSize() + blockSize - 1) / blockSize;
            i64 slotCount = static_cast<i64>(blockCacheBytes) / compressBlockSz;
            slotCount = std::min<i64>(slotCount, blockCnt);
            if (slotCount > 1) {
                auto want = slotCount * compressBlockSz;
                auto used = blockCacheUsed.load();
                while (true) {
                    auto room = blockCacheBudget - used;
                    if (room <= 0) {
                        want = 0;
                        break;
                    }
                    want = std::min(want, room);
                    if (blockCacheUsed.compare_exchange_weak(used, used + want)) {
                        break;
                    }
                }
                fastTaken[sd] = want;
                slotCount = want / compressBlockSz;
            }
            /// A floor of slots outside the budget (EGTB_FAST_MIN_SLOTS, 1 MB a side with 4 KB blocks). With a
            /// single slot once the budget was used up, every thread probing that side waited on the one slot
            /// lock while another decoded: the verify of kraabbkcaabb's White side (38 sub-endgames, -cache 4
            /// gone after 4 sides) ran 32 threads on 2.5 cores (31 threads in getScoreTiny's slot lock, one in
            /// fastLoadBlock's LZMA decode)
            slotCount = std::max<i64>(slotCount, std::min<i64>(blockCnt, EGTB_FAST_MIN_SLOTS));
            slotCount = std::max<i64>(1, slotCount);
            fastCache[sd].reset(new FastSlot[(size_t)slotCount]);
            fastSlotCount[sd] = slotCount;
            fastReady[sd].store(true, std::memory_order_release);
        }
    }
    auto blockIdx = idx / blockSize;
    auto& slot = fastCache[sd][(size_t)(blockIdx % fastSlotCount[sd])];
    std::lock_guard<std::mutex> slotlock(slot.m);
    if (!(slot.buf && idx >= slot.startpos && idx < slot.endpos)) {
        /// A block can fail for a moment: LzmaDecode allocates its tables on every call (SZ_ERROR_MEM when the
        /// computer is out of memory), a read can fail. A missing score is a wrong answer for the caller (the
        /// verify of kraabbkcaabb failed so while other jobs held all memory), so try again a few
        /// times before giving up; a broken file still fails every time
        auto ok = false;
        for (auto attempt = 0; attempt < 4 && !ok; attempt++) {
            if (attempt) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50 << attempt));
            }
            ok = fastLoadBlock(slot, blockIdx, side);
        }
        if (!ok) {
            return EGTB_SCORE_MISSING;
        }
    }
    if (two) {
        return ((const i16*)slot.buf)[idx - slot.startpos];
    }
    return cellToScoreAt(slot.buf[idx - slot.startpos], idx, side);
}

int EgtbFile::getScoreNoLock(const EgtbBoard& board, Side side)
{
    if (isIllegalDontCare() && board.isIncheck(BoardCore::getXSide(side))) {
        return EGTB_SCORE_ILLEGAL;
    }
    auto r = getIdx(board);
    if (r.flipSide) {
        side = BoardCore::getXSide(side);
    }
    return getScoreNoLock(r.key, side);
}

int EgtbFile::getScoreNoLock(i64 idx, Side side)
{
    if (isTwoBytes()) {
        if (idx < 0 || idx >= getSize()) {
            return EGTB_SCORE_MISSING;
        }

        int sd = static_cast<int>(side);

        if (!isDataReady(idx, side)) {
            if (!readBuf(idx, side)) {
                return EGTB_SCORE_MISSING;
            }
        }

        assert(idx >= startpos[sd] && idx < endpos[sd]);
        const i16* p = (const i16*)pBuf[sd];
        i16 score = p[idx - startpos[sd]];
        return score;
    }

    char cell = getCell(idx, side);
    return cellToScoreAt(cell, idx, side);
}

#ifdef _FELICITY_XQ_
bool EgtbFile::keepDraw120 = false;
#endif

int EgtbFile::getScore(i64 idx, Side side, bool useLock)
{
    auto score = getScoreRaw(idx, side, useLock);
#ifdef _FELICITY_XQ_
    if (!keepDraw120 && (score == EGTB_SCORE_DRAW_120 || score == -EGTB_SCORE_DRAW_120)) {
        return EGTB_SCORE_DRAW;   /// a draw by the 60-move rule is a draw
    }
#endif
    return score;
}

int EgtbFile::getScoreRaw(i64 idx, Side side, bool useLock)
{
    checkToLoadHeaderAndTables(Side::none); // load all sides
    if (loadStatus == EgtbLoadStatus::error) {
        return EGTB_SCORE_MISSING;
    }
    if (!isValidHeader()) {
        return EGTB_SCORE_MISSING;
    }
    /// In tiny mode the buffer may be replaced by another thread at any time, not only when data is not ready
    /// 1- and 2-byte files alike: with one lock per side for a 1-byte file, the verify of kraabbkcaabb's White
    /// side (captures into 38 sub-endgames read block by block) ran its 32 threads on 2 cores for hours
    if (useLock && memMode == EgtbMemMode::tiny && isCompressed() && compressBlockTables[static_cast<int>(side)]) {
        return getScoreTiny(idx, side);
    }
    if (useLock && (memMode != EgtbMemMode::all || !isDataReady(idx, side))) {
        std::lock_guard<std::mutex> thelock(sdmtx[static_cast<int>(side)]);
        return getScoreNoLock(idx, side);
    }
    return getScoreNoLock(idx, side);
}


////////////////////////////////////////////////////////////////////

i64 EgtbFile::setupIdxComputing(const std::string& name, int order)
{
    egtbName = name;
    size = parseAttr(name, egtbIdxArray, (int*)pieceCount, order);

    attackerCount = 0;
#ifdef _FELICITY_CHESS_
    auto from = QUEEN;
    auto to = PAWNSTD;
#else
    auto from = ROOKXQ;
    auto to = PAWNXQ;
#endif

    for (auto t = from; t <= to; t++) {
        attackerCount += pieceCount[0][t] + pieceCount[1][t];
    }
    return size;
}

u64 EgtbFile::computeSize(const std::string& name)
{
    EgtbIdxRecord egtbIdxRecord[16];
    return parseAttr(name, egtbIdxRecord, nullptr, 0);
}


/////////////////////////////////////////////////////////////////////////
EgtbKeyRec EgtbFile::getIdx(const EgtbBoard& board) const
{
    return EgtbKey::getKey(board, egtbIdxArray, 0);
}


/////////////////////////////////////////////////////////////////////////
int EgtbFile::cellToScore(char cell)
{
    assert(!isTwoBytes());
    return _cellToScore(cell);
}


int EgtbFile::_cellToScore(char cell)
{
    u8 s = (u8)cell;

    switch (s) {
        case TB_DRAW:
            return EGTB_SCORE_DRAW;
        case TB_MISSING:
            return EGTB_SCORE_MISSING;
        case TB_ILLEGAL:
            return EGTB_SCORE_ILLEGAL;
        case TB_UNSET:
            return EGTB_SCORE_UNSET;

        default:
            break;
    }

    if (s > TB_DRAW) {
        /// winning score, score should be positive 1 -> 1000, positive odd number
        if (s < TB_START_LOSING) {
            auto mi = int(s - TB_START_MATING) * 2 + 1;
            auto k = EGTB_SCORE_MATE - mi;
            assert(k > TB_DRAW && k <= EGTB_SCORE_MATE);
            return k;
        }

        /// lossing, score should be negative -1000 -> -870, negative even number
        auto mi = int(s - TB_START_LOSING) * 2;
        auto k = -EGTB_SCORE_MATE + mi;
        assert(k >= -EGTB_SCORE_MATE && k <= -EGTB_SCORE_MATE + 2 * TB_START_LOSING);
        return k;
    }

    assert(false);
    return EGTB_SCORE_ILLEGAL;
}

/// isSmallerScore(bestScore, score)
bool EgtbFile::isSmallerScore(int score0, int score1)
{
    assert(score1 != EGTB_SCORE_UNSET);
    return score0 == EGTB_SCORE_UNSET || score0 < score1;
}

/// Revert score for opposite side view
int EgtbFile::revertScore(int score, int inc, [[maybe_unused]] bool rule120)
{
    if (score <= EGTB_SCORE_MATE) {
        if (score != EGTB_SCORE_DRAW) {
            score = -score;
#ifdef _FELICITY_XQ_
            if (score == EGTB_SCORE_PERPETUAL_CHECK || score == -EGTB_SCORE_PERPETUAL_CHECK) {
                if (score > 0)
                    score -= 1 + inc;
                else
                    score += 1 + inc;
            } else {
                if (score > 0)
                    score -= inc;
                else
                    score += inc;
                if (rule120 && isPerpetualScoreOver120(score)) {
                    score = EGTB_SCORE_DRAW;
                }
            }
#else
            if (score > 0)
                score -= inc;
            else
                score += inc;
#endif
        }
    }

    return score;
}

bool EgtbFile::matchChilrenScore(int score, int chilrenScore)
{
    auto ok = score == chilrenScore || (score > EGTB_SCORE_MATE && chilrenScore > EGTB_SCORE_MATE);
#ifdef _FELICITY_XQ_
    if (ok) {
        return true;
    }
    if (isPerpetualScore(score) && isPerpetualScore(chilrenScore)) {
        auto ascore = std::abs(score);
        auto achilrenScore = std::abs(chilrenScore);
        return (ascore <= EGTB_SCORE_PERPETUAL_CHASE - 1
                && (achilrenScore == EGTB_SCORE_PERPETUAL_CHECK
                    || achilrenScore == EGTB_SCORE_PERPETUAL_CHASE))
               || (achilrenScore <= EGTB_SCORE_PERPETUAL_CHASE - 1
                   && (ascore == EGTB_SCORE_PERPETUAL_CHECK || ascore == EGTB_SCORE_PERPETUAL_CHASE));
    }
    return false;
#else
    return ok;
#endif
}

#ifdef _FELICITY_XQ_

bool EgtbFile::isPerpetualScore(int score)
{
    auto ascore = std::abs(score);
    return ascore > EGTB_SCORE_PERPETUAL_BELOW && ascore < EGTB_SCORE_PERPETUAL_ABOVE;
}

bool EgtbFile::isPerpetualForwardScore(int score)
{
    auto ascore = std::abs(score);
    return ascore > EGTB_SCORE_PERPETUAL_BELOW && ascore < EGTB_SCORE_PERPETUAL_CHASE;
}

bool EgtbFile::isPerpetualScoreOver120(int score)
{
    auto ascore = std::abs(score);
    return ascore > EGTB_SCORE_PERPETUAL_BELOW && ascore < EGTB_SCORE_PERPETUAL_120;
}

#endif

/// return true if score in the valid range
bool EgtbFile::pickBestFromRivalScore(int& bestScore, int score, bool rule120)
{
    if (score == EGTB_SCORE_UNSET) {
        return false;
    }

    score = revertScore(score, 1, rule120);
    if (isSmallerScore(bestScore, score)) {
        bestScore = score;
    }
    return true;
}

/// Score to string
std::string EgtbFile::explainScore(int score)
{
    std::string str;

#ifdef _FELICITY_XQ_
    if (isPerpetualScore(score)) {
        auto ascore = std::abs(score);
        if (ascore == EGTB_SCORE_PERPETUAL_CHECK) {
            str = "perpetual check score";
        } else if (ascore == EGTB_SCORE_PERPETUAL_CHASE) {
            str = "perpetual chase score";
        } else {
            str = "perpetual leading-score";
        }
    } else
#endif
        switch (score) {
            case EGTB_SCORE_DRAW:
                str = "draw";
                break;

            case EGTB_SCORE_MISSING:
                str = "missing (board is incorrect or missing some endgame databases)";
                break;
            case EGTB_SCORE_MATE:
                str = "mate";
                break;

            case EGTB_SCORE_ILLEGAL:
                str = "illegal";
                break;

            default: {
                auto mateInPly = EGTB_SCORE_MATE - abs(score);
                auto mateIn = (mateInPly + 1) / 2; /// devide 2 for full (not half or ply) moves
                if (score < 0) mateIn = -mateIn;
                str = "mate in " + std::to_string(mateIn) + " (" + std::to_string(mateInPly) + " "
                      + (mateInPly <= 1 ? "ply" : "plies") + ")";
                break;
            }
        }
    return str;
}
