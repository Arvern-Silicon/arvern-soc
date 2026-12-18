# The BL616 image, built with Bouffalo's SDK (BL_SDK_BASE: its checkout) and
# its RISC-V GCC (riscv64-unknown-elf-gcc on the PATH); GNU Make 4 or later
SDK_DEMO_PATH ?= $(abspath .)
export BL_SDK_BASE

CHIP ?= bl616
BOARD ?= bl616dk

include $(BL_SDK_BASE)/project.build
