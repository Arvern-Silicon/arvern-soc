/*----------------------------------------------------------------------------
 *          _    _           Family:    aRVern System IPs
 *         / \__/ \          File:      dirent_fatfs.c (flashback)
 *        /   /\   \         --------------------------------------------
 *    ===/   /=========      Copyright: (c) 2026, aRVern-dev
 *      /   / RV \   \       Contact:   arvernsilicon@gmail.com
 *     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * Full license text is available in the LICENSE file at the repository root.
 *----------------------------------------------------------------------------
 * opendir / readdir / closedir (include/dirent.h) on FatFs, for the engine's
 * file list (fs.cpp). One directory open at a time is enough (the engine
 * walks the data folder depth first, closing each before it returns), but
 * a small pool keeps a nested walk working.
 *----------------------------------------------------------------------------*/
#include <stddef.h>
#include <string.h>
#define DIR FF_DIR                              /* FatFs's own DIR, out of the way */
#include "ff.h"
#undef DIR
#include "dirent.h"

int arv_mount(void);                            /* syscalls.c */

#define NDIRS 4

struct fb_dir {
    FF_DIR        d;
    struct dirent ent;
    int           used;
};

static struct fb_dir dirs[NDIRS];

DIR *opendir(const char *path)
{
    int i;
    if (!arv_mount())
        return NULL;
    for (i = 0; i < NDIRS && dirs[i].used; i++) ;
    if (i == NDIRS || f_opendir(&dirs[i].d, path) != FR_OK)
        return NULL;
    dirs[i].used = 1;
    return &dirs[i];
}

struct dirent *readdir(DIR *dir)
{
    FILINFO fi;
    if (!dir || f_readdir(&dir->d, &fi) != FR_OK || !fi.fname[0])
        return NULL;
    strncpy(dir->ent.d_name, fi.fname, sizeof(dir->ent.d_name) - 1);
    dir->ent.d_name[sizeof(dir->ent.d_name) - 1] = '\0';
    return &dir->ent;
}

int closedir(DIR *dir)
{
    if (!dir)
        return -1;
    f_closedir(&dir->d);
    dir->used = 0;
    return 0;
}
