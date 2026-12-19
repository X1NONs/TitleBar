/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Decides when a system toast may be shown. Pure logic (no I/O, no clock), so it is unit-tested
 * on the host. Mirrors PrefBar's notification behaviour:
 *   debug_notify  0 off | 1 errors | 2 +warnings | 3 +milestones | 4 +trace   (default 1)
 *   startup       one "TitleBar V<x> by X1NONs" toast shortly after launch      (default on)
 * Flood protection: one toast per event key per cooldown, and a hard cap per run, so a fault
 * loop can never bury the screen in notifications.
 * Callers serialise access.
 */
#ifndef TITLEBAR_NOTIFY_POLICY_HPP
#define TITLEBAR_NOTIFY_POLICY_HPP

#include <cstdint>

namespace titlebar {

constexpr std::uint32_t fnv1a(const char* s) noexcept {
    std::uint32_t h = 2166136261u;
    for (; s && *s; ++s) {
        h ^= static_cast<std::uint8_t>(*s);
        h *= 16777619u;
    }
    return h;
}

class NotifyPolicy {
public:
    static constexpr unsigned kMaxKeys = 40;
    static constexpr unsigned kMaxToasts = 30;
    static constexpr std::uint64_t kStartupDelayMs = 1500;

    void configure(int level, bool startup) noexcept {
        level_ = level < 0 ? 0 : (level > 4 ? 4 : level);
        startup_ = startup;
    }

    /* Levels follow the log: 1 error, 2 warning, 3 info, 4 trace. A true result consumes a slot. */
    bool allow_event(int level, std::uint32_t key, std::uint64_t now_ms) noexcept {
        if (level < 1 || level > level_ || toasts_ >= kMaxToasts)
            return false;
        Slot* slot = nullptr;
        for (auto& s : slots_)
            if (s.used && s.key == key) { slot = &s; break; }
        if (slot && now_ms >= slot->last_ms && now_ms - slot->last_ms < cooldown_ms(level))
            return false;
        if (!slot) {
            slot = &slots_[0];
            for (auto& s : slots_) {
                if (!s.used) { slot = &s; break; }
                if (s.last_ms < slot->last_ms) slot = &s;
            }
        }
        slot->used = true;
        slot->key = key;
        slot->last_ms = now_ms;
        ++toasts_;
        return true;
    }

    /* True once, at least kStartupDelayMs after start, if the startup toast is enabled. */
    bool allow_startup(std::uint64_t now_ms, std::uint64_t start_ms) noexcept {
        if (startup_sent_ || now_ms < start_ms || now_ms - start_ms < kStartupDelayMs)
            return false;
        startup_sent_ = true;   /* decided once, whatever the setting */
        if (!startup_ || toasts_ >= kMaxToasts)
            return false;
        ++toasts_;
        return true;
    }

    unsigned toasts() const noexcept { return toasts_; }

private:
    struct Slot { bool used = false; std::uint32_t key = 0; std::uint64_t last_ms = 0; };

    static constexpr std::uint64_t cooldown_ms(int level) noexcept {
        return level <= 2 ? 30000u : (level == 3 ? 3000u : 15000u);
    }

    Slot slots_[kMaxKeys]{};
    unsigned toasts_ = 0;
    int level_ = 1;
    bool startup_ = true;
    bool startup_sent_ = false;
};

} // namespace titlebar

#endif /* TITLEBAR_NOTIFY_POLICY_HPP */
