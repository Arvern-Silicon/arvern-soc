/*----------------------------------------------------------------------------
 * The engine's drawers on Belenos (DG_DRAW_HOOKS, port/doomgeneric.patch).
 *
 *   spans    a floor or ceiling span is a textured span of the GPU: the flat
 *            (64 x 64, wrapping) from a cache of flats in VRAM, the light
 *            table (ds_colormap) as the remap table (texel through the table,
 *            as the engine's ds_colormap[texel]), (u, v) and their steps from
 *            the engine's 16.16 ds_xfrac / ds_yfrac / ds_xstep / ds_ystep.
 *   A span the GPU cannot take (a step beyond 16 texels per pixel, more
 *   flats in one frame than the cache holds) is the engine's. The columns
 *   (walls, sky, sprites) are the engine's: a GPU column would cost a fixed
 *   set-up (copying its texels to VRAM, the commands) that the short runs of
 *   a typical view do not repay.
 *
 * VRAM: frames A and B (dg_tang.c), the 34 light tables (8.5 KB, each on a
 * 256-byte boundary, the remap table's alignment), the flat cache. The GPU
 * writes 8-bit pixels with byte enables, so the CPU may draw the other pixels
 * of the frame meanwhile (the sky's columns among the planes); the masked
 * things (sprites, mid textures) wait for the planes (DG_PlanesDone).
 *----------------------------------------------------------------------------*/
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "r_local.h"
#include "belenos.h"

blns_t *dg_blns(void);                          /* dg_tang.c */
extern byte *ylookup[];                         /* r_draw.c: the view's row and column addresses */
extern int   columnofs[];

#define VRAM_LIGHT   0x20000u                   /* the light tables, 34 x 256 bytes  */
#define VRAM_FLATS   0x23000u                   /* the flat cache                    */
#define FLAT_SLOTS   16                         /* 64 KB: a frame shows up to about a dozen */
#define FLAT_BYTES   4096u
#define NLIGHT       34

static struct { int lump; uint32_t frame; } flat[FLAT_SLOTS];
static uint32_t           frame_no = 1;         /* the view being drawn (a slot's last use) */
static bool               light_ready, pending;
static int                cur_tex = -1;         /* the GPU's texture, light table and steps */
static const lighttable_t *cur_map;
static int16_t            cur_du, cur_dv;
static bool               cur_steps;

/* Counters for a debugger: the GPU's and the CPU's spans, flats loaded, errors */
volatile uint32_t dg_gpu_spans, dg_cpu_spans, dg_flat_loads, dg_gpu_errors;

static uint32_t vram_addr(const void *p)
{
    return (uint32_t) ((const uint8_t *) p - (const uint8_t *) blns_vram8(dg_blns()));
}

static void forget(void)                        /* after a wait or an error: resend everything */
{
    cur_tex   = -1;
    cur_map   = NULL;
    cur_steps = false;
}

/* A refused command (not expected): the GPU recovered, the CPU draws; after a
 * few, the CPU draws everything (reported once on stdout, the TTY) */
static void gpu_failed(void)
{
    blns_gpu_recover(dg_blns());
    forget();
    if (++dg_gpu_errors == 8u) {
        spanfunc = R_DrawSpan;
        printf("freedoom: GPU drawing refused, the CPU draws\n");
    }
}

static bool set_map(const lighttable_t *map)    /* (the table first: a remapping texture needs one) */
{
    if (map == cur_map)
        return true;
    if (blns_gpu_remap_table(dg_blns(), (VRAM_LIGHT + (uint32_t) (map - colormaps)) >> 2) != BLNS_OK)
        return false;
    cur_map = map;
    return true;
}

static bool set_steps(int16_t du, int16_t dv)
{
    if (cur_steps && du == cur_du && dv == cur_dv)
        return true;
    if (blns_gpu_tex_step(dg_blns(), du, dv) != BLNS_OK)
        return false;
    cur_du = du;
    cur_dv = dv;
    cur_steps = true;
    return true;
}

/*------------------------------- spans ------------------------------------*/

