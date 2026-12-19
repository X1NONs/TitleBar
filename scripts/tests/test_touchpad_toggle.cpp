/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "titlebar/touchpad_toggle.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>

using titlebar::TouchpadHold;
using titlebar::TouchpadTripleClick;

static void click(TouchpadTripleClick& d, std::uint64_t t) {
    assert(!d.update(true, t));
    assert(!d.update(true, t + 1)); // held state must not count as another click
    assert(!d.update(false, t + 2));
}

int main() {
    TouchpadTripleClick d;
    click(d, 100);
    click(d, 400);
    assert(d.update(true, 800)); // third distinct press inside 1.5s
    assert(!d.update(false, 802));

    click(d, 2000);
    click(d, 3700); // outside the window: this begins a new sequence
    assert(!d.update(true, 3900)); // second press in the restarted sequence
    assert(!d.update(false, 3901));
    assert(d.update(true, 4100)); // third press toggles

    d.reset();
    click(d, 5000);
    click(d, 5200);
    assert(d.update(true, 5400));
    std::cout << "TitleBar touchpad triple-click test: PASS\n";

    // ---- hold-to-close gesture ----
    TouchpadHold h;                       // 3000 ms
    assert(!h.update(false, 100));
    assert(!h.update(true, 1000));        // press starts
    assert(!h.update(true, 2900));        // 1900 ms: not yet
    assert(!h.update(true, 3999));        // 2999 ms: still not
    assert(h.update(true, 4000));         // exactly 3000 ms: fires
    assert(!h.update(true, 4100));        // fires once per hold
    assert(!h.update(true, 9000));
    assert(!h.update(false, 9001));       // release re-arms
    assert(!h.update(true, 9100));
    assert(!h.update(true, 11000));       // short second hold
    assert(!h.update(false, 11001));
    assert(!h.update(true, 12000));       // released early: must not fire later
    assert(!h.update(true, 14999));
    assert(h.update(true, 15000));

    // a quick triple-click is not a hold
    TouchpadHold quick;
    for (std::uint64_t t = 0; t < 3000; t += 300) {
        assert(!quick.update(true, t));
        assert(!quick.update(false, t + 100));
    }

    // a clock that steps backwards restarts the hold rather than firing early
    TouchpadHold clock;
    assert(!clock.update(true, 10000));
    assert(!clock.update(true, 20));      // time went backwards
    assert(!clock.update(true, 2900));
    assert(clock.update(true, 3020));     // 3000 ms after the restart

    // reset() disarms an in-progress hold
    TouchpadHold r(500);
    assert(!r.update(true, 0));
    r.reset();
    assert(!r.update(true, 600));         // new press starts at 600, not 0
    assert(r.update(true, 1100));

    // custom duration
    TouchpadHold fast(250);
    assert(!fast.update(true, 0));
    assert(fast.update(true, 250));
    std::cout << "TitleBar touchpad hold test: PASS\n";
}
