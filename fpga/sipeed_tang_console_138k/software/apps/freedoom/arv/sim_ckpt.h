/*----------------------------------------------------------------------------
 * The simulation's control block (SIMULATION builds): arv_sim, in the scratch
 * SRAM (link.ld .sram_sim), written by the bench (sim/rtl_sim bench
 * sim_ckpt.v), never initialised by startup.S.
 *
 *   cfg   the run's settings, valid when cfg.magic = SIM_CFG_MAGIC:
 *           ff_tic    game tics run without drawing (a fast-forward through
 *                     the demo: drawing does not change the game's state)
 *           ckpt_tic  the game tic a checkpoint is saved at (0: none)
 *           dfeat     the D-cache FEAT register (SIM_KEEP: startup.S's)
 *           ifeat     the I-cache FEAT register (SIM_KEEP: as it resets)
 *           dctrl     the D-cache CTRL register (SIM_KEEP: startup.S's EN)
 *   ckpt  a checkpoint's saved state; ckpt.magic0/1 = CKPT_MAGIC0/1 in a
 *         restored memory image make startup.S resume it
 *
 * A checkpoint: the frame copy finished, the interrupts off, the registers a
 * call preserves saved (arv_ckpt_save, startup.S), the D-cache cleaned, then
 * cmd = SIM_CMD_SAVE: the bench writes every memory to files and stops. A
 * restore: the bench loads them, the SoC starts from its reset, startup.S
 * finds the magic and arv_ckpt_resume sets the hardware up again
 * (arv_ckpt_rehw, dg_tang.c) and returns into the saved program.
 *----------------------------------------------------------------------------*/
#ifndef SIM_CKPT_H
#define SIM_CKPT_H

#define SIM_CFG_MAGIC  0x53494D43     /* "SIMC" */
#define CKPT_MAGIC0    0x434B5054     /* "CKPT" */
#define CKPT_MAGIC1    0x52455355     /* "RESU" */
#define SIM_CMD_SAVE   0x5341CE01
#define SIM_KEEP       0xFFFFFFFF
#define CKPT_OFS       64             /* byte offset of ckpt in arv_sim */

#ifndef __ASSEMBLER__
#include <stdint.h>

typedef struct {
    uint32_t magic;
    uint32_t ff_tic;
    uint32_t ckpt_tic;
    uint32_t dfeat;
    uint32_t ifeat;
    uint32_t dctrl;
    uint32_t rsvd[9];
    uint32_t cmd;                     /* the bench's mailbox (word 15) */
} arv_sim_cfg_t;

typedef struct {
    uint32_t magic0, magic1;
    uint32_t ra, sp, gp, tp;
    uint32_t s[12];
    uint32_t mstatus, mie, mtvec, mscratch;
    uint32_t mtime_lo, mtime_hi;
} arv_ckpt_t;

typedef struct {
    arv_sim_cfg_t cfg;
    arv_ckpt_t    ckpt;
} arv_sim_t;

_Static_assert(sizeof(arv_sim_cfg_t) == CKPT_OFS, "arv_sim_t layout (startup.S, sim_ckpt.v)");
_Static_assert(sizeof(arv_ckpt_t) == 96, "arv_ckpt_t layout (startup.S)");

extern volatile arv_sim_t arv_sim;
int arv_ckpt_save(volatile arv_ckpt_t *c);
#endif

#endif
