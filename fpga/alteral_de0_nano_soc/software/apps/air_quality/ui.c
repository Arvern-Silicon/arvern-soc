//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      ui.c  (DE0-Nano-SoC air-quality station)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Screens and touch (see ui.h); the Weather tab is in sky.c.
//----------------------------------------------------------------------------
#include "ui.h"
#include "ui_kit.h"
#include "log.h"
#include "de0_touch.h"

app_t app;
bool  ui_clock_set, ui_cal_request, ui_altitude_changed;

static series_t ser;
static int16_t  ed_alt, ed_lat;             // location editor
static date_t   ed_time;                    // clock editor
static uint8_t  ed_field;                   // 0 day, 1 month, 2 year, 3 hour, 4 minute

static const char *const tab_names[TAB_NR] = { "Home", "Weather", "Graph", "Air", "Setup" };
static const char *const mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
static const char *const wday[7] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };

//==========================================================
// FORMATTING
//==========================================================

char *put_str(char *p, const char *s)
{
    while (*s)
        *p++ = *s++;
    *p = 0;
    return p;
}

// v with 'dec' decimals (v already scaled), a minus sign when negative
char *put_fix(char *p, int32_t v, unsigned dec)
{
    char     tmp[12];
    unsigned n = 0;
    uint32_t u = v < 0 ? (uint32_t) -v : (uint32_t) v;

    if (v < 0)
        *p++ = '-';
    do {
        tmp[n++] = (char) ('0' + u % 10u);
        u /= 10u;
    } while (u != 0u || n <= dec);
    while (n > 0u) {
        if (n == dec)
            *p++ = '.';
        *p++ = tmp[--n];
    }
    *p = 0;
    return p;
}

char *put_2(char *p, unsigned v)
{
    *p++ = (char) ('0' + v / 10u % 10u);
    *p++ = (char) ('0' + v % 10u);
    *p = 0;
    return p;
}

// Rounded division of a hundredths value
int32_t div_round(int32_t v, int32_t d)
{
    return v >= 0 ? (v + d / 2) / d : -((-v + d / 2) / d);
}

// Temperature, 0.01 C, in the display unit (0.01 C or 0.01 F)
int32_t temp_disp(int32_t c100)
{
    return cfg.fahrenheit ? c100 * 9 / 5 + 3200 : c100;
}

const char *temp_unit(void)
{
    return cfg.fahrenheit ? DEG "F" : DEG "C";
}

//==========================================================
// WIDGETS
//==========================================================

void card(int x0, int y0, int x1, int y1, uint8_t c)
{
    gfx_rrect(x0, y0, x1, y1, 5, c);
}

void segmented(int x0, int y0, int x1, const char *const *labels, int n, int active, int h)
{
    card(x0, y0, x1, y0 + h, C_CARD);
    for (int k = 0; k < n; k++) {
        int a = x0 + (x1 - x0) * k / n, b = x0 + (x1 - x0) * (k + 1) / n;
        if (k == active) {
            gfx_rrect(a + 3, y0 + 3, b - 3, y0 + h - 3, 4, C_ACCENT);
            text((a + b) / 2, y0 + (h - 20) / 2, labels[k], &font_sans, C_BG, C_ACCENT, AL_CENTRE);
        } else {
            text((a + b) / 2, y0 + (h - 20) / 2, labels[k], &font_sans, C_MUTED, C_CARD, AL_CENTRE);
        }
    }
}

int segment_hit(int x0, int x1, int n, int x)
{
    int k = (x - x0) * n / (x1 - x0);
    return k < 0 ? 0 : (k >= n ? n - 1 : k);
}

void button(int x0, int y0, int x1, int y1, const char *label, bool primary)
{
    const uint8_t c = primary ? C_ACCENT : C_CARD2;
    gfx_rrect(x0, y0, x1, y1, 5, c);
    text((x0 + x1) / 2, y0 + (y1 - y0 - 20) / 2, label, &font_sans, (primary ? C_BG : C_INK),
         (c), AL_CENTRE);
}

static void seg_bar(int x, int y, int n_on, uint8_t c, int n, int w)
{
    for (int k = 0; k < n; k++)
        gfx_rect(x + k * (w + 3), y, x + k * (w + 3) + w, y + 6, k < n_on ? c : C_CARD2);
}

bool inside(int x, int y, int x0, int y0, int x1, int y1)
{
    return x >= x0 && x < x1 && y >= y0 && y < y1;
}

