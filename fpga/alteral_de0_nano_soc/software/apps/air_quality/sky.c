//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sky.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The Weather tab: the forecast as an animated sky next to its words, the
// sea-level pressure and its 3 h trend.
//
// The sky is redrawn every frame: a gradient of SKY_BANDS palette bands, then
// what the forecast and the hour call for: the sun and its turning rays,
// cloud layers drifting at their own speeds, rain, stars, lightning. Day,
// dusk (30 minutes either side of sunrise and sunset) and night follow the
// sun times of the latitude.
//
// Clouds: three wrapping strips the width of the panel, made once at start
// from unions of discs (a light top, a shaded 5-pixel base) and kept at
// 2 bpp in the spare VRAM after the frames; each layer is two transparent
// colour expansions (the strip's two parts either side of its offset).
//----------------------------------------------------------------------------
#include "ui_kit.h"
#include "log.h"

#define SX0         8
#define SY0         28
#define SX1         162
#define SY1         198
#define SW          (SX1 - SX0)             // strip width
#define SH          (SY1 - SY0)
#define SKY_BANDS   28

typedef struct {
    uint32_t byte;                          // VRAM byte address of the strip
    uint8_t  h;
} strip_t;

static const strip_t strip[3] = {           // A light, B dense, C upper layer
    { VRAM_SPARE,         70 },
    { VRAM_SPARE + 2696u, 70 },
    { VRAM_SPARE + 5392u, 60 }
};

static int16_t drop_x[72], drop_y[72];
static uint8_t star_x[42], star_y[42];
static uint32_t t0;

static uint32_t rng_state = 0x2545F491u;

static uint32_t rnd(uint32_t n)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state % n;
}

// A strip: discs drawn as bytes into the back frame (scratch, pitch SCR_W),
// the shaded base marked, then packed at 2 bpp into the spare VRAM
static void make_strip(const strip_t *s, unsigned puffs)
{
    volatile uint8_t *v = blns_vram8(&blns);
    const uint32_t    scratch = F1;
    const int         h = s->h;

    for (int y = 0; y < h; y++)
        for (int x = 0; x < SW; x++)
            v[scratch + (uint32_t) (y * (int) SCR_W + x)] = 0;
    for (unsigned p = 0; p < puffs; p++) {
        const int cx = (int) rnd(SW);
        const int cy = h * 45 / 100 + (int) rnd((uint32_t) (h * 30 / 100));
        for (int k = 0; k < 5; k++) {
            const int r  = 7 + (int) rnd(9);
            const int ox = cx + (k - 2) * r * 9 / 10 + (int) rnd(7) - 3;
            const int oy = cy - ((k >= 1 && k <= 3) ? r / 2 : 0) + (int) rnd(5) - 2;
            for (int dy = -r; dy <= r; dy++) {
                const int y = oy + dy;
                if (y < 0 || y >= h)
                    continue;
                const int dx = (int) isqrt((uint32_t) (r * r - dy * dy));
                for (int x = ox - dx; x <= ox + dx; x++)
                    v[scratch + (uint32_t) (y * (int) SCR_W + (x + SW) % SW)] = 1;
            }
        }
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < SW; x++) {
            const uint32_t a = scratch + (uint32_t) (y * (int) SCR_W + x);
            if (v[a] == 1u && (y + 5 >= h || v[a + 5u * SCR_W] == 0u))
                v[a] = 2;
        }
    for (int i = 0; i < (SW * h + 3) / 4; i++) {
        uint8_t b = 0;
        for (int k = 0; k < 4; k++) {
            const int p = i * 4 + k;
            if (p < SW * h)
                b |= (uint8_t) (v[scratch + (uint32_t) (p / SW * (int) SCR_W + p % SW)] << (2 * k));
        }
        v[s->byte + (uint32_t) i] = b;
    }
}

void sky_init(void)
{
    blns_gpu_wait(&blns);
    make_strip(&strip[0], 4u);
    make_strip(&strip[1], 6u);
    make_strip(&strip[2], 5u);
    for (int i = 0; i < 72; i++) {
        drop_x[i] = (int16_t) (SX0 + (int) rnd(SW + 60));
        drop_y[i] = (int16_t) (SY0 + (int) rnd(SH));
    }
    for (int i = 0; i < 42; i++) {
        star_x[i] = (uint8_t) (SX0 + 4 + (int) rnd(SW - 8));
        star_y[i] = (uint8_t) (SY0 + 4 + (int) rnd(SH - 34));
    }
    t0 = ms_now();
}

//==========================================================
// SKY
//==========================================================

typedef enum { PH_DAY, PH_DUSK, PH_NIGHT } phase_t;

