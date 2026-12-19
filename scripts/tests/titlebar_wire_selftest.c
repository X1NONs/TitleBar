/* build as C and as C++:  cc -I include scripts/tests/titlebar_wire_selftest.c   /  c++ -x c++ ... */
#include "titlebar/overlay_wire.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static titlebar_wire_t good(void)
{
    titlebar_wire_t p;
    memset(&p, 0, sizeof p);
    p.magic = TITLEBAR_WIRE_MAGIC; p.version = TITLEBAR_WIRE_VERSION; p.size = sizeof p;
    p.sequence = 1; p.corner = TITLEBAR_CORNER_TL; p.rows = 3; p.font_size = 24;
    p.margin_x = 20; p.margin_y = 20; p.r = p.g = p.b = p.a = 1.0f;
    strcpy(p.text[0], "Sample game title");
    return p;
}

int main(void)
{
    titlebar_wire_t p;
    CHECK(sizeof(titlebar_wire_t) == 352);
    CHECK(TITLEBAR_ROWS == 3);
    CHECK(offsetof(titlebar_wire_t, text) == 45);
    p = good(); { unsigned char b[4]; memcpy(b, &p.magic, 4); CHECK(!memcmp(b, "TLBR", 4)); }
    p = good(); CHECK(titlebar_wire_valid(&p, sizeof p) == 1);
    CHECK(offsetof(titlebar_wire_t, text) == 45);
    CHECK(titlebar_wire_valid(NULL, sizeof p) == 0);
    p = good(); CHECK(titlebar_wire_valid(&p, sizeof p - 1) == 0);      /* length mismatch */
    p = good(); p.magic ^= 1;          CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.version = 2;         CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.size = 10;           CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.sequence = 0;        CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.rows = 0;            CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.rows = TITLEBAR_ROWS + 1; CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_TEXT_SHADOW | TITLEBAR_WIRE_FLAG_TOUCHPAD_TOGGLE | TITLEBAR_WIRE_FLAG_OVERLAY_ENABLED | TITLEBAR_WIRE_FLAG_HORIZONTAL; CHECK(titlebar_wire_valid(&p, sizeof p));
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL | TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_SHORT; CHECK(titlebar_wire_valid(&p, sizeof p));
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL; CHECK(titlebar_wire_valid(&p, sizeof p)); /* medium */
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL | TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_LONG; CHECK(titlebar_wire_valid(&p, sizeof p));
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL; CHECK(titlebar_wire_valid(&p, sizeof p)); /* centered default */
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL | TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_LEFT; CHECK(titlebar_wire_valid(&p, sizeof p));
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL | TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_RIGHT; CHECK(titlebar_wire_valid(&p, sizeof p));
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_LEFT; CHECK(!titlebar_wire_valid(&p, sizeof p)); /* alignment only in horizontal mode */
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL | TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_MASK; CHECK(!titlebar_wire_valid(&p, sizeof p)); /* reserved alignment */
    p = good(); p.flags = TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_MASK; CHECK(!titlebar_wire_valid(&p, sizeof p)); /* reserved 11 */
    p = good(); p.flags = 0x80; CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.rows = TITLEBAR_ROWS;    CHECK(titlebar_wire_valid(&p, sizeof p));
    p = good(); p.corner = 1;          CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.corner = TITLEBAR_CORNER_BL; CHECK(titlebar_wire_valid(&p, sizeof p));
    p = good(); p.font_size = 9;       CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.font_size = 97;      CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.margin_x = NAN;      CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.margin_y = -1.0f;    CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.margin_x = INFINITY; CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.r = 1.5f;            CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); p.a = NAN;             CHECK(!titlebar_wire_valid(&p, sizeof p));
    p = good(); strcpy(p.title_id, "CUSA00001"); CHECK(titlebar_wire_valid(&p, sizeof(p)));
    p = good(); memset(p.title_id, 'A', sizeof(p.title_id)); CHECK(!titlebar_wire_valid(&p, sizeof(p)));
    p = good(); p.background_opacity = 100; CHECK(titlebar_wire_valid(&p, sizeof(p)));
    p = good(); p.background_opacity = 101; CHECK(!titlebar_wire_valid(&p, sizeof(p)));
    p = good(); p.options = TITLEBAR_WIRE_OPT_TOUCHPAD_CLOSE; CHECK(titlebar_wire_valid(&p, sizeof(p)));
    p = good(); p.options = 0x02; CHECK(!titlebar_wire_valid(&p, sizeof(p)));
    for (unsigned st = 0; st < TITLEBAR_STYLE_COUNT; ++st) { p = good(); p.style = (uint8_t)st; CHECK(titlebar_wire_valid(&p, sizeof(p))); }
    p = good(); p.style = TITLEBAR_STYLE_COUNT; CHECK(!titlebar_wire_valid(&p, sizeof(p)));
    p = good(); p.style = 255; CHECK(!titlebar_wire_valid(&p, sizeof(p)));
    p = good(); memset(p.text[0], 'B', sizeof p.text[0]);
    CHECK(!titlebar_wire_valid(&p, sizeof p)); /* displayed rows must terminate */
    printf(fails ? "TitleBar wire selftest: %d FAILED\n" : "TitleBar wire selftest: all passed\n", fails);
    return fails != 0;
}
