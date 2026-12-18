/*----------------------------------------------------------------------------
 *          _    _           Family:    aRVern System IPs
 *         / \__/ \          File:      syscalls.c (flashback)
 *        /   /\   \         --------------------------------------------
 *    ===/   /=========      Copyright: (c) 2026, aRVern-dev
 *      /   / RV \   \       Contact:   arvernsilicon@gmail.com
 *     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * Full license text is available in the LICENSE file at the repository root.
 *----------------------------------------------------------------------------
 * newlib system calls: files on the microSD card (FatFs), heap in the SDRAM
 *----------------------------------------------------------------------------*/
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "ff.h"
#include "tang_board.h"

#define NFILES 6                      /* a data file, a saved game, and room to spare */

static FATFS fs;
static int   mounted;
static FIL   files[NFILES];
static char  used[NFILES];
/* Fast seek (FF_USE_FASTSEEK): a read-only file gets a cluster link map, so a
 * seek does not walk the cluster chain
 * from the start; 64 words map a file in up to 31 fragments, a more fragmented
 * one seeks the plain way */
#define CLMT_N 64
static DWORD clmt[NFILES][CLMT_N];

extern char _heap_start[], _heap_end[];
static char *brk = _heap_start;

static int mount_card(void)
{
    if (!mounted && (f_mount(&fs, "", 1) == FR_OK)) mounted = 1;
    return mounted;
}

/* The card mounted (dirent_fatfs.c) */
int arv_mount(void) { return mount_card(); }

/* Current directory of the relative paths (the program's folder on the card) */
int arv_chdir(const char *path)
{
    return (mount_card() && (f_chdir(path) == FR_OK)) ? 0 : -1;
}

/* The files (not the folders) of the current directory, fn called with each 8.3 name */
int arv_listdir(void (*fn)(const char *name, void *ctx), void *ctx)
{
    DIR     d;
    FILINFO fi;
    if (!mount_card() || f_opendir(&d, ".") != FR_OK)
        return -1;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0])
        if (!(fi.fattrib & AM_DIR))
            fn(fi.fname, ctx);
    f_closedir(&d);
    return 0;
}

/* Heap reached by _sbrk (the high-water mark of the newlib allocator) */
char *arv_heap_brk(void) { return brk; }

void *_sbrk(ptrdiff_t incr)
{
    char *old = brk;
    if (brk + incr > _heap_end) { errno = ENOMEM; return (void *) -1; }
    brk += incr;
    return old;
}

int _open(const char *name, int flags, int mode)
{
    BYTE m = FA_READ;
    int  i;
    (void) mode;
    if (!mount_card()) { errno = EIO; return -1; }
    if ((flags & O_ACCMODE) != O_RDONLY) m = FA_WRITE | ((flags & O_ACCMODE) == O_RDWR ? FA_READ : 0);
    if (flags & O_CREAT) m |= (flags & O_TRUNC) ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
    for (i = 0; i < NFILES && used[i]; i++) ;
    if (i == NFILES) { errno = EMFILE; return -1; }
    if (f_open(&files[i], name, m) != FR_OK) { errno = ENOENT; return -1; }
    if (m == FA_READ) {
        clmt[i][0] = CLMT_N;
        files[i].cltbl = clmt[i];
        if (f_lseek(&files[i], CREATE_LINKMAP) != FR_OK)
            files[i].cltbl = NULL;
    }
    used[i] = 1;
    return i + 3;
}

int _close(int fd)
{
    int i = fd - 3;
    if (i < 0 || i >= NFILES || !used[i]) { errno = EBADF; return -1; }
    used[i] = 0;
    return (f_close(&files[i]) == FR_OK) ? 0 : -1;
}

/* File read statistics for a debugger: calls, bytes, machine-timer ticks */
uint32_t arv_read_calls, arv_read_bytes, arv_read_ticks;
uint32_t arv_mtime(void);

int _read(int fd, void *buf, size_t len)
{
    UINT n; int i = fd - 3;
    uint32_t t0;
    FRESULT r;
    if (i < 0 || i >= NFILES || !used[i]) { errno = EBADF; return -1; }
    t0 = arv_mtime();
    r = f_read(&files[i], buf, len, &n);
    arv_read_ticks += arv_mtime() - t0;
    arv_read_calls++;
    arv_read_bytes += n;
    return (r == FR_OK) ? (int) n : -1;
}

