//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bench.c  (bench_media)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The decode phases (bench.h) around the audio player's MP3 decoder and the
// picture viewer's JPEG and PNG decoders, used as they are: the media come
// from const arrays through the decoders' read callbacks, the PCM goes to a
// ring that is only folded into the checksum, the picture's rows (img.h's
// out_* calls, here instead of the viewer's scale.c) to the output buffer
// at full size.
//
// The work memory is split once: the MP3 state, then the JPEG and the PNG
// areas, each zeroed by bench_setup and used by its phase alone.
//----------------------------------------------------------------------------
#include <string.h>
#include "bench.h"
#include "mp3.h"
#include "img.h"
#include "decoders.h"

extern const uint8_t  media_mp3[], media_jpeg[], media_png[];
extern const uint32_t media_mp3_len, media_jpeg_len, media_png_len;

#define AREA_JPEG   (64u * 1024u)
#define AREA_PNG    (288u * 1024u)
#define AREA_SIZE   (224u * 1024u)
#define RING_N      2048u

#define FNV_INIT    2166136261u
#define FNV_PRIME   16777619u

static uint8_t  *work, *out;
static uint32_t  ring[RING_N];
static uint32_t  ring_w;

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
    memset(work, 0, BENCH_WORK_MAX);
}

//==========================================================
// THE STREAM: a const array
//==========================================================

static const uint8_t *src;
static uint32_t       src_len, src_pos;

static void src_open(const uint8_t *p, uint32_t n)
{
    src = p;
    src_len = n;
    src_pos = 0;
}

static unsigned src_read(uint8_t *dst, unsigned n)
{
    if (n > src_len - src_pos)
        n = src_len - src_pos;
    memcpy(dst, src + src_pos, n);
    src_pos += n;
    return n;
}

static int src_skip(uint32_t n)
{
    if (n > src_len - src_pos)
        return -1;
    src_pos += n;
    return 0;
}

static int src_seek(uint32_t offset)
{
    if (offset > src_len)
        return -1;
    src_pos = offset;
    return 0;
}

//==========================================================
// MP3
//==========================================================

void bench_mp3(bench_res_t *r)
{
    mp3_info_t info;
    char title[32] = "", artist[32] = "";
    sink_t sink = { ring, RING_N - 1u, &ring_w };
    uint32_t h = FNV_INIT;
    memset(r, 0, sizeof(*r));
    src_open(media_mp3, media_mp3_len);
    ring_w = 0;
    if (mp3_open(src_read, src_skip, media_mp3_len, work, &info, title, artist, sizeof(title))) {
        r->status = -1;
        return;
    }
    for (;;) {
        uint32_t w = ring_w;
        const int n = mp3_frame(&sink);
        if (n < 0) {
            r->status = n;
            break;
        }
        if (n == 0)
            break;
        for (; w != ring_w; w++)
            h = (h ^ ring[w & (RING_N - 1u)]) * FNV_PRIME;
        r->units++;
    }
    r->sum = h;
}

//==========================================================
// PICTURES: img.h's output into the buffer
//==========================================================

static unsigned out_w, out_h, out_next;
static int      out_err;

int out_begin(unsigned w, unsigned h)
{
    out_w = w;
    out_h = h;
    out_next = 0;
    if ((uint32_t) w * h * 3u > BENCH_OUT_MAX) {
        out_err = IMG_ERR_MEMORY;
        return -1;
    }
    return 0;
}

// The picture decoded smaller than its size: not expected here (out_fit
// asks for the full size), so a failure of the phase
int out_begin_smooth(unsigned w, unsigned h)
{
    out_err = IMG_ERR_UNSUPP;
    (void) w;
    (void) h;
    return -1;
}

void out_fit(uint32_t w, uint32_t h, unsigned *fw, unsigned *fh)
{
    *fw = (unsigned) w;
    *fh = (unsigned) h;
}

