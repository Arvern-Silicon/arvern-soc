//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (Tang Console 138K BL616: microSD to the FPGA)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The BL616's secondary image (flash 0x40000). The board's debugger firmware
// (flash 0x0) starts it when the board is powered without a PC. It gives the
// microSD slot to the FPGA: TF_SDIO_SEL (BL616 GPIO16, the select of the
// CH445P switch in front of the slot) low; the slot's BL616-side lines
// (GPIO10-15) are left as inputs. Then it idles. The SDK runs board_init()
// before main().
//----------------------------------------------------------------------------
#include "bflb_gpio.h"
#include "board.h"

int main(void)
{
    static const uint8_t sd_pins[] = { GPIO_PIN_10, GPIO_PIN_11, GPIO_PIN_12, GPIO_PIN_13, GPIO_PIN_14, GPIO_PIN_15 };
    struct bflb_device_s *gpio;

    gpio = bflb_device_get_by_name("gpio");
    bflb_gpio_init(gpio, GPIO_PIN_16, GPIO_OUTPUT | GPIO_FLOAT | GPIO_SMT_EN | GPIO_DRV_1);
    bflb_gpio_reset(gpio, GPIO_PIN_16);
    for (unsigned i = 0; i < sizeof(sd_pins); i++)
        bflb_gpio_init(gpio, sd_pins[i], GPIO_INPUT | GPIO_FLOAT | GPIO_SMT_EN);
    printf("sd_to_fpga: microSD slot given to the FPGA\r\n");

    for (;;)
        __asm volatile("wfi");
}
