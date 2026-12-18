//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      sdlink.h  (Tang Console 138K boot menu)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The SD card over the debugger in the boot menu: the session (a panel on
// the screen, the menu's inputs ignored) around the shared server
// (../../lib/sdlink/sdlink_srv.h, the protocol).
//----------------------------------------------------------------------------
#ifndef SDLINK_H
#define SDLINK_H

#include <stdbool.h>
#include "sdlink_srv.h"

void sdlink_init(void);
// Once a poll: true when a session began (it runs until it ends, the
// display and the inputs to the session); the caller then reads the card
// again and redraws
bool sdlink_poll(void);

#endif // SDLINK_H
