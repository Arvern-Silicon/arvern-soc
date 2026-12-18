//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bench.h  (bench_mem)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The memory tests, shared by the firmware (main.c) and the host reference
// (host_ref.c). Each test has a set-up part (building its data, a first
// pass that brings it into the caches as far as it fits) and a measured
// part with a fixed number of operations, so the measured part's cycles
// divided by mem_test_t.ops give the cost of one operation:
//   chase   dependent loads through a cyclic list of 32-byte nodes (one per
//           8-word line, two per 16-word line): random order = load latency
//           against the working set; address order = with the line fill,
//           streaming and prefetch helping
//   read    independent 32-bit loads, address order (bandwidth)
//   write   32-bit stores, address order (the write path's bandwidth)
//   copy    a 32-bit load and a store per word
//   code    calls through 1 KB blocks of straight-line code (blocks.S):
//           instruction fetch against the code's size
// Each measured part returns a checksum of what it read or computed.
//----------------------------------------------------------------------------
#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

#define BENCH_WORK_MAX  (2048u * 1024u)

typedef enum { T_CHASE_RND, T_CHASE_SEQ, T_READ, T_WRITE, T_COPY, T_CODE } mem_kind_t;

typedef struct {
    mem_kind_t kind;
    uint32_t   bytes;                       // working set (code: bytes of blocks)
    uint32_t   ops;                         // operations in the measured part
    const char *name;
} mem_test_t;

extern const mem_test_t mem_tests[];
extern const unsigned   mem_test_n;

void     bench_setup(uint8_t *work);
void     bench_prepare(unsigned t);          // the set-up part of test t
uint32_t bench_run(unsigned t);              // the measured part: its checksum

#endif
