/*
 * TitleBar metadata overlay publisher.
 * This module owns configuration, display-row composition and the loopback
 * packet heartbeat. It has no FPS, sensor, DCE or performance-sampling code.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "titlebar/overlay_service.h"
#include "titlebar/game_metadata.h"
#include "titlebar/overlay_wire.h"
#include "titlebar/runtime_log.h"

#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr char kConfigPath[] = "/data/titlebar/titlebar.conf";
constexpr unsigned kPublishIntervalUs = 250000;
constexpr unsigned kConfigRefreshInterval = 4; /* 1 second */
constexpr unsigned kClosePackets = 4;          /* hidden packets sent before exit (~1 s) */

struct OverlayConfig {
    bool overlay = true;
    bool text_shadow = true;
    bool horizontal = false;
    bool touchpad_toggle = true;
    bool touchpad_close = true;     /* hold the touchpad for 3 s to close TitleBar */
    bool background_enabled = true;
    int background_opacity = 70;    /* percent */
    int style = TITLEBAR_STYLE_CARD;
    int debug_notify = 1;           /* toasts: 0 off, 1 errors, 2 +warnings, 3 +info, 4 +trace */
    bool startup_notification = true;
    bool show_game_title = true;
    bool show_title_id = true;
    bool show_game_version = true;
    bool show_game_artwork = true;
    int font_size = 26;
    int corner = TITLEBAR_CORNER_TL;
    int margin_x = 24;
    int margin_y = 24;
    int horizontal_spacing = 0; /* 0 medium, 1 short, 2 long */
    int horizontal_alignment = 0; /* 0 center, 1 left, 2 right */
    float red = 0.95f;
    float green = 0.95f;
    float blue = 0.95f;
};

std::atomic<bool> g_running{false};
std::atomic<bool> g_close_done{false};

OverlayConfig default_config() noexcept {
    return OverlayConfig{};
}

void trim(char* value) noexcept {
    if (!value)
        return;
    char* begin = value;
    while (*begin && std::isspace(static_cast<unsigned char>(*begin)))
        ++begin;
    if (begin != value)
        std::memmove(value, begin, std::strlen(begin) + 1);
    std::size_t length = std::strlen(value);
    while (length && std::isspace(static_cast<unsigned char>(value[length - 1])))
        value[--length] = '\0';
}

bool parse_integer(const char* value, int minimum, int maximum, int* out) noexcept {
    if (!value || !*value || !out)
        return false;
    errno = 0;
    char* end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    if (errno || end == value || *end || parsed < minimum || parsed > maximum)
        return false;
    *out = static_cast<int>(parsed);
    return true;
}

bool parse_boolean(const char* value, bool* out) noexcept {
    int parsed = 0;
    if (!parse_integer(value, 0, 1, &parsed) || !out)
        return false;
    *out = parsed != 0;
    return true;
}

