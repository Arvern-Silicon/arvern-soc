//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sdlink.c  (Tang Console 138K boot menu)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The SD card over the debugger in the boot menu (see sdlink.h): the
// session and its panel.
//----------------------------------------------------------------------------
#include <string.h>
#include "tang_board.h"
#include "demo_kit.h"
#include "gfx.h"
#include "sdlink.h"

#define BOX          SDLINK_BOX

// The session's panel: centred, three lines and the progress of a file written
#define PANEL_W      336u
#define PANEL_H      104u
#define PANEL_X      ((SCR_W - PANEL_W) / 2u)
#define PANEL_Y      ((SCR_H - PANEL_H) / 2u)
#define CHAR_W       8u                     // the menu font, 8 x 16
#define CHAR_H       16u
#define LINE_X       (PANEL_X + 16u)
#define LINE_CH      ((PANEL_W - 32u) / CHAR_W)

void sdlink_init(void)
{
    sdlink_srv_init();
}

static char *put_num(char *d, uint32_t v)
{
    char t[10];
    unsigned n = 0;
    do { t[n++] = (char) ('0' + v % 10u); v /= 10u; } while (v);
    while (n)
        *d++ = t[--n];
    return d;
}

static void panel_line(unsigned row, const char *s, uint8_t colour)
{
    const unsigned y = PANEL_Y + 12u + row * (CHAR_H + 4u);
    rect(LINE_X, y, LINE_CH * CHAR_W, CHAR_H, C_PANEL);
    text(LINE_X, y, s, colour, C_PANEL, LINE_CH);
}

static void panel_status(const sdlink_box_t *b)
{
    static const char *const op[] = { "", "Connected", "Listing", "Checking", "Reading", "Writing",
                                      "Creating", "Renaming", "Deleting", "Verifying", "Done" };
    char l[64], *p = l;
    const char *o = (b->cmd <= SDLINK_BYE) ? op[b->cmd] : "?";
    while (*o)
        *p++ = *o++;
    if (b->path[0] && b->cmd != SDLINK_HELLO && b->cmd != SDLINK_BYE) {
        *p++ = ' ';
        for (const char *s = b->path; *s && p < l + sizeof(l) - 1u; s++)
            *p++ = *s;
    }
    *p = '\0';
    panel_line(1u, l, C_TEXT);
    p = put_num(l, sdlink_count.files);
    memcpy(p, " files, ", 8u);
    p = put_num(p + 8, (sdlink_count.bytes + 1023u) / 1024u);
    memcpy(p, " KB written", 12u);
    panel_line(2u, l, C_DIM);
    // a file being written of a size the host gave: a bar and its percentage
    const unsigned y = PANEL_Y + 12u + 3u * (CHAR_H + 4u), bw = LINE_CH * CHAR_W - 6u * CHAR_W;
    rect(LINE_X, y, LINE_CH * CHAR_W, CHAR_H, C_PANEL);
    if (b->cmd == SDLINK_WRITE && b->total) {
        const uint32_t at  = b->offset + b->length;
        const uint32_t pct = (at >= b->total) ? 100u : (uint32_t) (((uint64_t) at * 100u) / b->total);
        rect(LINE_X, y + 5u, bw, 6u, C_DIM);
        rect(LINE_X, y + 5u, (unsigned) ((uint64_t) bw * pct / 100u), 6u, C_ACCENT);
        p = put_num(l, pct);
        *p++ = ' ';
        *p++ = '%';
        *p = '\0';
        text(LINE_X + bw + CHAR_W, y, l, C_TEXT, C_PANEL, 5u);
    }
}

static void session(void)
{
    sdlink_box_t *const b = BOX;
    uint32_t last = ms_now();

    sdlink_count.files = sdlink_count.bytes = 0u;
    gfx_glass(GL_BIG, PANEL_X, PANEL_Y, PANEL_W, PANEL_H);
    panel_line(0u, "J-Link: SD card", C_ACCENT);
    for (;;) {
        const uint32_t cmd = sdlink_pending();
        if (cmd) {
            sdlink_answer(sdlink_run());
            panel_status(b);
            last = ms_now();
            if (cmd == SDLINK_BYE)
                break;
            continue;                       // the next command at once
        }
        if (ms_now() - last > SDLINK_IDLE_MS)
            break;
#ifdef SIMULATION
        wait_ms(1u);
#else
        wait_frames(1u);
#endif
        (void) gfx_frame();
    }
}

bool sdlink_poll(void)
{
    const uint32_t cmd = sdlink_pending();
    if (cmd == 0u)
        return false;
    if (cmd != SDLINK_HELLO) {              // outside a session: refused
        sdlink_answer(SDLINK_ERR_CMD);
        return false;
    }
    session();
    return true;
}
