//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      host_ref.c  (bench_mem)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The reference results: the same tests built for the host (make host_ref),
// the checksums written as main.c's expect table (expect.h).
//----------------------------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>
#include "bench.h"

int main(void)
{
    uint8_t *work = malloc(BENCH_WORK_MAX + 64u);
    if (!work)
        return 1;
    bench_setup((uint8_t *) (((uintptr_t) work + 63u) & ~(uintptr_t) 63u));
    for (unsigned t = 0; t < mem_test_n; t++) {
        bench_prepare(t);
        printf("    0x%08xu,   /* %s */\n", (unsigned) bench_run(t), mem_tests[t].name);
    }
    return 0;
}