bool parse_color(const char* value, OverlayConfig* config) noexcept {
    if (!value || !config || std::strlen(value) != 7 || value[0] != '#')
        return false;
    for (std::size_t i = 1; i < 7; ++i) {
        if (!std::isxdigit(static_cast<unsigned char>(value[i])))
            return false;
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long rgb = std::strtoul(value + 1, &end, 16);
    if (errno || end == value + 1 || *end || rgb > 0xFFFFFFUL)
        return false;
    config->red = static_cast<float>((rgb >> 16) & 0xFFu) / 255.0f;
    config->green = static_cast<float>((rgb >> 8) & 0xFFu) / 255.0f;
    config->blue = static_cast<float>(rgb & 0xFFu) / 255.0f;
    return true;
}

void apply_value(OverlayConfig* config, const char* key, const char* value) noexcept {
    if (!config || !key || !value)
        return;

#define APPLY_BOOL(name, member) \
    if (std::strcmp(key, name) == 0) { (void)parse_boolean(value, &config->member); return; }
#define APPLY_INT(name, member, min_value, max_value) \
    if (std::strcmp(key, name) == 0) { (void)parse_integer(value, min_value, max_value, &config->member); return; }

    APPLY_BOOL("overlay", overlay)
    APPLY_BOOL("text_shadow", text_shadow)
    APPLY_BOOL("overlay_horizontal", horizontal)
    APPLY_BOOL("touchpad_toggle", touchpad_toggle)
    APPLY_BOOL("touchpad_close", touchpad_close)
    APPLY_BOOL("background_enabled", background_enabled)
    APPLY_BOOL("startup_notification", startup_notification)
    APPLY_BOOL("show_game_title", show_game_title)
    APPLY_BOOL("show_title_id", show_title_id)
    APPLY_BOOL("show_game_version", show_game_version)
    APPLY_BOOL("show_game_artwork", show_game_artwork)
    APPLY_INT("overlay_font", font_size, 10, 96)
    APPLY_INT("background_opacity", background_opacity, 0, 100)
    APPLY_INT("debug_notify", debug_notify, 0, 4)
    APPLY_INT("overlay_x", margin_x, 0, 1800)
    APPLY_INT("overlay_y", margin_y, 0, 1000)
#undef APPLY_BOOL
#undef APPLY_INT

    if (std::strcmp(key, "overlay_corner") == 0) {
        if (std::strcmp(value, "0") == 0)
            config->corner = TITLEBAR_CORNER_TL;
        else if (std::strcmp(value, "2") == 0)
            config->corner = TITLEBAR_CORNER_BL;
        return;
    }
    if (std::strcmp(key, "overlay_style") == 0) {
        if (std::strcmp(value, "card") == 0)
            config->style = TITLEBAR_STYLE_CARD;
        else if (std::strcmp(value, "bar") == 0)
            config->style = TITLEBAR_STYLE_BAR;
        else if (std::strcmp(value, "vertical") == 0)
            config->style = TITLEBAR_STYLE_VERTICAL;
        else if (std::strcmp(value, "plain") == 0)
            config->style = TITLEBAR_STYLE_PLAIN;
        return;
    }
    if (std::strcmp(key, "overlay_horizontal_spacing") == 0) {
        if (std::strcmp(value, "short") == 0)
            config->horizontal_spacing = 1;
        else if (std::strcmp(value, "medium") == 0)
            config->horizontal_spacing = 0;
        else if (std::strcmp(value, "long") == 0)
            config->horizontal_spacing = 2;
        return;
    }
    if (std::strcmp(key, "overlay_horizontal_align") == 0) {
        if (std::strcmp(value, "left") == 0)
            config->horizontal_alignment = 1;
        else if (std::strcmp(value, "center") == 0)
            config->horizontal_alignment = 0;
        else if (std::strcmp(value, "right") == 0)
            config->horizontal_alignment = 2;
        return;
    }
    if (std::strcmp(key, "text_color") == 0)
        (void)parse_color(value, config);
}

bool load_config(OverlayConfig* output) noexcept {
    if (!output)
        return false;
    FILE* file = std::fopen(kConfigPath, "r");
    if (!file)
        return false;

    OverlayConfig next = default_config();
    char line[256];
    bool valid = true;
    while (std::fgets(line, sizeof(line), file)) {
        if (!std::strchr(line, '\n') && !std::feof(file)) {
            int ch = 0;
            while ((ch = std::fgetc(file)) != '\n' && ch != EOF) {}
            valid = false;
            continue;
        }
        trim(line);
        if (!line[0] || line[0] == '#' || line[0] == ';' || line[0] == '[')
            continue;
        char* equals = std::strchr(line, '=');
        if (!equals) {
            valid = false;
            continue;
        }
        *equals++ = '\0';
        trim(line);
        trim(equals);
        if (!line[0] || !equals[0]) {
            valid = false;
            continue;
        }
        apply_value(&next, line, equals);
    }
    if (std::ferror(file))
        valid = false;
    std::fclose(file);
    if (!valid)
        return false;
    *output = next;
    return true;
}

void ensure_default_config() noexcept {
    static const char defaults[] =
        "# TitleBar configuration. Boolean values: 0 = off, 1 = on.\n"
        "# Settings are reloaded automatically while TitleBar is running.\n\n"
        "[overlay]\n"
        "overlay=1\n"
        "# Look: card, bar, vertical or plain (card without a background).\n"
        "overlay_style=card\n"
        "text_color=#F2F2F2\n"
        "text_shadow=1\n"
        "overlay_font=26\n"
        "overlay_corner=0\n"
        "overlay_x=24\n"
        "overlay_y=24\n"
        "overlay_horizontal=0\n"
        "overlay_horizontal_spacing=medium\n"
        "overlay_horizontal_align=center\n"
        "background_enabled=1\n"
        "background_opacity=70\n\n"
        "[metadata]\n"
        "show_game_title=1\n"
        "show_title_id=1\n"
        "show_game_version=1\n"
        "show_game_artwork=1\n\n"
        "[input]\n"
        "touchpad_toggle=1\n"
        "# Hold the touchpad button for 3 seconds to close TitleBar completely.\n"
        "touchpad_close=1\n\n"
        "[notifications]\n"
        "# System toasts: 0 off, 1 errors, 2 +warnings, 3 +milestones, 4 +trace.\n"
        "debug_notify=1\n"
        "startup_notification=1\n";

    (void)mkdir("/data/titlebar", 0777);
    const int fd = open(kConfigPath, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0)
        return;
    const char* cursor = defaults;
    std::size_t remaining = sizeof(defaults) - 1;
    bool failed = false;
    while (remaining) {
        const ssize_t written = write(fd, cursor, remaining);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0) {
            failed = true;
            break;
        }
        cursor += written;
        remaining -= static_cast<std::size_t>(written);
    }
    (void)close(fd);
    if (failed)
        (void)unlink(kConfigPath);
}

