//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      gfx.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Drawing layer: 8 bpp, double-buffered, the whole screen redrawn into the
// back frame for every update (gfx_begin ... gfx_flip).
//
// Palette: the UI colours sit at fixed indices (C_*); the rest (text ramps,
// sky bands) is allocated from the top of the fixed set at every gfx_begin,
// in drawing order, so the same screen gets the same indices. gfx_flip
// presents the palette and the frame at the same frame start.
//
// Coordinates are landscape pixels, (0, 0) top left; a rectangle is
// [x0, x1) x [y0, y1), as the host mock-ups draw them.
//----------------------------------------------------------------------------
#ifndef GFX_H
#define GFX_H

#include <stdbool.h>
#include <stdint.h>
#include "demo_kit.h"

enum {
    C_BG, C_BAR, C_CARD, C_CARD2, C_INK, C_MUTED, C_DIM, C_GRID,
    C_TEMP, C_HUM, C_PRESS, C_GOOD, C_FAIR, C_POOR, C_ACCENT, C_TEMP_DK,
    C_HUM_DK, C_PRESS_DK, C_GOOD_DK,
    C_FIXED_NR
};

// RGB888 of the fixed colours (index C_*)
extern const uint32_t gfx_rgb[C_FIXED_NR];

void    gfx_init(void);
// Start a frame: the allocated palette entries are released
void    gfx_begin(void);
// Wait for the GPU, then show the frame and its palette from the next refresh
void    gfx_flip(void);

// A palette index holding rgb (a fixed colour, an entry allocated earlier in
// this frame, or a new one; 0 when the palette is full)
uint8_t gfx_colour(uint32_t rgb);
// n entries from bg towards fg: entry k (0 .. n-1) = bg + (fg - bg)(k+1)/n
uint8_t gfx_ramp(uint32_t fg, uint32_t bg, unsigned n);
// n new consecutive entries (colour expansion of a multi-colour source)
uint8_t gfx_run(const uint32_t *rgb, unsigned n);

void    gfx_rect(int x0, int y0, int x1, int y1, uint8_t c);
void    gfx_rrect(int x0, int y0, int x1, int y1, int r, uint8_t c);
void    gfx_hline(int x0, int x1, int y, uint8_t c, int dash);
void    gfx_vline(int x, int y0, int y1, uint8_t c, int dash);
void    gfx_line(int x0, int y0, int x1, int y1, uint8_t c);
void    gfx_disc(int cx, int cy, int r, uint8_t c);
// Clip window for lines, discs and fills (inclusive); gfx_noclip() resets it
void    gfx_clip(int x0, int y0, int x1, int y1);
void    gfx_noclip(void);

// Pixel address of (x, y) in the back frame
uint32_t gfx_at(int x, int y);

// Sine, 256 steps per turn, Q14
int32_t isin(unsigned a);
static inline int32_t icos(unsigned a) { return isin(a + 64u); }
uint32_t isqrt(uint32_t v);

#endif // GFX_H
