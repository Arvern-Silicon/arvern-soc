//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      ui_kit.h  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Widgets and formatting shared by the screens (ui.c, sky.c).
//----------------------------------------------------------------------------
#ifndef UI_KIT_H
#define UI_KIT_H

#include "ui.h"
#include "gfx.h"
#include "font.h"

#define TAB_Y       204
#define TAB_W       64

char       *put_str(char *p, const char *s);
char       *put_fix(char *p, int32_t v, unsigned dec);
char       *put_2(char *p, unsigned v);
int32_t     div_round(int32_t v, int32_t d);
int32_t     temp_disp(int32_t c100);
const char *temp_unit(void);

void        card(int x0, int y0, int x1, int y1, uint8_t c);
void        segmented(int x0, int y0, int x1, const char *const *labels, int n, int active, int h);
int         segment_hit(int x0, int x1, int n, int x);
void        button(int x0, int y0, int x1, int y1, const char *label, bool primary);
bool        inside(int x, int y, int x0, int y0, int x1, int y1);
uint8_t     band_colour(air_band_t b);
const char *band_name(air_band_t b);

// The Weather tab (sky.c)
void        sky_init(void);
void        scr_weather(void);

#endif // UI_KIT_H
