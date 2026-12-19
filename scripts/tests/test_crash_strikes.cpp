#include "titlebar/crash_strikes.hpp"

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

int main() {
    char dir[] = "/tmp/titlebar_strikes_XXXXXX";
    assert(mkdtemp(dir) != nullptr);

    char path[128];
    titlebar::renderer_crash_strike_path(0x04030000U, dir, path, sizeof path);
    assert(std::string(path) == std::string(dir) + "/shellui_crash_04030000");

    /* no file: zero strikes, never blocked */
    assert(titlebar::renderer_crash_strikes(path) == 0);
    assert(!titlebar::renderer_crash_blocked(path, false));

    /* one strike is not enough to block (could be an unrelated ShellUI restart) */
    assert(titlebar::renderer_crash_strike_add(path) == 1);
    assert(titlebar::renderer_crash_strikes(path) == 1);
    assert(!titlebar::renderer_crash_blocked(path, false));

    /* second strike blocks, force override unblocks */
    assert(titlebar::renderer_crash_strike_add(path) == 2);
    assert(titlebar::renderer_crash_blocked(path, false));
    assert(!titlebar::renderer_crash_blocked(path, true));

    /* strikes are per firmware */
    char other[128];
    titlebar::renderer_crash_strike_path(0x13400000U, dir, other, sizeof other);
    assert(titlebar::renderer_crash_strikes(other) == 0);
    assert(!titlebar::renderer_crash_blocked(other, false));

    /* a successful start clears the counter */
    titlebar::renderer_crash_strikes_clear(path);
    assert(titlebar::renderer_crash_strikes(path) == 0);
    assert(!titlebar::renderer_crash_blocked(path, false));

    /* garbage / huge file content is handled safely */
    {
        std::FILE* fp = std::fopen(path, "w");
        assert(fp);
        std::fputs("not a number\n", fp);
        std::fclose(fp);
        assert(titlebar::renderer_crash_strikes(path) == 0);
        fp = std::fopen(path, "w");
        std::fputs("4000000000\n", fp);
        std::fclose(fp);
        assert(titlebar::renderer_crash_strikes(path) == 1000);
    }

    /* empty / null path is a harmless no-op (unknown SDK) */
    assert(titlebar::renderer_crash_strikes(nullptr) == 0);
    assert(titlebar::renderer_crash_strike_add("") == 0);
    titlebar::renderer_crash_strikes_clear(nullptr);
    assert(!titlebar::renderer_crash_blocked("", false));

    titlebar::renderer_crash_strikes_clear(path);
    rmdir(dir);
    std::cout << "TitleBar crash-strike test: PASS\n";
}
