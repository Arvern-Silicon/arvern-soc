//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bench.h  (bench_video)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The decode phases, shared by the firmware (main.c) and the host reference
// (host_ref.c). The clip (video.c) is decoded in VIDEO_PHASES phases of
// VIDEO_FRAMES / VIDEO_PHASES frames each; every frame is converted to
// RGB888 in the output buffer, as a player would before display, and folded
// into the phase's checksum (FNV-1a over 32-bit words).
//
// bench_setup gives the decoder its memory: work (the decoder's state and
// its three frames, zeroed here) and out (one RGB888 frame, at least
// BENCH_OUT_MAX bytes).
//----------------------------------------------------------------------------
#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

#define BENCH_WORK_MAX  (1024u * 1024u)
#define BENCH_OUT_MAX   (512u * 1024u)

#define VIDEO_FRAMES    9u                  // gen_video.py FRAMES
#define VIDEO_PHASES    3u

typedef struct {
    int      status;                        // 0, or -1: decoder error or early end
    uint32_t sum;                           // the frames' checksum
    uint32_t units;                         // frames decoded
    uint32_t width, height;                 // the decoded size
} bench_res_t;

void bench_setup(uint8_t *work, uint8_t *out);
void bench_video(unsigned phase, bench_res_t *r);

#endif