static void chrome(void)
{
    char s[24], *p;

    gfx_rect(0, 0, SCR_W, 22, C_BAR);
    if (app.clock_ok) {
        const int32_t d = days_from_date(app.local.year, app.local.month, app.local.day);
        p = put_str(s, wday[weekday(d)]);
        *p++ = ' ';
        p = put_fix(p, app.local.day, 0u);
        *p++ = ' ';
        put_str(p, mon[app.local.month - 1u]);
        text(6, 3, s, &font_mono, C_MUTED, C_BAR, AL_LEFT);
        p = put_2(s, app.local.hour);
        *p++ = ':';
        put_2(p, app.local.min);
        text(SCR_W / 2, 1, s, &font_sans, C_INK, C_BAR, AL_CENTRE);
    } else {
        text(SCR_W / 2, 1, "--:--", &font_sans, C_POOR, C_BAR, AL_CENTRE);
    }
    uint32_t o, n;
    if (fram_ok) {
        p = put_str(s, "LOG ");
        p = put_fix(p, log_span(&o, &n) ? (int32_t) ((n - o) / 1440u) : 0, 0u);
        put_str(p, " d");
        gfx_rrect(250, 8, 256, 14, 3, C_GOOD);
        text(260, 3, s, &font_mono, C_MUTED, C_BAR, AL_LEFT);
    } else {
        gfx_rrect(250, 8, 256, 14, 3, C_POOR);
        text(260, 3, "NO LOG", &font_mono, C_POOR, C_BAR, AL_LEFT);
    }
    gfx_rect(0, TAB_Y, SCR_W, SCR_H, C_BAR);
    for (int k = 0; k < TAB_NR; k++) {
        const int  x0 = k * TAB_W;
        const bool on = k == (int) app.tab;
        if (on)
            gfx_rect(x0 + 8, TAB_Y, x0 + TAB_W - 8, TAB_Y + 3, C_ACCENT);
        text(x0 + TAB_W / 2, TAB_Y + 10, tab_names[k], &font_sans, (on ? C_INK : C_MUTED),
             C_BAR, AL_CENTRE);
    }
}

//==========================================================
// HOME
//==========================================================

