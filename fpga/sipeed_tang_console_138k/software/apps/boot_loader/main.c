//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (Tang Console 138K boot loader)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The boot loader: the program memory's firmware, which starts the boot menu
// (../boot_menu, MENU.BIN) at 0x41F00000 in the SDRAM.
//
//   1. The menu image already in the SDRAM (a reset after the menu ran, or
//      the image loaded over the debugger) and whole (its header, its
//      CRC-32): started at once, the card untouched.
//   2. Else /MENU.BIN from the card's root, read to 0x41F00000, checked the
//      same way, started.
//   3. Else, for QUIET_MS after the start, step 2 again every QUIET_STEP_MS
//      with nothing shown: at power-up the card can miss its first
//      initialisation or read (the driver repeats a read whose CRC-16 is
//      wrong; these tries cover a card not ready yet).
//   4. Then the error on the LEDs, the TTY and the screen, and the SD link
//      served (sdlink_srv.h: ../boot_menu/tools/sdlink.py puts a MENU.BIN
//      on the card); step 2 again after a link session (BYE, or
//      SDLINK_IDLE_MS without a command), and every RETRY_MS outside one.
//
// LEDs: 0x10 at the start, 0x11 the menu found in the SDRAM, 0x12 reading
// MENU.BIN, 0x30 | ERR_* on an error. The display is only set up on an
// error: the menu starts as after a reset of Belenos.
//----------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "tang_board.h"
#include "led_key_sw.h"
#include "ahb_aclint.h"
#include "belenos.h"
#include "tang_video.h"
#include "font_mono.h"
#include "ff.h"
#include "diskio.h"
#include "sdlink_srv.h"

#define MENU_BASE    0x41F00000u            // ../boot_menu/link.ld
#define MENU_MAX     0xF0000u               // up to the SD link's buffer
#define MENU_MAGIC   0x554E4D41u            // "AMNU"
#define MENU_HDR     16u
#define CHUNK        4096u                  // file read size
#define RETRY_MS     2000u
#define QUIET_MS     3000u                  // after the start: tries without the error screen
#define QUIET_STEP_MS 200u

enum { ERR_NONE, ERR_CARD, ERR_NO_MENU, ERR_READ, ERR_IMAGE };

typedef struct {
    uint32_t magic, size, crc, entry;       // tools/menu_image.py
} menu_hdr_t;

// Debugger view (magic 'BLDR')
typedef struct {
    uint32_t magic;
    uint32_t state;                         // 0 start, 1 resident, 2 card, 3 error
    uint32_t error;                         // ERR_*
    uint32_t fresult;                       // the FatFs result of the last error
    uint32_t loads;                         // MENU.BIN reads
    uint32_t tries;                         // menu_load calls (the quiet ones included)
    uint32_t crc_retries;                   // SD reads repeated for a wrong data CRC-16
} loader_status_t;

loader_status_t ldr = { 0x52444C42u, 0u, 0u, 0u, 0u, 0u, 0u };

static lks_t    lks;
static aclint_t aclint;
static blns_t   blns;
static FATFS    fs;
static bool     screen;
static uint32_t crc_table[256];

static const char *const err_text[] = {
    "", "No SD card", "No MENU.BIN on the SD card", "MENU.BIN: read error", "MENU.BIN: not a menu image"
};

#define TICKS_MS     (BOARD_TIME_HZ / 1000u)

// Milliseconds since 'from' (an MTIME_LO value)
static uint32_t ms_since(uint32_t from)
{
    return (aclint_mtime_lo(&aclint) - from) / TICKS_MS;
}

static void puts_tty(const char *s)
{
    while (*s)
        lks_tty_putc(&lks, *s++);
}

static void crc_init(void)
{
    for (uint32_t i = 0; i < 256u; i++) {
        uint32_t c = i;
        for (unsigned k = 0; k < 8u; k++)
            c = (c >> 1) ^ ((c & 1u) ? 0xEDB88320u : 0u);
        crc_table[i] = c;
    }
}

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--)
        c = crc_table[(c ^ *p++) & 0xFFu] ^ (c >> 8);
    return ~c;
}

// The image at MENU_BASE: its header, then its CRC-32. 'size': the bytes
// read from the card (0: the image found in the SDRAM)
static bool menu_ok(uint32_t size)
{
    const menu_hdr_t *h = (const menu_hdr_t *) MENU_BASE;
    if (h->magic != MENU_MAGIC || h->size <= MENU_HDR || h->size > MENU_MAX || (h->size & 3u) ||
        (size && size != h->size) || h->entry < MENU_BASE + MENU_HDR || h->entry >= MENU_BASE + h->size)
        return false;
    return crc32((const uint8_t *) MENU_BASE + MENU_HDR, h->size - MENU_HDR) == h->crc;
}

static void __attribute__((noreturn)) menu_start(void)
{
    const menu_hdr_t *h = (const menu_hdr_t *) MENU_BASE;
    __asm__ volatile ("fence\n\t.word 0x0000100f" ::: "memory");   // the image's stores done, fence.i
    ((void (*)(void)) h->entry)();
    for (;;)
        ;
}

