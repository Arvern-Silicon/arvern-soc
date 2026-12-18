//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      demo_quit.h  (Tang Console 138K demos)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Back to the boot menu from a demo (../../bsp/tang_menu.h): Select and Start
// held together on a USB gamepad (either USB-A port). The return comes once
// both are released, so the menu does not take a button still held for a
// press of its own.
//
// demo_quit_poll() polls the gamepads (once a frame is enough); on the
// gesture it calls finish (the program's last GPU work waited for; NULL:
// nothing to finish), then goes back to the menu. demo_kit's frame wait
// calls it in the demos that link demo_quit.c (demo_kit.c has a default that
// does nothing: the boot menu's); a demo without demo_kit calls it from its
// own loop. demo_quit.c needs the apb_usb_host driver and its HID decoder.
//----------------------------------------------------------------------------
#ifndef DEMO_QUIT_H
#define DEMO_QUIT_H

void demo_quit_poll(void (*finish)(void));

#endif // DEMO_QUIT_H