void append_row(char rows[TITLEBAR_ROWS][TITLEBAR_ROW_LEN],
                unsigned* count, const char* value) noexcept {
    if (!rows || !count || !value || *count >= TITLEBAR_ROWS)
        return;
    char* target = rows[*count];
    std::size_t used = 0;
    for (const unsigned char* source =
             reinterpret_cast<const unsigned char*>(value);
         *source && used + 1 < TITLEBAR_ROW_LEN; ++source) {
        target[used++] = (*source < 0x20u || *source == 0x7Fu)
            ? ' '
            : static_cast<char>(*source);
    }
    target[used] = '\0';
    if (used)
        ++(*count);
}

void copy_field(char* destination, std::size_t capacity,
                const char* source) noexcept {
    if (!destination || capacity == 0)
        return;
    std::memset(destination, 0, capacity);
    if (!source)
        return;
    std::snprintf(destination, capacity, "%s", source);
}

void build_rows(const OverlayConfig& config,
                const titlebar_game_metadata_t& metadata,
                char rows[TITLEBAR_ROWS][TITLEBAR_ROW_LEN],
                unsigned* row_count) noexcept {
    std::memset(rows, 0, sizeof(char) * TITLEBAR_ROWS * TITLEBAR_ROW_LEN);
    *row_count = 0;

    const bool has_game =
        (metadata.flags & TITLEBAR_METADATA_HAS_TITLE_ID) != 0;
    if (!has_game) {
        append_row(rows, row_count, "Waiting for game");
        return;
    }

    if (config.show_game_title) {
        append_row(rows, row_count,
            (metadata.flags & TITLEBAR_METADATA_HAS_TITLE) && metadata.title[0]
                ? metadata.title
                : "Unknown title");
    }
    if (config.show_title_id &&
        (metadata.flags & TITLEBAR_METADATA_HAS_TITLE_ID)) {
        char line[TITLEBAR_ROW_LEN]{};
        std::snprintf(line, sizeof(line), "ID: %s", metadata.title_id);
        append_row(rows, row_count, line);
    }
    if (config.show_game_version) {
        char line[TITLEBAR_ROW_LEN]{};
        if ((metadata.flags & TITLEBAR_METADATA_HAS_VERSION) && metadata.version[0])
            std::snprintf(line, sizeof(line), "Version: %s", metadata.version);
        else
            std::snprintf(line, sizeof(line), "Version: unavailable");
        append_row(rows, row_count, line);
    }
    if (*row_count == 0)
        append_row(rows, row_count, "TitleBar");
}

