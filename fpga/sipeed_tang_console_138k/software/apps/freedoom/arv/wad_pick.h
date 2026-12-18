/*----------------------------------------------------------------------------
 * The game picker's portable part (wad_pick.c): the IWADs of a folder, their
 * names and order, and the picker's frame drawn from the chosen WAD itself.
 *----------------------------------------------------------------------------*/
#ifndef WAD_PICK_H
#define WAD_PICK_H

#include <stdint.h>

#define PICK_MAX 16
#define PICK_W   320
#define PICK_H   200

typedef struct {
    char file[13];                       /* the file, 8.3 ("FDOOM1.WAD")          */
    char base[9];                        /* its name without extension: the game's data folder */
    char title[32];                      /* shown, upper case (the WAD's font has no lower case) */
    int  order;
} pick_wad_t;

/* The file added to the list when it is an IWAD (by its header); the new count */
int  pick_add(pick_wad_t *list, int n, const char *file);
/* The list in its shown order: id's games, then the Freedoom phases, then the others by name */
void pick_sort(pick_wad_t *list, int n);
/* The picker's frame for list[i] of n (8-bit, PICK_W x PICK_H) and its palette
 * (256 RGB triples): the WAD's TITLEPIC, a band with its name in the WAD's
 * small font, arrows when there is a choice; 0 when the WAD could be read */
int  pick_render(const pick_wad_t *list, int i, int n, uint8_t *frame, uint8_t *rgb);

#endif
