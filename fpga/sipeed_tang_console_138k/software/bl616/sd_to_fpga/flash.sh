#!/bin/bash
#------------------------------------------------------------------------------
# flash.sh <port> backup|write|erase|restore [file]
# The BL616 of the Tang Console 138K, in its boot ROM's update mode: hold its
# BOOT button while connecting the debug USB-C port, then release it (the
# port shows up as a USB CDC device). BL_SDK_BASE points at Bouffalo's SDK,
# whose flash tool (bouffalo_flash_cube/BLFlashCommand) does the work.
#   backup   reads 0x0-0x3FFFF (the debugger firmware) and 0x40000-0x13FFFF
#            (the secondary image) to ./backup/
#   write    writes bin/sd_to_fpga_bl616.bin at 0x40000 (the debugger
#            firmware at 0x0 is not touched)
#   erase    erases 0x40000-0x13FFFF: no secondary image
#   restore  writes [file] at 0x40000 (default ./backup/flash_0x40000.bin)
#------------------------------------------------------------------------------
set -e
cd "$(dirname "$0")"
: "${BL_SDK_BASE:?set BL_SDK_BASE to Bouffalo's SDK}"
case "$(uname -s)-$(uname -m)" in
  Darwin-*)      FC=BLFlashCommand-macos ;;
  Linux-aarch64) FC=BLFlashCommand-arm ;;
  Linux-*)       FC=BLFlashCommand-ubuntu ;;
  *)             FC=BLFlashCommand.exe ;;
esac
FC="$BL_SDK_BASE/tools/bflb_tools/bouffalo_flash_cube/$FC"
PORT=${1:?usage: flash.sh <port> backup|write|erase|restore [file]}
COMMON="--interface=uart --baudrate=2000000 --port=$PORT --chipname=bl616"
case "$2" in
  backup)  mkdir -p backup
           "$FC" $COMMON --read --flash --start=0x0     --len=0x40000  --file=backup/flash_0x00000.bin
           "$FC" $COMMON --read --flash --start=0x40000 --len=0x100000 --file=backup/flash_0x40000.bin ;;
  write)   "$FC" $COMMON --erase --flash --start=0x40000 --end=0x13FFFF
           "$FC" $COMMON --config=flash_0x40000.ini ;;
  erase)   "$FC" $COMMON --erase --flash --start=0x40000 --end=0x13FFFF ;;
  restore) f=${3:-backup/flash_0x40000.bin}
           ini=$(mktemp)
           printf '[cfg]\nerase = 1\nskip_mode = 0x0, 0x0\nboot2_isp_mode = 0\n\n[FW]\nfiledir = %s\naddress = 0x40000\n' "$f" > "$ini"
           "$FC" $COMMON --erase --flash --start=0x40000 --end=0x13FFFF
           "$FC" $COMMON --config="$ini"; rm -f "$ini" ;;
  *) echo "usage: flash.sh <port> backup|write|erase|restore [file]"; exit 1 ;;
esac
