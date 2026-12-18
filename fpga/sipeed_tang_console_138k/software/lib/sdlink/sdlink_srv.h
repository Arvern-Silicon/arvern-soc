//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sdlink_srv.h  (Tang Console 138K)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The SD card over the debugger: a host (boot_menu/tools/sdlink.py, through
// a J-Link) reads and writes the card's files with the program's FatFs,
// through a mailbox at a fixed address (the SDRAM's uncached alias), while
// the core runs. The boot menu and the boot loader serve it.
//
// The host fills the arguments, then increments seq; the program runs the
// command, sets status and the results, then copies seq into done. Data
// goes through buf (SDLINK_BUF, SDLINK_BUF_SIZE bytes, at the top of the
// SDRAM, uncached as the mailbox: the debugger's writes bypass the D-cache's
// lines, its reads see the program's). Paths are absolute, 8.3 names.
//
//   HELLO              a session starts (the card mounted); the boot menu
//                      shows a panel and ignores its inputs until BYE, or
//                      SDLINK_IDLE_MS without a command
//   LIST   path        buf: one line per entry, "D NAME\n" or "F <size> NAME\n";
//                      length: its bytes
//   STAT   path        result: the size; status FR_NO_FILE without it
//   READ   path, offset, length    buf: the bytes; length: how many were read
//   WRITE  path, offset, length    from buf; offset 0 creates or truncates
//   MKDIR  path
//   RENAME path, path2 (path2 is replaced if it exists)
//   DELETE path        a file or an empty folder
//   CRC    path        result: the file's CRC-32 (that of zlib)
//   BYE                the session ends: the program reads the card again
//
// status: a FatFs FRESULT (0 = FR_OK), or SDLINK_ERR_* for the others.
//
// The server: sdlink_pending once a poll, then sdlink_run and sdlink_answer
// for a command, or sdlink_answer alone to refuse it.
//----------------------------------------------------------------------------
#ifndef SDLINK_SRV_H
#define SDLINK_SRV_H

#include <stdint.h>

#define SDLINK_MAILBOX   0x51FFFE00u                // the last 512 bytes of the SDRAM, uncached alias
#define SDLINK_BUF       0x51FF0000u
#define SDLINK_BUF_SIZE  0xFE00u                    // up to the mailbox
#define SDLINK_MAGIC     0x4B4C4453u                // "SDLK"
#define SDLINK_IDLE_MS   10000u
#define SDLINK_PATH      120u

enum { SDLINK_HELLO = 1, SDLINK_LIST, SDLINK_STAT, SDLINK_READ, SDLINK_WRITE, SDLINK_MKDIR,
       SDLINK_RENAME, SDLINK_DELETE, SDLINK_CRC, SDLINK_BYE };
#define SDLINK_ERR_CMD   100u                       // unknown command
#define SDLINK_ERR_SIZE  101u                       // a length over the buffer
#define SDLINK_ERR_CARD  102u                       // no card mounted

typedef struct {
    volatile uint32_t magic;                        // SDLINK_MAGIC once the program serves
    volatile uint32_t version;                      // 3
    volatile uint32_t buf, buf_size;                // the data buffer
    volatile uint32_t seq;                          // host: incremented with each command
    volatile uint32_t done;                         // program: seq once the command is done
    volatile uint32_t cmd;
    volatile uint32_t status;
    volatile uint32_t offset;
    volatile uint32_t length;
    volatile uint32_t result;
    volatile uint32_t alive;                        // program: counts its polls (version 2)
    volatile uint32_t total;                        // host: the size of the file being written, 0: unknown (version 3)
    volatile uint32_t reserved[3];
    char              path[SDLINK_PATH];
    char              path2[SDLINK_PATH];
} sdlink_box_t;

#define SDLINK_BOX       ((sdlink_box_t *) SDLINK_MAILBOX)

// What the WRITE commands wrote: files created (offset 0), bytes
typedef struct {
    uint32_t files, bytes;
} sdlink_count_t;

extern sdlink_count_t sdlink_count;

// The mailbox announced (the host may already wait: a command it posted
// before stays pending)
void     sdlink_srv_init(void);
// Once a poll: the command waiting (0: none); the host sees the program serve
uint32_t sdlink_pending(void);
// The waiting command run on FatFs (HELLO mounts the card); its status
uint32_t sdlink_run(void);
// The command answered with that status
void     sdlink_answer(uint32_t status);

#endif // SDLINK_SRV_H
