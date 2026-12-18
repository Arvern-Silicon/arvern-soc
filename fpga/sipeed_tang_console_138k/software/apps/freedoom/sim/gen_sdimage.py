#!/usr/bin/env python3
"""The simulated microSD card: an 8 MB image laid out like a real card (MBR,
one FAT16 partition, formatted by macOS) with the card's directory structure,
as sd_image.bin and sd_image.mem (one byte per line, for $readmemh).

   gen_sdimage.py out_dir file...

Card layout (the convention of every Tang program on the card):
   /APPS/<APP>/        one folder per program: its data, its saves; the
                       program runs with this folder as current directory
   /MEDIA/PICTURES/    shared pictures
   /MEDIA/MUSIC/       shared music
The given files go to /APPS/FREEDOOM."""
import os, shutil, subprocess, sys, tempfile

SIZE = 8 * 1024 * 1024
out, files = sys.argv[1], sys.argv[2:]

def run(*cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

with tempfile.TemporaryDirectory() as tmp:
    dmg, mnt = os.path.join(tmp, 'card.dmg'), os.path.join(tmp, 'mnt')
    run('hdiutil', 'create', '-size', '8m', '-layout', 'MBRSPUD', '-fs', 'MS-DOS FAT16',
        '-volname', 'ARVERN', '-o', dmg)
    run('hdiutil', 'attach', dmg, '-nobrowse', '-mountpoint', mnt)
    try:
        for d in ('APPS/FREEDOOM', 'MEDIA/PICTURES', 'MEDIA/MUSIC'):
            os.makedirs(os.path.join(mnt, d))
        for f in files:
            shutil.copyfile(f, os.path.join(mnt, 'APPS', 'FREEDOOM', os.path.basename(f).upper()))
        run('dot_clean', '-m', mnt)
    finally:
        run('hdiutil', 'detach', mnt)
    run('hdiutil', 'convert', dmg, '-format', 'UDTO', '-o', os.path.join(tmp, 'card'))
    img = open(os.path.join(tmp, 'card.cdr'), 'rb').read()

if len(img) > SIZE:
    sys.exit("image larger than the card model (%d bytes)" % len(img))
img = img.ljust(SIZE, b'\0')
open(os.path.join(out, 'sd_image.bin'), 'wb').write(img)
with open(os.path.join(out, 'sd_image.mem'), 'w') as f:
    f.write('\n'.join('%02x' % b for b in img) + '\n')
print("%d files in /APPS/FREEDOOM, %d-byte image" % (len(files), len(img)))
