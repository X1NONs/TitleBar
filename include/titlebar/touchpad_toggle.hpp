/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <cstdint>

namespace titlebar {

/* Detect three distinct button-press edges inside one bounded time window.
 * A held button never counts twice; a late click starts a new sequence. */
class TouchpadTripleClick {
public:
    explicit constexpr TouchpadTripleClick(std::uint64_t window_ms = 1500) noexcept
        : window_ms_(window_ms) {}

    bool update(bool pressed, std::uint64_t now_ms) noexcept {
        bool toggled = false;
        if (pressed && !was_pressed_) {
            if (click_count_ == 0 || now_ms < first_click_ms_ ||
                now_ms - first_click_ms_ > window_ms_) {
                click_count_ = 1;
                first_click_ms_ = now_ms;
            } else {
                ++click_count_;
            }
            if (click_count_ >= 3) {
                click_count_ = 0;
                first_click_ms_ = 0;
                toggled = true;
            }
        }
        was_pressed_ = pressed;
        return toggled;
    }

    void reset() noexcept {
        was_pressed_ = false;
        click_count_ = 0;
        first_click_ms_ = 0;
    }

private:
    std::uint64_t window_ms_;
    std::uint64_t first_click_ms_ = 0;
    unsigned click_count_ = 0;
    bool was_pressed_ = false;
};

/* Detect one continuous press held for hold_ms. Fires exactly once per hold and re-arms on
 * release. A clock that steps backwards restarts the hold instead of firing early. */
class TouchpadHold {
public:
    explicit constexpr TouchpadHold(std::uint64_t hold_ms = 3000) noexcept
        : hold_ms_(hold_ms) {}

    bool update(bool pressed, std::uint64_t now_ms) noexcept {
        if (!pressed) {
            active_ = false;
            fired_ = false;
            return false;
        }
        if (!active_ || now_ms < since_ms_) {
            active_ = true;
            fired_ = false;
            since_ms_ = now_ms;
            return false;
        }
        if (!fired_ && now_ms - since_ms_ >= hold_ms_) {
            fired_ = true;
            return true;
        }
        return false;
    }

    void reset() noexcept {
        active_ = false;
        fired_ = false;
        since_ms_ = 0;
    }

private:
    std::uint64_t hold_ms_;
    std::uint64_t since_ms_ = 0;
    bool active_ = false;
    bool fired_ = false;
};

} // namespace titlebar
