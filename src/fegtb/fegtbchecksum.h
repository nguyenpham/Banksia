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
/*
 The 128-bit checksum of a Felicity tablebase file, the counterpart of the
 16 bytes Syzygy files carry at their end.
*/

#ifndef FEGTBCHECKSUM_H
#define FEGTBCHECKSUM_H

#include <atomic>
#include <cstdint>
#include <string>

namespace fegtb {

    const int EGTB_CHECKSUM_OFFSET = 112;
    const int EGTB_CHECKSUM_SIZE = 16;

    /// The checksum is the first 16 bytes of the SHA-256 of the whole file with the 16 bytes at
    /// EGTB_CHECKSUM_OFFSET taken as zero. All zero as the stored value means "no checksum yet".
    struct FileChecksum {
        uint8_t bytes[EGTB_CHECKSUM_SIZE] = {};

        bool isZero() const;
        bool operator==(const FileChecksum& o) const;
        std::string toHex() const;
    };

    enum class ChecksumResult { good, bad, absent, error };

    /// Hashes the file (reading it once, in 4 MB pieces). `keepGoing` can be cleared from another
    /// thread to stop; false is returned then, as for an unreadable or too small file.
    bool computeFileChecksum(const std::string& path, FileChecksum& out, const std::atomic<bool>* keepGoing = nullptr);

    /// The stored value; false when the file cannot be read or is shorter than a header.
    bool readStoredChecksum(const std::string& path, FileChecksum& out);

    /// Writes the 16 bytes into the header (the only bytes of the file touched).
    bool writeStoredChecksum(const std::string& path, const FileChecksum& value);

    /// good / bad: the stored value against the computed one; absent: nothing stored (`computed` is
    /// still filled); error: unreadable, or stopped half way.
    ChecksumResult verifyFileChecksum(const std::string& path, FileChecksum* computed = nullptr,
                                      const std::atomic<bool>* keepGoing = nullptr);

} // namespace fegtb

#endif // FEGTBCHECKSUM_H
