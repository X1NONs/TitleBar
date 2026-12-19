/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TITLEBAR_GAME_METADATA_H
#define TITLEBAR_GAME_METADATA_H

#include <stdint.h>

#define TITLEBAR_METADATA_TITLE_ID_LEN 16
#define TITLEBAR_METADATA_TITLE_LEN 128
#define TITLEBAR_METADATA_VERSION_LEN 32
#define TITLEBAR_METADATA_HAS_TITLE_ID 0x01u
#define TITLEBAR_METADATA_HAS_TITLE    0x02u
#define TITLEBAR_METADATA_HAS_VERSION  0x04u

typedef struct titlebar_game_metadata {
    char title_id[TITLEBAR_METADATA_TITLE_ID_LEN];
    char title[TITLEBAR_METADATA_TITLE_LEN];
    char version[TITLEBAR_METADATA_VERSION_LEN];
    uint8_t flags;
} titlebar_game_metadata_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Copies the active game's metadata. Returns 1 when a Title ID is present. */
int titlebar_game_metadata_snapshot(titlebar_game_metadata_t* out);

#ifdef __cplusplus
}

namespace titlebar::ps5 {
/* Called only after the controller confirms a new game session. */
void refresh_game_metadata(const char* title_id) noexcept;
void clear_game_metadata() noexcept;
}
#endif

#endif
