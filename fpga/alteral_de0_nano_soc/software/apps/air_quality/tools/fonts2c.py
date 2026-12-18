#!/usr/bin/env python3
#----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          Script:    fonts2c.py (air_quality)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
#----------------------------------------------------------------------------
# Renders the four fonts of the air-quality station from IBM Plex Sans (SIL
# Open Font License) and writes them, compressed, as font_data.h.
#
# Every glyph is cropped to its ink and drawn left-aligned in a fixed cell,
# the cell packed in the layout Belenos EXEC_EXPAND reads (row by row, pixels
# LSB first at 1, 2 or 4 bits per pixel) and a whole number of words, so the
# firmware pushes it as immediate data. The advance of a glyph is its ink
# width plus the font's spacing; a space advances by the space width.
# Values are coverage: 1 bpp ink, 2 bpp 0..3, 4 bpp 0..15.
#
#   mono : 1 bpp,  8 x 16, ASCII 32..126 and the degree sign (labels)
#   sans : 2 bpp, 12 x 20, ASCII 32..126 and the degree sign (values, buttons)
#   big  : 4 bpp, 22 x 32, "-.0123456789"                   (card readings)
#   xl   : 4 bpp, 32 x 52, "-.0123456789"                   (room temperature)
#
# Compression, per font over the packed cells (LZSS): a flag byte, then
# eight items, flag bit i (LSB first) telling item i: 0 a literal byte, 1 a
# copy of 3 to 18 bytes from 1 to 4096 bytes back, as a little-endian 16-bit
# word ((distance - 1) << 4 | (length - 3)).
#
#   tools/fonts2c.py <out.h> [--preview DIR]
#----------------------------------------------------------------------------
import argparse
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

FONT_DIR = os.path.expanduser('~/Library/Fonts')
ASCII = ''.join(chr(c) for c in range(32, 127)) + '°'
DIGITS = '-.0123456789'

# name, face, size, cell w, cell h, baseline, bpp, spacing, squeeze width, chars
FONTS = [
    ('mono', 'IBMPlexSans-Medium.ttf',   13,  8, 16,  -1, 1, 1,  7, ASCII),
    ('sans', 'IBMPlexSans-SemiBold.ttf', 16, 12, 20,  -1, 2, 1,  9, ASCII),
    ('big',  'IBMPlexSans-Bold.ttf',     31, 22, 32,  -5, 4, 2, 21, DIGITS),
    ('xl',   'IBMPlexSans-Bold.ttf',     58, 32, 52, -10, 4, 2, 31, DIGITS),
]
SPACE = {'mono': 4, 'sans': 5, 'big': 11, 'xl': 16}


