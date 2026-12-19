// Host tests for the toast policy (levels, cooldowns, cap, startup toast).
#include "titlebar/notify_policy.hpp"

#include <cassert>
#include <cstdint>

using titlebar::NotifyPolicy;
using titlebar::fnv1a;

int main() {
    // default (errors only): warnings, info and trace are silent
    NotifyPolicy p;
    assert(p.allow_event(1, fnv1a("a"), 0));
    assert(!p.allow_event(2, fnv1a("w"), 0));
    assert(!p.allow_event(3, fnv1a("i"), 0));
    assert(!p.allow_event(4, fnv1a("t"), 0));
    assert(!p.allow_event(0, fnv1a("z"), 0));     // out-of-range levels never toast
    assert(!p.allow_event(5, fnv1a("z"), 0));

    // levels are cumulative
    NotifyPolicy w; w.configure(2, true);
    assert(w.allow_event(1, 1, 0));
    assert(w.allow_event(2, 2, 0));
    assert(!w.allow_event(3, 3, 0));
    NotifyPolicy t; t.configure(4, true);
    assert(t.allow_event(3, 3, 0));
    assert(t.allow_event(4, 4, 0));

    // off silences everything, including errors; out-of-range settings are clamped
    NotifyPolicy off; off.configure(0, true);
    assert(!off.allow_event(1, 1, 0));
    NotifyPolicy hi; hi.configure(99, true);
    assert(hi.allow_event(4, 1, 0));
    NotifyPolicy lo; lo.configure(-3, true);
    assert(!lo.allow_event(1, 1, 0));

    // per-key cooldown: errors 30 s, info 3 s, trace 15 s; other keys are independent
    NotifyPolicy c; c.configure(4, true);
    const auto k = fnv1a("overlay.send");
    assert(c.allow_event(1, k, 1000));
    assert(!c.allow_event(1, k, 1000 + 29999));
    assert(c.allow_event(1, k, 1000 + 30000));
    assert(c.allow_event(1, fnv1a("other"), 1001));
    assert(c.allow_event(3, fnv1a("info"), 0));
    assert(!c.allow_event(3, fnv1a("info"), 2999));
    assert(c.allow_event(3, fnv1a("info"), 3000));
    assert(c.allow_event(4, fnv1a("trace"), 0));
    assert(!c.allow_event(4, fnv1a("trace"), 14999));
    assert(c.allow_event(4, fnv1a("trace"), 15000));
    // a clock that steps backwards does not let a key spam
    NotifyPolicy back; back.configure(1, true);
    assert(back.allow_event(1, k, 50000));
    assert(back.allow_event(1, k, 100));          // older time: treated as a fresh window

    // hard cap per run: distinct keys cannot bury the screen
    NotifyPolicy cap; cap.configure(1, true);
    unsigned shown = 0;
    for (std::uint32_t i = 0; i < 200; ++i)
        if (cap.allow_event(1, i + 1000, 0)) ++shown;
    assert(shown == NotifyPolicy::kMaxToasts);
    assert(cap.toasts() == NotifyPolicy::kMaxToasts);
    assert(!cap.allow_event(1, 9999999, 0));
    assert(!cap.allow_startup(10000, 0));          // the cap covers the startup toast too

    // startup toast: once, only after the delay, only when enabled
    NotifyPolicy s;
    assert(!s.allow_startup(1499, 0));
    assert(s.allow_startup(1500, 0));
    assert(!s.allow_startup(9000, 0));             // never twice
    NotifyPolicy s2; s2.configure(1, false);
    assert(!s2.allow_startup(5000, 0));            // disabled: silent...
    s2.configure(1, true);
    assert(!s2.allow_startup(6000, 0));            // ...and the decision is not retried
    NotifyPolicy s3;
    assert(!s3.allow_startup(100, 5000));          // clock before start: not due
    assert(s3.allow_startup(6500, 5000));

    // the startup toast counts toward the cap
    NotifyPolicy sc; sc.configure(1, true);
    assert(sc.allow_startup(2000, 0));
    unsigned rest = 0;
    for (std::uint32_t i = 0; i < 200; ++i)
        if (sc.allow_event(1, i + 5000, 0)) ++rest;
    assert(rest == NotifyPolicy::kMaxToasts - 1);

    // the slot table (40) is larger than the toast cap (30), so every allowed key always gets
    // a slot and a recent key can never be forgotten and re-toasted inside its cooldown
    static_assert(NotifyPolicy::kMaxKeys >= NotifyPolicy::kMaxToasts, "slots must cover the cap");
    NotifyPolicy fill; fill.configure(1, true);
    for (std::uint32_t i = 0; i < NotifyPolicy::kMaxToasts; ++i)
        assert(fill.allow_event(1, i + 1, 100));
    for (std::uint32_t i = 0; i < NotifyPolicy::kMaxToasts; ++i)
        assert(!fill.allow_event(1, i + 1, 200));   // all still in cooldown (and capped)
    return 0;
}
