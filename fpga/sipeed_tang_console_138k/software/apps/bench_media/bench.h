//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bench.h  (bench_media)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The three decode phases, shared by the firmware (main.c) and the host
// reference (host_ref.c). Each decodes its medium from media.c and returns
// a checksum of the output (FNV-1a over 32-bit words): the PCM frames as
// the sink stores them, the picture as RGB888 rows in the output buffer.
//
// bench_setup gives the phases their memory: work (the decoders' state,
// zeroed here) and out (the decoded picture, at least BENCH_OUT_MAX bytes).
//----------------------------------------------------------------------------
#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

#define BENCH_WORK_MAX  (512u * 1024u)
#define BENCH_OUT_MAX   (1024u * 1024u)

typedef struct {
    int      status;                        // 0, or the decoder's error (< 0)
    uint32_t sum;                           // the output's checksum
    uint32_t units;                         // MP3: frames decoded; a picture: rows
    uint32_t width, height;                 // a picture: the decoded size
} bench_res_t;

void bench_setup(uint8_t *work, uint8_t *out);
void bench_mp3(bench_res_t *r);
void bench_jpeg(bench_res_t *r);
void bench_png(bench_res_t *r);

#endif