def glyph(font, ch, cell_h, baseline, squeeze, bpp):
    """Coverage levels of one glyph, cropped to its ink (a glyph wider than
    'squeeze' is narrowed to it)."""
    w = max(1, int(round(font.getlength(ch)))) + 2
    img = Image.new('L', (w, cell_h), 0)
    ImageDraw.Draw(img).text((1, baseline), ch, font=font, fill=255)
    bb = img.getbbox()
    if bb is None:
        return np.zeros((cell_h, 0), np.uint8)
    g = img.crop((bb[0], 0, bb[2], cell_h))
    if g.width > squeeze:
        g = g.resize((squeeze, cell_h), Image.LANCZOS)
    a = np.asarray(g, np.int32)
    if bpp == 1:
        return (a >= 110).astype(np.uint8)
    if bpp == 2:
        return np.digitize(a, [40, 110, 190]).astype(np.uint8)
    return np.clip((a + 8) // 17, 0, 15).astype(np.uint8)


def pack(values, bpp):
    data = bytearray((len(values) * bpp + 7) // 8)
    for p, v in enumerate(values):
        bit = p * bpp
        data[bit // 8] |= int(v) << (bit % 8)
    return data


def lzss(data):
    """Greedy longest match through a hash of 3-byte prefixes."""
    out, flags_at, nbits = bytearray(), 0, 8
    heads = {}
    i = 0
    while i < len(data):
        if nbits == 8:
            flags_at = len(out)
            out.append(0)
            nbits = 0
        best, dist = 0, 0
        for j in reversed(heads.get(bytes(data[i:i + 3]), [])):
            if i - j > 4096:
                break
            n = 0
            while n < 18 and i + n < len(data) and data[j + n] == data[i + n]:
                n += 1
            if n > best:
                best, dist = n, i - j
                if n == 18:
                    break
        step = best if best >= 3 else 1
        if best >= 3:
            out[flags_at] |= 1 << nbits
            w = (dist - 1) << 4 | (best - 3)
            out += bytes((w & 255, w >> 8))
        else:
            out.append(data[i])
        for k in range(i, i + step):
            heads.setdefault(bytes(data[k:k + 3]), []).append(k)
        i += step
        nbits += 1
    return out


def unlzss(data, size):
    out = bytearray()
    i = 0
    while i < len(data):
        flags = data[i]
        i += 1
        for b in range(8):
            if i >= len(data):
                break
            if flags >> b & 1:
                w = data[i] | data[i + 1] << 8
                i += 2
                for _ in range((w & 15) + 3):
                    out.append(out[-(w >> 4) - 1])
            else:
                out.append(data[i])
                i += 1
    assert len(out) == size, (len(out), size)
    return out


def c_bytes(name, data):
    out = ['static const uint8_t %s[%d] = {' % (name, len(data))]
    for k in range(0, len(data), 16):
        out.append('    ' + ', '.join('0x%02x' % v for v in data[k:k + 16]) + ',')
    out.append('};')
    return out


def build(name, face, size, cw, ch_, base, bpp, spacing, squeeze, chars):
    font = ImageFont.truetype(os.path.join(FONT_DIR, face), size)
    assert cw * ch_ * bpp % 32 == 0, name
    cells, widths = [], []
    for c in chars:
        g = glyph(font, c, ch_, base, squeeze, bpp)
        assert g.shape[1] < cw, (name, c)
        cell = np.zeros((ch_, cw), np.uint8)
        cell[:, :g.shape[1]] = g
        cells.append(cell)
        widths.append(g.shape[1])
    raw = pack(np.concatenate([c.flatten() for c in cells]), bpp)
    comp = lzss(raw)
    assert unlzss(comp, len(raw)) == raw
    return dict(name=name, cw=cw, ch=ch_, bpp=bpp, spacing=spacing, chars=chars,
                cells=cells, widths=widths, raw=raw, comp=comp)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out_h')
    ap.add_argument('--preview')
    args = ap.parse_args()
    fonts = [build(*f) for f in FONTS]

    depth = {1: 'BLNS_EXP_1BPP', 2: 'BLNS_EXP_2BPP', 4: 'BLNS_EXP_4BPP'}
    out = ['/* Generated by tools/fonts2c.py (IBM Plex Sans, SIL OFL 1.1): do not edit. */',
           '#ifndef FONT_DATA_H', '#define FONT_DATA_H', '', '#include <stdint.h>', '']
    for f in fonts:
        n = f['name'].upper()
        chars = 'ASCII 32..126, then the degree sign' if f['chars'] == ASCII else '"%s"' % f['chars']
        out += ['/* %s: %d bpp, %d x %d cells, %s */' % (f['name'], f['bpp'], f['cw'], f['ch'], chars),
                '#define FONT_%s_W        %du' % (n, f['cw']),
                '#define FONT_%s_H        %du' % (n, f['ch']),
                '#define FONT_%s_DEPTH    %s' % (n, depth[f['bpp']]),
                '#define FONT_%s_SPACING  %du' % (n, f['spacing']),
                '#define FONT_%s_SPACE    %du' % (n, SPACE[f['name']]),
                '#define FONT_%s_GLYPHS   %du' % (n, len(f['chars'])),
                '#define FONT_%s_BYTES    %du' % (n, len(f['raw'])), '']
    out += ['#ifdef FONT_DATA_TABLES']
    for f in fonts:
        out += ['static const uint8_t font_%s_adv[%d] = { %s };' %
                (f['name'], len(f['widths']), ', '.join(str(w) for w in f['widths']))]
        out += c_bytes('font_%s_lz' % f['name'], f['comp'])
    out += ['#endif /* FONT_DATA_TABLES */', '', '#endif /* FONT_DATA_H */', '']
    open(args.out_h, 'w').write('\n'.join(out))
    tr = tc = 0
    for f in fonts:
        tr += len(f['raw'])
        tc += len(f['comp']) + len(f['widths'])
        print('%-5s raw %6d B  compressed %6d B (+%d widths)' %
              (f['name'], len(f['raw']), len(f['comp']), len(f['widths'])))
    print('total raw %d B, in ROM %d B' % (tr, tc))

    if args.preview:
        os.makedirs(args.preview, exist_ok=True)
        for f in fonts:
            text = '21.4 -3' if f['bpp'] == 4 else 'Pressure 1013 hPa, 21.4 °C'
            x, cols = 0, []
            for c in text:
                if c == ' ':
                    cols.append(np.zeros((f['ch'], SPACE[f['name']]), np.uint8))
                    continue
                k = f['chars'].index(c)
                cols.append(f['cells'][k][:, :f['widths'][k] + f['spacing']])
            a = np.concatenate(cols, axis=1).astype(np.float64) * 255 / ((1 << f['bpp']) - 1)
            Image.fromarray(a.astype(np.uint8)).resize((a.shape[1] * 3, a.shape[0] * 3), Image.NEAREST) \
                .save(os.path.join(args.preview, f['name'] + '.png'))


if __name__ == '__main__':
    main()
