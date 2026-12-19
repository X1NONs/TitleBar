/*
 * TitleBar controller.
 * Owns game/ShellUI lifecycle, metadata refresh and renderer startup.
 * Performance sampling is deliberately not part of this process.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "platform/ps5_platform.hpp"
#include "injection/ps5_injection.hpp"
#include "titlebar/game_metadata.h"
#include "titlebar/overlay_service.h"
#include "titlebar/runtime_log.h"
#include "titlebar/overlay_wire.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <cstring>
#include <csignal>
#include <sys/stat.h>
#include <sys/file.h>
#include <time.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

constexpr unsigned kShellUiStableSamples = 5;
constexpr unsigned kGameStableSamples = 3;
constexpr unsigned kGameExitGraceSamples = 5;
constexpr unsigned kPollIntervalUs = 100000;
constexpr std::uint64_t kOverlayRetryIntervalUs = 2000000ULL;
constexpr std::uint64_t kMetadataRetryIntervalUs = 5000000ULL;
constexpr std::uint64_t kRendererWarningDelayUs = 20000000ULL;
constexpr std::uint64_t kRendererWarningRepeatUs = 60000000ULL;
constexpr unsigned kMaxRendererWarnings = 3;
constexpr char kInstanceLockPath[] = "/system_tmp/titlebar.lock";

int acquire_instance_lock() noexcept {
    const int fd = open(kInstanceLockPath, O_CREAT | O_RDWR, 0600);
    if (fd < 0) {
        titlebar_debug_event(1, "instance.lock.open",
                             "cannot open instance lock %s (errno=%d)",
                             kInstanceLockPath, errno);
        return -1;
    }
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        const int saved_errno = errno;
        close(fd);
        titlebar_debug_event(2, "instance.lock.busy",
                             "another TitleBar instance owns the lock (errno=%d)",
                             saved_errno);
        return -1;
    }
    return fd;
}


std::uint64_t monotonic_us() noexcept {
    timespec ts{};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000ULL +
        static_cast<std::uint64_t>(ts.tv_nsec) / 1000ULL;
}

[[noreturn]] void run_controller() noexcept {
    pid_t stable_shellui_pid = -1;
    unsigned stable_shellui_samples = 0;
    pid_t stable_game_pid = -1;
    unsigned stable_game_samples = 0;
    unsigned missing_game_samples = 0;
    pid_t reported_game_pid = -1;
    char reported_title_id[16]{};
    pid_t reported_shellui_pid = -1;
    bool renderer_online = false;
    bool renderer_was_reported = false;
    unsigned renderer_warnings = 0;
    std::uint64_t next_renderer_warning_us = 0;
    std::uint64_t next_overlay_retry_us = 0;
    std::uint64_t next_metadata_retry_us = 0;

    titlebar_debug_event(
        3, "controller.start",
        "metadata controller started; waiting for ShellUI and a game");

    for (;;) {
        /* Touchpad hold: the publisher has sent its final hidden packets. Exiting also
         * releases the instance lock, so TitleBar can be loaded again. */
        if (titlebar_overlay_close_done()) {
            titlebar_debug_event(3, "controller.close",
                                 "closed by touchpad hold; exiting");
            _exit(0);
        }

        titlebar_notify_tick();   /* startup toast */

        const std::uint64_t now = monotonic_us();

        /* ShellUI must be stable before attempting renderer injection. */
        const pid_t observed_shellui_pid =
            titlebar::ps5::observe_shellui_pid();
        if (observed_shellui_pid > 0) {
            if (observed_shellui_pid == stable_shellui_pid) {
                if (stable_shellui_samples < kShellUiStableSamples)
                    ++stable_shellui_samples;
            } else {
                stable_shellui_pid = observed_shellui_pid;
                stable_shellui_samples = 1;
                renderer_online = false;
                renderer_was_reported = false;
                renderer_warnings = 0;
                reported_shellui_pid = -1;
            }
        } else {
            stable_shellui_pid = -1;
            stable_shellui_samples = 0;
            renderer_online = false;
            renderer_was_reported = false;
            renderer_warnings = 0;
        }

        const bool shellui_ready =
            stable_shellui_pid > 0 &&
            stable_shellui_samples >= kShellUiStableSamples;

        if (shellui_ready && reported_shellui_pid != stable_shellui_pid) {
            if (reported_shellui_pid > 0) {
                titlebar_debug_event(
                    2, "shellui.restart",
                    "ShellUI restarted (pid %d -> %d)",
                    static_cast<int>(reported_shellui_pid),
                    static_cast<int>(stable_shellui_pid));
            } else {
                titlebar_debug_event(
                    3, "shellui.ready",
                    "ShellUI detected (pid %d)",
                    static_cast<int>(stable_shellui_pid));
            }
            reported_shellui_pid = stable_shellui_pid;
        }

        /* A failed/incomplete process scan is not treated as a game exit. */
        const titlebar::ps5::ProcessLookupResult game =
            titlebar::ps5::find_game_process();
        bool game_exit_confirmed = false;

        if (game.pid > 0) {
            missing_game_samples = 0;
            if (game.pid == stable_game_pid) {
                if (stable_game_samples < kGameStableSamples)
                    ++stable_game_samples;
            } else {
                stable_game_pid = game.pid;
                stable_game_samples = 1;
            }
        } else if (game.size_query_rc != 0 || game.data_query_rc != 0) {
            if (reported_game_pid > 0) {
                stable_game_pid = reported_game_pid;
                stable_game_samples = kGameStableSamples;
            }
        } else if (reported_game_pid > 0 &&
                   missing_game_samples < kGameExitGraceSamples) {
            ++missing_game_samples;
            stable_game_pid = reported_game_pid;
            stable_game_samples = kGameStableSamples;
        } else {
            stable_game_pid = -1;
            stable_game_samples = 0;
            game_exit_confirmed = reported_game_pid > 0;
        }

        const bool game_ready =
            stable_game_pid > 0 &&
            stable_game_samples >= kGameStableSamples;

        if (!titlebar_overlay_is_running() && now >= next_overlay_retry_us) {
            next_overlay_retry_us = now + kOverlayRetryIntervalUs;
            const int overlay_rc = titlebar_overlay_start();
            titlebar_boot_stage("overlay_watchdog_retry", overlay_rc, 0);
            if (overlay_rc != 0) {
                titlebar_debug_event(
                    2, "overlay.retry",
                    "overlay publisher startup failed (rc=%d)", overlay_rc);
            }
        }

        if (game_ready && reported_game_pid != stable_game_pid) {
            reported_game_pid = stable_game_pid;
            missing_game_samples = 0;
            if (game.title_id[0]) {
                titlebar::ps5::refresh_game_metadata(game.title_id);
                std::snprintf(reported_title_id, sizeof(reported_title_id),
                              "%s", game.title_id);
                next_metadata_retry_us = now + kMetadataRetryIntervalUs;
            } else {
                titlebar::ps5::clear_game_metadata();
                reported_title_id[0] = '\0';
            }
            renderer_warnings = 0;
            next_renderer_warning_us = now + kRendererWarningDelayUs;
            titlebar_debug_event(
                3, "game.detected",
                "game detected (pid=%d title_id=%s)",
                static_cast<int>(stable_game_pid),
                game.title_id[0] ? game.title_id : "unavailable");
        } else if (game_ready && game.title_id[0] &&
                   std::strcmp(reported_title_id, game.title_id) != 0) {
            titlebar::ps5::refresh_game_metadata(game.title_id);
            std::snprintf(reported_title_id, sizeof(reported_title_id),
                          "%s", game.title_id);
            next_metadata_retry_us = now + kMetadataRetryIntervalUs;
            titlebar_debug_event(
                3, "game.metadata",
                "game metadata became available (title_id=%s)", game.title_id);
        } else if (game_ready && game.title_id[0] &&
                   now >= next_metadata_retry_us) {
            titlebar_game_metadata_t current_metadata{};
            (void)titlebar_game_metadata_snapshot(&current_metadata);
            const std::uint8_t required_metadata =
                TITLEBAR_METADATA_HAS_TITLE_ID |
                TITLEBAR_METADATA_HAS_TITLE |
                TITLEBAR_METADATA_HAS_VERSION;
            if ((current_metadata.flags & required_metadata) != required_metadata) {
                titlebar::ps5::refresh_game_metadata(game.title_id);
                titlebar_debug_event(
                    4, "game.metadata.retry",
                    "retrying installed-title metadata for %s", game.title_id);
            }
            next_metadata_retry_us = now + kMetadataRetryIntervalUs;
        } else if (game_exit_confirmed && reported_game_pid > 0) {
            titlebar_debug_event(
                3, "game.exited",
                "game process exited (pid=%d)",
                static_cast<int>(reported_game_pid));
            reported_game_pid = -1;
            reported_title_id[0] = '\0';
            next_metadata_retry_us = 0;
            missing_game_samples = 0;
            titlebar::ps5::clear_game_metadata();
        }

        /* Do not inject into the home screen; wait for a confirmed game. */
        if (!renderer_online && game_ready && shellui_ready)
            renderer_online = titlebar::ps5::ensure_shellui_renderer();

        if (renderer_online && !renderer_was_reported) {
            renderer_was_reported = true;
            titlebar_debug_event(
                3, "renderer.online",
                "TitleBar renderer online in ShellUI (pid=%d)",
                static_cast<int>(stable_shellui_pid));
        } else if (!renderer_online && renderer_was_reported) {
            renderer_was_reported = false;
            renderer_warnings = 0;
            next_renderer_warning_us = now + kRendererWarningDelayUs;
            titlebar_debug_event(
                2, "renderer.lost",
                "renderer lost after ShellUI change; waiting to reinject");
        }

        if (!renderer_online && game_ready && shellui_ready &&
            renderer_warnings < kMaxRendererWarnings &&
            now >= next_renderer_warning_us) {
            ++renderer_warnings;
            next_renderer_warning_us = now + kRendererWarningRepeatUs;
            titlebar_debug_event(
                2, "renderer.pending",
                "renderer is not online yet (ShellUI stability=%u/%u)",
                stable_shellui_samples, kShellUiStableSamples);
        }

        usleep(kPollIntervalUs);
    }
}

} // namespace

