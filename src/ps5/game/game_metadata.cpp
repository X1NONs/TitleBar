/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "titlebar/game_metadata.h"

#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <sys/stat.h>

namespace {
pthread_mutex_t g_metadata_mutex = PTHREAD_MUTEX_INITIALIZER;
titlebar_game_metadata_t g_metadata{};

void copy_string(char* destination, std::size_t capacity, const char* source) noexcept {
    if (!destination || capacity == 0)
        return;
    destination[0] = '\0';
    if (source)
        std::snprintf(destination, capacity, "%s", source);
}

bool valid_title_id(const char* value) noexcept {
    if (!value || !value[0])
        return false;
    std::size_t length = 0;
    for (; value[length] && length < TITLEBAR_METADATA_TITLE_ID_LEN; ++length) {
        const unsigned char c = static_cast<unsigned char>(value[length]);
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9')))
            return false;
    }
    return length > 0 && length < TITLEBAR_METADATA_TITLE_ID_LEN;
}

void append_utf8(char* output, std::size_t capacity, std::size_t* used,
                 unsigned int cp) noexcept {
    unsigned char bytes[4]{};
    std::size_t count = 0;
    if (cp <= 0x7Fu) {
        bytes[0] = static_cast<unsigned char>(cp); count = 1;
    } else if (cp <= 0x7FFu) {
        bytes[0] = static_cast<unsigned char>(0xC0u | (cp >> 6));
        bytes[1] = static_cast<unsigned char>(0x80u | (cp & 0x3Fu)); count = 2;
    } else if (cp <= 0xFFFFu) {
        bytes[0] = static_cast<unsigned char>(0xE0u | (cp >> 12));
        bytes[1] = static_cast<unsigned char>(0x80u | ((cp >> 6) & 0x3Fu));
        bytes[2] = static_cast<unsigned char>(0x80u | (cp & 0x3Fu)); count = 3;
    } else if (cp <= 0x10FFFFu) {
        bytes[0] = static_cast<unsigned char>(0xF0u | (cp >> 18));
        bytes[1] = static_cast<unsigned char>(0x80u | ((cp >> 12) & 0x3Fu));
        bytes[2] = static_cast<unsigned char>(0x80u | ((cp >> 6) & 0x3Fu));
        bytes[3] = static_cast<unsigned char>(0x80u | (cp & 0x3Fu)); count = 4;
    }
    if (count && *used + count < capacity) {
        std::memcpy(output + *used, bytes, count);
        *used += count;
        output[*used] = '\0';
    }
}

int hex_value(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool parse_json_string(const char* json, const char* key,
                       char* output, std::size_t capacity) noexcept {
    if (!json || !key || !output || capacity < 2)
        return false;
    output[0] = '\0';

    char needle[80]{};
    if (std::snprintf(needle, sizeof(needle), "\"%s\"", key) >=
        static_cast<int>(sizeof(needle)))
        return false;

    const std::size_t needle_len = std::strlen(needle);
    const char* cursor = json;
    while ((cursor = std::strstr(cursor, needle)) != nullptr) {
        const char* value = cursor + needle_len;
        while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
            ++value;
        if (*value++ != ':') { cursor += needle_len; continue; }
        while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
            ++value;
        if (*value++ != '"') { cursor += needle_len; continue; }

        std::size_t used = 0;
        while (*value && *value != '"') {
            unsigned int cp = static_cast<unsigned char>(*value++);
            if (cp == '\\') {
                const char esc = *value++;
                switch (esc) {
                case '"': cp = '"'; break;
                case '\\': cp = '\\'; break;
                case '/': cp = '/'; break;
                case 'b': cp = ' '; break;
                case 'f': cp = ' '; break;
                case 'n': cp = ' '; break;
                case 'r': cp = ' '; break;
                case 't': cp = ' '; break;
                case 'u': {
                    unsigned int decoded = 0;
                    for (int i = 0; i < 4; ++i) {
                        const int digit = hex_value(*value++);
                        if (digit < 0)
                            return false;
                        decoded = (decoded << 4) | static_cast<unsigned int>(digit);
                    }
                    cp = decoded;
                    break;
                }
                default: return false;
                }
            }
            if (cp < 0x20u)
                continue;
            const std::size_t before = used;
            append_utf8(output, capacity, &used, cp);
            if (used == before)
                return false;
        }
        return *value == '"' && used > 0;
    }
    return false;
}

bool read_file(const char* path, char* output, std::size_t capacity) noexcept {
    if (!path || !output || capacity < 2)
        return false;
    FILE* file = std::fopen(path, "rb");
    if (!file)
        return false;
    const std::size_t count = std::fread(output, 1, capacity - 1, file);
    const bool complete = !std::ferror(file) && std::feof(file);
    std::fclose(file);
    if (!complete)
        return false;
    output[count] = '\0';
    return true;
}
}

namespace titlebar::ps5 {
void refresh_game_metadata(const char* title_id) noexcept {
    titlebar_game_metadata_t next{};
    if (!valid_title_id(title_id)) {
        pthread_mutex_lock(&g_metadata_mutex);
        g_metadata = next;
        pthread_mutex_unlock(&g_metadata_mutex);
        return;
    }

    copy_string(next.title_id, sizeof(next.title_id), title_id);
    next.flags |= TITLEBAR_METADATA_HAS_TITLE_ID;

    char param_path[256]{};
    char json[8192]{};
    const char* param_candidates[] = {
        "/user/app/%s/sce_sys/param.json",
        "/user/appmeta/%s/param.json"
    };
    for (const char* format : param_candidates) {
        std::snprintf(param_path, sizeof(param_path), format, title_id);
        if (!read_file(param_path, json, sizeof(json)))
            continue;

        char title[TITLEBAR_METADATA_TITLE_LEN]{};
        char version[TITLEBAR_METADATA_VERSION_LEN]{};
        if (!(next.flags & TITLEBAR_METADATA_HAS_TITLE) &&
            parse_json_string(json, "titleName", title, sizeof(title))) {
            copy_string(next.title, sizeof(next.title), title);
            next.flags |= TITLEBAR_METADATA_HAS_TITLE;
        }
        if (!(next.flags & TITLEBAR_METADATA_HAS_VERSION) &&
            parse_json_string(json, "contentVersion", version, sizeof(version))) {
            copy_string(next.version, sizeof(next.version), version);
            next.flags |= TITLEBAR_METADATA_HAS_VERSION;
        }
        if ((next.flags & (TITLEBAR_METADATA_HAS_TITLE |
                           TITLEBAR_METADATA_HAS_VERSION)) ==
            (TITLEBAR_METADATA_HAS_TITLE | TITLEBAR_METADATA_HAS_VERSION))
            break;
    }

    pthread_mutex_lock(&g_metadata_mutex);
    g_metadata = next;
    pthread_mutex_unlock(&g_metadata_mutex);
}

void clear_game_metadata() noexcept {
    pthread_mutex_lock(&g_metadata_mutex);
    std::memset(&g_metadata, 0, sizeof(g_metadata));
    pthread_mutex_unlock(&g_metadata_mutex);
}
}

extern "C" int titlebar_game_metadata_snapshot(titlebar_game_metadata_t* out) {
    if (!out)
        return 0;
    pthread_mutex_lock(&g_metadata_mutex);
    *out = g_metadata;
    pthread_mutex_unlock(&g_metadata_mutex);
    return (out->flags & TITLEBAR_METADATA_HAS_TITLE_ID) != 0 ? 1 : 0;
}
