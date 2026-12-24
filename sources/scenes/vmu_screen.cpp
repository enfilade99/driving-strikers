#include <cstdio>
#include <cstring>
#include "vmu_screen.h"

/* 5x7 digits, one byte per row, leftmost pixel in bit 4 */
static const uint8_t DIGITS[12][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}, {0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, {0x00, 0x04, 0x00, 0x00, 0x00, 0x04, 0x00},
};

struct Canvas {
    uint8_t* out;

    /* x from the left, y from the top as you look at it in the controller */
    void dot(int x, int y) {
        if(x < 0 || y < 0 || x > 47 || y > 31) return;
        out[(31 - y) * 6 + 5 - (x >> 3)] |= 1 << (x & 7);
    }

    void box(int x, int y, int w, int h) {
        for(int j = 0; j < h; ++j) for(int i = 0; i < w; ++i) dot(x + i, y + j);
    }

    int glyph_width(const char* t, int scale) {
        int w = 0;
        for(; *t; ++t) w += (*t == ':' ? 3 : 5) * scale + scale;
        return w - scale;
    }

    void text(const char* t, int x, int y, int scale) {
        for(; *t; ++t) {
            const int g = *t == '-' ? 10 : *t == ':' ? 11 : *t - '0';
            const int skip = *t == ':' ? 1 : 0;   /* the colon only uses the middle columns */
            for(int j = 0; j < 7; ++j) {
                for(int i = skip; i < 5 - skip; ++i) {
                    if(DIGITS[g][j] & (0x10 >> i)) box(x + (i - skip) * scale, y + j * scale, scale, scale);
                }
            }
            x += (*t == ':' ? 3 : 5) * scale + scale;
        }
    }
};

static int within(int v, int max) { return v < 0 ? 0 : v > max ? max : v; }

void draw_match_vmu(uint8_t out[192], int left, int right, int seconds, float boost, bool boosting, int mine) {
    std::memset(out, 0, 192);
    Canvas c = {out};

    /* Score, twice as big while it's one digit each */
    char l[4], r[4], clock[8];
    snprintf(l, sizeof(l), "%d", within(left, 99));
    snprintf(r, sizeof(r), "%d", within(right, 99));
    const int s = (l[1] || r[1]) ? 1 : 2;
    const int top = s == 2 ? 0 : 3;
    const int lw = c.glyph_width(l, s), rw = c.glyph_width(r, s);
    const int lx = 19 - lw, rx = 28;
    c.text(l, lx, top, s);
    c.box(21, 6, 5, 2);
    c.text(r, rx, top, s);
    if(mine == 0) c.box(lx, 15, lw, 1);
    if(mine == 1) c.box(rx, 15, rw, 1);

    /* Clock */
    seconds = within(seconds, 599);
    snprintf(clock, sizeof(clock), "%d:%02d", seconds / 60, seconds % 60);
    c.text(clock, (48 - c.glyph_width(clock, 1)) / 2, 18, 1);

    /* Boost bar; striped while it's in use */
    c.box(0, 27, 48, 1);
    c.box(0, 31, 48, 1);
    c.box(0, 27, 1, 5);
    c.box(47, 27, 1, 5);
    const int fill = within(int(boost * 44.0f + 0.5f), 44);
    for(int x = 0; x < fill; ++x) {
        for(int y = 28; y < 31; ++y) {
            if(!boosting || ((x + y) & 3) < 2) c.dot(2 + x, y);
        }
    }
}