extern "C" int main() {
    const int mkdir_rc = mkdir("/data/titlebar", 0777);
    titlebar_boot_stage("entry", mkdir_rc, errno);

    const int instance_lock_fd = acquire_instance_lock();
    if (instance_lock_fd < 0)
        return 1;
    (void)instance_lock_fd; /* Keep the descriptor open for process lifetime. */

    errno = 0;
    const auto previous_sigpipe = signal(SIGPIPE, SIG_IGN);
    titlebar_boot_stage(
        "after_sigpipe",
        previous_sigpipe == SIG_ERR ? -1 : 0,
        previous_sigpipe == SIG_ERR ? errno : 0);

#ifdef SYS_thr_set_name
    errno = 0;
    const long name_rc = syscall(SYS_thr_set_name, -1L, "TitleBar.elf");
    const int name_errno = errno;
#else
    const long name_rc = -1;
    const int name_errno = ENOSYS;
#endif
    titlebar_debug_event(
        name_rc == 0 ? 3 : 2, "process.name",
        "main thread name request rc=%ld errno=%d", name_rc, name_errno);

    const int overlay_rc = titlebar_overlay_start();
    if (overlay_rc == 0) {
        titlebar_debug_event(
            3, "overlay.start",
            "metadata overlay publisher startup requested");
    } else {
        titlebar_debug_event(
            2, "overlay.start",
            "overlay publisher did not start (rc=%d); watchdog retries enabled",
            overlay_rc);
    }

    titlebar_boot_stage("runtime_start", overlay_rc, 0);

    run_controller();
}