/* The flat of ds_lumpnum in the cache: its slot, loaded from ds_source on a
 * miss into the least recently used slot not used by this view (the GPU may
 * still read those); -1 when every slot is in use */
static int flat_slot(void)
{
    int victim = -1;
    for (int i = 0; i < FLAT_SLOTS; i++) {
        if (flat[i].frame && flat[i].lump == ds_lumpnum) {
            flat[i].frame = frame_no;
            return i;
        }
        if (flat[i].frame != frame_no && (victim < 0 || flat[i].frame < flat[victim].frame))
            victim = i;
    }
    if (victim < 0)
        return -1;
    {
        volatile uint32_t *dst = (volatile uint32_t *) (blns_vram8(dg_blns()) + VRAM_FLATS + victim * FLAT_BYTES);
        const uint32_t    *src = (const uint32_t *) ds_source;
        for (unsigned k = 0; k < FLAT_BYTES / 4u; k++)
            dst[k] = src[k];
    }
    flat[victim].lump  = ds_lumpnum;
    flat[victim].frame = frame_no;
    dg_flat_loads++;
    return victim;
}

static void R_DrawSpanGPU(void)
{
    blns_t  *b = dg_blns();
    int      n = ds_x2 - ds_x1 + 1, s;
    uint32_t dst;

    if (n <= 0)
        return;
    if (ds_xstep >= (16 << 16) || ds_xstep <= -(16 << 16) || ds_ystep >= (16 << 16) || ds_ystep <= -(16 << 16) ||
        (s = flat_slot()) < 0) {
        R_DrawSpan();                           /* other pixels than the GPU's: no wait */
        dg_cpu_spans++;
        return;
    }
    dst = vram_addr(ylookup[ds_y] + columnofs[ds_x1]);
    if (!set_map(ds_colormap))
        goto cpu;
    if (s != cur_tex) {
        const blns_tex_t t = { .addr = VRAM_FLATS + (uint32_t) s * FLAT_BYTES, .log2_w = 6, .log2_h = 6,
                               .swap = BLNS_SWAP_NONE, .remap = BLNS_REMAP_SRC };
        if (blns_gpu_tex_begin(b, &t, dst, SCREENWIDTH, 0) != BLNS_OK)
            goto cpu;
        cur_tex   = s;
        cur_steps = false;
    }
    if (!set_steps((int16_t) (ds_xstep >> 5), (int16_t) (ds_ystep >> 5)))
        goto cpu;
    if (blns_gpu_tex_span(b, dst, (uint16_t) n, (uint16_t) (ds_xfrac >> 10), (uint16_t) (ds_yfrac >> 10)) != BLNS_OK)
        goto cpu;
    pending = true;
    dg_gpu_spans++;
    return;
cpu:
    gpu_failed();
    R_DrawSpan();
    dg_cpu_spans++;
}

/*------------------------------- hooks ------------------------------------*/

/* After the engine picks its drawers (start, a view size or detail change):
 * the light tables copied to VRAM once, the drawers replaced at full detail */
void DG_SetDrawFuncs(void)
{
    if (!light_ready && colormaps) {
        volatile uint32_t *dst = (volatile uint32_t *) (blns_vram8(dg_blns()) + VRAM_LIGHT);
        const uint32_t    *src = (const uint32_t *) colormaps;
        for (unsigned k = 0; k < NLIGHT * 256u / 4u; k++)
            dst[k] = src[k];
        light_ready = true;
    }
    if (dg_gpu_errors >= 8u)
        return;
    if (spanfunc == R_DrawSpan)
        spanfunc = R_DrawSpanGPU;
}

/* After the planes: the GPU's spans finished before the masked things are
 * drawn over them */
void DG_PlanesDone(void)
{
    if (pending)
        blns_gpu_wait(dg_blns());
    pending = false;
    forget();
    frame_no++;
}

/* After the whole view (nothing of the GPU's left by then: a hook kept for
 * drawers that run past the planes) */
void DG_ViewDone(void)
{
    if (pending)
        blns_gpu_wait(dg_blns());
    pending = false;
    forget();
}
