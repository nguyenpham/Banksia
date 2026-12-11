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

#ifndef fegtbio_h
#define fegtbio_h

#include <fstream>
#include <algorithm>
#include <cstdint>
#include <string>

namespace fegtb {

    /// Reads and writes of large buffers, in pieces.
    ///
    /// ONE std::ostream::write() of more than 2 GB never returns with the MinGW-w64 libstdc++ on
    /// Windows (GCC 16.2, MSYS2): the data reaches the disk, then the call spins at 100% of a core
    /// in msvcrt's _write, for ever (the C runtime takes an unsigned int count). ONE read() of more
    /// than 2 GB fails at once and reads nothing (gcount 0). 256 MB pieces are far under any such
    /// limit and cost nothing (each one is still one system call).
    const std::streamsize EGTB_IO_CHUNK = 256LL * 1024 * 1024;

    inline bool egtbWrite(std::ostream& out, const char* data, long long len)
    {
        for (long long done = 0; done < len && out;) {
            auto n = static_cast<std::streamsize>(std::min<long long>(EGTB_IO_CHUNK, len - done));
            out.write(data + done, n);
            done += n;
        }
        return static_cast<bool>(out);
    }

    inline bool egtbRead(std::istream& in, char* data, long long len)
    {
        for (long long done = 0; done < len;) {
            auto n = static_cast<std::streamsize>(std::min<long long>(EGTB_IO_CHUNK, len - done));
            if (!in.read(data + done, n) || in.gcount() != n) {
                return false;
            }
            done += n;
        }
        return static_cast<bool>(in);
    }

    /// A read-only file read at given offsets by many threads at once, with no lock: pread on POSIX, ReadFile with
    /// an OVERLAPPED offset (handle opened FILE_FLAG_OVERLAPPED, one event per thread) on Windows. A shared
    /// std::ifstream needs a lock around seek + read, and with many probing threads that lock was the bottleneck:
    /// probing a big 1-1 endgame with 34 threads ran on 2.5 cores, 30 of them waiting while one read.
    /// Implemented in fegtbfile.cpp, so the system headers stay out of this one.
    class EgtbPosFile
    {
    public:
        EgtbPosFile() = default;
        ~EgtbPosFile() { close(); }
        EgtbPosFile(const EgtbPosFile&) = delete;
        EgtbPosFile& operator=(const EgtbPosFile&) = delete;

        bool open(const std::string& path);
        void close();
        bool isOpen() const { return handle != invalidHandle; }
        /// exactly `len` bytes at `offset`; false on any error or a short read
        bool readAt(long long offset, char* data, long long len) const;

    private:
        static constexpr std::intptr_t invalidHandle = -1;
        std::intptr_t handle = invalidHandle;
    };

} // namespace fegtb

#endif /* fegtbio_h */
