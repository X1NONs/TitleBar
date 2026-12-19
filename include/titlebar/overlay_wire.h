/*
 * TitleBar - renderer packet (controller -> ShellUI renderer)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The packet deliberately contains display-ready text rows. Game discovery,
 * metadata lookup, configuration and packet production live outside the
 * renderer. The renderer only validates, receives and draws this structure.
 */
#ifndef TITLEBAR_OVERLAY_WIRE_H
#define TITLEBAR_OVERLAY_WIRE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TITLEBAR_WIRE_MAGIC   0x52424C54u /* little-endian bytes "TLBR" */
#define TITLEBAR_WIRE_VERSION 10u
#define TITLEBAR_WIRE_PORT    39030u
#define TITLEBAR_CONTROL_PORT 39031u
#define TITLEBAR_ROWS         3   /* title, Title ID, version */
#define TITLEBAR_ROW_LEN      96
#define TITLEBAR_TITLE_ID_LEN 16   /* artwork key; empty = no artwork */
#define TITLEBAR_CORNER_TL    0
#define TITLEBAR_CORNER_BL    2

#define TITLEBAR_WIRE_BYTES 352u

#define TITLEBAR_WIRE_FLAG_TEXT_SHADOW       0x01u
#define TITLEBAR_WIRE_FLAG_TOUCHPAD_TOGGLE   0x02u
#define TITLEBAR_WIRE_FLAG_OVERLAY_ENABLED   0x04u
#define TITLEBAR_WIRE_FLAG_HORIZONTAL        0x08u
#define TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_MASK  0x30u
#define TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_SHORT 0x10u
#define TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_LONG  0x20u
#define TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_MASK  0xC0u
#define TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_LEFT  0x40u
#define TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_RIGHT 0x80u
/* overlay styles */
#define TITLEBAR_STYLE_CARD     0u  /* icon left, text right, background panel */
#define TITLEBAR_STYLE_BAR      1u  /* full-width bar: small icon + one line of text */
#define TITLEBAR_STYLE_VERTICAL 2u  /* icon on top in the corner, info below, panel */
#define TITLEBAR_STYLE_PLAIN    3u  /* card layout without a background panel */
#define TITLEBAR_STYLE_COUNT    4u

/* options byte */
#define TITLEBAR_WIRE_OPT_TOUCHPAD_CLOSE 0x01u  /* hold touchpad 3 s = close TitleBar */
#define TITLEBAR_WIRE_KNOWN_OPTIONS      TITLEBAR_WIRE_OPT_TOUCHPAD_CLOSE

#define TITLEBAR_WIRE_KNOWN_FLAGS ( \
    TITLEBAR_WIRE_FLAG_TEXT_SHADOW | \
    TITLEBAR_WIRE_FLAG_TOUCHPAD_TOGGLE | \
    TITLEBAR_WIRE_FLAG_OVERLAY_ENABLED | \
    TITLEBAR_WIRE_FLAG_HORIZONTAL | \
    TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_MASK | \
    TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_MASK)

#pragma pack(push, 1)
typedef struct titlebar_wire {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint64_t sequence;
    uint8_t corner;
    uint8_t rows;
    uint8_t flags;
    uint16_t font_size;
    float margin_x;
    float margin_y;
    float r;
    float g;
    float b;
    float a;
    char text[TITLEBAR_ROWS][TITLEBAR_ROW_LEN];
    char title_id[TITLEBAR_TITLE_ID_LEN];
    uint8_t background_opacity;   /* 0 = no background panel, else 1..100 percent */
    uint8_t options;              /* TITLEBAR_WIRE_OPT_* */
    uint8_t style;                /* TITLEBAR_STYLE_* */
} titlebar_wire_t;
#pragma pack(pop)

#ifdef __cplusplus
static_assert(sizeof(titlebar_wire_t) == TITLEBAR_WIRE_BYTES,
              "titlebar_wire_t layout changed");
#else
typedef char titlebar_wire_size_check[
    (sizeof(titlebar_wire_t) == TITLEBAR_WIRE_BYTES) ? 1 : -1];
#endif

static inline int titlebar_wire_valid(const titlebar_wire_t* p, size_t len)
{
    if (!p || len != sizeof(titlebar_wire_t))
        return 0;
    if (p->magic != TITLEBAR_WIRE_MAGIC ||
        p->version != TITLEBAR_WIRE_VERSION ||
        p->size != sizeof(titlebar_wire_t) ||
        p->sequence == 0)
        return 0;
    if (p->rows < 1 || p->rows > TITLEBAR_ROWS)
        return 0;
    if (p->flags & (uint8_t)~TITLEBAR_WIRE_KNOWN_FLAGS)
        return 0;
    if ((p->flags & TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_MASK) ==
        TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_MASK)
        return 0;
    if ((p->flags & TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_MASK) ==
        TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_MASK)
        return 0;
    if (!(p->flags & TITLEBAR_WIRE_FLAG_HORIZONTAL) &&
        (p->flags & (TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_MASK |
                     TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_MASK)))
        return 0;
    if (p->corner != TITLEBAR_CORNER_TL &&
        p->corner != TITLEBAR_CORNER_BL)
        return 0;
    if (p->font_size < 10 || p->font_size > 96)
        return 0;
    if (!(p->margin_x >= 0.0f && p->margin_x <= 1800.0f) ||
        !(p->margin_y >= 0.0f && p->margin_y <= 1000.0f))
        return 0;
    if (!(p->r >= 0.0f && p->r <= 1.0f &&
          p->g >= 0.0f && p->g <= 1.0f &&
          p->b >= 0.0f && p->b <= 1.0f &&
          p->a >= 0.0f && p->a <= 1.0f))
        return 0;
    for (unsigned i = 0; i < p->rows; ++i) {
        if (!memchr(p->text[i], '\0', sizeof(p->text[i])))
            return 0;
    }
    if (!memchr(p->title_id, '\0', sizeof(p->title_id)))
        return 0;
    if (p->background_opacity > 100)
        return 0;
    if (p->options & (uint8_t)~TITLEBAR_WIRE_KNOWN_OPTIONS)
        return 0;
    if (p->style >= TITLEBAR_STYLE_COUNT)
        return 0;
    return 1;
}

#endif /* TITLEBAR_OVERLAY_WIRE_H */
