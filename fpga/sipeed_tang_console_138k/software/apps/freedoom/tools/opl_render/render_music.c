/*----------------------------------------------------------------------------
 *          _    _           Family:    aRVern System IPs
 *         / \__/ \          File:      render_music.c (freedoom)
 *        /   /\   \         --------------------------------------------
 *    ===/   /=========      Copyright: (c) 2026, aRVern-dev
 *      /   / RV \   \       Contact:   arvernsilicon@gmail.com
 *     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * Full license text is available in the LICENSE file at the repository root.
 *----------------------------------------------------------------------------
 * Host tool: the music of a Doom IWAD rendered once, offline, by Chocolate
 * Doom's OPL music player (i_oplmusic.c: the IWAD's GENMIDI instruments, the
 * MUS or MIDI songs, the DMX voice allocation) on the Nuked OPL3 emulator,
 * both fetched by tools/fetch_opl.py and used unmodified. This file is the
 * rest: the OPL driver (the chip and the player's timer callbacks run against
 * the sample count instead of real time), the few engine calls the player
 * makes (lumps from the IWAD, memory, a temporary file), the encoder.
 *
 *     render_music IWAD OUTDIR [--wav]
 *
 * writes OUTDIR/<LUMP>.ADP for every music lump (D_*): one pass of the song
 * and half a second of release, mono, at the Tang's mixing rate; with --wav
 * also OUTDIR/<LUMP>.WAV (16-bit PCM, to listen to on the host).
 *
 * <LUMP>.ADP: "WADP", the sample rate, the number of samples, a reserved word
 * (all 32-bit little-endian), then IMA ADPCM, mono, 4 bits per sample, the
 * first sample in the low nibble, decoded from predictor 0 and step index 0
 * (also where the song starts again): the format of the Wolf4SDL port's
 * music, played by ../../arv/i_sound_arv.c.
 *----------------------------------------------------------------------------*/
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "doomtype.h"
#include "i_sound.h"
#include "opl.h"
#include "opl3.h"
#include "opl_queue.h"

#define RATE      22040                   /* the Tang's mixing rate: BOARD_HCLK_HZ / 1536 */
#define TAIL      (RATE / 2)              /* release after the last event   */
#define MAX_SECS  900

extern const music_module_t music_opl_module;  /* i_oplmusic.c */
int snd_samplerate = RATE;

/*------------------------------- IWAD -------------------------------------*/

typedef struct { uint32_t pos, size; char name[9]; } lump_t;
static uint8_t *wad;
static lump_t  *lumps;
static uint32_t nlumps;

static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24); }

static int wad_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    long  n;
    if (!f || fseek(f, 0, SEEK_END) || (n = ftell(f)) < 12 || fseek(f, 0, SEEK_SET))
        return -1;
    wad = malloc((size_t) n);
    if (!wad || fread(wad, 1, (size_t) n, f) != (size_t) n)
        return -1;
    fclose(f);
    if (memcmp(wad, "IWAD", 4) && memcmp(wad, "PWAD", 4))
        return -1;
    nlumps = le32(wad + 4);
    const uint8_t *d = wad + le32(wad + 8);
    lumps = calloc(nlumps, sizeof(lump_t));
    for (uint32_t i = 0; i < nlumps; i++, d += 16) {
        lumps[i].pos  = le32(d);
        lumps[i].size = le32(d + 4);
        memcpy(lumps[i].name, d + 8, 8);
    }
    return 0;
}

static const lump_t *wad_find(const char *name)
{
    for (uint32_t i = nlumps; i-- > 0;)                /* the last one wins, as in the engine */
        if (!strncasecmp(lumps[i].name, name, 8))
            return &lumps[i];
    return NULL;
}

void *W_CacheLumpName(const char *name, int tag)
{
    const lump_t *l = wad_find(name);
    (void) tag;
    if (!l) {
        fprintf(stderr, "render_music: no lump %s\n", name);
        exit(1);
    }
    return wad + l->pos;
}

void W_ReleaseLumpName(const char *name) { (void) name; }

/*------------------------------- engine calls -----------------------------*/

