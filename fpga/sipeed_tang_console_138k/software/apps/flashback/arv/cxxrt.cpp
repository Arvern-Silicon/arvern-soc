//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    cxxrt.cpp (flashback)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The little C++ run-time the engine needs, without exceptions or RTTI:
// operator new and delete on the C heap, and the pure-virtual call trap.
// new returns zeroed memory (calloc): the SDRAM is not cleared at power-up,
// and the engine reads a few members its constructors do not set.
//----------------------------------------------------------------------------
#include <stdlib.h>
#include <stdio.h>

void *operator new(size_t n)                    { return calloc(1, n ? n : 1); }
void *operator new[](size_t n)                  { return calloc(1, n ? n : 1); }
void  operator delete(void *p) noexcept         { free(p); }
void  operator delete[](void *p) noexcept       { free(p); }
void  operator delete(void *p, size_t) noexcept   { free(p); }
void  operator delete[](void *p, size_t) noexcept { free(p); }

extern "C" void __cxa_pure_virtual(void)
{
	fputs("flashback: pure virtual call\n", stderr);
	exit(1);
}
