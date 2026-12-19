/*
 * TitleBar runtime logging.
 * This is intentionally independent of the overlay publisher: controller and
 * HTTP diagnostics remain available even when the UDP renderer channel fails.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "titlebar/runtime_log.h"

#include "titlebar/notification.h"
#include "titlebar/notify_policy.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef TITLEBAR_VERSION
#define TITLEBAR_VERSION "0.1.0"
#endif

namespace {

constexpr char kDebugPath[] = "/data/titlebar/debug.log";
constexpr char kBootPath[] = "/data/titlebar/boot.log";
constexpr off_t kDebugLimit = 128 * 1024;
constexpr off_t kBootLimit = 32 * 1024;

pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;
std::uint64_t g_start_us = 0;

/* Toast decisions are serialised separately from the log file, and the toast itself is sent
 * outside g_log_mutex so a slow notification call can never stall logging. */
pthread_mutex_t g_notify_mutex = PTHREAD_MUTEX_INITIALIZER;
titlebar::NotifyPolicy g_policy;
std::uint64_t g_policy_start_ms = 0;

std::uint64_t monotonic_us() noexcept {
    timespec ts{};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000ULL +
        static_cast<std::uint64_t>(ts.tv_nsec) / 1000ULL;
}

/* Call with g_notify_mutex held. */
void startup_toast_if_due_locked() noexcept {
    const std::uint64_t now_ms = monotonic_us() / 1000ULL;
    if (g_policy_start_ms == 0)
        g_policy_start_ms = now_ms;
    if (g_policy.allow_startup(now_ms, g_policy_start_ms))
        titlebar_notify_send("TitleBar V" TITLEBAR_VERSION " by X1NONs");
}

void rotate_if_needed(const char* path, off_t limit) noexcept {
    struct stat status{};
    if (!path || stat(path, &status) != 0 || status.st_size <= limit)
        return;
    char backup[192]{};
    std::snprintf(backup, sizeof(backup), "%s.1", path);
    (void)unlink(backup);
    (void)rename(path, backup);
}

const char* level_name(int level) noexcept {
    switch (level) {
    case 1: return "ERROR";
    case 2: return "WARN ";
    case 3: return "INFO ";
    case 4: return "TRACE";
    default: return "?????";
    }
}

} // namespace

extern "C" void titlebar_debug_event(
    int level, const char* key, const char* format, ...) {
    if (!key || !format)
        return;
    if (level < 1)
        level = 1;
    if (level > 4)
        level = 4;

    char message[768]{};
    va_list args;
    va_start(args, format);
    (void)std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    pthread_mutex_lock(&g_log_mutex);
    const std::uint64_t now = monotonic_us();
    if (g_start_us == 0)
        g_start_us = now;
    rotate_if_needed(kDebugPath, kDebugLimit);
    FILE* file = std::fopen(kDebugPath, "a");
    if (file) {
        const double elapsed = now >= g_start_us
            ? static_cast<double>(now - g_start_us) / 1000000.0
            : 0.0;
        std::fprintf(file, "[%9.3f] %s %-20.20s %s\n",
                     elapsed, level_name(level), key, message);
        (void)std::fflush(file);
        std::fclose(file);
    }
    pthread_mutex_unlock(&g_log_mutex);

    pthread_mutex_lock(&g_notify_mutex);
    startup_toast_if_due_locked();
    if (g_policy.allow_event(level, titlebar::fnv1a(key), monotonic_us() / 1000ULL)) {
        char toast[256]{};
        std::snprintf(toast, sizeof(toast), "TitleBar: %s", message);
        titlebar_notify_send(toast);
    }
    pthread_mutex_unlock(&g_notify_mutex);
}

extern "C" void titlebar_notify_configure(int level, int startup) {
    pthread_mutex_lock(&g_notify_mutex);
    g_policy.configure(level, startup != 0);
    pthread_mutex_unlock(&g_notify_mutex);
}

extern "C" void titlebar_notify_tick(void) {
    pthread_mutex_lock(&g_notify_mutex);
    startup_toast_if_due_locked();
    pthread_mutex_unlock(&g_notify_mutex);
}

extern "C" void titlebar_boot_stage(
    const char* stage, int rc, int aux) noexcept {
    pthread_mutex_lock(&g_log_mutex);
    rotate_if_needed(kBootPath, kBootLimit);
    FILE* file = std::fopen(kBootPath, "a");
    if (file) {
        std::fprintf(file,
                     "t=%llu pid=%d stage=%s rc=%d aux=%d\n",
                     static_cast<unsigned long long>(monotonic_us()),
                     static_cast<int>(getpid()),
                     stage ? stage : "unknown",
                     rc, aux);
        (void)std::fflush(file);
        std::fclose(file);
    }
    pthread_mutex_unlock(&g_log_mutex);
}
