/*----------------------------------------------------------------------------
 * doomgeneric on the Tang Console 138K.
 *
 *   video   Belenos at 8 bpp, 320 x 200, double buffered: the engine draws
 *           into VRAM frame B (dg_frame_buffer, link.ld; DG_DIRECT_FB), and
 *           each finished frame is a GPU copy to frame A, the one displayed.
 *           The palette is the Belenos LUT; the DPI scaler fits the frame to
 *           the panel or the HDMI picture.
 *   time    the ACLINT machine timer (milliseconds).
 *   input   a USB gamepad on either USB-A port (J15, J16): the d-pad moves and
 *           turns, A fires (Enter in a menu or outside a level), B opens doors (and answers
 *           yes), X runs, Y changes weapon, L / R strafe, Start is the menu
 *           (Esc), Select the automap.
 *   files   the program's folder on the card (the one the boot menu started,
 *           else /APPS/FREEDOOM: chdir_app) holds the IWADs; the game picker
 *           (pick_game) shows them and starts the engine in the chosen game's
 *           own folder: its configuration, saved games and songs (syscalls.c).
 *----------------------------------------------------------------------------*/
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "doomgeneric.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "i_video.h"
#include "m_controls.h"
#include "tang_board.h"
#include "led_key_sw.h"
#include "belenos.h"
#include "ahb_aclint.h"
#include "usb_hid.h"
#include "tang_video.h"
#include "wad_pick.h"
#include "tang_menu.h"

#define FRAME_W  320
#define FRAME_H  200
#define FRAME_A  0x00000u                       /* displayed                          */
#define FRAME_B  0x10000u                       /* drawn (dg_frame_buffer, link.ld)   */

static blns_t    blns __attribute__((section(".sram_bss")));   /* in the SRAM: every GPU call reads it */
static aclint_t  aclint;
static lks_t     lks;
static usb_hid_t usb[2];

static void tty_puts(const char *s)
{
    while (*s)
        lks_tty_putc(&lks, *s++);
}

/* stdout / stderr (syscalls.c): the TTY register, shown in the simulation log
 * and readable over the debugger */
void arv_tty_write(const void *buf, size_t len)
{
    const char *c = buf;
    while (len--)
        lks_tty_putc(&lks, *c++);
}

/* HDMI hot-plug (tang_video.h): a monitor plugged in restarts the link */
static void hdmi_watch(void)
{
    (void) tang_video_watch(&lks);
}

/* The Belenos device, for the GPU drawers (dg_gpu.c) */
blns_t *dg_blns(void) { return &blns; }

/* Raw machine-timer count (BOARD_MTIME_HZ), for profiling counters */
uint32_t arv_mtime(void) { return (uint32_t) aclint_mtime_read(&aclint); }
uint32_t arv_mtime_lo(void) { return aclint_mtime_lo(&aclint); }     /* i_sound_arv.c: interrupt time */

static void board_start(void)
{
    const aclint_config_t tcfg = { .base = BOARD_ACLINT_BASE, .num_harts = 1u,
                                   .sswi = true, .mtime_hz = BOARD_TIME_HZ };
    const tang_video_t    vid  = { .w = FRAME_W, .h = FRAME_H, .bpp = BLNS_BPP_8, .frame = FRAME_A,
                                   .picture_x100 = 133u };      /* 4:3, as the game was drawn */
    lks_init(&lks, BOARD_LKS_BASE);
    usb_hid_init(&usb[0], BOARD_USB0_BASE);
    usb_hid_init(&usb[1], BOARD_USB1_BASE);
    aclint_init(&aclint, &tcfg);
    tang_video_init(&blns, &aclint);
    tang_video_config(&vid);
    blns_lut_select(&blns, true, 0);
    tang_video_picture();
    tang_video_start();
}

/*------------------------------- video ------------------------------------*/

void DG_Init(void)
{
}

/* A GPU error (not expected): logged, the GPU recovered */
static void gpu_check(blns_status_t st)
{
    if (st != BLNS_ERR_GPU && st != BLNS_ERR_STATE)
        return;
    tty_puts("freedoom: GPU error, recovered\n");
    blns_gpu_recover(&blns);
}

#ifdef SIMULATION
/* The bench's performance reporter (perf_marks.v, run/run -frames A:B):
 * trace_mark, the presented frame count, at each frame; trace_wait 1 / 0
 * around the wait for the display */
volatile uint32_t trace_mark;
volatile uint32_t trace_wait;
#endif

