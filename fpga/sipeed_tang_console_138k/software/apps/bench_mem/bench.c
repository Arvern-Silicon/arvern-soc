//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      bench.c  (bench_mem)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The memory tests (bench.h). The work memory, zeroed by bench_setup, holds
// the lists and buffers:
//   [0, 1 MB)        the chase lists (node offsets from the base), then the
//                    read and write tests' 1 MB, the copy's source
//   [1 MB, 1.25 MB)  the copy's destination
// A list is a cycle of 32-byte nodes, the first word of each the byte offset
// of the next one: a random cycle (Sattolo's shuffle with a fixed LCG) or the
// address order. The host reference (HOST_REF) runs the same tests, with the
// code blocks replaced by what they compute.
//----------------------------------------------------------------------------
#include "bench.h"

#define KB          1024u
#define NODE        32u                     // bytes per list node: one per 8-word line, two per 16-word line
#define BLK         1024u                   // bytes per code block (blocks.S)
#define BLK_INSTR   256u                    // instructions per block, ret included

const mem_test_t mem_tests[] = {
    { T_CHASE_RND,    1u * KB,  65536u, "chase 1K"    },
    { T_CHASE_RND,    2u * KB,  65536u, "chase 2K"    },
    { T_CHASE_RND,    4u * KB,  65536u, "chase 4K"    },
    { T_CHASE_RND,    8u * KB,  65536u, "chase 8K"    },
    { T_CHASE_RND,   16u * KB,  65536u, "chase 16K"   },
    { T_CHASE_RND,   32u * KB,  65536u, "chase 32K"   },
    { T_CHASE_RND,   64u * KB,  65536u, "chase 64K"   },
    { T_CHASE_RND,  128u * KB,  65536u, "chase 128K"  },
    { T_CHASE_RND,  256u * KB,  65536u, "chase 256K"  },
    { T_CHASE_RND, 1024u * KB,  65536u, "chase 1M"    },
    { T_CHASE_SEQ, 1024u * KB,  65536u, "seqchase 1M" },
    { T_READ,         4u * KB, 262144u, "read 4K"     },
    { T_READ,      1024u * KB, 262144u, "read 1M"     },
    { T_WRITE,     1024u * KB, 262144u, "write 1M"    },
    { T_COPY,       256u * KB,  65536u, "copy 256K"   },
    { T_CODE,         1u * KB, 262144u, "code 1K"     },
    { T_CODE,         2u * KB, 262144u, "code 2K"     },
    { T_CODE,         4u * KB, 262144u, "code 4K"     },
    { T_CODE,         8u * KB, 262144u, "code 8K"     },
    { T_CODE,        16u * KB, 262144u, "code 16K"    },
    { T_CODE,        32u * KB, 262144u, "code 32K"    },
    { T_CODE,        64u * KB, 262144u, "code 64K"    },
    { T_CODE,       128u * KB, 262144u, "code 128K"   },
};
const unsigned mem_test_n = sizeof(mem_tests) / sizeof(mem_tests[0]);

static uint8_t *work;

#ifdef HOST_REF
static uint32_t call_blk(unsigned k, uint32_t a) { (void) k; return a + (BLK_INSTR - 1u); }
#else
extern uint8_t mem_blocks[];
typedef uint32_t (*blk_fn_t)(uint32_t);
static uint32_t call_blk(unsigned k, uint32_t a) { return ((blk_fn_t) (void *) (mem_blocks + BLK * k))(a); }
#endif

void bench_setup(uint8_t *work_mem)
{
    work = work_mem;
    for (uint32_t i = 0; i < BENCH_WORK_MAX / 4u; i++)
        ((volatile uint32_t *) (void *) work)[i] = 0;
}

static uint32_t at(uint32_t off) { return *(volatile uint32_t *) (void *) (work + off); }

