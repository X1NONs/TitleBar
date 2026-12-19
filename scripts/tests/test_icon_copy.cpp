// Host tests for the renderer's game-icon staging helpers.
#include "titlebar/icon_copy.hpp"

#include <cassert>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
const unsigned char kSig[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};

void write_file(const std::string& path, const std::vector<unsigned char>& bytes) {
    FILE* f = std::fopen(path.c_str(), "wb");
    assert(f);
    if (!bytes.empty())
        assert(std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
    std::fclose(f);
}
std::vector<unsigned char> read_file(const std::string& path) {
    std::vector<unsigned char> out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    unsigned char b[512];
    for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) out.insert(out.end(), b, b + n);
    std::fclose(f);
    return out;
}
bool exists(const std::string& p) { return access(p.c_str(), F_OK) == 0; }
std::vector<unsigned char> png(size_t body) {
    std::vector<unsigned char> v(kSig, kSig + 8);
    for (size_t i = 0; i < body; ++i) v.push_back(static_cast<unsigned char>(i * 7));
    return v;
}
}  // namespace

int main() {
    using titlebar::copy_png;
    using titlebar::icon_title_ok;

    // Title IDs become path components: reject anything that could escape or is oversize.
    assert(icon_title_ok("CUSA00001", 16));
    assert(icon_title_ok("PPSA01234", 16));
    assert(icon_title_ok("ABCDEFGHIJKLMNO", 16));          // 15 chars + NUL fits
    assert(!icon_title_ok("ABCDEFGHIJKLMNOP", 16));         // 16 chars does not
    assert(!icon_title_ok("", 16));
    assert(!icon_title_ok(nullptr, 16));
    assert(!icon_title_ok("../etc/passwd", 16));
    assert(!icon_title_ok("A/B", 16));
    assert(!icon_title_ok("A B", 16));
    assert(!icon_title_ok("CUSA.0001", 16));

    char tmpl[] = "/tmp/titlebar-icon-test-XXXXXX";
    assert(mkdtemp(tmpl));
    const std::string d = tmpl;

    // valid PNG, larger than the 4 KiB copy buffer, is copied byte for byte
    write_file(d + "/ok.png", png(10000));
    assert(copy_png((d + "/ok.png").c_str(), (d + "/out.png").c_str()));
    assert(read_file(d + "/out.png") == read_file(d + "/ok.png"));

    // not a PNG: refused, and no partial file is left behind
    write_file(d + "/bad.png", std::vector<unsigned char>(5000, 'x'));
    assert(!copy_png((d + "/bad.png").c_str(), (d + "/bad_out.png").c_str()));
    assert(!exists(d + "/bad_out.png"));

    // shorter than a signature, and empty
    write_file(d + "/short.png", std::vector<unsigned char>(kSig, kSig + 4));
    assert(!copy_png((d + "/short.png").c_str(), (d + "/short_out.png").c_str()));
    assert(!exists(d + "/short_out.png"));
    write_file(d + "/empty.png", {});
    assert(!copy_png((d + "/empty.png").c_str(), (d + "/empty_out.png").c_str()));
    assert(!exists(d + "/empty_out.png"));

    // over the size cap: refused and cleaned up
    write_file(d + "/big.png", png(5000));
    assert(!copy_png((d + "/big.png").c_str(), (d + "/big_out.png").c_str(), 1000));
    assert(!exists(d + "/big_out.png"));

    // missing source, unwritable destination
    assert(!copy_png((d + "/missing.png").c_str(), (d + "/m_out.png").c_str()));
    assert(!exists(d + "/m_out.png"));
    assert(!copy_png((d + "/ok.png").c_str(), (d + "/no_such_dir/x.png").c_str()));

    std::system(("rm -rf " + d).c_str());
    return 0;
}