/* The finished frame (I_FinishUpdate): the palette when the engine changed it
 * (the LUT bank not shown, selected at a frame start), then frame B copied to
 * frame A in the vertical blanking, or at once when the frame is late (the
 * driver's adaptive present). The copy runs on while the engine computes its
 * next tic; the engine draws into frame B only after it (DG_FrameStart). */
static bool present_pending;

void DG_DrawFrame(void)
{
    static uint32_t rgb[256];
    const blns_surf_t src = { FRAME_B, FRAME_W, BLNS_SWAP_NONE };
    const blns_surf_t dst = { FRAME_A, FRAME_W, BLNS_SWAP_NONE };
    bool waited;

    hdmi_watch();
    if (palette_changed) {
        for (int i = 0; i < 256; i++)
            rgb[i] = ((uint32_t) colors[i].r << 16) | ((uint32_t) colors[i].g << 8) | colors[i].b;
        tang_video_palette(rgb, 256u);
        palette_changed = false;
    }
    gpu_check(blns_gpu_present_copy(&blns, &src, &dst, FRAME_W, FRAME_H, BLNS_PRESENT_ADAPTIVE, &waited));
    present_pending = true;
#ifdef SIMULATION
    trace_mark++;                                   /* a frame boundary */
    tty_puts("freedoom: frame\n");                  /* counted by the stimulus (sim/freedoom.v) */
#endif
}

/* Before the engine draws into frame B (D_Display, each wipe step): the
 * previous frame's copy out of it finished */
void DG_FrameStart(void)
{
    if (!present_pending)
        return;
#ifdef SIMULATION
    trace_wait = 1u;
#endif
    gpu_check(blns_gpu_wait(&blns));
    present_pending = false;
#ifdef SIMULATION
    trace_wait = 0u;
#endif
}

void DG_SetWindowTitle(const char *title) { (void) title; }

/*------------------------------- time -------------------------------------*/

/* Milliseconds from 32-bit timer deltas (no 64-bit division) */
uint32_t DG_GetTicksMs(void)
{
    static uint32_t last, rem, ms;
    const uint32_t  now = aclint_mtime_lo(&aclint);
    hdmi_watch();
    rem  += now - last;
    last  = now;
    ms   += rem / (BOARD_TIME_HZ / 1000u);
    rem  %= BOARD_TIME_HZ / 1000u;
    return ms;
}

void DG_SleepMs(uint32_t ms)
{
    const uint32_t t0 = DG_GetTicksMs();
    while (DG_GetTicksMs() - t0 < ms)
        ;
}

/*------------------------------- input ------------------------------------*/

/* Buttons a debugger adds to the gamepads' (USB_BTN_* bits), for scripted tests */
volatile uint32_t arv_pad_inject;

/* Each gamepad button and the key(s) it presses (A: pad_a_key) */
static const struct { uint32_t btn; unsigned char key[2]; } pad_keys[] = {
    { USB_BTN_UP,     { KEY_UPARROW,    0 } },
    { USB_BTN_DOWN,   { KEY_DOWNARROW,  0 } },
    { USB_BTN_LEFT,   { KEY_LEFTARROW,  0 } },
    { USB_BTN_RIGHT,  { KEY_RIGHTARROW, 0 } },
    { USB_BTN_B,      { KEY_USE,        'y' } },
    { USB_BTN_X,      { KEY_RSHIFT,     0 } },
    { USB_BTN_Y,      { KEY_INS,        0 } },
    { USB_BTN_L,      { KEY_STRAFE_L,   0 } },
    { USB_BTN_R,      { KEY_STRAFE_R,   0 } },
    { USB_BTN_START,  { KEY_ESCAPE,     0 } },
    { USB_BTN_SELECT, { KEY_TAB,        0 } },
};
#define NPAD ((int) (sizeof(pad_keys) / sizeof(pad_keys[0])))

/* Key events from the button changes, oldest first */
static uint16_t queue[32];
static unsigned q_rd, q_wr;

static void queue_key(int pressed, unsigned char key)
{
    if (key && (q_wr - q_rd) < 32u)
        queue[q_wr++ & 31u] = (uint16_t) ((pressed ? 0x100u : 0u) | key);
}

/* The buttons held on the gamepads (and injected) */
static uint32_t pad_buttons(void)
{
    uint32_t b = arv_pad_inject;
    for (int i = 0; i < 2; i++) {
        (void) usb_hid_service(&usb[i]);
        if (usb_hid_type(&usb[i]) == USB_HID_GAMEPAD)
            b |= usb_hid_buttons(&usb[i]);
    }
    return b;
}