void out_row(unsigned y, const uint8_t *rgb)
{
    if (y != out_next || y >= out_h) {
        out_err = IMG_ERR_FORMAT;
        return;
    }
    memcpy(out + 3u * out_w * y, rgb, 3u * out_w);
    out_next++;
}

void out_rect(unsigned y, unsigned x0, unsigned n, const uint8_t *rgb, const uint8_t *mask)
{
    if (y >= out_h || x0 + n > out_w)
        return;
    uint8_t *d = out + 3u * (out_w * y + x0);
    for (unsigned i = 0; i < n; i++, d += 3, rgb += 3)
        if (!mask || mask[i]) {
            d[0] = rgb[0];
            d[1] = rgb[1];
            d[2] = rgb[2];
        }
}

void out_fill(unsigned x0, unsigned y0, unsigned w, unsigned h, uint32_t rgb)
{
    for (unsigned y = y0; y < y0 + h && y < out_h; y++)
        for (unsigned x = x0; x < x0 + w && x < out_w; x++) {
            uint8_t *d = out + 3u * (out_w * y + x);
            d[0] = (uint8_t) (rgb >> 16);
            d[1] = (uint8_t) (rgb >> 8);
            d[2] = (uint8_t) rgb;
        }
}

static void picture(bench_res_t *r, const uint8_t *file, uint32_t len, uint32_t area_off,
                    int (*decode)(img_info_t *))
{
    img_info_t info;
    const img_area_t area = { work + area_off, AREA_SIZE };
    memset(r, 0, sizeof(*r));
    memset(&info, 0, sizeof(info));
    out_err = 0;
    out_w = out_h = out_next = 0;
    src_open(file, len);
    img_begin(src_read, src_seek, len, &area, 1u);
    int e = decode(&info);
    if (!e && out_err)
        e = out_err;
    if (!e && (out_next != out_h || info.out_w != info.width || info.out_h != info.height))
        e = IMG_ERR_FORMAT;
    r->status = e;
    r->units = out_next;
    r->width = info.out_w;
    r->height = info.out_h;
    r->sum = e ? 0 : fnv_words(FNV_INIT, out, 3u * out_w * out_h);
}

void bench_jpeg(bench_res_t *r) { picture(r, media_jpeg, media_jpeg_len, AREA_JPEG, jpeg_decode); }
void bench_png(bench_res_t *r)  { picture(r, media_png, media_png_len, AREA_PNG, png_decode); }

//==========================================================
// HOST: the synthesis window of mp3_win.S in C
//==========================================================

#if !defined(__riscv)
// pcm[2j] (left), pcm[2j + 1] (right) = clip16((sum + 64) >> 7), the sum
// (wrapping) over t < 8 of mulh(v[128 t + j], d[64 t + j])
// + mulh(v[128 t + 96 + j], d[64 t + 32 + j])
static int32_t mulh32(int32_t a, int32_t b) { return (int32_t) (((int64_t) a * b) >> 32); }

void mp3_win2(const int32_t *vl, const int32_t *vr, const int32_t *d, int16_t *pcm)
{
    for (unsigned j = 0; j < 32u; j++) {
        uint32_t sl = 0, sr = 0;
        for (unsigned t = 0; t < 8u; t++) {
            sl += (uint32_t) mulh32(vl[128u * t + j], d[64u * t + j]);
            sr += (uint32_t) mulh32(vr[128u * t + j], d[64u * t + j]);
            sl += (uint32_t) mulh32(vl[128u * t + 96u + j], d[64u * t + 32u + j]);
            sr += (uint32_t) mulh32(vr[128u * t + 96u + j], d[64u * t + 32u + j]);
        }
        int32_t a = (int32_t) (sl + 64u) >> 7, b = (int32_t) (sr + 64u) >> 7;
        pcm[2u * j]      = (int16_t) ((a > 32767) ? 32767 : (a < -32768) ? -32768 : a);
        pcm[2u * j + 1u] = (int16_t) ((b > 32767) ? 32767 : (b < -32768) ? -32768 : b);
    }
}
#endif
