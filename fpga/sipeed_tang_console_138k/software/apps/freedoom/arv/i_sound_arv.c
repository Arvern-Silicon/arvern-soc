/*----------------------------------------------------------------------------
 * The engine's sound effects and music (DG_ARV_SOUND, port/doomgeneric.patch:
 * a sound module and a music module of i_sound.c).
 *
 *   sounds    the IWAD's DS lumps (DMX: format 3, rate, length; the first
 *             and last 16 bytes skipped, as DMX does), played from the zone
 *             where W_CacheLumpNum puts them: locked (PU_STATIC) while a
 *             channel plays them, released (PU_CACHE) afterwards (Update).
 *   mixing    one channel per engine channel (snd_channels, at most SND_CH),
 *             each stepped from its lump's rate to SND_RATE (Q16, nearest
 *             sample) and weighted left and right from the engine's volume
 *             (0-127) and separation (0-254), summed and clipped to 16 bits.
 *   Tang      22.04 kHz, each sample sent twice per 44.08 kHz I2S frame, on
 *             the sound output the boot menu selected; the I2S FIFO-low
 *             interrupt (PLIC source BOARD_PLIC_SRC_I2S) mixes one sample per
 *             two free FIFO words, and is off while no channel plays (the
 *             I2S master sends zeros on an empty FIFO): silence costs no CPU
 *             time. arv_snd_busy / arv_snd_irqs count the interrupt's mtime
 *             ticks and calls (read over the J-Link: the CPU share).
 *   music     pre-rendered (tools/opl_render: <LUMP>.ADP, IMA ADPCM at
 *             SND_RATE, in the program's folder), loaded whole into one SDRAM
 *             buffer (MUS_MAX, allocated once): MUS_FIRST bytes when the song
 *             starts, MUS_STEP more at each Poll (every frame) until all of it
 *             is in, then the file is closed; the mixer decodes one nibble per
 *             sample into both sides, weighted by the music volume, and loops
 *             in memory (a song started again is not read again). RegisterSong
 *             gets the lump's data: its name is that of the lump whose cache
 *             it is.
 *   host      (DG_SOUND_HOST) the same mixer, one tic of samples per game
 *             tic into the WAV file dg_host.c opens (-wav).
 *
 * The in-game switches are the engine's own: Options > Sound Volume > Sfx
 * Volume at 0 starts no sound at all (StartSound refuses volume 0), Music
 * Volume at 0 (or the game paused) stops the stream where it is: nothing is
 * read or decoded, and with no effect playing the interrupt is off.
 *----------------------------------------------------------------------------*/
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "doomtype.h"
#include "deh_str.h"
#include "i_sound.h"
#include "m_misc.h"
#include "w_wad.h"
#include "z_zone.h"

#define SND_CH 8

#ifdef DG_SOUND_HOST
#define SND_RATE 22040u
static inline void irq_off(void) { }
static inline void irq_on(void)  { }
#else
#include "tang_board.h"
#include "apb_i2s.h"
#include "ahb_plic.h"
#define RATIO    384u                                  /* MCLK / LRCK: 16.93 MHz / 384 = 44.08 kHz (an HDMI audio rate) */
#define SND_RATE (BOARD_HCLK_HZ / (4u * RATIO))      /* mixing rate, 22.04 kHz: each sample sent twice */
#define TX_THR   8u                                    /* FIFO refill threshold, words */
static inline void irq_off(void) { __asm__ volatile ("csrc mstatus, 8" ::: "memory"); }
static inline void irq_on(void)  { __asm__ volatile ("csrs mstatus, 8" ::: "memory"); }
#endif

typedef struct {
    const uint8_t *data;                               /* 8-bit unsigned samples */
    uint32_t       len;                                /* samples */
    uint32_t       pos;                                /* Q16 */
    uint32_t       step;                               /* Q16 source samples per output sample */
    int32_t        vl, vr;                             /* weights 0..254 */
} snd_ch_t;

static snd_ch_t          ch[SND_CH];
static volatile uint32_t active;                       /* a bit per playing channel (cleared by the mixer at the end) */
static int               ch_lump[SND_CH];              /* the lump a channel holds locked, -1: none */
static boolean           sfx_prefix;