static uint32_t pad_prev;                       /* the buttons of the last poll */
static unsigned char pad_a_key;                 /* the key A pressed: released with it */

static void poll_pads(void)
{
    const uint32_t b = pad_buttons(), change = b ^ pad_prev;
    pad_prev = b;
    /* A: Enter in a menu or outside a level (one key: on the title screen a
       second key would also pick the main menu's first entry), else fire */
    if (change & USB_BTN_A) {
        if (b & USB_BTN_A)
            pad_a_key = (menuactive || gamestate != GS_LEVEL || demoplayback) ? KEY_ENTER : KEY_FIRE;
        queue_key((b & USB_BTN_A) != 0u, pad_a_key);
    }
    for (int i = 0; i < NPAD; i++)
        if (change & pad_keys[i].btn) {
            queue_key((b & pad_keys[i].btn) != 0u, pad_keys[i].key[0]);
            queue_key((b & pad_keys[i].btn) != 0u, pad_keys[i].key[1]);
        }
}

int DG_GetKey(int *pressed, unsigned char *key)
{
    if (key_nextweapon == 0)                    /* Y: the next weapon (unbound by default) */
        key_nextweapon = KEY_INS;
    if (q_rd == q_wr)
        poll_pads();
    if (q_rd == q_wr)
        return 0;
    *pressed = (queue[q_rd & 31u] >> 8) & 1;
    *key = (unsigned char) queue[q_rd & 31u];
    q_rd++;
    return 1;
}

/* The game's Quit (syscalls.c _exit): the frame copy finished, then back
 * to the boot menu (returns without one: the simulation) */
void arv_quit(void)
{
    tty_puts("freedoom: quit\n");
    if (present_pending)
        (void) blns_gpu_wait(&blns);
    tang_return_to_menu();
}

#ifdef SIMULATION
/*---------------------- simulation control (sim_ckpt.h) -------------------*/

#include "sim_ckpt.h"
#include "ff.h"
#include "diskio.h"
#include "doomstat.h"
#include "d_loop.h"

void arv_snd_resume(void);                      /* i_sound_arv.c */

volatile arv_sim_t arv_sim __attribute__((section(".sram_sim")));

static bool sim_cfg_ok(void) { return arv_sim.cfg.magic == SIM_CFG_MAGIC; }

/* The caches' run-time settings the bench chose */
static void sim_cache_cfg(void)
{
    if (!sim_cfg_ok())
        return;
    if (arv_sim.cfg.dctrl != SIM_KEEP)
        CACHE_REG(BOARD_DCACHE_BASE, CACHE_CTRL) = arv_sim.cfg.dctrl;
    if (arv_sim.cfg.dfeat != SIM_KEEP)
        CACHE_REG(BOARD_DCACHE_BASE, CACHE_FEAT) = arv_sim.cfg.dfeat;
    if (arv_sim.cfg.ifeat != SIM_KEEP)
        CACHE_REG(BOARD_ICACHE_BASE, CACHE_FEAT) = arv_sim.cfg.ifeat;
}

/* Every write of the D-cache in the SDRAM, before the bench reads it */
static void dcache_clean(void)
{
    CACHE_REG(BOARD_DCACHE_BASE, CACHE_MAINT_CMD) = 0x6u;          /* clean, the whole cache */
    while (CACHE_REG(BOARD_DCACHE_BASE, CACHE_STATUS) & 0x4u)      /* MAINT_BUSY */
        ;
    while (!(CACHE_REG(BOARD_DCACHE_BASE, CACHE_STATUS) & 0x1u))   /* WBUF_EMPTY */
        ;
}

/* From arv_ckpt_resume (startup.S), on the saved stack: the hardware the
 * program uses set up again after the SoC's reset */
void arv_ckpt_rehw(void)
{
    board_start();
    aclint_mtime_write(&aclint, ((uint64_t) arv_sim.ckpt.mtime_hi << 32) | arv_sim.ckpt.mtime_lo);
    (void) disk_initialize(0);                  /* the SPI controller and the card */
    arv_snd_resume();
    sim_cache_cfg();
    palette_changed = true;                     /* the LUT written again at the next frame */
    present_pending = false;
}

