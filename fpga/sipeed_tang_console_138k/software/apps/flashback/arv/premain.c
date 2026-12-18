/*----------------------------------------------------------------------------
 *          _    _           Family:    aRVern System IPs
 *         / \__/ \          File:      premain.c (flashback)
 *        /   /\   \         --------------------------------------------
 *    ===/   /=========      Copyright: (c) 2026, aRVern-dev
 *      /   / RV \   \       Contact:   arvernsilicon@gmail.com
 *     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * Full license text is available in the LICENSE file at the repository root.
 *----------------------------------------------------------------------------
 * What runs between startup.S and the engine's main: the board up, the C++
 * constructors (.init_array), then the program's folder made the current
 * one. The engine reads its data from DATA/ and writes its saved games to
 * the current folder, both relative paths.
 *
 * The program's folder is the first line of /APPS/LAST.TXT, where the boot
 * menu writes the folder of the program it starts ("FLASHBCK", or
 * "FOLDER/NAME" in a folder of programs), when it holds DATA/LEVEL1.MAP;
 * else /APPS/FLASHBCK.
 *----------------------------------------------------------------------------*/
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define APP_DIR "/APPS/FLASHBCK"

void fb_board_start(void);                      /* systemstub_tang.cpp */
int  arv_chdir(const char *path);               /* syscalls.c */

extern void (*__init_array_start[])(void);      /* link.ld */
extern void (*__init_array_end[])(void);

static char app_dir[48];

static int has_data(void)
{
    struct stat st;
    return stat("DATA/LEVEL1.MAP", &st) == 0;
}

static void chdir_app(void)
{
    FILE *f = fopen("/APPS/LAST.TXT", "r");
    strcpy(app_dir, "/APPS/");
    if (f) {
        if (fgets(app_dir + 6, (int) sizeof(app_dir) - 6, f))
            app_dir[6 + strcspn(app_dir + 6, "\r\n")] = '\0';
        fclose(f);
    }
    if (app_dir[6] && arv_chdir(app_dir) == 0 && has_data())
        return;
    strcpy(app_dir, APP_DIR);
    if (arv_chdir(app_dir) != 0 || !has_data())
        printf("flashback: no %s/DATA/LEVEL1.MAP (the game's files)\n", APP_DIR);
}

void arv_premain(void)
{
    fb_board_start();
    for (void (**c)(void) = __init_array_start; c < __init_array_end; c++)
        (*c)();
    chdir_app();
    printf("flashback: %s\n", app_dir);
}