static const uint32_t g_day[3]   = { 0x2D6BD6u, 0x5C97E3u, 0xA8D1F4u };
static const uint32_t g_dusk[3]  = { 0x1A1F33u, 0x4B3D5Eu, 0xB8705Au };
static const uint32_t g_night[3] = { 0x04060Eu, 0x0B1330u, 0x1C2A55u };
static const uint32_t g_storm[3] = { 0x0C0F18u, 0x232A3Au, 0x3E4658u };
static const uint32_t g_grey[3]  = { 0x4A5870u, 0x7584A0u, 0xA6B2C6u };
static const uint32_t g_flash[3] = { 0x5A6378u, 0x8590A8u, 0xB6BFD2u };

static const uint32_t c_light[2]  = { 0xDCE6F2u, 0xAEBBCCu };
static const uint32_t c_near[2]   = { 0xF4F7FBu, 0xBCC7D6u };
static const uint32_t c_duskc[2]  = { 0x9C8CA0u, 0x76687Eu };
static const uint32_t c_dark[2]   = { 0x5E6578u, 0x424858u };
static const uint32_t c_dark2[2]  = { 0x767D90u, 0x545B6Cu };
static const uint32_t c_night[2]  = { 0x1E2744u, 0x161D36u };
static const uint32_t c_sdark[2]  = { 0x2E3342u, 0x22262Fu };
static const uint32_t c_sdark2[2] = { 0x3C4252u, 0x2C313Du };

static void gradient(const uint32_t *g)
{
    for (int k = 0; k < SKY_BANDS; k++) {
        const int y0 = SY0 + (k * SH + SKY_BANDS - 1) / SKY_BANDS;
        const int y1 = SY0 + ((k + 1) * SH + SKY_BANDS - 1) / SKY_BANDS;
        const int t  = k * 2 * 255 / (SKY_BANDS - 1);           // 0 .. 510
        const uint32_t c = t < 255 ? rgb_lerp(g[0], g[1], (unsigned) t, 255u)
                                   : rgb_lerp(g[1], g[2], (unsigned) (t - 255), 255u);
        gfx_rect(SX0, y0, SX1, y1, gfx_colour(c));
    }
}

// Strip s at vertical position y (may start above the panel), offset off
static void layer(int s, int off, int y, const uint32_t *col)
{
    const strip_t *st = &strip[s];
    const uint8_t  base = gfx_run(col, 2u);
    int            row0 = 0, h = st->h;

    if (y < SY0) {
        row0 = SY0 - y;
        h   -= row0;
        y    = SY0;
    }
    if (y + h > SY1)
        h = SY1 - y;
    if (h <= 0)
        return;
    off %= SW;
    for (int part = 0; part < 2; part++) {
        const int w  = part ? off : SW - off;
        const int c0 = part ? 0 : off;
        const int dx = part ? SW - off : 0;
        if (w <= 0)
            continue;
        const blns_expand_t e = { .width = (uint16_t) w, .height = (uint16_t) h, .src_pitch = SW,
                                  .depth = BLNS_EXP_2BPP };
        blns_gpu_expand_begin(&blns, &e, gfx_at(SX0 + dx, y), 0, base, 0);
        blns_gpu_expand(&blns, st->byte * 4u + (uint32_t) (row0 * SW + c0), gfx_at(SX0 + dx, y));
    }
}

static void sun(int cx, int cy, uint32_t t, bool rays)
{
    if (rays) {
        const unsigned ang = t * 367u / 10000u;              // 0.9 rad/s in 1/256 turn
        const uint8_t  c   = gfx_colour(0xFFE08Au);
        for (unsigned k = 0; k < 12u; k++) {
            const unsigned th = ang + k * 256u / 12u;
            const int r2 = 34 + ((k & 1u) ? 5 : 0);
            gfx_line(cx + (23 * icos(th) >> 14), cy + (23 * isin(th) >> 14),
                     cx + (r2 * icos(th) >> 14), cy + (r2 * isin(th) >> 14), c);
        }
    }
    gfx_disc(cx, cy, rays ? 18 : 15, gfx_colour(0xFFD24Au));
    if (rays)
        gfx_disc(cx - 4, cy - 4, 9, gfx_colour(0xFFE58Fu));
}

static void rain(uint32_t t, int n, int speed, int slant100, int len_x, int len_y, uint32_t rgb)
{
    const uint8_t c    = gfx_colour(rgb);
    const int     span = SH - 46;
    const int     wrap = SW + (n > 46 ? 30 : 20);

    gfx_clip(SX0, SY0 + 44, SX1 - 1, SY1 - 1);
    for (int i = 0; i < n; i++) {
        const int yy = SY0 + 46 + (int) (((uint32_t) (drop_y[i] - SY0) + t * (uint32_t) speed / 1000u) % (uint32_t) span);
        int       xx = drop_x[i] - (yy - SY0) * slant100 / 100;
        xx = SX0 + ((xx - SX0) % wrap + wrap) % wrap - (wrap - SW) / 2;
        gfx_line(xx, yy, xx - len_x, yy + len_y, c);
    }
    gfx_clip(SX0, SY0, SX1 - 1, SY1 - 1);
}

