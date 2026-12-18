/*----------------------------------------------------------------------------
 * doomgeneric on the host, headless: the reference of the Tang build (the same
 * engine, patch and 8-bit frame) for checking frames and for the simulation's
 * WAD (tools/make_sim_wad.py).
 *
 *   dg_host [-frames N] [-dump DIR] [-lumplog FILE] [-wav FILE] <engine arguments>
 *
 *   -frames N      stop after N presented frames (default: run to the end)
 *   -dump DIR      every presented frame as DIR/fNNNNN.ppm
 *   -lumplog FILE  every read of the IWAD as "offset length" lines
 *   -wav FILE      the sound effects (../arv/i_sound_arv.c, the Tang build's
 *                  mixer) as a 22.04 kHz 16-bit stereo WAV file
 *   -drawstats     per frame: the column and span calls, their pixels, the
 *                  distinct sources and light tables, the steps beyond 16
 *                  texels per pixel (what a GPU back end must cache and leave
 *                  to the CPU)
 *
 * The clock advances 1/35 s per frame (one game tic per frame outside a
 * timedemo too); there is no input.
 *----------------------------------------------------------------------------*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "doomgeneric.h"
#include "i_system.h"
#include "i_video.h"
#include "r_local.h"

pixel_t dg_frame_buffer[DOOMGENERIC_RESX * DOOMGENERIC_RESY];

/* -drawstats: wrappers around the engine's column and span drawers */
static long frames;
static int drawstats;
#define NSRC 8192
static const void *csrc[NSRC], *fsrc[256], *lmaps[64];
static long ncsrc, nfsrc, nlmaps, ccalls, cpix, cbig, cbigpix, scalls, spix, sbig, sbigpix;
static int seen(const void **set, long *n, long cap, const void *p)
{
    for (long i = 0; i < *n; i++)
        if (set[i] == p) return 1;
    if (*n < cap) set[(*n)++] = p;
    return 0;
}
static void stat_col(void)
{
    int n = dc_yh - dc_yl + 1;
    ccalls++; cpix += n;
    if (dc_iscale >= (16 << 16)) { cbig++; cbigpix += n; }
    seen(csrc, &ncsrc, NSRC, dc_source);
    seen(lmaps, &nlmaps, 64, dc_colormap);
    R_DrawColumn();
}
static void stat_span(void)
{
    int n = ds_x2 - ds_x1 + 1;
    scalls++; spix += n;
    if (abs(ds_xstep) >= (16 << 16) || abs(ds_ystep) >= (16 << 16)) { sbig++; sbigpix += n; }
    seen(fsrc, &nfsrc, 256, ds_source);
    seen(lmaps, &nlmaps, 64, ds_colormap);
    R_DrawSpan();
}
static void stats_frame(void)
{
    if (colfunc == R_DrawColumn) colfunc = basecolfunc = stat_col;
    if (spanfunc == R_DrawSpan) spanfunc = stat_span;
    printf("drawstats %ld: col %ld calls %ld px (%.1f/call) %ld srcs, big %ld calls %ld px | "
           "span %ld calls %ld px (%.1f/call) %ld flats, big %ld calls %ld px | %ld lightmaps\n",
           frames, ccalls, cpix, ccalls ? (double) cpix / ccalls : 0.0, ncsrc, cbig, cbigpix,
           scalls, spix, scalls ? (double) spix / scalls : 0.0, nfsrc, sbig, sbigpix, nlmaps);
    ncsrc = nfsrc = nlmaps = ccalls = cpix = cbig = cbigpix = scalls = spix = sbig = sbigpix = 0;
}

static long        max_frames = -1;
static const char *dump_dir;
static FILE       *lumplog;
static uint32_t    now_ms;

/* w_file_stdc.c reads the IWAD through this (host/Makefile: -Dfread=host_fread) */
size_t host_fread(void *ptr, size_t size, size_t n, FILE *f)
{
    long pos = ftell(f);
    size_t r = fread(ptr, size, n, f);
    if (lumplog)
        fprintf(lumplog, "%ld %zu\n", pos, size * n);
    return r;
}

void DG_Init(void) {}

void DG_DrawFrame(void)
{
    if (dump_dir) {
        char name[512];
        snprintf(name, sizeof(name), "%s/f%05ld.ppm", dump_dir, frames);
        FILE *f = fopen(name, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", DOOMGENERIC_RESX, DOOMGENERIC_RESY);
            for (int i = 0; i < DOOMGENERIC_RESX * DOOMGENERIC_RESY; i++) {
                struct color c = colors[dg_frame_buffer[i]];
                unsigned char rgb[3] = { c.r, c.g, c.b };
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
        }
    }
    if (drawstats)
        stats_frame();
    frames++;
    now_ms += 1000 / 35 + 1;
    if (max_frames >= 0 && frames >= max_frames) {
        if (lumplog)
            fclose(lumplog);
        printf("dg_host: %ld frames\n", frames);
        I_Quit();                               /* the engine's exit functions, as its Quit: the settings file */
        exit(0);
    }
}

void DG_SleepMs(uint32_t ms) { now_ms += ms; }
uint32_t DG_GetTicksMs(void) { return now_ms++; }
int DG_GetKey(int *pressed, unsigned char *key) { (void) pressed; (void) key; return 0; }
void DG_SetWindowTitle(const char *title) { (void) title; }

extern FILE *dg_sound_wav;                      /* ../arv/i_sound_arv.c */

static void wav_header(FILE *f, uint32_t bytes)
{
    const uint32_t rate = 22040u;
    uint8_t h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                      0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0 };
    const uint32_t v[4] = { bytes + 36u, rate, rate * 4u, bytes };
    const int      at[4] = { 4, 24, 28, 40 };
    for (int k = 0; k < 4; k++)
        for (int b = 0; b < 4; b++)
            h[at[k] + b] = (uint8_t) (v[k] >> (8 * b));
    fwrite(h, 1, sizeof(h), f);
}

static void wav_close(void)
{
    if (!dg_sound_wav)
        return;
    const long end = ftell(dg_sound_wav);
    fseek(dg_sound_wav, 0, SEEK_SET);
    wav_header(dg_sound_wav, (uint32_t) (end - 44));
    fclose(dg_sound_wav);
    dg_sound_wav = NULL;
}

int main(int argc, char **argv)
{
    char *args[64];
    int n = 0;
    args[n++] = argv[0];
    for (int i = 1; i < argc && n < 63; i++) {
        if (!strcmp(argv[i], "-frames") && i + 1 < argc)
            max_frames = atol(argv[++i]);
        else if (!strcmp(argv[i], "-dump") && i + 1 < argc)
            dump_dir = argv[++i];
        else if (!strcmp(argv[i], "-lumplog") && i + 1 < argc)
            lumplog = fopen(argv[++i], "w");
        else if (!strcmp(argv[i], "-wav") && i + 1 < argc) {
            if ((dg_sound_wav = fopen(argv[++i], "wb")) != NULL) {
                wav_header(dg_sound_wav, 0u);
                atexit(wav_close);
            }
        } else if (!strcmp(argv[i], "-drawstats"))
            drawstats = 1;
        else
            args[n++] = argv[i];
    }
    args[n] = NULL;
    doomgeneric_Create(n, args);
    for (;;)
        doomgeneric_Tick();
}
