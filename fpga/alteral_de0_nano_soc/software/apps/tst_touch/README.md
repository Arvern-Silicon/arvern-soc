# tst_touch — LT24 touch panel test

A check of the LT24's touch panel: its AD7843 ADC on the touch SPI (`0x1004_3000`) and
its pen interrupt `ADC_PENIRQ_N` on pin 0 of the touch GPIO (`0x1004_4000`, PLIC source
30), through the board layer `../../bsp/de0_touch.c` and the touch layer of the
`apb_spi` driver (`arvern-ips/apb_spi/sw/touch`). The simulation build checks the
function against the bench's AD7843 model; the board build is an interactive test.

## Simulation

`sim/rtl_sim/run/run tst_touch` builds the firmware with `-DSIMULATION`; the stimulus
(`sim/rtl_sim/src/tst_touch.v`) drives the panel model. The LEDs show `0x10 | phase`
while the test waits for the stimulus.

| Phase | LEDs | Stimulus | Check |
|---|---|---|---|
| 1 idle | | none | pen up: `ADC_PENIRQ_N` high, no pen interrupt, a read refused |
| 2 touch | `0x11` | touch at X `0x5A3`, Y `0x2C7` | the pen interrupt through the PLIC; the sample is the model's X / Y exactly, and the default map gives its pixels |
| 3 release | `0x12` | pen up | a read refused |
| 4 lift | `0x13` | touch, pen up after four conversions | the read refused: the pen was up once the conversions ended |
| 5 map | | none | the calibration solved from three synthetic targets maps them back to within a pixel |

The LEDs then give the verdict: `0xA5` pass, `0xE0 | phase` failure in that phase (6:
an interrupt from another source). The stimulus also checks that every conversion used
a ratiometric 12-bit control word with the pen interrupt enabled (`0xD0` for X, `0x90`
for Y) and that the chip select ends high and the serial clock low.

## Board

1. Three crosses appear one after the other: touch each one and lift the pen. The
   three raw samples give the calibration; three samples in a line start it again.
2. Each touch then draws a dot under the pen. `KEY1` clears the screen.

The LEDs show `0x10 | n` while cross `n` waits, then the pen (bit 7) and the number of
dots drawn (bits 6:0); `0xE1` if the touch devices do not answer.