static void stars(uint32_t t)
{
    static const uint32_t lv[3] = { 0x5D6788u, 0xA6B0CCu, 0xF2F5FFu };
    const unsigned f = t * 25u / 1000u;

    for (unsigned k = 0; k < 42u; k++) {
        unsigned g = k % 3u;
        if (k % 4u == 0u)
            g = (g + ((f / 6u + k) % 5u) / 4u) % 3u;
        gfx_rect(star_x[k], star_y[k], star_x[k] + 1, star_y[k] + 1, gfx_colour(lv[g]));
        if (k % 3u == 2u) {
            const uint8_t d = gfx_colour(lv[0]);
            gfx_rect(star_x[k] - 1, star_y[k], star_x[k], star_y[k] + 1, d);
            gfx_rect(star_x[k] + 1, star_y[k], star_x[k] + 2, star_y[k] + 1, d);
            gfx_rect(star_x[k], star_y[k] - 1, star_x[k] + 1, star_y[k], d);
            gfx_rect(star_x[k], star_y[k] + 1, star_x[k] + 1, star_y[k] + 2, d);
        }
    }
}

static phase_t phase(void)
{
    int rise, set;
    const int  now = app.local.hour * 60 + app.local.min;
    const bool up  = sun_times(cfg.lat_x10, day_of_year(&app.local), &rise, &set);

    if (!up)
        return set == 1440 ? PH_DAY : PH_NIGHT;
    if (app.summer) {
        rise += 60;
        set  += 60;
    }
    if ((now >= rise - 30 && now < rise + 30) || (now >= set - 30 && now < set + 30))
        return PH_DUSK;
    return (now >= rise + 30 && now < set - 30) ? PH_DAY : PH_NIGHT;
}

static void draw_sky(sky_t sky, uint32_t t)
{
    const phase_t ph = phase();

    gfx_clip(SX0, SY0, SX1 - 1, SY1 - 1);
    if (sky == SKY_STORM) {
        const bool flash = (t * 25u / 1000u) % 30u == 18u || (t * 25u / 1000u) % 30u == 19u ||
                           (t * 25u / 1000u) % 30u == 21u;
        gradient(flash ? g_flash : g_storm);
        layer(2, (int) (t * 9u / 1000u), SY0 - 14, c_sdark2);
        layer(1, (int) (t * 18u / 1000u), SY0 + 2, c_sdark);
        if (flash) {
            static const int16_t b[6][2] = { { 96, 68 }, { 88, 100 }, { 100, 104 },
                                             { 84, 146 }, { 98, 150 }, { 78, 192 } };
            const uint8_t c = gfx_colour(0xFFF6C8u);
            for (int k = 0; k < 5; k++) {
                gfx_line(b[k][0], b[k][1], b[k + 1][0], b[k + 1][1], c);
                gfx_line(b[k][0] + 1, b[k][1], b[k + 1][0] + 1, b[k + 1][1], c);
            }
        }
        rain(t, 72, 220, 60, 6, 10, 0x8C9AB4u);
    } else if (ph == PH_NIGHT) {
        gradient(g_night);
        stars(t);
        if (sky == SKY_RAIN) {
            layer(2, (int) (t * 5u / 1000u), SY0 - 14, c_night);
            layer(1, (int) (t * 11u / 1000u), SY0 + 2, c_sdark);
            rain(t, 46, 150, 35, 3, 8, 0x5D6E8Cu);
        } else {
            layer(0, (int) (t * 4u / 1000u), SY0 + 108, c_night);
            if (sky == SKY_CLOUD)
                layer(1, (int) (t * 9u / 1000u), SY0 + 30, c_night);
        }
    } else {
        const bool dusk = ph == PH_DUSK;
        if (sky == SKY_RAIN) {
            gradient(dusk ? g_dusk : g_grey);
            layer(2, (int) (t * 5u / 1000u), SY0 - 14, c_dark2);
            layer(1, (int) (t * 11u / 1000u), SY0 + 2, c_dark);
            rain(t, 46, 150, 35, 3, 8, 0x9FB3D1u);
        } else if (sky == SKY_CLOUD) {
            gradient(dusk ? g_dusk : g_day);
            sun(120, 66, t, false);
            layer(0, (int) (t * 7u / 1000u), SY0 + 8, dusk ? c_duskc : c_light);
            layer(1, (int) (t * 16u / 1000u), SY0 + 64, dusk ? c_duskc : c_near);
        } else {
            gradient(dusk ? g_dusk : g_day);
            sun(104, dusk ? 150 : 82, t, true);
            layer(0, (int) (t * 6u / 1000u), SY0 + 96, dusk ? c_duskc : c_light);
        }
    }
    gfx_noclip();
    for (int k = 0; k < 6; k++) {                           // rounded corners
        const int t2 = 2 * (6 - k) - 1;
        const int dx = 6 - (int) ((isqrt((uint32_t) (144 - t2 * t2) << 8) + 16u) >> 5);
        gfx_rect(SX0, SY0 + k, SX0 + dx, SY0 + k + 1, C_BG);
        gfx_rect(SX1 - dx, SY0 + k, SX1, SY0 + k + 1, C_BG);
        gfx_rect(SX0, SY1 - k - 1, SX0 + dx, SY1 - k, C_BG);
        gfx_rect(SX1 - dx, SY1 - k - 1, SX1, SY1 - k, C_BG);
    }
}