static void build_list(uint32_t bytes, int random)
{
    const uint32_t n = bytes / NODE;
    uint32_t *w = (uint32_t *) (void *) work;
    for (uint32_t i = 0; i < n; i++)        // random: the identity, shuffled below; else the address order
        w[i * (NODE / 4u)] = (random ? i : (i + 1u) % n) * NODE;
    if (random) {                           // Sattolo on the identity: a single cycle through every node
        uint32_t s = 0x2545F491u;
        for (uint32_t i = n - 1u; i > 0; i--) {
            s = s * 1664525u + 1013904223u;
            const uint32_t j = (s >> 8) % i;
            const uint32_t t = w[i * (NODE / 4u)];
            w[i * (NODE / 4u)] = w[j * (NODE / 4u)];
            w[j * (NODE / 4u)] = t;
        }
    }
}

static uint32_t chase(uint32_t ops)
{
    uint32_t off = 0, sum = 0;
    for (uint32_t i = 0; i < ops; i++) {
        off = at(off);
        sum += off;
    }
    return sum ^ off;
}

static uint32_t read_words(uint32_t bytes, uint32_t ops)
{
    const volatile uint32_t *w = (const volatile uint32_t *) (void *) work;
    const uint32_t n = bytes / 4u;
    uint32_t s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for (uint32_t done = 0; done < ops; done += n)
        for (uint32_t i = 0; i < n; i += 4u) {
            s0 += w[i];
            s1 += w[i + 1u];
            s2 += w[i + 2u];
            s3 += w[i + 3u];
        }
    return s0 ^ (s1 << 1) ^ (s2 << 2) ^ (s3 << 3);
}

static uint32_t write_words(uint32_t ops)
{
    volatile uint32_t *w = (volatile uint32_t *) (void *) work;
    for (uint32_t i = 0; i < ops; i += 4u) {
        w[i]      = i;
        w[i + 1u] = i ^ 0x5A5A5A5Au;
        w[i + 2u] = i + 0x01000193u;
        w[i + 3u] = ~i;
    }
    return ops;
}

static uint32_t copy_words(uint32_t ops)
{
    const volatile uint32_t *src = (const volatile uint32_t *) (void *) work;
    volatile uint32_t *dst = (volatile uint32_t *) (void *) (work + 1024u * KB);
    uint32_t s = 0;
    for (uint32_t i = 0; i < ops; i += 2u) {
        const uint32_t a = src[i], b = src[i + 1u];
        dst[i]      = a;
        dst[i + 1u] = b;
        s += a ^ b;
    }
    return s;
}

static uint32_t code(uint32_t bytes, uint32_t ops)
{
    const uint32_t blocks = bytes / BLK, calls = ops / BLK_INSTR;
    uint32_t a = 0;
    for (uint32_t c = 0; c < calls; c += blocks)
        for (uint32_t k = 0; k < blocks; k++)
            a = call_blk(k, a);
    return a;
}

void bench_prepare(unsigned t)
{
    const mem_test_t *m = &mem_tests[t];
    switch (m->kind) {
    case T_CHASE_RND:
    case T_CHASE_SEQ:
        build_list(m->bytes, m->kind == T_CHASE_RND);
        (void) chase(m->bytes / NODE);      // one lap: in the caches as far as it fits
        break;
    case T_READ:
        (void) read_words(m->bytes, m->bytes / 4u);
        break;
    case T_WRITE:
        break;
    case T_COPY:
        (void) read_words(m->bytes, m->bytes / 4u);
        break;
    case T_CODE:
        (void) code(m->bytes, (m->bytes / BLK) * BLK_INSTR);
        break;
    }
}

uint32_t bench_run(unsigned t)
{
    const mem_test_t *m = &mem_tests[t];
    switch (m->kind) {
    case T_CHASE_RND:
    case T_CHASE_SEQ: return chase(m->ops);
    case T_READ:      return read_words(m->bytes, m->ops);
    case T_WRITE:     return write_words(m->ops);
    case T_COPY:      return copy_words(m->ops);
    case T_CODE:      return code(m->bytes, m->ops);
    }
    return 0;
}