/* A checkpoint (sim_ckpt.h): returns when the bench restores it */
static void sim_checkpoint(void)
{
    uint64_t t;
    printf("freedoom: checkpoint at tic %d\n", gametic);
    if (present_pending) {
        gpu_check(blns_gpu_wait(&blns));
        present_pending = false;
    }
    __asm__ volatile ("csrc mstatus, 8" ::: "memory");
    t = aclint_mtime_read(&aclint);
    arv_sim.ckpt.mtime_lo = (uint32_t) t;
    arv_sim.ckpt.mtime_hi = (uint32_t) (t >> 32);
    if (arv_ckpt_save(&arv_sim.ckpt) == 0) {
        arv_sim.ckpt.magic0 = CKPT_MAGIC0;
        arv_sim.ckpt.magic1 = CKPT_MAGIC1;
        dcache_clean();
        arv_sim.cfg.cmd = SIM_CMD_SAVE;         /* the bench saves the memories and stops */
        for (;;)
            ;
    }
    __asm__ volatile ("csrs mstatus, 8" ::: "memory");
    printf("freedoom: resumed at tic %d\n", gametic);
}

/* Before each tic: the fast-forward (no drawing up to ff_tic) and the
 * checkpoint at ckpt_tic */
static void sim_tick(void)
{
    /* The tic of the last checkpoint taken, not a flag: a resumed run
     * restores it with the rest of the memory, and saves again only at a
     * different tic */
    static uint32_t saved_tic;
    if (!sim_cfg_ok())
        return;
    nodrawers = (uint32_t) gametic < arv_sim.cfg.ff_tic;
    if (arv_sim.cfg.ckpt_tic && arv_sim.cfg.ckpt_tic != saved_tic &&
        (uint32_t) gametic >= arv_sim.cfg.ckpt_tic) {
        saved_tic = arv_sim.cfg.ckpt_tic;
        sim_checkpoint();
    }
}
#endif

/*------------------------------- entry ------------------------------------*/

int arv_chdir(const char *path);

#define APP_DIR "/APPS/FREEDOOM"

/* Extra arguments, each followed by a comma. The simulation plays the
 * first demo of the trimmed Phase 1 IWAD (sim/) as a timedemo: every tic is
 * drawn, whatever the clock */
#ifdef SIMULATION
#define DG_ARGS "-iwad", "fdoom1.wad", "-timedemo", "demo1",
#else
#define DG_ARGS
#endif

int arv_listdir(void (*fn)(const char *name, void *ctx), void *ctx);
char *arv_heap_brk(void);

/* The .WAD files of the program's folder (8.3 names) */
#define NAMES_MAX 32
static char names[NAMES_MAX][13];
static int  nnames;

static void add_name(const char *name, void *ctx)
{
    const size_t len = strlen(name);
    (void) ctx;
    if (nnames < NAMES_MAX && len > 4 && len < 13 && !strcasecmp(name + len - 4, ".WAD"))
        strcpy(names[nnames++], name);
}

static int list_wads(void)
{
    nnames = 0;
    return (arv_listdir(add_name, NULL) == 0) ? nnames : 0;
}

/* The program's folder: the first line of /APPS/LAST.TXT, where the boot menu
 * writes the folder of the program it starts ("FREEDOOM", or "FOLDER/NAME" in a
 * folder of programs), when that folder holds a WAD; else APP_DIR */
static char app_dir[48];

static int chdir_app(void)
{
    FILE *f = fopen("/APPS/LAST.TXT", "r");
    strcpy(app_dir, "/APPS/");
    if (f) {
        if (fgets(app_dir + 6, (int) sizeof(app_dir) - 6, f))
            app_dir[6 + strcspn(app_dir + 6, "\r\n")] = '\0';
        fclose(f);
    }
    if (app_dir[6] && arv_chdir(app_dir) == 0 && list_wads() > 0)
        return 0;
    strcpy(app_dir, APP_DIR);
    if (arv_chdir(app_dir) != 0)
        return -1;
    (void) list_wads();
    return 0;
}

#ifndef SIMULATION
extern uint8_t dg_frame_buffer[];               /* frame B (link.ld) */