/* Music: the song's ADPCM in one buffer (Poll loads bytes, the mixer decodes nibbles) */
#define MUS_MAX    (6u << 20)                          /* the longest song (Freedoom's: 5.7 MB) */
#define MUS_FIRST  (64u << 10)                         /* loaded when a song starts */
#define MUS_STEP   (16u << 10)                         /* loaded per Poll until the song is in */
#define MUS_HEADER 16u                                 /* "WADP", rate, samples, reserved */
static uint8_t          *mbuf;
static volatile uint32_t m_nib;                        /* the song's samples (nibbles) */
static volatile uint32_t m_have;                       /* bytes loaded */
static volatile uint32_t m_rd;                         /* nibbles decoded */
static volatile bool     m_loop;                       /* the song starts again at its end */
static volatile bool     m_live;                       /* the mixer decodes (playing, not paused, volume > 0) */
static volatile bool     m_done;                       /* a song played once reached its end */
static volatile int32_t  m_vol;                        /* 0..127 */
static int32_t           m_pred, m_idx;
volatile uint32_t        arv_music_starved;            /* samples the ring did not have */

static const int16_t ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767 };
static const int8_t ima_index[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

static inline int32_t ima_decode(unsigned code)
{
    int32_t step = ima_step[m_idx], d = step >> 3;
    if (code & 4) d += step;
    if (code & 2) d += step >> 1;
    if (code & 1) d += step >> 2;
    m_pred += (code & 8) ? -d : d;
    if (m_pred > 32767) m_pred = 32767;
    if (m_pred < -32768) m_pred = -32768;
    m_idx += ima_index[code];
    if (m_idx < 0) m_idx = 0;
    if (m_idx > 88) m_idx = 88;
    return m_pred;
}

/* The next music sample (0 when none) */
static inline int32_t music1(void)
{
    if (!m_live)
        return 0;
    uint32_t r = m_rd;
    if (r >= m_nib) {
        if (!m_loop) {
            m_live = false;
            m_done = true;
            return 0;
        }
        r = 0;
        m_pred = 0;
        m_idx = 0;
    }
    if (r >= m_have * 2u) {
        arv_music_starved++;
        return 0;
    }
    const unsigned b = mbuf[r >> 1];
    m_rd = r + 1u;
    return (ima_decode((r & 1u) ? (b >> 4) : (b & 15u)) * m_vol) >> 7;
}

/* One stereo sample: right << 16 | left */
static inline uint32_t mix1(void)
{
    int32_t  l = music1(), r = l;
    uint32_t m = active;
    while (m) {
        const unsigned c = (unsigned) __builtin_ctz(m);
        snd_ch_t *s = &ch[c];
        const uint32_t i = s->pos >> 16;
        m &= m - 1u;
        if (i >= s->len) {
            active &= ~(1u << c);
            continue;
        }
        const int32_t v = (int32_t) s->data[i] - 128;
        l += v * s->vl;
        r += v * s->vr;
        s->pos += s->step;
    }
    l = l > 32767 ? 32767 : l < -32768 ? -32768 : l;
    r = r > 32767 ? 32767 : r < -32768 ? -32768 : r;
    return ((uint32_t) (uint16_t) r << 16) | (uint16_t) l;
}

/*------------------------------- output -----------------------------------*/

#ifdef DG_SOUND_HOST

FILE *dg_sound_wav;                                    /* dg_host.c (-wav): 16-bit stereo PCM after a 44-byte header */
extern int gametic;

static bool out_init(void) { return true; }
static void out_kick(void) { }
static void out_stop(void) { }

/* One tic of samples per game tic since the last call */
static void out_update(void)
{
    static int      tic = -1;
    static uint32_t frac;
    if (!dg_sound_wav)
        return;
    if (tic < 0)
        tic = gametic;
    for (; tic < gametic; tic++) {
        frac += SND_RATE;
        for (; frac >= 35u; frac -= 35u) {
            const uint32_t w = mix1();
            const uint8_t  b[4] = { (uint8_t) w, (uint8_t) (w >> 8), (uint8_t) (w >> 16), (uint8_t) (w >> 24) };
            fwrite(b, 1, 4, dg_sound_wav);
        }
    }
}

#else

static apb_i2s_t i2s;
static plic_t    plic;
static unsigned  plic_ctx;
uint32_t arv_mtime_lo(void);                           /* dg_tang.c */
volatile uint32_t arv_snd_busy, arv_snd_irqs;          /* the interrupt's mtime ticks and calls */

/* One stereo sample per two free FIFO words (sent twice); off when nothing plays */
static void feed(void)
{
    unsigned n = (i2s.tx_depth - apb_i2s_tx_level(&i2s)) / 2u;
    while (n--) {
        const uint32_t w = mix1();
        i2s.regs->TXDATA = w;
        i2s.regs->TXDATA = w;
    }
    if (!active && !m_live)
        apb_i2s_irq_enable(&i2s, 0u);
}

void __attribute__((interrupt("machine"), aligned(4))) arv_trap_handler(void)
{
    uint32_t cause, id;
    __asm__ volatile ("csrr %0, mcause" : "=r" (cause));
    if (!(cause >> 31))
        for (;;)
            ;                                          /* an exception: none is expected */
    const uint32_t t0 = arv_mtime_lo();
    while ((id = plic_claim(&plic, plic_ctx)) != 0u) {
        if (id == BOARD_PLIC_SRC_I2S)
            feed();
        (void) plic_complete(&plic, plic_ctx, id);
    }
    arv_snd_busy += arv_mtime_lo() - t0;
    arv_snd_irqs++;
}

/* The I2S master (on the output the boot menu selected) running, its
 * interrupt routed and off; false when the hardware does not answer (the
 * engine then plays no sound) */
static bool out_init(void)
{
    const apb_i2s_config_t cfg = {
        .clocks     = { .mdiv = 1u, .ratio = RATIO },
        .format     = APB_I2S_FMT_I2S,
        .mclk       = true,
        .rx_dly     = 1u,
        .tx_packing = APB_I2S_STEREO,
        .rx_packing = APB_I2S_STEREO
    };
    const plic_config_t pcfg = { .base = BOARD_PLIC_BASE, .num_sources = BOARD_PLIC_SOURCES,
                                 .num_harts = BOARD_PLIC_HARTS, .prio_bits = BOARD_PLIC_PRIO_BITS,
                                 .su_mode = BOARD_PLIC_SU_MODE };
    if ((apb_i2s_init(&i2s, BOARD_I2S_BASE) != APB_I2S_OK) || (apb_i2s_configure(&i2s, &cfg) != APB_I2S_OK) ||
        (apb_i2s_set_thresholds(&i2s, TX_THR, 1u) != APB_I2S_OK) ||
        (plic_init(&plic, &pcfg) != PLIC_OK) || (plic_context(&plic, 0u, false, &plic_ctx) != PLIC_OK))
        return false;
    (void) plic_set_priority(&plic, BOARD_PLIC_SRC_I2S, 1u);
    (void) plic_set_threshold(&plic, plic_ctx, 0u);
    (void) plic_enable(&plic, plic_ctx, BOARD_PLIC_SRC_I2S);
    __asm__ volatile ("csrw mtvec, %0" :: "r" (&arv_trap_handler));
    __asm__ volatile ("csrs mie, %0" :: "r" (1u << 11));          /* MEIE */
    apb_i2s_irq_enable(&i2s, 0u);
    apb_i2s_start(&i2s, true, false);
    irq_on();
    return true;
}

/* A channel started: the interrupt on (with the interrupts off around the change) */
static void out_kick(void) { apb_i2s_irq_enable(&i2s, APB_I2S_IRQ_TX_LOW); }
static void out_stop(void) { apb_i2s_irq_enable(&i2s, 0u); apb_i2s_stop(&i2s); }
static void out_update(void) { }

#ifdef SIMULATION
/* After a simulation checkpoint's restore (dg_tang.c): the I2S master and its
 * interrupt set up again, the interrupt on while something plays */
void arv_snd_resume(void)
{
    if (out_init() && (active || m_live))
        out_kick();
}
#endif

#endif

/*------------------------------- module -----------------------------------*/

/* The lump of a channel no longer playing: released when no other channel plays it */
static void release(int c)
{
    const int lump = ch_lump[c];
    if (lump < 0 || (active & (1u << c)))
        return;
    ch_lump[c] = -1;
    for (int k = 0; k < SND_CH; k++)
        if (ch_lump[k] == lump)
            return;
    W_ReleaseLumpNum(lump);
}

static boolean snd_init(boolean use_sfx_prefix)
{
    sfx_prefix = use_sfx_prefix;
    for (int c = 0; c < SND_CH; c++)
        ch_lump[c] = -1;
    return out_init();
}

static void snd_shutdown(void)
{
    irq_off();
    active = 0;
    irq_on();
    out_stop();
}

static int snd_lump(sfxinfo_t *sfx)
{
    char name[9];
    if (sfx->link)
        sfx = sfx->link;
    if (sfx_prefix)
        M_snprintf(name, sizeof(name), "ds%s", DEH_String(sfx->name));
    else
        M_StringCopy(name, DEH_String(sfx->name), sizeof(name));
    return W_CheckNumForName(name);
}

static void snd_update(void)
{
    for (int c = 0; c < SND_CH; c++)
        release(c);
    out_update();
}

static void weights(snd_ch_t *s, int vol, int sep)
{
    if (sep < 0) sep = 0;
    if (sep > 254) sep = 254;
    s->vl = ((254 - sep) * vol) / 127;
    s->vr = (sep * vol) / 127;
}

static void snd_params(int c, int vol, int sep)
{
    if (c < 0 || c >= SND_CH)
        return;
    irq_off();
    weights(&ch[c], vol, sep);
    irq_on();
}

static void snd_stop(int c)
{
    if (c < 0 || c >= SND_CH)
        return;
    irq_off();
    active &= ~(1u << c);
    irq_on();
    release(c);
}

/* The sound on channel c (the engine's channel number, also the handle);
 * -1 when nothing plays: volume 0 (the switch), no valid lump */
static int snd_start(sfxinfo_t *sfx, int c, int vol, int sep)
{
    if (c < 0 || c >= SND_CH)
        return -1;
    snd_stop(c);
    const int lump = sfx->lumpnum;
    if (vol <= 0 || lump < 0)
        return -1;
    const uint32_t size = (uint32_t) W_LumpLength((unsigned) lump);
    if (size < 8u)
        return -1;
    const uint8_t *d = W_CacheLumpNum(lump, PU_STATIC);
    const uint32_t rate = d[2] | ((uint32_t) d[3] << 8);
    const uint32_t len  = d[4] | ((uint32_t) d[5] << 8) | ((uint32_t) d[6] << 16) | ((uint32_t) d[7] << 24);
    if (d[0] != 3u || d[1] != 0u || len > size - 8u || len <= 48u || rate == 0u) {
        ch_lump[c] = lump;
        release(c);
        return -1;
    }
    snd_ch_t *s = &ch[c];
    ch_lump[c] = lump;
    irq_off();
    s->data = d + 8 + 16;
    s->len  = len - 32u;
    s->pos  = 0;
    s->step = (uint32_t) (((uint64_t) rate << 16) / SND_RATE);
    weights(s, vol, sep);
    active |= 1u << c;
    out_kick();
    irq_on();
    return c;
}

static boolean snd_playing(int c)
{
    return c >= 0 && c < SND_CH && (active & (1u << c));
}

static void snd_cache(sfxinfo_t *sounds, int num) { (void) sounds; (void) num; }

/*------------------------------- music module -----------------------------*/

static int      m_fd = -1;
static uint32_t m_bytes;                               /* the song's ADPCM bytes */
static bool     m_play, m_paused;
static char     m_song[2][9];                          /* RegisterSong's lump names (two handles alternate) */
static unsigned m_slot;
static char     m_loaded[9];                           /* the song wholly in the buffer ("": none) */

/* Decoding on when a song plays, unpaused, at a volume above 0 */
static void m_update(void)
{
    const bool live = m_play && !m_done && !m_paused && m_vol > 0;
    irq_off();
    m_live = live;
    if (live)
        out_kick();
    irq_on();
}

static void m_close(void)
{
    if (m_fd >= 0)
        close(m_fd);
    m_fd = -1;
}

/* Up to max more bytes of the song into the buffer; the file closed once
 * the song is in (or on an error: the rest plays as silence) */
static void m_fill(uint32_t max, const char *name)
{
    while (m_fd >= 0 && max) {
        uint32_t k = m_bytes - m_have;
        if (k > max)
            k = max;
        const int n = k ? (int) read(m_fd, mbuf + m_have, k) : 0;
        if (n <= 0) {
            m_close();
            return;
        }
        m_have += (uint32_t) n;
        max -= (uint32_t) n;
        if (m_have >= m_bytes) {
            m_close();
            if (name)
                memcpy(m_loaded, name, sizeof(m_loaded));
        }
    }
}

static boolean mus_init(void)
{
    m_vol = 64;
    return (mbuf = malloc(MUS_MAX)) != NULL;
}

static void mus_stop(void)
{
    irq_off();
    m_live = false;
    irq_on();
    m_play = false;
    if (m_fd >= 0) {                                   /* stopped while loading: not whole */
        m_close();
        m_loaded[0] = '\0';
    }
}

static void mus_shutdown(void) { mus_stop(); }
static void mus_volume(int vol) { m_vol = vol < 0 ? 0 : vol > 127 ? 127 : vol; m_update(); }
static void mus_pause(void) { m_paused = true; m_update(); }
static void mus_resume(void) { m_paused = false; m_update(); }

/* The handle: the name of the lump whose cache the data is (NULL: unknown) */
static void *mus_register(void *data, int len)
{
    (void) len;
    for (unsigned i = 0; i < numlumps; i++)
        if (lumpinfo[i].cache == data) {
            char *h = m_song[m_slot++ & 1u];
            memcpy(h, lumpinfo[i].name, 8);
            h[8] = '\0';
            return h;
        }
    return NULL;
}

static void mus_unregister(void *handle) { (void) handle; }

/* <LUMP>.ADP from the program's folder (the buffer's song again: not read);
 * no file, another rate or too long: silence */
static const char *m_name;

static void mus_play(void *handle, boolean looping)
{
    uint8_t hd[MUS_HEADER];
    char    path[16];
    mus_stop();
    if (!handle || !mbuf)
        return;
    m_name = handle;
    if (strcmp(m_loaded, m_name)) {
        m_loaded[0] = '\0';
        snprintf(path, sizeof(path), "%s.ADP", m_name);
        if ((m_fd = open(path, O_RDONLY)) < 0)
            return;
        if (read(m_fd, hd, sizeof(hd)) != (int) sizeof(hd) || memcmp(hd, "WADP", 4) ||
            (hd[4] | (hd[5] << 8) | (hd[6] << 16) | ((uint32_t) hd[7] << 24)) != SND_RATE) {
            m_close();
            return;
        }
        const uint32_t samples = hd[8] | (hd[9] << 8) | (hd[10] << 16) | ((uint32_t) hd[11] << 24);
        if (samples == 0u || (samples + 1u) / 2u > MUS_MAX) {
            m_close();
            return;
        }
        irq_off();
        m_nib  = samples;
        m_have = 0;
        irq_on();
        m_bytes = (samples + 1u) / 2u;
        m_fill(MUS_FIRST, m_name);
    }
    irq_off();
    m_rd = 0;
    m_pred = m_idx = 0;
    m_loop = looping;
    m_done = false;
    irq_on();
    m_play = true;
    m_update();
}

static boolean mus_playing(void) { return m_play && !m_done; }
static void mus_poll(void) { if (m_fd >= 0) m_fill(MUS_STEP, m_name); }

static snddevice_t mus_devices[] = { SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
                                     SNDDEVICE_SOUNDCANVAS, SNDDEVICE_GENMIDI, SNDDEVICE_AWE32, SNDDEVICE_ADLIB };

music_module_t arv_music_module = {
    mus_devices, sizeof(mus_devices) / sizeof(mus_devices[0]),
    mus_init, mus_shutdown, mus_volume, mus_pause, mus_resume, mus_register, mus_unregister,
    mus_play, mus_stop, mus_playing, mus_poll
};

static snddevice_t snd_devices[] = { SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
                                     SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32 };

sound_module_t arv_sound_module = {
    snd_devices, sizeof(snd_devices) / sizeof(snd_devices[0]),
    snd_init, snd_shutdown, snd_lump, snd_update, snd_params, snd_start, snd_stop, snd_playing, snd_cache
};
