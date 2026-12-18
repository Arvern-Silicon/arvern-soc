//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      demo_quit.c  (Tang Console 138K demos)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Select + Start on a gamepad: back to the boot menu (see demo_quit.h).
//----------------------------------------------------------------------------
#include <stdbool.h>
#include <stdint.h>
#include "demo_quit.h"
#include "tang_board.h"
#include "tang_menu.h"
#include "usb_hid.h"

#define QUIT_BUTTONS (USB_BTN_SELECT | USB_BTN_START)

void demo_quit_poll(void (*finish)(void))
{
    static usb_hid_t usb[2];
    static bool      started, armed;
    uint32_t         b = 0;

    if (!started) {                           // a port the menu enabled keeps its device
        started = true;
        (void) usb_hid_init(&usb[0], BOARD_USB0_BASE);
        (void) usb_hid_init(&usb[1], BOARD_USB1_BASE);
    }
    for (unsigned i = 0; i < 2u; i++) {
        (void) usb_hid_service(&usb[i]);
        if (usb_hid_type(&usb[i]) == USB_HID_GAMEPAD)
            b |= usb_hid_buttons(&usb[i]);
    }
    if ((b & QUIT_BUTTONS) == QUIT_BUTTONS) {
        armed = true;
    } else if (armed && !(b & QUIT_BUTTONS)) {
        armed = false;
        if (finish)
            finish();
        tang_return_to_menu();                // returns only without a menu
    }
}