/* The picker's frame shown: its palette, then frame B copied to frame A */
static void pick_show(const uint8_t *frame, const uint8_t *pal)
{
    static uint32_t   rgb[256];
    const blns_surf_t src = { FRAME_B, FRAME_W, BLNS_SWAP_NONE };
    const blns_surf_t dst = { FRAME_A, FRAME_W, BLNS_SWAP_NONE };
    bool waited;
    for (int k = 0; k < 256; k++)
        rgb[k] = ((uint32_t) pal[3 * k] << 16) | ((uint32_t) pal[3 * k + 1] << 8) | pal[3 * k + 2];
    memcpy(dg_frame_buffer, frame, FRAME_W * FRAME_H);
    tang_video_palette(rgb, 256u);
    gpu_check(blns_gpu_present_copy(&blns, &src, &dst, FRAME_W, FRAME_H, BLNS_PRESENT_ADAPTIVE, &waited));
    gpu_check(blns_gpu_wait(&blns));
}

/* The game picker (wad_pick.c): the IWADs of the program's folder, each shown
 * with its title screen; left / right choose, A or Start plays, B goes back to
 * the boot menu. The choice is
 * kept in LASTWAD.TXT and preselected the next time; a single IWAD starts at
 * once. iwad: the chosen file's full path; then the current directory is the
 * game's own folder (its name without .WAD, made when missing), where the
 * engine keeps its configuration and saved games and finds the songs, so that
 * each game has its own. -1 when the folder holds no IWAD */
static int pick_game(char *iwad, size_t size)
{
    static pick_wad_t list[PICK_MAX];
    char  last[16] = "";
    int   n = 0, sel = 0;
    FILE *f;

    for (int i = 0; i < nnames; i++)
        n = pick_add(list, n, names[i]);
    if (n == 0)
        return -1;
    pick_sort(list, n);
    if ((f = fopen("LASTWAD.TXT", "r"))) {
        if (fgets(last, (int) sizeof(last), f))
            last[strcspn(last, "\r\n")] = '\0';
        fclose(f);
    }
    for (int i = 0; i < n; i++)
        if (!strcasecmp(list[i].file, last))
            sel = i;
    if (n > 1) {
        uint8_t *frame = malloc(FRAME_W * FRAME_H + 768);
        uint32_t prev = pad_buttons();          /* buttons held at the start do not count */
        int      shown = -1;
        tty_puts("freedoom: game picker\n");
        for (;;) {
            hdmi_watch();
            if (shown != sel && frame) {
                if (pick_render(list, sel, n, frame, frame + FRAME_W * FRAME_H) == 0)
                    pick_show(frame, frame + FRAME_W * FRAME_H);
                shown = sel;
            }
            const uint32_t b = pad_buttons(), press = b & ~prev;
            prev = b;
            if (press & USB_BTN_LEFT)
                sel = (sel + n - 1) % n;
            else if (press & USB_BTN_RIGHT)
                sel = (sel + 1) % n;
            else if (press & (USB_BTN_A | USB_BTN_START))
                break;
            else if (press & USB_BTN_B)
                arv_quit();                     /* back to the boot menu (returns without one) */
        }
        pad_prev = prev;                        /* the A still held is no press in the game */
        free(frame);
    }
    if (strcasecmp(list[sel].file, last) && (f = fopen("LASTWAD.TXT", "w"))) {
        fprintf(f, "%s\n", list[sel].file);
        fclose(f);
    }
    snprintf(iwad, size, "%s/%s", app_dir, list[sel].file);
    (void) mkdir(list[sel].base, 0777);
    if (arv_chdir(list[sel].base) != 0)
        tty_puts("freedoom: no game folder, the program's used\n");
    tty_puts("freedoom: ");
    tty_puts(list[sel].title);
    tty_puts("\n");
    return 0;
}
#endif

int main(void)
{
    /* without a pick (the simulation, or no IWAD the picker knows), the
       engine looks for its IWAD in the program's folder */
    static char *argv[8] = { "freedoom", "-mb", "8", DG_ARGS };
    int argc = 0;
    board_start();
    tty_puts("freedoom: start\n");
    if (chdir_app() != 0) {
        tty_puts("freedoom: no " APP_DIR " on the card\n");
        for (;;)
            ;
    }
    while (argv[argc])
        argc++;
#ifndef SIMULATION
    static char iwad[64];
    if (pick_game(iwad, sizeof(iwad)) == 0) {
        argv[argc++] = "-iwad";
        argv[argc++] = iwad;
    }
#endif
    printf("freedoom: heap at %p\n", (void *) arv_heap_brk());
#ifdef SIMULATION
    sim_cache_cfg();
#endif
    doomgeneric_Create(argc, argv);
    for (;;) {
#ifdef SIMULATION
        sim_tick();
#endif
        doomgeneric_Tick();
    }
}
