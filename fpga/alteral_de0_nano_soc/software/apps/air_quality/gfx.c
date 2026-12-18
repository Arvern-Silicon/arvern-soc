//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      gfx.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Drawing layer (see gfx.h). Fills, spans, lines and discs go through the
// GPU's x/y mode on the back frame.
//----------------------------------------------------------------------------
#include "gfx.h"

const uint32_t gfx_rgb[C_FIXED_NR] = {
    0x0E131Du, 0x090C14u, 0x1A2232u, 0x232D40u, 0xE9EDF3u, 0x8C97AAu, 0x4A5468u, 0x2C3649u,
    0xFF9F43u, 0x4FC3F7u, 0xB39DDBu, 0x4CD07Du, 0xF5C542u, 0xFF5C5Cu, 0x5AA9FFu,
    0x433225u, 0x1C3A4Du, 0x323147u, 0x1C3D32u     // TEMP, HUM, PRESS, GOOD over BG at 22 %
};

#define RAMPS_MAX   48u

typedef struct {
    uint32_t fg, bg;
    uint8_t  n, base;
} ramp_t;

static ramp_t   ramps[RAMPS_MAX];
static unsigned ramp_nr;
static unsigned pal_nr;             // entries in use
static uint32_t back;               // pixel address of the frame being drawn
static uint8_t  cur_colour;
static int16_t  sin_q14[256];

//==========================================================
// MATHS
//==========================================================

// Quarter wave by the Chebyshev recurrence, Q30, then mirrored
static void sin_init(void)
{
    const int64_t two_cos = 2LL * 1073418433;            // 2 cos(2 pi / 256), Q30
    int64_t s0 = 0, s1 = 26350943;                     // sin(0), sin(2 pi / 256), Q30

    for (unsigned n = 0; n <= 64u; n++) {
        int16_t v = (int16_t) ((s0 + (1 << 15)) >> 16);
        sin_q14[n] = v;
        sin_q14[128u - n] = v;
        sin_q14[(128u + n) & 255u] = (int16_t) -v;
        sin_q14[(256u - n) & 255u] = (int16_t) -v;
        int64_t s2 = ((two_cos * s1) >> 30) - s0;
        s0 = s1;
        s1 = s2;
    }
}

int32_t isin(unsigned a)
{
    return sin_q14[a & 255u];
}

