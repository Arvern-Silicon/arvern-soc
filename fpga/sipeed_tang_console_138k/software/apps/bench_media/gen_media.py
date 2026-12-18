#!/usr/bin/env python3
# ----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          File:      gen_media.py  (bench_media)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
# ----------------------------------------------------------------------------
# The media of the benchmark, all synthetic, into media.c (const arrays):
#   media_mp3   stereo 44.1 kHz MPEG-1 Layer III, CBR 128 kbit/s joint
#               stereo (lame): chords of decaying harmonic tones, a bass
#               line and short percussive noise bursts (long and short blocks)
#   media_jpeg  baseline JPEG, 4:2:0 (Pillow): gradients, hard-edged shapes,
#               stripes and a pseudo-random texture
#   media_png   8-bit RGB PNG, not interlaced (Pillow): another picture of
#               the same kind
# The bytes depend on the lame and Pillow versions: after a regeneration
# the expected checksums in main.c come from `make host_ref` again.
#
#   python3 gen_media.py [output.c]        (default: media.c next to this file)
# ----------------------------------------------------------------------------
import io
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

from PIL import Image

RATE        = 44100
MP3_FRAMES  = 36                 # 1152 samples each
JPEG_SIZE   = (400, 300)
PNG_SIZE    = (256, 200)


class Lcg:
    """A fixed pseudo-random sequence (independent of the Python version)."""
    def __init__(self, seed):
        self.s = seed & 0xFFFFFFFF

    def next(self):
        self.s = (self.s * 1664525 + 1013904223) & 0xFFFFFFFF
        return self.s >> 8


def music(n):
    """n stereo samples of 16-bit PCM, interleaved little-endian."""
    rng = Lcg(0x4D503321)
    chords = [(220.0, 277.18, 329.63), (196.0, 246.94, 293.66),
              (174.61, 220.0, 261.63), (164.81, 207.65, 246.94)]
    bass = [55.0, 49.0, 43.65, 41.2]
    beat = RATE // 4                                       # 4 events a second
    out = bytearray()
    noise = 0.0
    for i in range(n):
        t = i / RATE
        k = (i // (beat * 4)) % len(chords)
        tb = (i % beat) / RATE                             # time since the beat
        env = math.exp(-tb * 6.0)
        l = r = 0.0
        for j, f in enumerate(chords[k]):
            v = env * (math.sin(2 * math.pi * f * t) + 0.35 * math.sin(4 * math.pi * f * t)
                       + 0.15 * math.sin(6 * math.pi * f * t))
            l += v * (0.6 - 0.2 * j)
            r += v * (0.2 + 0.2 * j)
        b = math.sin(2 * math.pi * bass[k] * t) * math.exp(-((i % (beat * 2)) / RATE) * 3.0)
        l += 0.8 * b
        r += 0.8 * b
        if (i // beat) % 2 == 1 and tb < 0.03:             # a snare-like burst
            noise = ((rng.next() & 0xFFFF) / 32768.0 - 1.0) * math.exp(-tb * 120.0)
            l += 0.9 * noise
            r += 0.7 * noise
        out += struct.pack('<hh', int(max(-1.0, min(1.0, l * 0.22)) * 32767),
                           int(max(-1.0, min(1.0, r * 0.22)) * 32767))
    return bytes(out)


def make_mp3(tmp):
    wav = os.path.join(tmp, 'music.wav')
    mp3 = os.path.join(tmp, 'music.mp3')
    with wave.open(wav, 'wb') as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(music(MP3_FRAMES * 1152))
    lame = shutil.which('lame')
    if not lame:
        sys.exit('gen_media.py: lame not found')
    subprocess.run([lame, '--quiet', '-b', '128', '-m', 'j', '--noreplaygain', '-q', '2',
                    '--resample', '44.1', wav, mp3], check=True)
    with open(mp3, 'rb') as f:
        return f.read()


def picture(size, seed, variant):
    """Gradients, discs, a rotated square, stripes and a noise texture."""
    w, h = size
    rng = Lcg(seed)
    px = []
    cx, cy = w * 0.35, h * 0.45
    for y in range(h):
        for x in range(w):
            r = (x * 255) // (w - 1)
            g = (y * 255) // (h - 1)
            b = ((x + y) * 255) // (w + h - 2)
            if variant:
                r, b = b, (r ^ (y & 0x3F))
            dx, dy = x - cx, y - cy
            d2 = dx * dx + dy * dy
            if d2 < (h * 0.3) ** 2:                         # a disc with rings
                ring = int(math.sqrt(d2)) // 6
                if ring & 1:
                    r, g, b = 240, 200 - ring * 4, 40
                else:
                    r, g, b = 30, 60 + ring * 3, 200
            u = (x - w * 0.72) * 0.8 + (y - h * 0.5) * 0.6   # a square at an angle
            v = -(x - w * 0.72) * 0.6 + (y - h * 0.5) * 0.8
            if abs(u) < h * 0.18 and abs(v) < h * 0.18:
                r, g, b = 250, 250, 250
                if abs(u) < h * 0.08 and abs(v) < h * 0.08:
                    r, g, b = 10, 10, 10
            if y > h * 0.82 and (x // 8) % 2 == 0:          # stripes
                r, g, b = 255 - r, 255 - g, 255 - b
            n = (rng.next() % 41) - 20                      # texture
            px.append((max(0, min(255, r + n)), max(0, min(255, g + n)), max(0, min(255, b + n))))
    im = Image.new('RGB', size)
    im.putdata(px)
    return im


def make_jpeg():
    buf = io.BytesIO()
    picture(JPEG_SIZE, 0x4A504547, 0).save(buf, 'JPEG', quality=85, subsampling=2,
                                           progressive=False, optimize=False)
    return buf.getvalue()


def make_png():
    buf = io.BytesIO()
    picture(PNG_SIZE, 0x504E4721, 1).save(buf, 'PNG', optimize=False, compress_level=6)
    return buf.getvalue()


def c_array(name, data):
    lines = ['const uint8_t %s[%d] __attribute__((aligned(4))) = {' % (name, len(data))]
    for i in range(0, len(data), 16):
        lines.append('    ' + ', '.join('0x%02x' % b for b in data[i:i + 16]) + ',')
    lines.append('};')
    lines.append('const uint32_t %s_len = %du;' % (name, len(data)))
    return '\n'.join(lines) + '\n'


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, 'media.c')
    with tempfile.TemporaryDirectory() as tmp:
        mp3 = make_mp3(tmp)
    jpeg = make_jpeg()
    png = make_png()
    with open(out, 'w') as f:
        f.write('// bench_media media, generated by gen_media.py: do not edit\n')
        f.write('//   media_mp3   %d bytes, %d frames of 1152 samples, stereo 44.1 kHz\n' % (len(mp3), MP3_FRAMES))
        f.write('//   media_jpeg  %d bytes, %d x %d baseline 4:2:0\n' % (len(jpeg), JPEG_SIZE[0], JPEG_SIZE[1]))
        f.write('//   media_png   %d bytes, %d x %d RGB\n' % (len(png), PNG_SIZE[0], PNG_SIZE[1]))
        f.write('#include <stdint.h>\n\n')
        f.write(c_array('media_mp3', mp3) + '\n')
        f.write(c_array('media_jpeg', jpeg) + '\n')
        f.write(c_array('media_png', png))
    print('%s: mp3 %d, jpeg %d, png %d bytes' % (out, len(mp3), len(jpeg), len(png)))


if __name__ == '__main__':
    main()