bool build_packet(const OverlayConfig& config,
                  std::uint64_t sequence,
                  bool overlay_visible,
                  titlebar_wire_t* packet) noexcept {
    if (!packet)
        return false;
    std::memset(packet, 0, sizeof(*packet));

    titlebar_game_metadata_t metadata{};
    (void)titlebar_game_metadata_snapshot(&metadata);

    packet->magic = TITLEBAR_WIRE_MAGIC;
    packet->version = TITLEBAR_WIRE_VERSION;
    packet->size = static_cast<std::uint16_t>(sizeof(*packet));
    packet->sequence = sequence ? sequence : 1;
    packet->corner = static_cast<std::uint8_t>(config.corner);
    packet->font_size = static_cast<std::uint16_t>(config.font_size);
    packet->margin_x = static_cast<float>(config.margin_x);
    packet->margin_y = static_cast<float>(config.margin_y);
    packet->r = config.red;
    packet->g = config.green;
    packet->b = config.blue;
    packet->a = 1.0f;

    const bool game_active =
        (metadata.flags & TITLEBAR_METADATA_HAS_TITLE_ID) != 0;
    std::uint8_t flags = 0;
    if (config.text_shadow)
        flags |= TITLEBAR_WIRE_FLAG_TEXT_SHADOW;
    if (config.touchpad_toggle)
        flags |= TITLEBAR_WIRE_FLAG_TOUCHPAD_TOGGLE;
    if (overlay_visible && game_active)
        flags |= TITLEBAR_WIRE_FLAG_OVERLAY_ENABLED;
    if (config.horizontal) {
        flags |= TITLEBAR_WIRE_FLAG_HORIZONTAL;
        if (config.horizontal_spacing == 1)
            flags |= TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_SHORT;
        else if (config.horizontal_spacing == 2)
            flags |= TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_LONG;
        if (config.horizontal_alignment == 1)
            flags |= TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_LEFT;
        else if (config.horizontal_alignment == 2)
            flags |= TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_RIGHT;
    }
    packet->flags = flags;
    packet->background_opacity = (config.background_enabled && config.background_opacity > 0)
        ? static_cast<std::uint8_t>(config.background_opacity) : 0;
    if (config.touchpad_close)
        packet->options |= TITLEBAR_WIRE_OPT_TOUCHPAD_CLOSE;
    packet->style = static_cast<std::uint8_t>(config.style);

    char rows[TITLEBAR_ROWS][TITLEBAR_ROW_LEN]{};
    unsigned count = 0;
    build_rows(config, metadata, rows, &count);
    packet->rows = static_cast<std::uint8_t>(count);
    for (unsigned i = 0; i < count; ++i)
        copy_field(packet->text[i], sizeof(packet->text[i]), rows[i]);
    /* The renderer finds the game icon from the Title ID itself; empty disables it. */
    if (config.show_game_artwork && game_active)
        copy_field(packet->title_id, sizeof(packet->title_id), metadata.title_id);

    return titlebar_wire_valid(packet, sizeof(*packet)) != 0;
}

void poll_control(int control_fd, bool* overlay_visible, bool* close_requested,
                  bool allow_close) noexcept {
    if (control_fd < 0 || !overlay_visible || !close_requested)
        return;
    for (;;) {
        char message[48]{};
        const ssize_t count = recv(control_fd, message, sizeof(message) - 1,
                                   MSG_DONTWAIT);
        if (count < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                return;
            titlebar_debug_event(2, "overlay.control.recv",
                                 "control receive failed (errno=%d)", errno);
            return;
        }
        if (count == 0)
            return;
        message[count] = '\0';
        if (std::strcmp(message, "TCTL1:OVERLAY:ON") == 0) {
            *overlay_visible = true;
            titlebar_debug_event(1, "overlay.visible", "overlay shown by touchpad triple-click");
        } else if (std::strcmp(message, "TCTL1:OVERLAY:OFF") == 0) {
            *overlay_visible = false;
            titlebar_debug_event(1, "overlay.hidden", "overlay hidden by touchpad triple-click");
        } else if (std::strcmp(message, "TCTL1:CLOSE") == 0) {
            if (allow_close) {
                *close_requested = true;
                titlebar_debug_event(1, "overlay.close", "close requested by touchpad hold");
            } else {
                titlebar_debug_event(3, "overlay.close.ignored", "close request ignored: touchpad_close=0");
            }
        } else {
            titlebar_debug_event(4, "overlay.control.invalid",
                                 "ignored unknown overlay control message");
        }
    }
}

