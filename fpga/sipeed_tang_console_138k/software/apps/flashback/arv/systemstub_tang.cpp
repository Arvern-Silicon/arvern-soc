//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    systemstub_tang.cpp (flashback)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// The engine's platform (REminiscence's SystemStub) on the Tang Console 138K.
//
//   video   Belenos at 8 bpp, 256 x 224, double buffered: the engine's dirty
//           rectangles are copied into VRAM frame B, and each updateScreen
//           applies the palette (the LUT bank not shown) and has the GPU copy
//           frame B to frame A, the one displayed, in the vertical blanking
//           (adaptive present). The DPI scaler fits the frame to the panel or
//           the HDMI picture. The palette is kept as the engine's 6-bit values
//           (getPaletteEntry returns them exactly).
//   input   a USB gamepad on either USB-A port: the d-pad moves, A is Space
//           (action), B Shift (run, gun), X Enter (use the item), Y Backspace
//           (inventory, skip), Start Escape (options); Select + Start, both
//           released, goes back to the boot menu. A flag is set on a press and
//           cleared on a release, as the engine's keyboard events are.
//   time    the ACLINT machine timer, in milliseconds.
//   audio   audio_tang.c: the I2S interrupt calls the engine's mixer.
//
// The engine's name for the factory, SystemStub_SDL_create, is kept: the
// port builds the engine without its SDL stub.
//----------------------------------------------------------------------------
#include <stdint.h>
#include <string.h>
#include "systemstub.h"

extern "C" {
#include "tang_board.h"
#include "led_key_sw.h"
#include "belenos.h"
#include "ahb_aclint.h"
#include "usb_hid.h"
#include "tang_video.h"
#include "tang_menu.h"

void     fb_audio_start(void (*cb)(void *, uint8_t *, int), void *param);
void     fb_audio_stop(void);
void     fb_audio_lock(void);
void     fb_audio_unlock(void);
unsigned fb_audio_rate(void);
}

#define FRAME_W  256
#define FRAME_H  224
#define FRAME_A  0x00000u                       // displayed
#define FRAME_B  0x10000u                       // drawn (copyRect)

extern "C" uint8_t fb_frame_b[];                // frame B in the processor's address map (link.ld)

static blns_t    blns __attribute__((section(".sram_bss")));   // in the SRAM: every GPU call reads it
static aclint_t  aclint;
static lks_t     lks;
static usb_hid_t usb[2];
static bool      present_pending;               // a copy out of frame B still running

extern "C" void arv_tty_write(const void *buf, size_t len)
{
	const char *c = (const char *)buf;
	while (len--)
		lks_tty_putc(&lks, *c++);
}

extern "C" uint32_t arv_mtime(void) { return (uint32_t)aclint_mtime_read(&aclint); }

// Board start-up, before the engine's main (startup.S, arv_premain)
extern "C" void fb_board_start(void)
{
	const aclint_config_t tcfg = { BOARD_ACLINT_BASE, 1u, true, BOARD_TIME_HZ };
	tang_video_t vid;
	memset(&vid, 0, sizeof(vid));
	vid.w = FRAME_W;
	vid.h = FRAME_H;
	vid.bpp = BLNS_BPP_8;
	vid.frame = FRAME_A;
	vid.picture_x100 = 133u;                    // 4:3, as the game was drawn
	lks_init(&lks, BOARD_LKS_BASE);
	usb_hid_init(&usb[0], BOARD_USB0_BASE);
	usb_hid_init(&usb[1], BOARD_USB1_BASE);
	aclint_init(&aclint, &tcfg);
	tang_video_init(&blns, &aclint);
	tang_video_config(&vid);
	blns_lut_select(&blns, true, 0);
	tang_video_picture();
	tang_video_start();
}

// Before the CPU writes into frame B: the last copy out of it finished
static void frame_b_free(void)
{
	if (present_pending) {
		if (blns_gpu_wait(&blns) != BLNS_OK)
			blns_gpu_recover(&blns);
		present_pending = false;
	}
}

// The engine's quit or error (syscalls.c _exit): the frame copy finished,
// then back to the boot menu (returns without one: the simulation)
extern "C" void arv_quit(void)
{
	fb_audio_stop();
	frame_b_free();
	tang_return_to_menu();
}

#ifdef SIMULATION
// The bench's performance reporter: the presented frame count
extern "C" { volatile uint32_t trace_mark; }
#endif

// Buttons a debugger adds to the gamepads' (USB_BTN_* bits), for scripted tests
extern "C" { volatile uint32_t arv_pad_inject; }

namespace {

struct SystemStub_Tang : SystemStub {
	uint8    _pal[256][3];                      // the engine's 6-bit values
	bool     _palChanged;
	uint32   _padPrev;
	bool     _backArmed;                        // Select + Start seen held
	uint32   _msLast, _msRem, _ms;

	void init(const char *title, int w, int h) {
		(void)title; (void)w; (void)h;
		memset(&_pi, 0, sizeof(_pi));
		memset(_pal, 0, sizeof(_pal));
		_palChanged = true;
		_padPrev = 0;
		_backArmed = false;
		_msLast = aclint_mtime_lo(&aclint);
		_msRem = _ms = 0;
		frame_b_free();
		memset(fb_frame_b, 0, FRAME_W * FRAME_H);
	}
	void destroy() {
		fb_audio_stop();
		frame_b_free();
	}