void arv_tty_write(const void *buf, size_t len);

int _write(int fd, const void *buf, size_t len)
{
    UINT n; int i = fd - 3;
    if (fd == 1 || fd == 2) {                                 /* stdout / stderr: the TTY */
        arv_tty_write(buf, len);
        return (int) len;
    }
    if (i < 0 || i >= NFILES || !used[i]) { errno = EBADF; return -1; }
    return (f_write(&files[i], buf, len, &n) == FR_OK) ? (int) n : -1;
}

off_t _lseek(int fd, off_t off, int whence)
{
    int i = fd - 3; FSIZE_t pos;
    if (i < 0 || i >= NFILES || !used[i]) { errno = EBADF; return -1; }
    pos = (whence == SEEK_SET) ? 0 : (whence == SEEK_CUR) ? f_tell(&files[i]) : f_size(&files[i]);
    pos += off;
    return (f_lseek(&files[i], pos) == FR_OK) ? (off_t) pos : -1;
}

int _fstat(int fd, struct stat *st) { memset(st, 0, sizeof(*st)); st->st_mode = (fd < 3) ? S_IFCHR : S_IFREG; return 0; }
int _isatty(int fd) { return fd < 3; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void) pid; (void) sig; errno = EINVAL; return -1; }
void arv_quit(void);
/* exit: the game's quit, or an engine error (its message already on the TTY):
 * back to the boot menu (systemstub_tang.cpp) */
void _exit(int code) { (void) code; arv_quit(); for (;;) ; }
int _unlink(const char *name) { return (f_unlink(name) == FR_OK) ? 0 : -1; }
/* The saved games' folder and the file a save is written to before it replaces the old one */
int mkdir(const char *path, mode_t mode)
{
    FRESULT r;
    (void) mode;
    char p[64];
    size_t n = strlen(path);
    if (!mount_card()) { errno = EIO; return -1; }
    if (n >= sizeof(p)) { errno = ENAMETOOLONG; return -1; }
    memcpy(p, path, n + 1);
    while ((n > 1) && (p[n - 1] == '/')) p[--n] = '\0';      /* "dir/" is "dir" */
    r = f_mkdir(p);
    if (r == FR_EXIST) { errno = EEXIST; return -1; }
    return (r == FR_OK) ? 0 : -1;
}
/* rename() itself: newlib's is link() then unlink(), and its link() is the
 * simulator's system call (an ecall); a save is written to a temporary file
 * renamed over the old one */
int rename(const char *old, const char *new)
{
    if (!mount_card()) { errno = EIO; return -1; }
    (void) f_unlink(new);                                 /* rename() replaces the target */
    if (f_rename(old, new) != FR_OK) { errno = EACCES; return -1; }
    return 0;
}
int _link(const char *old, const char *new) { (void) old; (void) new; errno = EMLINK; return -1; }   /* FAT has no links */
/* time(): the machine timer's seconds since power-up (the engine seeds its random
 * numbers with it) */
int _gettimeofday(struct timeval *tv, void *tz)
{
    const uint32_t t = arv_mtime();
    (void) tz;
    tv->tv_sec  = (time_t) (t / BOARD_TIME_HZ);
    tv->tv_usec = 0;
    return 0;
}

/* No real-time clock: files get a fixed time stamp (2026-01-01 00:00) */
DWORD get_fattime(void) { return ((DWORD) (2026 - 1980) << 25) | (1u << 21) | (1u << 16); }

/* stat over FatFs: the root directory always exists */
int _stat(const char *path, struct stat *st)
{
    FILINFO fi;
    char    p[64];
    size_t  n = strlen(path);
    memset(st, 0, sizeof(*st));
    if (n >= sizeof(p)) { errno = ENAMETOOLONG; return -1; }
    memcpy(p, path, n + 1);
    while ((n > 1) && (p[n - 1] == '/')) p[--n] = '\0';      /* "dir/" is "dir" */
    if ((strcmp(p, "/") == 0) || (strcmp(p, ".") == 0)) { st->st_mode = S_IFDIR; return 0; }
    if (!mount_card() || f_stat(p, &fi) != FR_OK) { errno = ENOENT; return -1; }
    st->st_mode = (fi.fattrib & AM_DIR) ? S_IFDIR : S_IFREG;
    st->st_size = (off_t) fi.fsize;
    return 0;
}
