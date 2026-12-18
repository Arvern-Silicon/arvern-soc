//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    systemstub_host.cpp (flashback)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Headless SystemStub for the host build: checks the port with the real game
// data on the development machine, without the board.
//
//   FB_MS=n        stop after n ms of game time (default 60000)
//   FB_DUMP=dir    write each presented frame as dir/fNNNNN.ppm (every
//                  FB_EVERY-th frame, default 1)
//   FB_INPUT=list  scripted input, "ms:key[:hold_ms],..." with key one of
//                  enter space shift backspace escape up down left right
//                  (buttons are pressed once at ms, directions held)
//
// Game time is virtual: it advances with sleep(), so a run is repeatable.
// The audio callback is called for the samples each sleep covers. At the
// end the run prints the frame count and the peak heap in use.
//----------------------------------------------------------------------------
#include <malloc/malloc.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "systemstub.h"

namespace {

const int kRate = 22050;

struct Press { uint32 at, until; int key; };

struct SystemStub_Host : SystemStub {
	int _w, _h;
	uint8 *_fb;
	uint8 _pal[256][3];         // 6-bit components
	uint32 _now;                // virtual ms
	uint32 _end;
	const char *_dump;
	int _every;
	int _frames;
	size_t _heapPeak;
	AudioCallback _cb;
	void *_cbParam;
	uint32 _samplesDone;
	Press _presses[256];
	int _nPresses;

	void init(const char *title, int w, int h) {
		_w = w; _h = h;
		_fb = (uint8 *)calloc(w * h, 1);
		memset(_pal, 0, sizeof(_pal));
		memset(&_pi, 0, sizeof(_pi));
		_now = 0; _frames = 0; _heapPeak = 0; _cb = 0; _samplesDone = 0;
		const char *e = getenv("FB_MS");
		_end = e ? atoi(e) : 60000;
		_dump = getenv("FB_DUMP");
		e = getenv("FB_EVERY");
		_every = e ? atoi(e) : 1;
		parseInput(getenv("FB_INPUT"));
		printf("host: %s %dx%d, %u ms\n", title, w, h, _end);
	}
	void parseInput(const char *s) {
		static const char *names[] = { "enter", "space", "shift", "backspace", "escape", "up", "down", "left", "right" };
		_nPresses = 0;
		while (s && *s && _nPresses < 256) {
			char key[16] = { 0 };
			unsigned at = 0, hold = 100;
			int n = 0;
			if (sscanf(s, "%u:%15[a-z]%n", &at, key, &n) < 2) break;
			s += n;
			if (*s == ':') { sscanf(s + 1, "%u%n", &hold, &n); s += 1 + n; }
			for (int k = 0; k < 9; ++k) {
				if (strcmp(key, names[k]) == 0) {
					_presses[_nPresses++] = (Press){ at, at + hold, k };
				}
			}
			if (*s == ',') ++s;
		}
	}
	void destroy() {
		malloc_statistics_t st;
		malloc_zone_statistics(NULL, &st);
		printf("host: %d frames, %u ms, heap peak %zu KB\n", _frames, _now, _heapPeak / 1024);
		free(_fb);
	}
	void setPalette(const uint8 *pal, int n) {
		for (int i = 0; i < n; ++i) {
			for (int c = 0; c < 3; ++c) _pal[i][c] = pal[i * 3 + c] >> 2;
		}
	}
	void setPaletteEntry(int i, const Color *c) {
		_pal[i][0] = c->r; _pal[i][1] = c->g; _pal[i][2] = c->b;
	}
	void getPaletteEntry(int i, Color *c) {
		c->r = _pal[i][0]; c->g = _pal[i][1]; c->b = _pal[i][2];
	}
	void setOverscanColor(int i) {}
	void copyRect(int x, int y, int w, int h, const uint8 *buf, int pitch) {
		buf += y * pitch + x;
		for (int j = 0; j < h; ++j) {
			memcpy(_fb + (y + j) * _w + x, buf, w);
			buf += pitch;
		}
	}
	void fadeScreen() {}
	void updateScreen(int shakeOffset) {
		malloc_statistics_t st;
		malloc_zone_statistics(NULL, &st);
		if (st.size_in_use > _heapPeak) _heapPeak = st.size_in_use;
		if (_dump && _frames % _every == 0) {
			char path[512];
			snprintf(path, sizeof(path), "%s/f%05d.ppm", _dump, _frames);
			FILE *f = fopen(path, "wb");
			if (f) {
				fprintf(f, "P6\n%d %d\n255\n", _w, _h);
				for (int i = 0; i < _w * _h; ++i) {
					const uint8 *p = _pal[_fb[i]];
					uint8 rgb[3] = { (uint8)((p[0] << 2) | (p[0] >> 4)), (uint8)((p[1] << 2) | (p[1] >> 4)),
					                 (uint8)((p[2] << 2) | (p[2] >> 4)) };
					fwrite(rgb, 1, 3, f);
				}
				fclose(f);
			}
		}
		++_frames;
	}
	void processEvents() {
		_pi.dirMask = 0;
		for (int i = 0; i < _nPresses; ++i) {
			const Press &p = _presses[i];
			if (p.key >= 5) {
				if (_now >= p.at && _now < p.until) _pi.dirMask |= 1 << (p.key - 5);
			} else if (_now >= p.at && p.at != 0xFFFFFFFF) {
				switch (p.key) {
				case 0: _pi.enter = true; break;
				case 1: _pi.space = true; break;
				case 2: _pi.shift = true; break;
				case 3: _pi.backspace = true; break;
				case 4: _pi.escape = true; break;
				}
				_presses[i].at = 0xFFFFFFFF;       // pressed once (an edge)
			}
		}
		if (_now >= _end) {
			destroy();
			exit(0);
		}
	}
	void sleep(int duration) {
		_now += duration;
		if (_cb) {
			static uint8 buf[4096];
			uint32 target = (uint64_t)_now * kRate / 1000;
			while (_samplesDone < target) {
				int n = target - _samplesDone;
				if (n > (int)sizeof(buf)) n = sizeof(buf);
				_cb(_cbParam, buf, n);
				_samplesDone += n;
			}
		}
	}
	uint32 getTimeStamp() { return _now; }
	void startAudio(AudioCallback callback, void *param) { _cb = callback; _cbParam = param; }
	void stopAudio() { _cb = 0; }
	uint32 getOutputSampleRate() { return kRate; }
	void lockAudio() {}
	void unlockAudio() {}
};

} // namespace

SystemStub *SystemStub_SDL_create() {
	return new SystemStub_Host();
}