void *Z_Malloc(int size, int tag, void *ptr) { (void) tag; (void) ptr; return malloc((size_t) size); }
void  Z_Free(void *ptr) { free(ptr); }
void *I_Realloc(void *ptr, size_t size)
{
    void *p = realloc(ptr, size);
    if (!p && size) { fprintf(stderr, "render_music: out of memory\n"); exit(1); }
    return p;
}
const char *DEH_String(const char *s) { return s; }
FILE *M_fopen(const char *filename, const char *mode) { return fopen(filename, mode); }
int   M_remove(const char *path) { return remove(path); }

boolean M_WriteFile(const char *name, const void *source, int length)
{
    FILE *f = fopen(name, "wb");
    if (!f) return false;
    const boolean ok = fwrite(source, 1, (size_t) length, f) == (size_t) length;
    fclose(f);
    return ok;
}

char *M_TempFile(const char *s)
{
    const char *dir = getenv("TMPDIR");
    char *p = malloc(4096);
    snprintf(p, 4096, "%s/render_music_%d_%s", dir ? dir : "/tmp", (int) getpid(), s);
    return p;
}

int M_snprintf(char *buf, size_t buf_len, const char *s, ...)
{
    va_list a;
    va_start(a, s);
    const int n = vsnprintf(buf, buf_len, s, a);
    va_end(a);
    return n;
}

boolean M_StringConcat(char *dest, const char *src, size_t dest_size)
{
    const size_t l = strlen(dest);
    if (l >= dest_size) return false;
    snprintf(dest + l, dest_size - l, "%s", src);
    return strlen(src) < dest_size - l;
}

/*------------------------------- OPL driver -------------------------------*/

/* The chip and the player's timer: a callback is due at a time in
 * microseconds of the rendered output, run before the sample it precedes */
static opl3_chip             chip;
static opl_callback_queue_t *queue;
static uint64_t              now_us;
static unsigned int          rate = RATE;

opl_init_result_t OPL_Init(unsigned int port_base)
{
    (void) port_base;
    if (!queue)
        queue = OPL_Queue_Create();
    OPL_Queue_Clear(queue);
    OPL3_Reset(&chip, rate);
    now_us = 0;
    return OPL_INIT_OPL3;
}

void OPL_Shutdown(void) { }
void OPL_SetSampleRate(unsigned int r) { rate = r; }
void OPL_WriteRegister(int reg, int value) { OPL3_WriteRegBuffered(&chip, (Bit16u) reg, (Bit8u) value); }

/* Every key off, waveform select on (needed for the instruments' waveforms
 * in OPL2 mode), the OPL3 mode bit as asked */
void OPL_InitRegisters(int opl3)
{
    OPL_WriteRegister(0x105, opl3 ? 0x01 : 0x00);
    OPL_WriteRegister(0x01, 0x20);
    OPL_WriteRegister(0x08, 0x00);
    for (int c = 0; c < 9; c++) {
        OPL_WriteRegister(0xB0 + c, 0x00);
        OPL_WriteRegister(0x1B0 + c, 0x00);
    }
}

void OPL_SetCallback(uint64_t us, opl_callback_t callback, void *data) { OPL_Queue_Push(queue, callback, data, now_us + us); }
void OPL_ClearCallbacks(void) { OPL_Queue_Clear(queue); }
void OPL_Lock(void) { }
void OPL_Unlock(void) { }
void OPL_SetPaused(int paused) { (void) paused; }
void OPL_AdjustCallbacks(float factor) { OPL_Queue_AdjustCallbacks(queue, now_us, factor); }

/*------------------------------- encoder ----------------------------------*/

