/*----------------------------------------------------------------------------
 * The game picker's portable part: which files of the program's folder are
 * IWADs, what they are called, in which order they are shown, and the
 * picker's frame, drawn from the WAD itself:
 *
 *   picture   its TITLEPIC (a patch: columns of posts) in its PLAYPAL's first
 *             palette, as the game shows it
 *   band      the bottom 22 lines in the palette's darkest colour, the game's
 *             name and "PRESS A TO PLAY, B FOR THE MENU" in the WAD's small font (STCFN033 to
 *             STCFN095: '!' to '_', upper case only), "<" and ">" when there
 *             is more than one game
 *
 * A lump the WAD lacks is left out (no picture: the dark colour; no font: no
 * text). Files are read with stdio and closed again; the platform layer
 * (dg_tang.c on the Tang, ../host/pick_preview.c on the host) lists the
 * folder, shows the frame and reads the gamepad.
 *----------------------------------------------------------------------------*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "wad_pick.h"

static const struct { const char *file, *title; } known[] = {
    { "DOOM1.WAD",    "DOOM SHAREWARE" },
    { "DOOM.WAD",     "DOOM" },                       /* THE ULTIMATE DOOM with episode 4 */
    { "DOOM2.WAD",    "DOOM II" },
    { "TNT.WAD",      "FINAL DOOM: TNT EVILUTION" },
    { "PLUTONIA.WAD", "FINAL DOOM: PLUTONIA" },
    { "FDOOM1.WAD",   "FREEDOOM: PHASE 1" },
    { "FDOOM2.WAD",   "FREEDOOM: PHASE 2" },
    { "FREEDM.WAD",   "FREEDM" },
};
#define NKNOWN ((int) (sizeof(known) / sizeof(known[0])))

typedef struct { uint32_t pos, size; char name[9]; } lump_t;

static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24); }
static int16_t  le16(const uint8_t *p) { return (int16_t) (p[0] | (p[1] << 8)); }

/* The WAD's directory (NULL: not a WAD of that kind) */
static lump_t *wad_dir(FILE *f, int iwad_only, uint32_t *n)
{
    uint8_t h[12];
    if (fread(h, 1, 12, f) != 12 || memcmp(h + 1, "WAD", 3) || (h[0] != 'I' && (iwad_only || h[0] != 'P')))
        return NULL;
    *n = le32(h + 4);
    if (*n == 0 || *n > 65536u || fseek(f, (long) le32(h + 8), SEEK_SET))
        return NULL;
    lump_t  *l = calloc(*n, sizeof(lump_t));
    uint8_t  e[16];
    for (uint32_t i = 0; l && i < *n; i++) {
        if (fread(e, 1, 16, f) != 16) {
            free(l);
            return NULL;
        }
        l[i].pos  = le32(e);
        l[i].size = le32(e + 4);
        memcpy(l[i].name, e + 8, 8);
    }
    return l;
}

static const lump_t *find(const lump_t *l, uint32_t n, const char *name)
{
    for (uint32_t i = n; i-- > 0;)
        if (!strncasecmp(l[i].name, name, 8))
            return &l[i];
    return NULL;
}

/* A lump's data (malloc'd, NULL when absent) */
static uint8_t *load(FILE *f, const lump_t *l, uint32_t n, const char *name, uint32_t *size)
{
    const lump_t *e = find(l, n, name);
    uint8_t      *d;
    if (!e || !e->size || fseek(f, (long) e->pos, SEEK_SET) || !(d = malloc(e->size)))
        return NULL;
    if (fread(d, 1, e->size, f) != e->size) {
        free(d);
        return NULL;
    }
    if (size)
        *size = e->size;
    return d;
}

int pick_add(pick_wad_t *list, int n, const char *file)
{
    const size_t len = strlen(file);
    if (n >= PICK_MAX || len < 5 || len > 12 || strcasecmp(file + len - 4, ".WAD"))
        return n;
    FILE    *f = fopen(file, "rb");
    uint32_t nl;
    lump_t  *l = f ? wad_dir(f, 1, &nl) : NULL;
    if (!l) {
        if (f)
            fclose(f);
        return n;
    }
    pick_wad_t *w = &list[n];
    memset(w, 0, sizeof(*w));
    for (size_t i = 0; i < len; i++)
        w->file[i] = (char) ((file[i] >= 'a' && file[i] <= 'z') ? file[i] - 32 : file[i]);
    memcpy(w->base, w->file, len - 4);
    w->order = NKNOWN;
    snprintf(w->title, sizeof(w->title), "%s", w->base);
    for (int k = 0; k < NKNOWN; k++)
        if (!strcmp(w->file, known[k].file)) {
            w->order = k;
            snprintf(w->title, sizeof(w->title), "%s", known[k].title);
        }
    if (!strcmp(w->file, "DOOM.WAD") && find(l, nl, "E4M1"))
        snprintf(w->title, sizeof(w->title), "THE ULTIMATE DOOM");
    free(l);
    fclose(f);
    return n + 1;
}

