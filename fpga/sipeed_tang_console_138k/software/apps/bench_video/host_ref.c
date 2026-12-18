//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      host_ref.c  (bench_video)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The reference results: the same decoder and clip built for the host
// (make host_ref), the checksums printed as main.c's expect table.
//----------------------------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>
#include "bench.h"

int main(void)
{
    uint8_t *work = malloc(BENCH_WORK_MAX + 16u), *out = malloc(BENCH_OUT_MAX + 16u);
    if (!work || !out)
        return 1;
    bench_setup((uint8_t *) (((uintptr_t) work + 15u) & ~(uintptr_t) 15u),
                (uint8_t *) (((uintptr_t) out + 15u) & ~(uintptr_t) 15u));
    int bad = 0;
    for (unsigned n = 1; n <= VIDEO_PHASES; n++) {
        bench_res_t r;
        bench_video(n, &r);
        printf("    { 0x%08xu, %4uu, %4uu, %4uu },   // phase %u%s\n", (unsigned) r.sum, (unsigned) r.units,
               (unsigned) r.width, (unsigned) r.height, n, r.status ? " FAILED" : "");
        bad |= (r.status != 0);
    }
    return bad;
}