uint32_t isqrt(uint32_t v)
{
    uint32_t r = 0, bit = 1u << 30;

    while (bit > v)
        bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

//==========================================================
// PALETTE
//==========================================================

// RGB565 as the LUT keeps it, widened back to 8 bits a channel
static uint32_t q565(uint32_t rgb)
{
    uint32_t r = (rgb >> 19) & 31u, g = (rgb >> 10) & 63u, b = (rgb >> 3) & 31u;

    return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

uint8_t gfx_colour(uint32_t rgb)
{
    rgb = q565(rgb);
    for (unsigned i = 0; i < pal_nr; i++)
        if (pal[i] == rgb)
            return (uint8_t) i;
    if (pal_nr >= 256u)
        return 0;
    pal[pal_nr] = rgb;
    return (uint8_t) pal_nr++;
}

uint8_t gfx_ramp(uint32_t fg, uint32_t bg, unsigned n)
{
    if (n == 1u)
        return gfx_colour(fg);
    for (unsigned i = 0; i < ramp_nr; i++)
        if (ramps[i].fg == fg && ramps[i].bg == bg && ramps[i].n == n)
            return ramps[i].base;
    if (pal_nr + n > 256u || ramp_nr >= RAMPS_MAX)
        return 0;
    const uint8_t base = (uint8_t) pal_nr;
    for (unsigned k = 1; k <= n; k++) {
        // rounded as the mock-ups: bg + (fg - bg) k / n
        uint32_t out = 0;
        for (unsigned sh = 0; sh < 24u; sh += 8u) {
            int a = (int) ((bg >> sh) & 0xFFu), b = (int) ((fg >> sh) & 0xFFu);
            int v = a * (int) n + (b - a) * (int) k;
            out |= (uint32_t) ((v + (int) n / 2) / (int) n) << sh;
        }
        pal[pal_nr++] = q565(out);
    }
    ramps[ramp_nr++] = (ramp_t) { fg, bg, (uint8_t) n, base };
    return base;
}

uint8_t gfx_run(const uint32_t *rgb, unsigned n)
{
    if (pal_nr + n > 256u)
        return 0;
    const uint8_t base = (uint8_t) pal_nr;
    for (unsigned k = 0; k < n; k++)
        pal[pal_nr++] = q565(rgb[k]);
    return base;
}

//==========================================================
// FRAMES
//==========================================================

void gfx_init(void)
{
    sin_init();
    back = F1;
    gfx_begin();
}

void gfx_begin(void)
{
    for (unsigned i = 0; i < C_FIXED_NR; i++)
        pal[i] = q565(gfx_rgb[i]);
    pal_nr  = C_FIXED_NR;
    ramp_nr = 0;
    blns_gpu_xy_begin(&blns, back, 0, C_BG);
    cur_colour = C_BG;
    gfx_noclip();
}

void gfx_flip(void)
{
    blns_gpu_wait(&blns);
    blns_lut_present(&blns, pal, 256);
    blns_set_frame(&blns, 0, back);
    wait_frames(1);
    back = (back == F0) ? F1 : F0;
}

uint32_t gfx_at(int x, int y)
{
    return back + (uint32_t) (y * (int) SCR_W + x);
}

//==========================================================
// PRIMITIVES
//==========================================================

static void colour(uint8_t c)
{
    if (c != cur_colour) {
        blns_gpu_colour_set(&blns, c);
        cur_colour = c;
    }
}

void gfx_clip(int x0, int y0, int x1, int y1)
{
    blns_gpu_clip(&blns, x0, y0, x1, y1);
}

void gfx_noclip(void)
{
    blns_gpu_clip(&blns, 0, 0, (int) SCR_W - 1, (int) SCR_H - 1);
}

void gfx_rect(int x0, int y0, int x1, int y1, uint8_t c)
{
    if (x1 <= x0 || y1 <= y0)
        return;
    colour(c);
    blns_gpu_fill_xy(&blns, x0, y0, (uint16_t) (x1 - x0), (uint16_t) (y1 - y0));
}

void gfx_rrect(int x0, int y0, int x1, int y1, int r, uint8_t c)
{
    gfx_rect(x0, y0 + r, x1, y1 - r, c);
    for (int k = 0; k < r; k++) {
        // inset of row k: r - round(sqrt(r^2 - (r - k - 1/2)^2))
        int32_t  t  = 2 * (r - k) - 1;
        uint32_t q  = isqrt((uint32_t) (4 * r * r - t * t) << 8);     // 32 sqrt(...)
        int      dx = r - (int) ((q + 16u) >> 5);
        gfx_rect(x0 + dx, y0 + k, x1 - dx, y0 + k + 1, c);
        gfx_rect(x0 + dx, y1 - k - 1, x1 - dx, y1 - k, c);
    }
}

static void dashed(int x0, int y0, int x1, int y1, uint8_t c, int dash)
{
    blns_line_t opt = { .phase_reset = true };

    colour(c);
    if (dash)
        blns_gpu_line_pattern(&blns, (1u << dash) - 1u, 2u * (unsigned) dash);
    blns_gpu_line_px(&blns, x0, y0, x1, y1, &opt);
    if (dash)
        blns_gpu_line_solid(&blns);
}

void gfx_hline(int x0, int x1, int y, uint8_t c, int dash)
{
    if (x1 > x0)
        dashed(x0, y, x1 - 1, y, c, dash);
}

void gfx_vline(int x, int y0, int y1, uint8_t c, int dash)
{
    if (y1 > y0)
        dashed(x, y0, x, y1 - 1, c, dash);
}

void gfx_line(int x0, int y0, int x1, int y1, uint8_t c)
{
    colour(c);
    blns_gpu_line_px(&blns, x0, y0, x1, y1, 0);
}

void gfx_disc(int cx, int cy, int r, uint8_t c)
{
    colour(c);
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int) isqrt((uint32_t) (r * r - dy * dy));
        blns_gpu_fill_xy(&blns, cx - dx, cy + dy, (uint16_t) (2 * dx + 1), 1u);
    }
}