static void scr_home(void)
{
    char s[32], *p;
    const reading_t *r = &app.r;

    card(6, 28, 158, 198, C_CARD);
    text(16, 34, "ROOM", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (app.have && r->t_ok) {
        put_fix(s, div_round(temp_disp(r->t), 10), 1u);
        int x = text(14, 56, s, &font_xl, C_TEMP, C_CARD, AL_LEFT);
        text(x + 3, 62, temp_unit(), &font_sans, C_TEMP, C_CARD, AL_LEFT);
    } else {
        text(14, 62, "--", &font_sans, C_MUTED, C_CARD, AL_LEFT);
    }
    if (app.h.rate_ok) {
        int32_t rate = cfg.fahrenheit ? app.h.t_rate * 9 / 5 : app.h.t_rate;
        p = s;
        if (rate >= 0)
            *p++ = '+';
        p = put_fix(p, div_round(rate, 10), 1u);
        p = put_str(p, " ");
        p = put_str(p, temp_unit());
        put_str(p, "/h");
        text(16, 116, s, &font_mono, C_INK, C_CARD, AL_LEFT);
    }
    if (app.h.today_ok) {
        p = put_fix(put_str(s, "min "), div_round(temp_disp(app.h.t_min), 10), 1u);
        p = put_fix(put_str(p, "   max "), div_round(temp_disp(app.h.t_max), 10), 1u);
        text(16, 136, s, &font_mono, C_MUTED, C_CARD, AL_LEFT);
    }
    gfx_hline(16, 148, 158, C_GRID, 0);
    text(16, 166, "Probe", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    text(148, 164, probe_ok ? "OK" : "NONE", &font_sans, (probe_ok ? C_GOOD : C_POOR), C_CARD,
         AL_RIGHT);

    // humidity
    card(164, 28, 314, 82, C_CARD);
    text(174, 32, "HUMIDITY", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (app.have && r->rh_ok) {
        put_fix(s, div_round(r->rh, 100), 0u);
        int x = text(172, 48, s, &font_big, C_HUM, C_CARD, AL_LEFT);
        text(x + 4, 54, "%", &font_sans, C_HUM, C_CARD, AL_LEFT);
    }
    text(304, 58, "ideal 40-60", &font_mono, C_MUTED, C_CARD, AL_RIGHT);
    // pressure
    card(164, 86, 314, 140, C_CARD);
    text(174, 90, "PRESSURE", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (app.have && r->p_ok) {
        put_fix(s, div_round((int32_t) r->p, 100), 0u);
        int x = text(172, 106, s, &font_big, C_PRESS, C_CARD, AL_LEFT);
        text(x + 4, 112, "hPa", &font_sans, C_PRESS, C_CARD, AL_LEFT);
    }
    // air
    card(164, 144, 314, 198, C_CARD);
    text(174, 148, "AIR (VOC)", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (app.have && r->gas_ok && app.h.voc_base) {
        const unsigned   idx = air_index(r->gas, app.h.voc_base);
        const air_band_t b   = air_band(idx);
        const uint8_t    c   = band_colour(b);
        int bars = ((int) idx + 12) / 25;
        text(172, 165, band_name(b), &font_sans, (c), C_CARD, AL_LEFT);
        seg_bar(226, 172, bars < 1 ? 1 : bars, c, 4, 17);
    } else {
        text(172, 165, "--", &font_sans, C_MUTED, C_CARD, AL_LEFT);
    }
}

uint8_t band_colour(air_band_t b)
{
    return b == AIR_GOOD ? C_GOOD : (b == AIR_FAIR ? C_FAIR : C_POOR);
}

const char *band_name(air_band_t b)
{
    return b == AIR_GOOD ? "Good" : (b == AIR_FAIR ? "Fair" : "Poor");
}

//==========================================================
// GRAPH
//==========================================================

#define PX0     40
#define PX1     312
#define PY0     70
#define PY1     144

static const char *const q_names[Q_NR] = { "Temp", "RH", "Press", "Air" };
static const char *const spans[2] = { "24 h", "7 d" };

// A series value in hundredths of the display unit
static int32_t disp(int32_t v)
{
    switch (app.graph_q) {
    case Q_TEMP:  return temp_disp(v);
    case Q_PRESS: return v * 10;
    case Q_AIR:   return v * 100;
    default:      return v;
    }
}

static uint32_t span_min(void)
{
    return app.graph_span ? 7u * 1440u : 1440u;
}

static void graph_series(void)
{
    if (app.series_stale) {
        hist_series(&ser, (quantity_t) app.graph_q, app.std_min, span_min(), app.h.voc_base);
        app.series_stale = false;
    }
}

static int local_now(void)
{
    return app.local.hour * 60 + app.local.min;
}

static void scr_graph(void)
{
    static const uint8_t line_c[Q_NR] = { C_TEMP, C_HUM, C_PRESS, C_GOOD };
    static const uint8_t fill_c[Q_NR] = { C_TEMP_DK, C_HUM_DK, C_PRESS_DK, C_GOOD_DK };
    static const uint8_t steps[] = { 1, 2, 4, 5, 10, 20, 25, 50, 100 };
    char s[24], *p;

    graph_series();
    segmented(6, 26, 314, q_names, Q_NR, app.graph_q, 34);

    int32_t lo = 0, st = 1;
    if (ser.any) {
        const int32_t mn = disp(ser.min), mx = disp(ser.max);
        for (unsigned i = 0; i < sizeof steps; i++) {
            st = steps[i] * 100;
            lo = (mn >= 0 ? mn / st : -((-mn + st - 1) / st)) * st;
            if (lo + 2 * st >= mx)
                break;
        }
    }
    for (int k = 0; k <= 2; k++) {
        const int y = PY1 - (PY1 - PY0) * k / 2;
        gfx_hline(PX0, PX1, y, C_GRID, 4);
        put_fix(s, (lo + k * st) / 100, 0u);
        text(34, y - 8, s, &font_mono, C_MUTED, C_BG, AL_RIGHT);
    }
    const int now = local_now();
    if (!app.graph_span) {
        for (int h = 24; h >= 0; h -= 6) {
            const int x = PX1 - (PX1 - PX0) * h / 24;
            gfx_vline(x, PY0, PY1, C_GRID, 4);
            if (h) {
                put_2(s, (unsigned) ((now - h * 60 + 30 + 1440) / 60 % 24));
                text(x, PY1 + 2, s, &font_mono, C_MUTED, C_BG, h == 24 ? AL_LEFT : AL_CENTRE);
            } else {
                text(x, PY1 + 2, "now", &font_mono, C_MUTED, C_BG, AL_RIGHT);
            }
        }
    } else {
        const int32_t today = days_from_date(app.local.year, app.local.month, app.local.day);
        int xr = PX1;                                   // right edge of the day being labelled
        for (int k = 0; k <= 7; k++) {
            const int age = now + k * 1440;             // minutes back to that day's midnight
            int x = PX1 - (int) ((int64_t) (PX1 - PX0) * age / (7 * 1440));
            if (x < PX0)
                x = PX0;
            if (age < 7 * 1440)
                gfx_vline(x, PY0, PY1, C_GRID, 4);
            if (xr - x > 22)
                text((x + xr) / 2, PY1 + 2, wday[weekday(today - k)], &font_mono, C_MUTED,
                     C_BG, AL_CENTRE);
            xr = x;
            if (x == PX0)
                break;
        }
    }

    // fill under the curve, then the curve through the column averages
    int py[GRAPH_COLS];
    for (int i = 0; i < GRAPH_COLS; i++) {
        if (ser.ok[i]) {
            int32_t y = PY1 - (int32_t) ((int64_t) (disp(ser.v[i]) - lo) * (PY1 - PY0) / (2 * st));
            py[i] = y < PY0 - 4 ? PY0 - 4 : (y > PY1 ? PY1 : (int) y);
            gfx_vline(PX0 + i, py[i] + 1, PY1, fill_c[app.graph_q], 0);
        }
    }
    int last = -1;
    for (int i = 0; i < GRAPH_COLS; i++) {
        if (!ser.ok[i])
            continue;
        if (last >= 0 && i - last < 16)
            gfx_line(PX0 + last, py[last], PX0 + i, py[i], line_c[app.graph_q]);
        else
            gfx_rect(PX0 + i, py[i], PX0 + i + 1, py[i] + 1, line_c[app.graph_q]);
        last = i;
    }

    // touched point
    if (app.cursor >= 0 && !app.graph_span) {
        int c = -1;
        for (int d = 0; d < GRAPH_COLS && c < 0; d++) {
            if (app.cursor - d >= 0 && ser.ok[app.cursor - d])
                c = app.cursor - d;
            else if (app.cursor + d < GRAPH_COLS && ser.ok[app.cursor + d])
                c = app.cursor + d;
        }
        if (c >= 0) {
            const int tx = PX0 + c, ty = py[c];
            const int t  = now + 1440 - (GRAPH_COLS - 1 - c) * 1440 / GRAPH_COLS;   // >= 0
            const int bx = tx - 110 >= 0 ? tx - 110 : tx + 6;
            gfx_vline(tx, PY0, PY1, C_INK, 2);
            gfx_rrect(tx - 3, ty - 3, tx + 4, ty + 4, 3, C_INK);
            gfx_rrect(bx, 74, bx + 104, 110, 4, C_CARD2);
            p = put_2(s, (unsigned) (t / 60 % 24));
            *p++ = ':';
            put_2(p, (unsigned) (t % 60));
            text(bx + 6, 76, s, &font_mono, C_MUTED, C_CARD2, AL_LEFT);
            p = put_fix(s, div_round(disp(ser.v[c]), app.graph_q == Q_TEMP ? 10 : 100),
                        app.graph_q == Q_TEMP ? 1u : 0u);
            put_str(p, app.graph_q == Q_TEMP ? (cfg.fahrenheit ? " " DEG "F" : " " DEG "C")
                                             : (app.graph_q == Q_PRESS ? " hPa" : " %"));
            text(bx + 6, 90, s, &font_sans, C_INK, C_CARD2, AL_LEFT);
        }
    }

    // span and its statistics
    segmented(6, 166, 100, spans, 2, app.graph_span, 34);
    card(104, 166, 314, 200, C_CARD);
    if (ser.any) {
        const int32_t v[3] = { ser.min, ser.avg, ser.max };
        static const char *const lab[3] = { "min", "avg", "max" };
        for (int k = 0; k < 3; k++) {
            int e = text(112 + 68 * k, 175, lab[k], &font_mono, C_MUTED, C_CARD, AL_LEFT);
            const bool t = app.graph_q == Q_TEMP;
            put_fix(s, div_round(disp(v[k]), t ? 10 : 100), t ? 1u : 0u);
            text(e + 4, 173, s, &font_sans, C_INK, C_CARD, AL_LEFT);
        }
    }
}

//==========================================================
// AIR
//==========================================================

static void scr_air(void)
{
    char s[16];
    const bool ok = app.have && app.r.gas_ok && app.h.voc_base;
    const unsigned   idx = ok ? air_index(app.r.gas, app.h.voc_base) : 0u;
    const air_band_t b   = air_band(idx);

    card(6, 28, 314, 106, C_CARD);
    text(16, 34, "AIR (VOC)  relative index", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (ok) {
        gfx_rrect(16, 56, 108, 92, 6, band_colour(b));
        text(62, 63, band_name(b), &font_sans, C_BG, band_colour(b), AL_CENTRE);
        put_fix(s, (int32_t) idx, 0u);
        int x = text(124, 54, s, &font_big, C_INK, C_CARD, AL_LEFT);
        text(x + 3, 60, "%", &font_sans, C_INK, C_CARD, AL_LEFT);
    } else {
        text(16, 63, "Warming up", &font_sans, C_MUTED, C_CARD, AL_LEFT);
    }
    text(124, 88, "of the clean-air baseline", &font_mono, C_MUTED, C_CARD, AL_LEFT);

    // zones at their thresholds (50 %, 80 %) and the index
    const int zx0 = 16, zx1 = 304, zy = 128;
    const int x50 = zx0 + (zx1 - zx0) / 2, x80 = zx0 + (zx1 - zx0) * 4 / 5;
    text(zx0, 110, "Poor", &font_mono, C_POOR, C_BG, AL_LEFT);
    text((x50 + x80) / 2, 110, "Fair", &font_mono, C_FAIR, C_BG, AL_CENTRE);
    text(zx1, 110, "Good", &font_mono, C_GOOD, C_BG, AL_RIGHT);
    gfx_rect(zx0, zy, x50 - 1, zy + 8, C_POOR);
    gfx_rect(x50 + 1, zy, x80 - 1, zy + 8, C_FAIR);
    gfx_rect(x80 + 1, zy, zx1, zy + 8, C_GOOD);
    if (ok) {
        const int mx = zx0 + (zx1 - zx0) * (int) idx / 100;
        gfx_rect(mx - 1, zy - 4, mx + 2, zy + 12, C_INK);
    }

    card(6, 146, 314, 198, C_CARD);
    text(16, 150, "Gas resistance", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    text(16, 168, "Baseline (best of 4 days)", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (ok) {
        put_fix(s, (int32_t) ((app.r.gas + 500u) / 1000u), 0u);
        text(248, 148, s, &font_sans, C_INK, C_CARD, AL_RIGHT);
        put_fix(s, (int32_t) ((app.h.voc_base + 500u) / 1000u), 0u);
        text(248, 166, s, &font_sans, C_INK, C_CARD, AL_RIGHT);
    }
    text(254, 150, "kOhm", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    text(254, 168, "kOhm", &font_mono, C_MUTED, C_CARD, AL_LEFT);
}

//==========================================================
// SETUP
//==========================================================

static const char *const intervals[3] = { "1 min", "5 min", "15 min" };
static const char *const units[2] = { DEG "C", DEG "F" };

static char *put_location(char *p, int alt, int lat)
{
    p = put_fix(p, alt, 0u);
    p = put_str(p, " m    ");
    p = put_fix(p, lat < 0 ? -lat : lat, 1u);
    return put_str(p, lat < 0 ? DEG " S" : DEG " N");
}

static void scr_setup(void)
{
    char s[32], *p;
    uint32_t o, n;

    card(6, 26, 314, 58, C_CARD);
    text(16, 34, "Clock", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    if (app.clock_ok) {
        p = put_fix(s, app.local.day, 0u);
        *p++ = ' ';
        p = put_str(p, mon[app.local.month - 1u]);
        p = put_str(p, "  ");
        p = put_2(p, app.local.hour);
        *p++ = ':';
        p = put_2(p, app.local.min);
        *p++ = ':';
        put_2(p, app.local.sec);
        text(64, 32, s, &font_sans, C_INK, C_CARD, AL_LEFT);
    } else {
        text(64, 32, "not set", &font_sans, C_POOR, C_CARD, AL_LEFT);
    }
    button(246, 29, 306, 55, "Set", false);

    card(6, 62, 314, 96, C_CARD);
    text(16, 70, "Log every", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    segmented(96, 62, 314, intervals, 3, cfg.log_min == 1u ? 0 : (cfg.log_min == 5u ? 1 : 2), 34);

    card(6, 100, 314, 128, C_CARD);
    if (fram_ok) {
        const uint32_t days  = log_span(&o, &n) ? (n - o) / 1440u : 0u;
        const uint32_t total = log_capacity() * cfg.log_min / 1440u;
        p = put_fix(put_str(s, "Memory  FRAM "), (int32_t) (fram.size / 1024u), 0u);
        put_str(p, " KB");
        text(16, 102, s, &font_mono, C_MUTED, C_CARD, AL_LEFT);
        p = put_fix(s, (int32_t) days, 0u);
        p = put_fix(put_str(p, " of "), (int32_t) total, 0u);
        put_str(p, " days");
        text(306, 102, s, &font_mono, C_INK, C_CARD, AL_RIGHT);
        gfx_rect(16, 119, 304, 124, C_CARD2);
        gfx_rect(16, 119, 16 + (int) (288u * (cfg.count > log_capacity() ? 1u : cfg.count) /
                                      (log_capacity() ? log_capacity() : 1u)), 124, C_ACCENT);
    } else {
        text(16, 102, "Memory  no FRAM", &font_mono, C_POOR, C_CARD, AL_LEFT);
    }

    card(6, 132, 314, 162, C_CARD);
    text(16, 139, "Location", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    put_location(s, cfg.altitude_m, cfg.lat_x10);
    text(84, 137, s, &font_sans, C_INK, C_CARD, AL_LEFT);
    button(246, 134, 306, 160, "Edit", false);

    card(6, 166, 314, 200, C_CARD);
    text(16, 175, "Units", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    segmented(62, 166, 158, units, 2, cfg.fahrenheit, 34);
    button(170, 166, 306, 200, "Touch calib.", false);
}

static void press_setup(int x, int y)
{
    if (inside(x, y, 246, 29, 306, 55)) {
        ed_time  = app.local;
        if (!app.clock_ok)
            ed_time = (date_t) { 2027, 1, 1, 12, 0, 0 };
        ed_field = 3u;
        app.editor = ED_CLOCK;
    } else if (inside(x, y, 96, 62, 314, 96)) {
        static const uint8_t m[3] = { 1u, 5u, 15u };
        cfg.log_min = m[segment_hit(96, 314, 3, x)];
        log_save();
    } else if (inside(x, y, 246, 134, 306, 160)) {
        ed_alt = cfg.altitude_m;
        ed_lat = cfg.lat_x10;
        app.editor = ED_LOCATION;
    } else if (inside(x, y, 62, 166, 158, 200)) {
        cfg.fahrenheit = (uint8_t) segment_hit(62, 158, 2, x);
        log_save();
    } else if (inside(x, y, 170, 166, 306, 200)) {
        ui_cal_request = true;
    }
}

//==========================================================
// EDITORS
//==========================================================

static void scr_location(void)
{
    char s[40], *p;
    int  rise, set;

    card(6, 26, 314, 200, C_CARD);
    text(16, 32, "LOCATION  for the forecast", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    for (int k = 0; k < 2; k++) {
        const int y = k ? 110 : 54;
        text(16, y + 9, k ? "Latitude" : "Altitude", &font_mono, C_INK, C_CARD, AL_LEFT);
        button(110, y, 150, y + 34, "-", false);
        button(266, y, 306, y + 34, "+", false);
        if (k) {
            p = put_fix(s, ed_lat < 0 ? -ed_lat : ed_lat, 1u);
            put_str(p, ed_lat < 0 ? DEG " S" : DEG " N");
        } else {
            put_str(put_fix(s, ed_alt, 0u), " m");
        }
        text(208, y + 7, s, &font_sans, C_INK, C_CARD, AL_CENTRE);
    }
    if (app.p_station) {
        p = put_str(s, "sea level  ");
        put_str(put_fix(p, div_round((int32_t) sealevel_pa(app.p_station, sealevel_factor(ed_alt)), 10), 1u),
                " hPa");
        text(110, 91, s, &font_mono, C_MUTED, C_CARD, AL_LEFT);
    }
    if (app.clock_ok) {
        const bool up = sun_times(ed_lat, day_of_year(&app.local), &rise, &set);
        const int  dst = app.summer ? 60 : 0;
        if (up) {
            p = put_str(s, "sunrise ");
            p = put_2(p, (unsigned) ((rise + dst) / 60));
            *p++ = ':';
            p = put_2(p, (unsigned) ((rise + dst) % 60));
            p = put_str(p, "   sunset ");
            p = put_2(p, (unsigned) ((set + dst) / 60 % 24));
            *p++ = ':';
            put_2(p, (unsigned) ((set + dst) % 60));
        } else {
            put_str(s, set == 1440 ? "the sun does not set" : "the sun does not rise");
        }
        text(110, 147, s, &font_mono, C_MUTED, C_CARD, AL_LEFT);
    }
    button(16, 164, 156, 194, "Cancel", false);
    button(164, 164, 304, 194, "Save", true);
}

static void press_location(int x, int y, bool held)
{
    for (int k = 0; k < 2; k++) {
        const int yy = k ? 110 : 54;
        const int d  = inside(x, y, 110, yy, 150, yy + 34) ? -1 : (inside(x, y, 266, yy, 306, yy + 34) ? 1 : 0);
        if (!d)
            continue;
        if (k) {
            ed_lat = (int16_t) (ed_lat + d);
            ed_lat = ed_lat > 900 ? 900 : (ed_lat < -900 ? -900 : ed_lat);
        } else {
            ed_alt = (int16_t) (ed_alt + 10 * d);
            ed_alt = ed_alt > 4000 ? 4000 : (ed_alt < -400 ? -400 : ed_alt);
        }
        return;
    }
    if (held)
        return;
    if (inside(x, y, 16, 164, 156, 194)) {
        app.editor = ED_NONE;
    } else if (inside(x, y, 164, 164, 304, 194)) {
        cfg.altitude_m = ed_alt;
        cfg.lat_x10    = ed_lat;
        log_save();
        ui_altitude_changed = true;
        app.editor = ED_NONE;
    }
}

// Clock editor: day, month, year; hour, minute; the selected field steps
static const int16_t fld[5][4] = {
    { 16, 54, 86, 88 }, { 94, 54, 184, 88 }, { 192, 54, 306, 88 },
    { 16, 98, 96, 132 }, { 104, 98, 184, 132 }
};

static void scr_clock(void)
{
    char s[8];

    card(6, 26, 314, 200, C_CARD);
    text(16, 32, "CLOCK  summer time is automatic", &font_mono, C_MUTED, C_CARD, AL_LEFT);
    for (unsigned k = 0; k < 5u; k++) {
        const uint8_t c = k == ed_field ? C_ACCENT : C_CARD2;
        static const uint8_t f[5] = { 0, 1, 2, 3, 4 };
        switch (f[k]) {
        case 0:  put_fix(s, ed_time.day, 0u);         break;
        case 1:  put_str(s, mon[ed_time.month - 1u]); break;
        case 2:  put_fix(s, ed_time.year, 0u);        break;
        case 3:  put_2(s, ed_time.hour);              break;
        default: put_2(s, ed_time.min);               break;
        }
        gfx_rrect(fld[k][0], fld[k][1], fld[k][2], fld[k][3], 5, c);
        text((fld[k][0] + fld[k][2]) / 2, fld[k][1] + 7, s, &font_sans, (k == ed_field ? C_BG : C_INK),
             (c), AL_CENTRE);
    }
    button(196, 98, 246, 132, "-", false);
    button(256, 98, 306, 132, "+", false);
    button(16, 164, 156, 194, "Cancel", false);
    button(164, 164, 304, 194, "Save", true);
}

static void step_time(int d)
{
    date_t *t = &ed_time;

    switch (ed_field) {
    case 0:  t->day   = (uint8_t) ((t->day - 1 + d + 31) % 31 + 1);       break;
    case 1:  t->month = (uint8_t) ((t->month - 1 + d + 12) % 12 + 1);     break;
    case 2:  t->year  = (uint16_t) (t->year + d < 2000 ? 2099 : (t->year + d > 2099 ? 2000 : t->year + d)); break;
    case 3:  t->hour  = (uint8_t) ((t->hour + d + 24) % 24);              break;
    default: t->min   = (uint8_t) ((t->min + d + 60) % 60);               break;
    }
    if (t->day > days_in_month(t->year, t->month))
        t->day = (uint8_t) (ed_field == 0u && d > 0 ? 1u : days_in_month(t->year, t->month));
}

static void press_clock(int x, int y, bool held)
{
    if (inside(x, y, 196, 98, 246, 132)) {
        step_time(-1);
        return;
    }
    if (inside(x, y, 256, 98, 306, 132)) {
        step_time(1);
        return;
    }
    if (held)
        return;
    for (unsigned k = 0; k < 5u; k++)
        if (inside(x, y, fld[k][0], fld[k][1], fld[k][2], fld[k][3]))
            ed_field = (uint8_t) k;
    if (inside(x, y, 16, 164, 156, 194)) {
        app.editor = ED_NONE;
    } else if (inside(x, y, 164, 164, 304, 194)) {
        ed_time.sec  = 0u;
        app.local    = ed_time;
        ui_clock_set = true;
        app.editor   = ED_NONE;
    }
}

//==========================================================
// CALIBRATION
//==========================================================

static void cross(int x, int y, const char *msg)
{
    gfx_begin();
    gfx_rect(0, 0, SCR_W, SCR_H, C_BG);
    text(SCR_W / 2, 100, msg, &font_sans, C_INK, C_BG, AL_CENTRE);
    if (x >= 0) {
        gfx_line(x - 10, y, x + 10, y, C_ACCENT);
        gfx_line(x, y - 10, x, y + 10, C_ACCENT);
        gfx_rrect(x - 2, y - 2, x + 3, y + 3, 2, C_INK);
    }
    gfx_flip();
}

bool ui_calibrate(void)
{
    static const int sx[3] = { 30, 290, 160 }, sy[3] = { 30, 120, 210 };
    uint16_t rx[3], ry[3];
    touch_cal_t cal;

    for (int k = 0; k < 3; k++) {
        cross(sx[k], sy[k], "Touch the cross");
        while (!touch_read_raw(&rx[k], &ry[k]))
            ;
        while (touch_pen_down())
            ;
        sense_wait_ms(100u);
    }
    const bool ok = touch_cal_solve(sx, sy, rx, ry, &cal);
    if (ok) {
        cfg.cal      = cal;
        cfg.have_cal = 1u;
        touch_set_cal(&cal);
        log_save();
    }
    cross(-1, -1, ok ? "Saved" : "Not saved: try again");
    sense_wait_ms(800u);
    return ok;
}

//==========================================================
// DISPATCH
//==========================================================

void ui_init(void)
{
    app.cursor       = -1;
    app.series_stale = true;
}

bool ui_animated(void)
{
    return app.tab == TAB_WEATHER && app.editor == ED_NONE;
}

void ui_draw(void)
{
    gfx_begin();
    gfx_rect(0, 0, SCR_W, SCR_H, C_BG);
    chrome();
    switch (app.editor) {
    case ED_CLOCK:    scr_clock();    break;
    case ED_LOCATION: scr_location(); break;
    default:
        switch (app.tab) {
        case TAB_HOME:    scr_home();    break;
        case TAB_WEATHER: scr_weather(); break;
        case TAB_GRAPH:   scr_graph();   break;
        case TAB_AIR:     scr_air();     break;
        default:          scr_setup();   break;
        }
    }
    gfx_flip();
}

void ui_press(int x, int y, bool held)
{
    if (app.editor == ED_CLOCK) {
        press_clock(x, y, held);
        return;
    }
    if (app.editor == ED_LOCATION) {
        press_location(x, y, held);
        return;
    }
    if (held)
        return;
    if (y >= TAB_Y) {
        app.tab    = (tab_t) segment_hit(0, SCR_W, TAB_NR, x);
        app.cursor = -1;
        return;
    }
    switch (app.tab) {
    case TAB_GRAPH:
        if (y < 62) {
            app.graph_q      = (uint8_t) segment_hit(6, 314, Q_NR, x);
            app.series_stale = true;
            app.cursor       = -1;
        } else if (inside(x, y, 6, 166, 100, 200)) {
            app.graph_span   = (uint8_t) segment_hit(6, 100, 2, x);
            app.series_stale = true;
            app.cursor       = -1;
        } else if (inside(x, y, PX0 - 8, PY0 - 6, PX1 + 8, PY1 + 6)) {
            int c = x - PX0;
            app.cursor = c < 0 ? 0 : (c >= GRAPH_COLS ? GRAPH_COLS - 1 : c);
        }
        break;
    case TAB_SETUP:
        press_setup(x, y);
        break;
    default:
        break;
    }
}
