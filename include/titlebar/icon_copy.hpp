/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Game-icon staging helpers for the ShellUI renderer.
 *
 * ShellUI cannot read /data and loading a file it cannot read can hang the console, so the
 * renderer copies the icon itself and only ever loads a copy that passed these checks.
 * Pure stdio, so it is unit-tested on the host.
 */
#ifndef TITLEBAR_ICON_COPY_HPP
#define TITLEBAR_ICON_COPY_HPP

#include <cstddef>
#include <cstdio>
#include <cstring>

namespace titlebar {

constexpr std::size_t kIconMaxBytes = 4u * 1024u * 1024u;

/* A Title ID becomes part of file paths: allow only [A-Za-z0-9_] and require it to fit. */
inline bool icon_title_ok(const char* id, std::size_t capacity) noexcept {
    if (!id || !id[0])
        return false;
    for (std::size_t n = 0; id[n]; ++n) {
        const char c = id[n];
        const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                        (c >= 'a' && c <= 'z') || c == '_';
        if (!ok || n + 1 >= capacity)
            return false;
    }
    return true;
}

/* Copy a PNG, refusing anything without a PNG signature or above max_bytes. A failed copy
 * leaves no partial file behind. */
inline bool copy_png(const char* src, const char* dst,
                     std::size_t max_bytes = kIconMaxBytes) noexcept {
    static const unsigned char kSig[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    std::FILE* in = std::fopen(src, "rb");
    if (!in)
        return false;
    std::FILE* out = std::fopen(dst, "wb");
    if (!out) {
        std::fclose(in);
        return false;
    }
    unsigned char buf[4096];
    std::size_t total = 0;
    bool ok = true;
    for (;;) {
        const std::size_t n = std::fread(buf, 1, sizeof(buf), in);
        if (n == 0)
            break;
        if (total == 0 && (n < sizeof(kSig) || std::memcmp(buf, kSig, sizeof(kSig)) != 0)) {
            ok = false;
            break;
        }
        total += n;
        if (total > max_bytes || std::fwrite(buf, 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    if (std::ferror(in))
        ok = false;
    std::fclose(in);
    if (std::fclose(out) != 0)
        ok = false;
    if (!ok || total == 0) {
        std::remove(dst);
        return false;
    }
    return true;
}

}  // namespace titlebar

#endif /* TITLEBAR_ICON_COPY_HPP */