// /MENU.BIN read to MENU_BASE; ERR_* (ERR_NONE: the image is good)
static int menu_load(FRESULT *fr)
{
    FIL  f;
    UINT got;
    ldr.tries++;
    if ((*fr = f_mount(&fs, "", 1)) != FR_OK)
        return ERR_CARD;
    if ((*fr = f_open(&f, "/MENU.BIN", FA_READ)) != FR_OK)
        return ERR_NO_MENU;
    const uint32_t size = (uint32_t) f_size(&f);
    if (size <= MENU_HDR || size > MENU_MAX) {
        (void) f_close(&f);
        *fr = FR_OK;
        return ERR_IMAGE;
    }
    lks_led_set(&lks, 0x12u);
    ldr.state = 2u;
    ldr.loads++;
    for (uint32_t done = 0; done < size; done += got) {
        const uint32_t k = (size - done < CHUNK) ? size - done : CHUNK;
        *fr = f_read(&f, (uint8_t *) MENU_BASE + done, k, &got);
        if (*fr == FR_OK && got != k)
            *fr = FR_INT_ERR;
        if (*fr != FR_OK) {
            (void) f_close(&f);
            return ERR_READ;
        }
    }
    (void) f_close(&f);
    *fr = FR_OK;
    return menu_ok(size) ? ERR_NONE : ERR_IMAGE;
}

//==========================================================
// THE SCREEN (on an error): text drawn by the core in frame 0
//==========================================================

#define C_BG         0u
#define C_TEXT       1u
#define C_ERROR      2u
#define C_DIM        3u
#define TEXT_X       24u
#define TEXT_Y       96u
#define LINE_H       24u

static void text(unsigned row, const char *s, uint8_t colour)
{
    volatile uint8_t *const fb = (volatile uint8_t *) BOARD_VRAM_BASE;
    const unsigned y0 = TEXT_Y + row * LINE_H;
    for (unsigned x = TEXT_X; x < SCR_W - TEXT_X; x += FONT_W) {
        const unsigned c = (*s >= 32 && *s <= 126) ? (unsigned) *s - 32u : 0u;
        for (unsigned r = 0; r < FONT_H; r++) {
            const uint8_t g = font_mono[c * FONT_H + r];
            volatile uint8_t *p = fb + (y0 + r) * SCR_W + x;
            for (unsigned b = 0; b < FONT_W; b++)
                p[b] = ((g >> b) & 1u) ? colour : C_BG;
        }
        if (*s)
            s++;
    }
}

static void screen_on(void)
{
    static const uint32_t pal[4] = { 0x000000u, 0xFFFFFFu, 0xFF5050u, 0x8090A0u };
    const tang_video_t vid = { .w = SCR_W, .h = SCR_H, .bpp = BLNS_BPP_8, .frame = 0u };
    volatile uint32_t *fb = (volatile uint32_t *) BOARD_VRAM_BASE;

    if (tang_video_init(&blns, &aclint) != BLNS_OK)
        return;
    tang_video_config(&vid);
    tang_video_picture();
    for (unsigned i = 0; i < SCR_W * SCR_H / 4u; i++)
        fb[i] = 0u;
    blns_lut_load(&blns, 0, 0, pal, 4);
    blns_lut_select(&blns, true, 0);
    tang_video_start();
    text(0u, "aRVern boot loader", C_TEXT);
    screen = true;
}

static void report(int err, FRESULT fr)
{
    static const char *const fr_digits = "0123456789";
    char line[24] = "FatFs result ";
    ldr.state   = 3u;
    ldr.error   = (uint32_t) err;
    ldr.fresult = (uint32_t) fr;
    lks_led_set(&lks, 0x30u | (uint32_t) err);
    puts_tty("boot_loader: ");
    puts_tty(err_text[err]);
    puts_tty("\n");
    if (!screen)
        screen_on();
    if (!screen)
        return;
    line[13] = fr_digits[fr / 10u];
    line[14] = fr_digits[fr % 10u];
    text(1u, err_text[err], C_ERROR);
    text(2u, (fr != FR_OK) ? line : "", C_DIM);
    text(4u, "SD link ready: boot_menu/tools/sdlink.py", C_DIM);
    text(5u, "put MENU.BIN /MENU.BIN", C_DIM);
}

int main(void)
{
    const aclint_config_t acfg = { .base = BOARD_ACLINT_BASE, .num_harts = 1u,
                                   .sswi = true, .mtime_hz = BOARD_TIME_HZ };
    FRESULT fr = FR_OK;

    aclint_init(&aclint, &acfg);
    const uint32_t t_start = aclint_mtime_lo(&aclint);
    lks_init(&lks, BOARD_LKS_BASE);
    lks_led_set(&lks, 0x10u);
    crc_init();
    sdlink_srv_init();
    if (menu_ok(0u)) {
        ldr.state = 1u;
        lks_led_set(&lks, 0x11u);
        puts_tty("boot_loader: the menu in the SDRAM\n");
        menu_start();
    }

    for (;;) {
        const int err = menu_load(&fr);
        ldr.crc_retries = sd_disk_crc_retries();
        if (err == ERR_NONE) {
            puts_tty("boot_loader: MENU.BIN\n");
            menu_start();
        }
        if (!screen && ms_since(t_start) < QUIET_MS) {
            const uint32_t t = aclint_mtime_lo(&aclint);
            while (ms_since(t) < QUIET_STEP_MS)
                ;
            continue;
        }
        report(err, fr);

        // The SD link until the next try
        bool     session = false;
        uint32_t last    = aclint_mtime_lo(&aclint);
        for (;;) {
            const uint32_t cmd = sdlink_pending();
            if (cmd) {
                sdlink_answer(sdlink_run());
                last = aclint_mtime_lo(&aclint);
                if (cmd == SDLINK_HELLO)
                    session = true;
                else if (cmd == SDLINK_BYE)
                    break;
                continue;
            }
            if (ms_since(last) > (session ? SDLINK_IDLE_MS : RETRY_MS))
                break;
            if (screen)
                (void) tang_video_poll(false);
        }
    }
}