	void setPalette(const uint8 *pal, int n) {          // 8-bit components
		for (int i = 0; i < n; ++i)
			for (int c = 0; c < 3; ++c)
				_pal[i][c] = pal[i * 3 + c] >> 2;
		_palChanged = true;
	}
	void setPaletteEntry(int i, const Color *c) {       // 6-bit components
		_pal[i][0] = c->r;
		_pal[i][1] = c->g;
		_pal[i][2] = c->b;
		_palChanged = true;
	}
	void getPaletteEntry(int i, Color *c) {
		c->r = _pal[i][0];
		c->g = _pal[i][1];
		c->b = _pal[i][2];
	}
	void setOverscanColor(int i) { (void)i; }

	// buf: the engine's whole 256-wide frame; (x, y, w, h): the part to copy
	void copyRect(int x, int y, int w, int h, const uint8 *buf, int pitch) {
		if (x < 0) { w += x; x = 0; }
		if (y < 0) { h += y; y = 0; }
		if (x + w > FRAME_W) w = FRAME_W - x;
		if (y + h > FRAME_H) h = FRAME_H - y;
		if (w <= 0 || h <= 0)
			return;
		frame_b_free();
		const uint8 *s = buf + y * pitch + x;
		uint8 *d = fb_frame_b + y * FRAME_W + x;
		for (int j = 0; j < h; ++j) {
			memcpy(d, s, w);
			s += pitch;
			d += FRAME_W;
		}
	}
	// The engine's cross-fade needs true colour: the new screen comes at once
	void fadeScreen() {}

	void updateScreen(int shakeOffset) {
		static uint32_t rgb[256];
		const blns_surf_t src = { FRAME_B, FRAME_W, BLNS_SWAP_NONE };
		const blns_surf_t dst = { FRAME_A, FRAME_W, BLNS_SWAP_NONE };
		bool waited;
		(void)shakeOffset;                          // the screen shake is not shown
		(void)tang_video_watch(&lks);
		if (_palChanged) {
			for (int i = 0; i < 256; ++i) {
				const uint32_t r = (_pal[i][0] << 2) | (_pal[i][0] >> 4);
				const uint32_t g = (_pal[i][1] << 2) | (_pal[i][1] >> 4);
				const uint32_t b = (_pal[i][2] << 2) | (_pal[i][2] >> 4);
				rgb[i] = (r << 16) | (g << 8) | b;
			}
			tang_video_palette(rgb, 256u);
			_palChanged = false;
		}
		if (blns_gpu_present_copy(&blns, &src, &dst, FRAME_W, FRAME_H, BLNS_PRESENT_ADAPTIVE, &waited) != BLNS_OK)
			blns_gpu_recover(&blns);
		present_pending = true;
#ifdef SIMULATION
		trace_mark++;
#endif
	}

	static uint32 padButtons() {
		uint32 b = arv_pad_inject;
		for (int i = 0; i < 2; ++i) {
			(void)usb_hid_service(&usb[i]);
			if (usb_hid_type(&usb[i]) == USB_HID_GAMEPAD)
				b |= usb_hid_buttons(&usb[i]);
		}
		return b;
	}
	// A flag set on a press, cleared on a release (the engine clears a flag
	// itself when it has used the press)
	static void edge(bool &flag, uint32 b, uint32 change, uint32 bit) {
		if (change & bit)
			flag = (b & bit) != 0;
	}
	void processEvents() {
		const uint32 b = padButtons(), change = b ^ _padPrev;
		const uint32 back = USB_BTN_SELECT | USB_BTN_START;
		_padPrev = b;
		if ((b & back) == back) {
			_backArmed = true;
			return;
		}
		if (_backArmed) {
			if ((b & back) == 0)
				arv_quit();
			return;
		}
		_pi.dirMask = ((b & USB_BTN_UP) ? PlayerInput::DIR_UP : 0) | ((b & USB_BTN_DOWN) ? PlayerInput::DIR_DOWN : 0) |
		              ((b & USB_BTN_LEFT) ? PlayerInput::DIR_LEFT : 0) | ((b & USB_BTN_RIGHT) ? PlayerInput::DIR_RIGHT : 0);
		edge(_pi.space, b, change, USB_BTN_A);
		edge(_pi.shift, b, change, USB_BTN_B);
		edge(_pi.enter, b, change, USB_BTN_X);
		edge(_pi.backspace, b, change, USB_BTN_Y);
		edge(_pi.escape, b, change, USB_BTN_START);
	}

	// Milliseconds from 32-bit timer deltas (no 64-bit division)
	uint32 getTimeStamp() {
		const uint32_t now = aclint_mtime_lo(&aclint);
		_msRem += now - _msLast;
		_msLast = now;
		_ms += _msRem / (BOARD_TIME_HZ / 1000u);
		_msRem %= BOARD_TIME_HZ / 1000u;
		return _ms;
	}
	void sleep(int duration) {
		const uint32 t0 = getTimeStamp();
		while ((int)(getTimeStamp() - t0) < duration)
			(void)tang_video_watch(&lks);
	}

	void startAudio(AudioCallback callback, void *param) { fb_audio_start(callback, param); }
	void stopAudio() { fb_audio_stop(); }
	uint32 getOutputSampleRate() { return fb_audio_rate(); }
	void lockAudio() { fb_audio_lock(); }
	void unlockAudio() { fb_audio_unlock(); }
};

} // namespace

SystemStub *SystemStub_SDL_create()
{
	return new SystemStub_Tang();
}
