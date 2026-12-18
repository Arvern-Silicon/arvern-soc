# demo_kit — the Tang demos' shared layer

The code shared by the Tang Console demos and the boot menu: the display
set-up on Belenos (panel or HDMI), frames and palettes, the scene runner, the
HDMI link watch and the music.

## Display, frames, scenes

`demo_init()` sets up Belenos for the build's display: the RGB panel, or
HDMI at 720 × 480p. For HDMI it reads the monitor's EDID over DDC to get its
aspect ratio, and sends the AVI, audio and SPD InfoFrames. A frame is
`SCR_W` × `SCR_H` at 8 bpp, and the VRAM holds two. `pal[]` is the working
palette: `pal_show()` loads it into the LUT bank the display is not using and
swaps the banks at the next frame start. `demo_run()` runs a list of scenes in
a loop; a scene calls `scene_frame()` once per frame, which skips to the next
scene when `KEY1` is pressed.
[`demo_kit.h`](demo_kit.h) has the rest (load meter, trace marker). The kit
also reads the switch inputs of `apb_board_io`: switch 0 holds the scene,
switch 2 writes the eight-step load bar to the LED register. The Tang has no
switches (`arvern_fpga.v` ties those inputs to 0), so no scene is held, and the
load bar shows only in a demo that sets `demo_meter_leds`, on the Tang's two
LEDs (its low two bits).

## Back to the boot menu

A demo that links [`demo_quit.c`](demo_quit.c) (with the `apb_usb_host`
driver and its HID decoder) returns to the boot menu when Select and Start
are held together on a USB gamepad and then released. The frame wait polls
the gamepads, waits for the GPU to finish, then returns to the menu
([`../../bsp/tang_menu.h`](../../bsp/tang_menu.h)). The boot menu uses the kit
without `demo_quit.c`: `demo_kit.c` has a default that does nothing. A demo without the kit calls `demo_quit_poll()` from its own loop
([`demo_quit.h`](demo_quit.h)). The simulation builds do not poll.

## The HDMI link

A monitor may accept only a link that starts after the monitor is ready, so
the frame wait watches the hot-plug line and restarts the link (off for 1 s,
then on) in three cases:

- **The line comes back** after 1 s low and stays up for 0.5 s. A return
  within 5 s of a restart is ignored: a TV may drop the line while it locks.
- **The line stays low with the link on.** A monitor that selects this input
  while the link already runs may hold the line low and wait; a monitor on
  another input also holds it low. Every 2 s the link is turned off for at
  most 0.2 s: a monitor that is present raises the line at once, which
  restarts the link. There is no probe within 10 s of a restart, because a
  monitor waking from standby holds the line low during that time.
- **`KEY1` is held for 1 s.** With the line low, this also stops the probes
  until the line changes, for a display that shows the picture with the line
  low.

Nothing happens while the line is up. The watch polls the sticky
`DPI_IRQ_FLAG.DETECT` flag (no interrupt), so a drop and return between two
frames is still seen. A monitor on another input
or asleep at start-up does not answer the EDID read: the picture then uses
the `BOARD_HDMI_ASPECT` aspect ratio, and the next restart reads the EDID again before the
link comes on. `hdmi_restarts` counts the restarts;
[`../../tools/hdmi_log.py`](../../tools/hdmi_log.py) logs the line, the link
and the watch over a J-Link while a program runs.

## Music

A demo with a [`score.py`](../../apps/demo_effects/score.py) plays music, a
section per scene, on the sound output the boot menu selected (board I/O
`AUDIO_OUT`: HDMI, the onboard speaker or a Pmod I2S2):

- [`music.c`](music.c) is the synthesiser: six channels (pulse with three
  duties, triangle, saw with a detuned octave, sine, noise, a kick drum),
  each note with an attack, a decay to a sustain level and a release,
  optional vibrato, and a shared echo; integer only, 22.04 kHz. A new tune
  at the same tempo takes over on the next beat, at the same place in its
  bar; a tune at another tempo starts after a short fade.
- [`music_i2s.c`](music_i2s.c) streams it through the I2S controller from the
  controller's `TX_LOW` interrupt, sending each sample twice (44.08 kHz, close
  to the 44.1 kHz HDMI audio rate). It installs its own handler in `mtvec`: the
  demos use no other interrupt.
- [`demo_music.c`](demo_music.c) starts it with the first scene and changes
  the tune with each scene (`demo_run` calls `demo_music_scene`; without
  this file a weak default does nothing). The simulation builds are silent.

A score is a Python script: [`tools/tunes.py`](tools/tunes.py) provides instruments,
chords, arpeggios, bass lines, drum patterns and melodies in note names,
and writes the demo's `music_data.h` (the Makefile regenerates it when the
score changes). The demo's `main.c` names its tunes:

```c
#include "music_data.h"
const mus_tune_t *const *const demo_tunes    = music_tunes;
const unsigned                 demo_tunes_nr = sizeof(music_tunes) / sizeof(music_tunes[0]);
```

and its Makefile adds `music.c`, `music_i2s.c`, `demo_music.c` and the
`apb_i2s` and `ahb_plic` drivers. Every tune is a whole number of 16-step bars;
the script reports channels of unequal length.
