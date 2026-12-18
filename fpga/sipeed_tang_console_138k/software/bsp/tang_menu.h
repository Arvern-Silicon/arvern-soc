/*----------------------------------------------------------------------------
 *          _    _           Family:    aRVern System IPs
 *         / \__/ \          File:      tang_menu.h
 *        /   /\   \         --------------------------------------------
 *    ===/   /=========      Copyright: (c) 2026, aRVern-dev
 *      /   / RV \   \       Contact:   arvernsilicon@gmail.com
 *     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * Full license text is available in the LICENSE file at the repository root.
 *----------------------------------------------------------------------------
 * Back to the boot menu from a program, without a reset. The menu stays in
 * the last megabyte of the SDRAM while a program runs (../apps/boot_menu);
 * its image starts with its header (magic, size, CRC-32, entry), then "BACK"
 * and its second entry, which starts the menu again straight at its list.
 * The menu's own start-up sets up the display, the sound, the interrupt
 * controller and the gamepads again; the program first finishes what it has
 * running on them (a GPU command list, a sound stream it wants to end
 * cleanly), as before a reset.
 *
 * tang_return_to_menu() turns the interrupts off and jumps; it returns only
 * when there is no menu to go back to (the simulation, a menu without the
 * second entry), with the interrupts off.
 *----------------------------------------------------------------------------*/
#ifndef TANG_MENU_H
#define TANG_MENU_H

#include <stdint.h>

#define TANG_MENU_BASE   0x41F00000u        /* ../apps/boot_menu/link.ld        */
#define TANG_MENU_MAGIC  0x554E4D41u        /* "AMNU"                           */
#define TANG_MENU_BACK   0x4B434142u        /* "BACK", after the 16-byte header */

static inline void tang_return_to_menu(void)
{
    const volatile uint32_t *h = (const volatile uint32_t *) TANG_MENU_BASE;
    __asm__ volatile ("csrci mstatus, 8");
    __asm__ volatile ("csrw mie, x0");
    if (h[0] == TANG_MENU_MAGIC && h[4] == TANG_MENU_BACK &&
        h[5] >= TANG_MENU_BASE + 24u && h[5] < TANG_MENU_BASE + h[1])
        ((void (*)(void)) (uintptr_t) h[5])();
}

#endif
