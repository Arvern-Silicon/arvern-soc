//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      syscalls.c  (bench_lua)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The newlib-nano system calls of the Lua benchmark: the heap (malloc) from
// link.ld's _heap_start.._heap_end, stdout and stderr to the TTY, no files
// (open fails), no time.
//----------------------------------------------------------------------------
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>
#include <sys/time.h>

void bench_out(const char *s, size_t n);

extern char _heap_start[], _heap_end[];
static char *brk_ptr = _heap_start;

void *_sbrk(ptrdiff_t incr)
{
    if (brk_ptr + incr > _heap_end || brk_ptr + incr < _heap_start) { errno = ENOMEM; return (void *) -1; }
    char *p = brk_ptr;
    brk_ptr += incr;
    return p;
}

int _write(int fd, const char *buf, int n)
{
    if (fd != 1 && fd != 2) { errno = EBADF; return -1; }
    bench_out(buf, (size_t) n);
    return n;
}

int  _read(int fd, char *buf, int n)        { (void) fd; (void) buf; (void) n; return 0; }
int  _open(const char *p, int f, int m)     { (void) p; (void) f; (void) m; errno = ENOENT; return -1; }
int  _close(int fd)                         { (void) fd; return -1; }
int  _lseek(int fd, int o, int w)           { (void) fd; (void) o; (void) w; return 0; }
int  _isatty(int fd)                        { return fd <= 2; }
int  _fstat(int fd, struct stat *st)        { (void) fd; st->st_mode = S_IFCHR; return 0; }
int  _getpid(void)                          { return 1; }
int  _kill(int pid, int sig)                { (void) pid; (void) sig; errno = EINVAL; return -1; }
int  _gettimeofday(struct timeval *tv, void *tz) { (void) tz; if (tv) { tv->tv_sec = 0; tv->tv_usec = 0; } return 0; }
void _exit(int code)                        { (void) code; for (;;) ; }
