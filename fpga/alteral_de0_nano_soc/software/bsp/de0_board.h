/*----------------------------------------------------------------------------
 *          _    _           Family:    aRVern System IPs
 *         / \__/ \          File:      de0_board.h
 *        /   /\   \         --------------------------------------------
 *    ===/   /=========      Copyright: (c) 2026, aRVern-dev
 *      /   / RV \   \       Contact:   arvernsilicon@gmail.com
 *     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * Full license text is available in the LICENSE file at the repository root.
 *----------------------------------------------------------------------------
 * DE0-Nano-SoC example SoC: memory map, clocks and interrupt wiring
 * (rtl/verilog/ahb_decoder.v, ahb_bus_system.v, arvern_fpga.v).
 *----------------------------------------------------------------------------*/
#ifndef DE0_BOARD_H
#define DE0_BOARD_H

/* Clocks */
#define BOARD_HCLK_HZ         50000000u     /* core and bus clock                 */
#define BOARD_MTIME_HZ        5000000u      /* ACLINT mtime tick (clk_lf)         */

/* Timebase handed to the ACLINT driver: the board-level simulation runs the
 * firmware's delays 500 times faster */
#ifdef SIMULATION
#define BOARD_TIME_HZ         (BOARD_MTIME_HZ / 500u)
#else
#define BOARD_TIME_HZ         BOARD_MTIME_HZ
#endif

/* Memory map */
#define BOARD_ROM_BASE        0x20000000u   /* program memory, 48 KB, executable  */
#define BOARD_SRAM_BASE       0x80000000u   /* data SRAM, 48 KB                   */
#define BOARD_VRAM_BASE       0x82000000u   /* Belenos VRAM window, 160 KB        */
#define BOARD_VRAM_WORDS      40960u        /* two 320 x 240 frames + 10 KB spare */
#define BOARD_ACLINT_BASE     0x02000000u   /* ACLINT: MSWI, MTIMER, SSWI         */
#define BOARD_PLIC_BASE       0x0C000000u   /* PLIC, 4 MB window                  */
#define BOARD_LKS_BASE        0x10040000u   /* LEDs / keys / switches             */
#define BOARD_BLNS_BASE       0x10050000u   /* Belenos register port              */
#define BOARD_GPIO_BASE       0x10041000u   /* GPIO, pins on GPIO_1[25:0]         */
#define BOARD_GPIO_NR         26u           /* GPIO_NR                            */
#define BOARD_GPIO_ARD_BASE   0x10042000u   /* GPIO, pins on ARDUINO_IO[15:0]     */
#define BOARD_GPIO_ARD_NR     16u           /* GPIO_NR: D0-D13, SDA (14), SCL (15) */
#define BOARD_TOUCH_SPI_BASE  0x10043000u   /* SPI, LT24 touch ADC (AD7843)       */
#define BOARD_TOUCH_GPIO_BASE 0x10044000u   /* GPIO, LT24 touch lines             */
#define BOARD_TOUCH_GPIO_NR   2u            /* GPIO_NR                            */
#define BOARD_TOUCH_PIN_PENIRQ 0u           /* touch GPIO pin: ADC_PENIRQ_N       */
#define BOARD_TOUCH_PIN_BUSY  1u            /* touch GPIO pin: ADC_BUSY           */
#define BOARD_ARD_I2C_BASE    0x10045000u   /* I2C, Arduino GPIO function 0       */
#define BOARD_ARD_SPI_BASE    0x10046000u   /* SPI, Arduino GPIO function 1       */

/* Arduino GPIO alternate functions (ALT_EN, ALT_SEL0 = function number):
 * function 0 is the I2C, SDA on D2 or SDA (pin 14), SCL on D3 or SCL (pin 15);
 * function 1 the SPI, D10 CS_N, D11 MOSI, D12 MISO, D13 SCK. A function on
 * any other pin leaves the pin undriven. */
#define BOARD_ARD_ALT_I2C       0u
#define BOARD_ARD_ALT_SPI       1u
#define BOARD_ARD_I2C_PINS_D2D3 0x000Cu     /* SDA D2, SCL D3                     */
#define BOARD_ARD_I2C_PINS_SDASCL 0xC000u   /* SDA pin 14, SCL pin 15             */
#define BOARD_ARD_SPI_PINS      0x3C00u     /* D10-D13                            */

/* Air-quality sensors on the Arduino header (the sensor shield of
 * apps/air_quality): Arduino GPIO pins, either bit-banged (apb_gpio_i2c /
 * _spi / _ow) or handed to the I2C and SPI above; pull-ups on the breakouts
 * or the shield */
#define BOARD_SENS_PIN_SDA      2u          /* D2:  I2C SDA, PCF8523 and BME688   */
#define BOARD_SENS_PIN_SCL      3u          /* D3:  I2C SCL                       */
#define BOARD_SENS_PIN_RTC_CLK  9u          /* D9:  PCF8523 INT1/CLKOUT, 1 Hz     */
#define BOARD_SENS_PIN_FRAM_CS  10u         /* D10: FRAM CS_N                     */
#define BOARD_SENS_PIN_FRAM_MOSI 11u        /* D11: FRAM SI                       */
#define BOARD_SENS_PIN_FRAM_MISO 12u        /* D12: FRAM SO                       */
#define BOARD_SENS_PIN_FRAM_SCK 13u         /* D13: FRAM SCK                      */
#define BOARD_SENS_PIN_OW       15u         /* SCL: DS18B20 DQ                    */

/* Platform interrupts (irq_platform_i[n] -> mip[16+n], mcause 16+n) */
#define BOARD_IRQ_BELENOS     16u           /* Belenos irq_o                      */

/* PLIC (NUM_SOURCES 49, NUM_HARTS 1, SU_MODE_EN 0, PRIO_BITS 3): context 0
 * drives mip.MEIP (mcause 11); the core has no S-mode, so no S context. KEY
 * and SW reach the hart only through the PLIC; 29-31 are the touch panel,
 * 32-47 the Arduino GPIO, 48-49 the Arduino I2C and SPI. */
#define BOARD_PLIC_SOURCES      49u
#define BOARD_PLIC_HARTS        1u
#define BOARD_PLIC_PRIO_BITS    3u
#define BOARD_PLIC_SU_MODE      0
#define BOARD_PLIC_SRC_GPIO(n)  (1u + (n))  /* GPIO pin n, n = 0..25              */
#define BOARD_PLIC_SRC_KEY      27u         /* KEY edge (apb_led_key_sw)          */
#define BOARD_PLIC_SRC_SW       28u         /* SW edge  (apb_led_key_sw)          */
#define BOARD_PLIC_SRC_TOUCH_SPI 29u        /* touch SPI (apb_spi irq_o)          */
#define BOARD_PLIC_SRC_TOUCH_PEN 30u        /* touch GPIO pin 0: PENIRQ_N         */
#define BOARD_PLIC_SRC_TOUCH_BUSY 31u       /* touch GPIO pin 1: BUSY             */
#define BOARD_PLIC_SRC_GPIO_ARD(n) (32u + (n)) /* Arduino GPIO pin n, n = 0..15    */
#define BOARD_PLIC_SRC_RTC_1HZ  BOARD_PLIC_SRC_GPIO_ARD(BOARD_SENS_PIN_RTC_CLK)
#define BOARD_PLIC_SRC_ARD_I2C  48u         /* Arduino I2C (apb_i2c irq_o)        */
#define BOARD_PLIC_SRC_ARD_SPI  49u         /* Arduino SPI (apb_spi irq_o)        */

#endif /* DE0_BOARD_H */
