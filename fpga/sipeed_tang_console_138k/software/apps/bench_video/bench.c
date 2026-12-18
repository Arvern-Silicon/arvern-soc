//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bench.c  (bench_video)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The decode phases (bench.h) around pl_mpeg's MPEG-1 video decoder
// (tools/fetch_plm.py), video only: the elementary stream comes from the
// const array, the decoder's allocations from a bump allocator over the work
// memory (no free), each decoded frame goes through pl_mpeg's RGB conversion
// to the output buffer.
//----------------------------------------------------------------------------
#include <stddef.h>
#include <string.h>
#include "bench.h"

static uint8_t *work, *out;
static size_t   work_used;

static void *bump_alloc(size_t n)
{
    n = (n + 15u) & ~(size_t) 15u;
    if (work_used + n > BENCH_WORK_MAX)
        return NULL;
    void *p = work + work_used;
    work_used += n;
    return p;
}

static void *bump_realloc(void *p, size_t n)
{
    (void) p;                               // a buffer over memory never grows
    (void) n;
    return NULL;
}

#define PLM_NO_STDIO
#define PLM_MALLOC(sz)      bump_alloc(sz)
#define PLM_FREE(p)         ((void) (p))
#define PLM_REALLOC(p, sz)  bump_realloc(p, sz)
#define PL_MPEG_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"         // upstream, in the demuxer (unused)
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#include "pl_mpeg/pl_mpeg.h"
#pragma GCC diagnostic pop

extern const uint8_t  media_video[];
extern const uint32_t media_video_len;

#define FNV_INIT    2166136261u
#define FNV_PRIME   16777619u

static plm_video_t *video;

static uint32_t fnv_words(uint32_t h, const uint8_t *p, uint32_t n)
{
    const uint32_t *w = (const uint32_t *) (const void *) p;   // 4-byte aligned, little-endian
    for (uint32_t i = 0; i < n / 4u; i++)
        h = (h ^ w[i]) * FNV_PRIME;
    for (uint32_t i = n & ~3u; i < n; i++)
        h = (h ^ p[i]) * FNV_PRIME;
    return h;
}

void bench_setup(uint8_t *work_mem, uint8_t *out_mem)
{
    work = work_mem;
    out = out_mem;
    work_used = 0;
    video = NULL;
    memset(work, 0, BENCH_WORK_MAX);
}

void bench_video(unsigned phase, bench_res_t *r)
{
    const uint32_t n = VIDEO_FRAMES / VIDEO_PHASES;
    uint32_t h = FNV_INIT;
    memset(r, 0, sizeof(*r));
    (void) phase;
    if (!video) {
        plm_buffer_t *buf = plm_buffer_create_with_memory((uint8_t *) media_video, media_video_len, 0);
        video = buf ? plm_video_create_with_buffer(buf, 1) : NULL;
        if (!video || !plm_video_has_header(video)) {
            r->status = -1;
            return;
        }
    }
    r->width = (uint32_t) plm_video_get_width(video);
    r->height = (uint32_t) plm_video_get_height(video);
    const uint32_t stride = r->width * 3u;
    for (uint32_t i = 0; i < n; i++) {
        plm_frame_t *f = plm_video_decode(video);
        if (!f) {
            r->status = -1;
            break;
        }
        plm_frame_to_rgb(f, out, (int) stride);
        h = fnv_words(h, out, stride * r->height);
        r->units++;
    }
    r->sum = h;
}
