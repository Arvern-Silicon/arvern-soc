//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      font.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Fonts and text (see font.h).
//----------------------------------------------------------------------------
#define FONT_DATA_TABLES
#include "font.h"
#include "font_data.h"
#include "gfx.h"

struct font {
    uint8_t        w, h, depth, levels, spacing, space, glyphs;
    const char    *chars;               // glyph order, NULL: ASCII 32..126 then DEG
    const uint8_t *adv;                 // ink width of each glyph
    const uint8_t *lz;                  // the packed cells, compressed
    uint32_t      *cells;               // unpacked
    uint16_t       lz_n, words;         // compressed bytes, words a cell
};

static uint32_t mono_cells[FONT_MONO_BYTES / 4u];
static uint32_t sans_cells[FONT_SANS_BYTES / 4u];
static uint32_t big_cells[FONT_BIG_BYTES / 4u];
static uint32_t xl_cells[FONT_XL_BYTES / 4u];

#define FONT(n, lv, ch, cells)                                                              \
    { FONT_##n##_W, FONT_##n##_H, FONT_##n##_DEPTH, lv, FONT_##n##_SPACING, FONT_##n##_SPACE, \
      FONT_##n##_GLYPHS, ch, font_##cells##_adv, font_##cells##_lz, cells##_cells,         \
      sizeof(font_##cells##_lz), FONT_##n##_BYTES / 4u / FONT_##n##_GLYPHS }

const font_t font_mono = FONT(MONO, 1u, 0, mono);
const font_t font_sans = FONT(SANS, 3u, 0, sans);
const font_t font_big  = FONT(BIG, 15u, "-.0123456789", big);
const font_t font_xl   = FONT(XL, 15u, "-.0123456789", xl);

// LZSS (tools/fonts2c.py): a flag byte, then eight literals or copies
static void unpack(const font_t *f)
{
    const uint8_t *in = f->lz, *end = f->lz + f->lz_n;
    uint8_t       *o  = (uint8_t *) f->cells;

    while (in < end) {
        unsigned flags = *in++;
        for (int b = 0; b < 8 && in < end; b++, flags >>= 1) {
            if (flags & 1u) {
                const unsigned w = in[0] | (unsigned) in[1] << 8;
                const uint8_t *s = o - (w >> 4) - 1;
                in += 2;
                for (unsigned n = (w & 15u) + 3u; n; n--)
                    *o++ = *s++;
            } else {
                *o++ = *in++;
            }
        }
    }
}

void font_init(void)
{
    unpack(&font_mono);
    unpack(&font_sans);
    unpack(&font_big);
    unpack(&font_xl);
}

int font_height(const font_t *f)
{
    return f->h;
}

static int glyph(const font_t *f, char c)
{
    if (!f->chars) {
        uint8_t u = (uint8_t) c;
        return (u >= 32u && u < 127u) ? u - 32 : (u == 0xB0u ? 95 : -1);
    }
    for (int i = 0; f->chars[i]; i++)
        if (f->chars[i] == c)
            return i;
    return -1;
}

int text_width(const font_t *f, const char *s)
{
    int n = 0;
    char last = 0;

    for (; *s; s++) {
        int g = glyph(f, *s);
        if (*s == ' ')
            n += f->space;
        else if (g >= 0)
            n += f->adv[g] + f->spacing;
        last = *s;
    }
    if (last && last != ' ')
        n -= f->spacing;
    return n;
}

int text(int x, int y, const char *s, const font_t *f, uint8_t fg, uint8_t bg, align_t al)
{
    if (al == AL_CENTRE)
        x -= text_width(f, s) / 2;
    else if (al == AL_RIGHT)
        x -= text_width(f, s);

    const uint8_t       base = f->levels == 1u ? fg : gfx_ramp(gfx_rgb[fg], gfx_rgb[bg], f->levels);
    const blns_expand_t e    = { .width = f->w, .height = f->h, .depth = f->depth };

    blns_gpu_expand_begin(&blns, &e, gfx_at(x, y), 0, base, 0);
    for (; *s; s++) {
        int g = glyph(f, *s);
        if (*s == ' ') {
            x += f->space;
        } else if (g >= 0) {
            if (f->adv[g])
                blns_gpu_expand_imm(&blns, gfx_at(x, y), f->cells + (unsigned) g * f->words);
            x += f->adv[g] + f->spacing;
        }
    }
    return x;
}
