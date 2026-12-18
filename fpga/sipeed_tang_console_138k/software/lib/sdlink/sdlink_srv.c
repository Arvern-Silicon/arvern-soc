//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sdlink_srv.c  (Tang Console 138K)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The SD card over the debugger (see sdlink_srv.h): the mailbox and the
// commands on FatFs.
//----------------------------------------------------------------------------
#include <stdint.h>
#include "ff.h"
#include "sdlink_srv.h"

#define BOX          SDLINK_BOX
#define BUF          ((uint8_t *) SDLINK_BUF)

sdlink_count_t  sdlink_count;
static FATFS    fs;

void sdlink_srv_init(void)
{
    BOX->version  = 3u;
    BOX->total    = 0u;
    BOX->buf      = SDLINK_BUF;
    BOX->buf_size = SDLINK_BUF_SIZE;
    BOX->done     = BOX->seq;
    BOX->magic    = SDLINK_MAGIC;
}

uint32_t sdlink_pending(void)
{
    sdlink_box_t *const b = BOX;
    if (b->magic != SDLINK_MAGIC)
        sdlink_srv_init();
    b->alive++;
    return (b->seq != b->done) ? b->cmd : 0u;
}

void sdlink_answer(uint32_t status)
{
    BOX->status = status;
    BOX->done   = BOX->seq;
}

static uint32_t crc32_file(FIL *f, FRESULT *fr)
{
    uint32_t c = 0xFFFFFFFFu;
    UINT     n;
    do {
        if ((*fr = f_read(f, BUF, SDLINK_BUF_SIZE, &n)) != FR_OK)
            return 0u;
        for (UINT i = 0; i < n; i++) {
            c ^= BUF[i];
            for (unsigned k = 0; k < 8u; k++)
                c = (c >> 1) ^ (0xEDB88320u & (uint32_t) -(int32_t) (c & 1u));
        }
    } while (n == SDLINK_BUF_SIZE);
    return ~c;
}

static char *put_num(char *d, uint32_t v)
{
    char t[10];
    unsigned n = 0;
    do { t[n++] = (char) ('0' + v % 10u); v /= 10u; } while (v);
    while (n)
        *d++ = t[--n];
    return d;
}

static FRESULT list(const char *path, uint32_t *len)
{
    DIR     d;
    FILINFO fi;
    FRESULT fr;
    char   *p = (char *) BUF, *const end = (char *) BUF + SDLINK_BUF_SIZE - 32u;

    if ((fr = f_opendir(&d, path)) != FR_OK)
        return fr;
    while ((fr = f_readdir(&d, &fi)) == FR_OK && fi.fname[0] && p < end) {
        if (fi.fattrib & AM_DIR) {
            *p++ = 'D';
        } else {
            *p++ = 'F';
            *p++ = ' ';
            p = put_num(p, (uint32_t) fi.fsize);
        }
        *p++ = ' ';
        for (const char *s = fi.fname; *s; s++)
            *p++ = *s;
        *p++ = '\n';
    }
    f_closedir(&d);
    *len = (uint32_t) (p - (char *) BUF);
    return fr;
}

uint32_t sdlink_run(void)
{
    sdlink_box_t *const b = BOX;
    FIL      f;
    FRESULT  fr = FR_OK;
    FILINFO  fi;
    UINT     n = 0;
    uint32_t len = b->length;

    b->path[SDLINK_PATH - 1u]  = '\0';
    b->path2[SDLINK_PATH - 1u] = '\0';
    switch (b->cmd) {
    case SDLINK_HELLO:
        fr = f_mount(&fs, "", 1);
        break;
    case SDLINK_LIST:
        fr = list(b->path, &len);
        b->length = len;
        break;
    case SDLINK_STAT:
        fr = f_stat(b->path, &fi);
        b->result = (fr == FR_OK) ? (uint32_t) fi.fsize : 0u;
        break;
    case SDLINK_READ:
    case SDLINK_WRITE:
        if (len > SDLINK_BUF_SIZE)
            return SDLINK_ERR_SIZE;
        if (b->cmd == SDLINK_READ)
            fr = f_open(&f, b->path, FA_READ);
        else
            fr = f_open(&f, b->path, FA_WRITE | ((b->offset == 0u) ? FA_CREATE_ALWAYS : FA_OPEN_EXISTING));
        if (fr == FR_OK) {
            fr = f_lseek(&f, b->offset);
            if (fr == FR_OK)
                fr = (b->cmd == SDLINK_READ) ? f_read(&f, BUF, len, &n) : f_write(&f, BUF, len, &n);
            const FRESULT fc = f_close(&f);
            if (fr == FR_OK)
                fr = fc;
        }
        b->length = n;
        if (b->cmd == SDLINK_WRITE && fr == FR_OK && n == len) {
            sdlink_count.bytes += n;
            if (b->offset == 0u)
                sdlink_count.files++;
        }
        break;
    case SDLINK_MKDIR:
        fr = f_mkdir(b->path);
        break;
    case SDLINK_RENAME:
        (void) f_unlink(b->path2);
        fr = f_rename(b->path, b->path2);
        break;
    case SDLINK_DELETE:
        fr = f_unlink(b->path);
        break;
    case SDLINK_CRC:
        fr = f_open(&f, b->path, FA_READ);
        if (fr == FR_OK) {
            b->result = crc32_file(&f, &fr);
            (void) f_close(&f);
        }
        break;
    case SDLINK_BYE:
        break;
    default:
        return SDLINK_ERR_CMD;
    }
    return (uint32_t) fr;
}