int open_control_socket() noexcept {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return -1;
    int enabled = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(TITLEBAR_CONTROL_PORT);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        titlebar_debug_event(2, "overlay.control.bind",
                             "cannot bind control port %u (errno=%d)",
                             static_cast<unsigned>(TITLEBAR_CONTROL_PORT), errno);
        close(fd);
        return -1;
    }
    const int current_flags = fcntl(fd, F_GETFL, 0);
    if (current_flags >= 0)
        (void)fcntl(fd, F_SETFL, current_flags | O_NONBLOCK);
    titlebar_debug_event(3, "overlay.control.ready",
                         "overlay control receiver listening on port %u",
                         static_cast<unsigned>(TITLEBAR_CONTROL_PORT));
    return fd;
}

void* overlay_worker(void*) noexcept {
    ensure_default_config();

    int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd < 0) {
        titlebar_debug_event(1, "overlay.socket",
                             "could not create UDP socket (errno=%d)", errno);
        g_running.store(false, std::memory_order_release);
        return nullptr;
    }

    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(TITLEBAR_WIRE_PORT);
    destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    int control_fd = open_control_socket();
    OverlayConfig config = default_config();
    (void)load_config(&config);
    titlebar_notify_configure(config.debug_notify, config.startup_notification ? 1 : 0);
    bool overlay_visible = config.overlay;
    bool closing = false;
    unsigned close_packets = 0;
    std::uint64_t sequence = 0;
    unsigned ticks = 0;
    unsigned send_errors = 0;
    titlebar_debug_event(3, "overlay.start",
                         "metadata publisher started on UDP port %u",
                         static_cast<unsigned>(TITLEBAR_WIRE_PORT));

    for (;;) {
        if (!closing && (ticks++ % kConfigRefreshInterval) == 0) {
            OverlayConfig updated = config;
            if (load_config(&updated)) {
                if (updated.overlay != config.overlay)
                    overlay_visible = updated.overlay;
                config = updated;
                titlebar_notify_configure(config.debug_notify, config.startup_notification ? 1 : 0);
            }
        }

        bool close_requested = false;
        poll_control(control_fd, &overlay_visible, &close_requested, config.touchpad_close);
        if (close_requested && !closing) {
            closing = true;
            overlay_visible = false;   /* every remaining packet hides the overlay */
        }
        titlebar_wire_t packet{};
        if (build_packet(config, ++sequence, overlay_visible, &packet)) {
            const ssize_t sent = sendto(
                socket_fd, &packet, sizeof(packet), 0,
                reinterpret_cast<const sockaddr*>(&destination),
                sizeof(destination));
            if (sent != static_cast<ssize_t>(sizeof(packet))) {
                if (send_errors++ == 0 || (send_errors % 40u) == 0u)
                    titlebar_debug_event(
                        2, "overlay.send",
                        "UDP publish failed (sent=%ld errno=%d)",
                        static_cast<long>(sent), errno);
            } else {
                send_errors = 0;
            }
        } else {
            titlebar_debug_event(2, "overlay.packet",
                                 "internal packet validation failed");
        }

        if (closing && ++close_packets >= kClosePackets)
            g_close_done.store(true, std::memory_order_release);

        (void)usleep(kPublishIntervalUs);
    }

    /* The worker is intentionally process-lifetime. */
    if (control_fd >= 0)
        close(control_fd);
    close(socket_fd);
    g_running.store(false, std::memory_order_release);
    return nullptr;
}

} // namespace

extern "C" int titlebar_overlay_start(void) {
    bool expected = false;
    if (!g_running.compare_exchange_strong(
            expected, true, std::memory_order_acq_rel))
        return 0;

    pthread_t thread{};
    const int rc = pthread_create(&thread, nullptr, overlay_worker, nullptr);
    if (rc != 0) {
        g_running.store(false, std::memory_order_release);
        return rc;
    }
    (void)pthread_detach(thread);
    return 0;
}

extern "C" int titlebar_overlay_close_done(void) {
    return g_close_done.load(std::memory_order_acquire) ? 1 : 0;
}

extern "C" int titlebar_overlay_is_running(void) {
    return g_running.load(std::memory_order_acquire) ? 1 : 0;
}
