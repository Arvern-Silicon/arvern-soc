/*----------------------------------------------------------------------------
 * The game picker on the host (../arv/wad_pick.c, as the Tang build draws
 * it): every frame it would show, one PPM file per game.
 *
 *   pick_preview OUTDIR WAD...      (run in the folder of the WADs, 8.3 names)
 *
 * writes OUTDIR/pickN.ppm for the games in their shown order.
 *----------------------------------------------------------------------------*/
#include <stdio.h>
#include <stdint.h>
#include "../arv/wad_pick.h"

int main(int argc, char **argv)
{
    static pick_wad_t list[PICK_MAX];
    static uint8_t    frame[PICK_W * PICK_H], rgb[768];
    int n = 0;
    if (argc < 3) {
        fprintf(stderr, "usage: pick_preview OUTDIR WAD...\n");
        return 1;
    }
    for (int i = 2; i < argc; i++)
        n = pick_add(list, n, argv[i]);
    pick_sort(list, n);
    for (int i = 0; i < n; i++) {
        char path[4096];
        if (pick_render(list, i, n, frame, rgb)) {
            fprintf(stderr, "pick_preview: cannot read %s\n", list[i].file);
            continue;
        }
        snprintf(path, sizeof(path), "%s/pick%d.ppm", argv[1], i);
        FILE *f = fopen(path, "wb");
        if (!f)
            return 1;
        fprintf(f, "P6\n%d %d\n255\n", PICK_W, PICK_H);
        for (int k = 0; k < PICK_W * PICK_H; k++)
            fwrite(&rgb[3 * frame[k]], 1, 3, f);
        fclose(f);
        printf("%d %-12s %s\n", i, list[i].file, list[i].title);
    }
    return 0;
}