//==========================================================
// FORECAST CARD
//==========================================================

// Greedy word wrap into at most 3 lines of maxw pixels
static int wrap(const char *s, int maxw, char out[3][40])
{
    int n = 0;

    while (*s && n < 3) {
        int len = 0, best = 0;
        for (;;) {
            while (s[len] && s[len] != ' ')
                len++;
            char tmp[40];
            int  k;
            for (k = 0; k < len && k < 39; k++)
                tmp[k] = s[k];
            tmp[k] = 0;
            if (best && text_width(&font_sans, tmp) > maxw)
                break;
            best = len;
            if (!s[len])
                break;
            len++;
        }
        int k;
        for (k = 0; k < best && k < 39; k++)
            out[n][k] = s[k];
        out[n++][k] = 0;
        s += best;
        while (*s == ' ')
            s++;
    }
    return n;
}

static void arrow(int x, int y, trend_t tr, uint8_t c)
{
    const int      ang = tr == TREND_RISING ? -25 : (tr == TREND_FALLING ? 25 : 0);   // 1/256 turn
    const unsigned th  = (unsigned) (ang + 256);
    const int      ex  = x + (16 * icos(th) >> 14), ey = y + (16 * isin(th) >> 14);

    for (int o = 0; o < 2; o++) {
        gfx_line(x, y + o, ex, ey + o, c);
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            const unsigned hb = th + 128u - (unsigned) (sgn * 25);
            gfx_line(ex, ey + o, ex + (7 * icos(hb) >> 14), ey + o + (7 * isin(hb) >> 14), c);
        }
    }
}

void scr_weather(void)
{
    char       s[24], lines[3][40], *p;
    const uint32_t t = ms_now() - t0;
    const bool fc = app.fc_ok;

    draw_sky(fc ? app.fc.sky : SKY_CLOUD, t);

    card(168, 28, 314, 198, C_CARD);
    int n = wrap(fc ? app.fc.text : "Forecast after 3 h of pressure readings", 128, lines);
    int y = 54;
    if (fc && app.fc.storm_warning) {
        if (n <= 2) {
            gfx_rrect(176, 96, 306, 118, 4, C_POOR);
            text(241, 97, "STORM WARNING", &font_sans, C_BG, C_POOR, AL_CENTRE);
        } else {
            gfx_rrect(176, 32, 306, 52, 4, C_POOR);
            text(241, 32, "STORM WARNING", &font_sans, C_BG, C_POOR, AL_CENTRE);
            y = 58;
        }
    }
    if (!(fc && app.fc.storm_warning && n > 2))
        text(178, 34, "12 h FORECAST", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    for (int k = 0; k < n; k++, y += 20)
        text(178, y, lines[k], &font_sans, (fc ? C_INK : C_MUTED), C_CARD, AL_LEFT);

    gfx_hline(178, 304, 124, C_GRID, 0);
    text(178, 130, "PRESSURE", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (app.have && app.r.p_ok) {
        put_fix(s, div_round((int32_t) app.r.p, 100), 0u);
        int x = text(176, 146, s, &font_big, C_PRESS, C_CARD, AL_LEFT);
        text(x + 4, 152, "hPa", &font_sans, C_PRESS, C_CARD, AL_LEFT);
    }
    if (app.h.p3h_ok && app.have && app.r.p_ok) {
        const int32_t d  = div_round((int32_t) app.r.p, 10) - app.h.p3h;
        const trend_t tr = d > 16 ? TREND_RISING : (d < -16 ? TREND_FALLING : TREND_STEADY);
        const uint8_t c  = (fc && app.fc.storm_warning) ? C_POOR :
                           (tr == TREND_RISING ? C_GOOD : (tr == TREND_FALLING ? C_FAIR : C_MUTED));
        p = s;
        *p++ = d < 0 ? '-' : '+';
        p = put_fix(p, d < 0 ? -d : d, 1u);
        put_str(p, " hPa/3h");
        text(200, 178, s, &font_mono, (c), C_CARD, AL_LEFT);
        arrow(180, 186, tr, c);
    }
}
