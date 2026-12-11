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

#include "fegtbchecksum.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace fegtb {

namespace {

    /// SHA-256 (FIPS 180-4), small and portable; the digest is checked against `shasum -a 256`
    class Sha256
    {
    public:
        Sha256() { reset(); }

        void reset()
        {
            static const uint32_t init[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                              0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
            memcpy(h_, init, sizeof(h_));
            len_ = 0;
            fill_ = 0;
        }

        void update(const uint8_t* p, size_t n)
        {
            len_ += n;
            if (fill_) {
                const auto k = std::min(n, sizeof(buf_) - fill_);
                memcpy(buf_ + fill_, p, k);
                fill_ += k;
                p += k;
                n -= k;
                if (fill_ == sizeof(buf_)) {
                    block(buf_);
                    fill_ = 0;
                }
            }
            for (; n >= 64; p += 64, n -= 64) {
                block(p);
            }
            if (n) {
                memcpy(buf_, p, n);
                fill_ = n;
            }
        }

        void finish(uint8_t out[32])
        {
            const uint64_t bits = len_ * 8;
            uint8_t pad[72] = { 0x80 };
            const size_t padLen = (fill_ < 56 ? 56 : 120) - fill_;
            for (int i = 0; i < 8; i++) {
                pad[padLen + i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
            }
            update(pad, padLen + 8);
            for (int i = 0; i < 8; i++) {
                out[4 * i] = static_cast<uint8_t>(h_[i] >> 24);
                out[4 * i + 1] = static_cast<uint8_t>(h_[i] >> 16);
                out[4 * i + 2] = static_cast<uint8_t>(h_[i] >> 8);
                out[4 * i + 3] = static_cast<uint8_t>(h_[i]);
            }
        }

    private:
        static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

        void block(const uint8_t* p)
        {
            static const uint32_t k[64] = {
                0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
                0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
                0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
                0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
                0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
                0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
                0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
                0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
            };
            uint32_t w[64];
            for (int i = 0; i < 16; i++) {
                w[i] = (uint32_t(p[4 * i]) << 24) | (uint32_t(p[4 * i + 1]) << 16) | (uint32_t(p[4 * i + 2]) << 8)
                       | uint32_t(p[4 * i + 3]);
            }
            for (int i = 16; i < 64; i++) {
                const auto s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
                const auto s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            auto a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
            for (int i = 0; i < 64; i++) {
                const auto t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
                const auto t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
                h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
            }
            h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d; h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
        }

        uint32_t h_[8];
        uint64_t len_;
        uint8_t buf_[64];
        size_t fill_;
    };

    struct FileCloser
    {
        void operator()(FILE* f) const { if (f) fclose(f); }
    };
    using FilePtr = std::unique_ptr<FILE, FileCloser>;

} // namespace

bool FileChecksum::isZero() const
{
    for (auto b : bytes) {
        if (b) return false;
    }
    return true;
}

bool FileChecksum::operator==(const FileChecksum& o) const
{
    return memcmp(bytes, o.bytes, sizeof(bytes)) == 0;
}

std::string FileChecksum::toHex() const
{
    static const char* digits = "0123456789abcdef";
    std::string s;
    for (auto b : bytes) {
        s += digits[b >> 4];
        s += digits[b & 15];
    }
    return s;
}

bool computeFileChecksum(const std::string& path, FileChecksum& out, const std::atomic<bool>* keepGoing)
{
    FilePtr f(fopen(path.c_str(), "rb"));
    if (!f) {
        return false;
    }
    std::vector<uint8_t> buf(4 << 20);
    Sha256 sha;
    uint64_t pos = 0;
    for (;;) {
        if (keepGoing && !*keepGoing) {
            return false;
        }
        const auto n = fread(buf.data(), 1, buf.size(), f.get());
        if (n == 0) {
            break;
        }
        /// the stored checksum counts as zero, so that stamping does not change what is hashed
        const uint64_t from = EGTB_CHECKSUM_OFFSET, to = from + EGTB_CHECKSUM_SIZE;
        if (pos < to && pos + n > from) {
            const auto a = std::max<uint64_t>(pos, from), b = std::min<uint64_t>(pos + n, to);
            memset(buf.data() + (a - pos), 0, b - a);
        }
        sha.update(buf.data(), n);
        pos += n;
    }
    if (ferror(f.get()) || pos < static_cast<uint64_t>(EGTB_CHECKSUM_OFFSET + EGTB_CHECKSUM_SIZE)) {
        return false;
    }
    uint8_t digest[32];
    sha.finish(digest);
    memcpy(out.bytes, digest, EGTB_CHECKSUM_SIZE);
    return true;
}

bool readStoredChecksum(const std::string& path, FileChecksum& out)
{
    FilePtr f(fopen(path.c_str(), "rb"));
    if (!f || fseek(f.get(), EGTB_CHECKSUM_OFFSET, SEEK_SET) != 0) {
        return false;
    }
    return fread(out.bytes, 1, EGTB_CHECKSUM_SIZE, f.get()) == static_cast<size_t>(EGTB_CHECKSUM_SIZE);
}

bool writeStoredChecksum(const std::string& path, const FileChecksum& value)
{
    FilePtr f(fopen(path.c_str(), "r+b"));
    if (!f || fseek(f.get(), EGTB_CHECKSUM_OFFSET, SEEK_SET) != 0) {
        return false;
    }
    return fwrite(value.bytes, 1, EGTB_CHECKSUM_SIZE, f.get()) == static_cast<size_t>(EGTB_CHECKSUM_SIZE)
           && fflush(f.get()) == 0;
}

ChecksumResult verifyFileChecksum(const std::string& path, FileChecksum* computed, const std::atomic<bool>* keepGoing)
{
    FileChecksum stored, now;
    if (!readStoredChecksum(path, stored) || !computeFileChecksum(path, now, keepGoing)) {
        return ChecksumResult::error;
    }
    if (computed) {
        *computed = now;
    }
    return stored.isZero() ? ChecksumResult::absent : (stored == now ? ChecksumResult::good : ChecksumResult::bad);
}

} // namespace fegtb