static const int ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767 };
static const int ima_index[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

/* One sample to a nibble; the encoder tracks the decoder's state exactly */
static int ima_encode(int sample, int *pred, int *index)
{
    int step = ima_step[*index], diff = sample - *pred, code = 0, delta = step >> 3;
    if (diff < 0) { code = 8; diff = -diff; }
    if (diff >= step) { code |= 4; diff -= step; delta += step; }
    step >>= 1;
    if (diff >= step) { code |= 2; diff -= step; delta += step; }
    step >>= 1;
    if (diff >= step) { code |= 1; delta += step; }
    *pred += (code & 8) ? -delta : delta;
    if (*pred > 32767) *pred = 32767;
    if (*pred < -32768) *pred = -32768;
    *index += ima_index[code];
    if (*index < 0) *index = 0;
    if (*index > 88) *index = 88;
    return code;
}

static void put32(FILE *f, uint32_t v) { uint8_t b[4] = { v, v >> 8, v >> 16, v >> 24 }; fwrite(b, 1, 4, f); }
static void put16(FILE *f, uint16_t v) { uint8_t b[2] = { v, v >> 8 }; fwrite(b, 1, 2, f); }

static int write_adp(const char *path, const int16_t *s, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fwrite("WADP", 1, 4, f);
    put32(f, rate); put32(f, n); put32(f, 0);
    int pred = 0, index = 0;
    for (uint32_t i = 0; i < n; i += 2) {
        const int lo = ima_encode(s[i], &pred, &index);
        const int hi = i + 1 < n ? ima_encode(s[i + 1], &pred, &index) : 0;
        fputc(lo | (hi << 4), f);
    }
    fclose(f);
    return 0;
}

static int write_wav(const char *path, const int16_t *s, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fwrite("RIFF", 1, 4, f); put32(f, 36 + 2 * n); fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 1); put32(f, rate); put32(f, 2 * rate); put16(f, 2); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, 2 * n);
    for (uint32_t i = 0; i < n; i++) put16(f, (uint16_t) s[i]);
    fclose(f);
    return 0;
}

/*------------------------------- render -----------------------------------*/

/* One pass of a song (the player not looping) and TAIL samples of release */
static uint32_t render(const lump_t *l, int16_t *out, uint32_t max)
{
    uint32_t n = 0, quiet = 0;
    music_opl_module.Init();
    music_opl_module.SetMusicVolume(127);
    void *h = music_opl_module.RegisterSong(wad + l->pos, (int) l->size);
    if (!h) {
        music_opl_module.Shutdown();
        return 0;
    }
    music_opl_module.PlaySong(h, false);
    while (n < max) {
        opl_callback_t cb;
        void *data;
        while (!OPL_Queue_IsEmpty(queue) && OPL_Queue_Peek(queue) <= now_us)
            if (OPL_Queue_Pop(queue, &cb, &data))
                cb(data);
        if (OPL_Queue_IsEmpty(queue) && ++quiet > TAIL)
            break;
        Bit16s b[2];
        OPL3_GenerateResampled(&chip, b);
        out[n++] = (int16_t) (((int32_t) b[0] + b[1]) / 2);
        now_us = (uint64_t) n * 1000000u / rate;
    }
    music_opl_module.StopSong();
    music_opl_module.UnRegisterSong(h);
    music_opl_module.Shutdown();
    return n;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: render_music IWAD OUTDIR [--wav]\n");
        return 1;
    }
    const int wav_too = argc > 3 && !strcmp(argv[3], "--wav");
    if (wad_load(argv[1])) {
        fprintf(stderr, "render_music: cannot read %s\n", argv[1]);
        return 1;
    }
    const uint32_t max = (uint32_t) RATE * MAX_SECS;
    int16_t *buf = malloc(sizeof(int16_t) * max);
    unsigned songs = 0;
    uint64_t bytes = 0;
    for (uint32_t i = 0; i < nlumps; i++) {
        const lump_t *l = &lumps[i];
        if (strncasecmp(l->name, "D_", 2) || l->size < 4 ||
            (memcmp(wad + l->pos, "MUS\x1a", 4) && memcmp(wad + l->pos, "MThd", 4)))
            continue;
        const uint32_t n = render(l, buf, max);
        if (!n)
            continue;
        int peak = 0;
        for (uint32_t k = 0; k < n; k++)
            peak = abs(buf[k]) > peak ? abs(buf[k]) : peak;
        char path[4096];
        snprintf(path, sizeof(path), "%s/%s.ADP", argv[2], l->name);
        if (write_adp(path, buf, n)) {
            fprintf(stderr, "render_music: cannot write %s\n", path);
            return 1;
        }
        if (wav_too) {
            snprintf(path, sizeof(path), "%s/%s.WAV", argv[2], l->name);
            write_wav(path, buf, n);
        }
        songs++;
        bytes += 16 + (n + 1) / 2;
        printf("%-8s %6.1f s  peak %5d%s\n", l->name, (double) n / rate, peak, n >= max ? "  (cut at the limit)" : "");
    }
    printf("%u songs, %.1f MB of ADPCM\n", songs, bytes / 1048576.0);
    return 0;
}