void pick_sort(pick_wad_t *list, int n)
{
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0; j--) {
            pick_wad_t *a = &list[j - 1], *b = &list[j];
            if (a->order < b->order || (a->order == b->order && strcmp(a->file, b->file) <= 0))
                break;
            pick_wad_t t = *a;
            *a = *b;
            *b = t;
        }
}

/* A patch drawn with its offsets from (x, y), clipped to the frame */
static void patch(uint8_t *frame, const uint8_t *p, uint32_t size, int x, int y)
{
    if (size < 8)
        return;
    const int w = le16(p), h = le16(p + 2);
    x -= le16(p + 4);
    y -= le16(p + 6);
    if (w <= 0 || h <= 0 || 8u + 4u * (uint32_t) w > size)
        return;
    for (int c = 0; c < w; c++) {
        uint32_t o = le32(p + 8 + 4 * c);
        const int px = x + c;
        while (o + 3 < size && p[o] != 0xFF) {
            const int top = p[o], len = p[o + 1];
            if (o + 4u + (uint32_t) len > size)
                break;
            for (int k = 0; k < len; k++) {
                const int py = y + top + k;
                if (px >= 0 && px < PICK_W && py >= 0 && py < PICK_H)
                    frame[py * PICK_W + px] = p[o + 3 + k];
            }
            o += 4u + (uint32_t) len;
        }
    }
}

/* The small font: a patch per character '!' to '_' (NULL entries: absent) */
typedef struct { uint8_t *ch[63]; uint32_t size[63]; } font_t;

static int text_width(const font_t *ft, const char *s)
{
    int w = 0;
    for (; *s; s++) {
        const int c = (*s >= 'a' && *s <= 'z') ? *s - 32 : *s;
        if (c >= '!' && c <= '_' && ft->ch[c - '!'])
            w += le16(ft->ch[c - '!']);
        else
            w += 4;
    }
    return w;
}

static void text(uint8_t *frame, const font_t *ft, const char *s, int x, int y)
{
    for (; *s; s++) {
        const int c = (*s >= 'a' && *s <= 'z') ? *s - 32 : *s;
        if (c >= '!' && c <= '_' && ft->ch[c - '!']) {
            patch(frame, ft->ch[c - '!'], ft->size[c - '!'], x, y);
            x += le16(ft->ch[c - '!']);
        } else {
            x += 4;
        }
    }
}

int pick_render(const pick_wad_t *list, int i, int n, uint8_t *frame, uint8_t *rgb)
{
    const pick_wad_t *w = &list[i];
    FILE    *f = fopen(w->file, "rb");
    uint32_t nl, size;
    lump_t  *l = f ? wad_dir(f, 0, &nl) : NULL;
    if (!l) {
        if (f)
            fclose(f);
        return -1;
    }
    /* the palette, its darkest colour */
    uint8_t *pal = load(f, l, nl, "PLAYPAL", &size);
    if (pal && size >= 768)
        memcpy(rgb, pal, 768);
    else
        for (int k = 0; k < 256; k++)
            rgb[3 * k] = rgb[3 * k + 1] = rgb[3 * k + 2] = (uint8_t) k;
    free(pal);
    int dark = 0, lum = 1 << 30;
    for (int k = 0; k < 256; k++) {
        const int y = 3 * rgb[3 * k] + 6 * rgb[3 * k + 1] + rgb[3 * k + 2];
        if (y < lum) { lum = y; dark = k; }
    }
    memset(frame, dark, PICK_W * PICK_H);
    uint8_t *title = load(f, l, nl, "TITLEPIC", &size);
    if (title)
        patch(frame, title, size, 0, 0);
    free(title);
    /* the band and its text */
    memset(frame + (PICK_H - 22) * PICK_W, dark, 22 * PICK_W);
    font_t ft;
    char   name[9];
    for (int c = 0; c < 63; c++) {
        snprintf(name, sizeof(name), "STCFN%03d", '!' + c);
        ft.ch[c] = load(f, l, nl, name, &ft.size[c]);
    }
    const char *hint = "PRESS A TO PLAY, B FOR THE MENU";
    text(frame, &ft, w->title, (PICK_W - text_width(&ft, w->title)) / 2, PICK_H - 20);
    text(frame, &ft, hint, (PICK_W - text_width(&ft, hint)) / 2, PICK_H - 10);
    if (n > 1) {
        text(frame, &ft, "<", 8, PICK_H - 15);
        text(frame, &ft, ">", PICK_W - 8 - text_width(&ft, ">"), PICK_H - 15);
    }
    for (int c = 0; c < 63; c++)
        free(ft.ch[c]);
    free(l);
    fclose(f);
    return 0;
}
