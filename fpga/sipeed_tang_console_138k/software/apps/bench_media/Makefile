NAME    = bench_media

# Load MARCH and toolchain configuration from auto-generated file (based on RTL config)
MARCH_CONFIG_FILE = ../../../sim/rtl_sim/run/march_config.sh
# march_config.sh is written from the RTL by the bitstream build and the simulation; it is
# generated here when absent (a prebuilt bitstream), so the firmware matches the core.
MARCH_RTL_FILE    = ../../../rtl/verilog/arvern_fpga.v
MARCH_GEN         = ../../../sim/rtl_sim/bin/gen_march_config.sh
ifneq ($(shell test -f $(MARCH_CONFIG_FILE) && echo y),y)
    $(info Generating $(MARCH_CONFIG_FILE) from $(MARCH_RTL_FILE))
    $(shell $(MARCH_GEN) $(MARCH_RTL_FILE) $(MARCH_CONFIG_FILE) >/dev/null)
endif
ifeq ($(shell test -f $(MARCH_CONFIG_FILE) && echo y),y)
    MARCH_STD  := $(shell bash -c 'source $(MARCH_CONFIG_FILE) && echo $$MARCH_STD')
    MARCH_COMP := $(shell bash -c 'source $(MARCH_CONFIG_FILE) && echo $$MARCH_COMP')
    MABI       := $(shell bash -c 'source $(MARCH_CONFIG_FILE) && echo $${MABI:-ilp32}')
    CC         := $(shell bash -c 'source $(MARCH_CONFIG_FILE) && echo $$TC_CC')
    OBJCOPY    := $(shell bash -c 'source $(MARCH_CONFIG_FILE) && echo $$TC_OBJCOPY')
    OBJDUMP    := $(shell bash -c 'source $(MARCH_CONFIG_FILE) && echo $$TC_OBJDUMP')
    OBJSIZE    := $(shell bash -c 'source $(MARCH_CONFIG_FILE) && echo $$TC_SIZE')
else
    $(error $(MARCH_CONFIG_FILE) not found and not generated: check $(MARCH_GEN))
endif

# Optimization level for test firmware. Overridable so a source-level debug
# build can drop it, e.g.  make TC_OPT=-Og
TC_OPT    ?= -O2

MARCH      = $(MARCH_COMP)
BSP_DIR    = ../../bsp
AUDIO_DIR  = ../audio_player
PICT_DIR   = ../picture_viewer

# The decoders, used as they are in their applications
DEC_SRC    = $(AUDIO_DIR)/mp3.c $(PICT_DIR)/jpeg.c $(PICT_DIR)/png.c $(PICT_DIR)/inflate.c $(PICT_DIR)/img.c
DEC_ASM    = $(AUDIO_DIR)/mp3_win.S
DEC_HDR    = $(AUDIO_DIR)/mp3.h $(AUDIO_DIR)/mp3_tab.h $(AUDIO_DIR)/mp3_dct32.h $(AUDIO_DIR)/codec.h \
             $(PICT_DIR)/img.h $(PICT_DIR)/decoders.h $(PICT_DIR)/inflate.h
APP_SRC    = main.c bench.c media.c
INC        = -I$(AUDIO_DIR) -I$(PICT_DIR) -I$(BSP_DIR)

CFLAGS  = -march=$(MARCH) -mabi=$(MABI) -nostartfiles -g $(TC_OPT) -ffunction-sections -fdata-sections \
          -Wl,--gc-sections -Wall $(INC) $(EXTRA_CFLAGS) $(FLAVOR_CFLAGS)

all: ${NAME}.elf ${NAME}.ihex ${NAME}.lst ${NAME}.size ${NAME}_sim.elf ${NAME}_sim.ihex ${NAME}_sim.lst

SIM_FW_DEFINES ?=
SIM_STAMP      := .sim_defines
$(shell printf '%s\n' '$(SIM_FW_DEFINES)' | cmp -s - $(SIM_STAMP) || { printf '%s\n' '$(SIM_FW_DEFINES)' > $(SIM_STAMP); rm -f ${NAME}_sim.elf; })
${NAME}_sim.elf: FLAVOR_CFLAGS = -DSIMULATION $(SIM_FW_DEFINES)
${NAME}_sim.elf: $(SIM_STAMP)

${NAME}.elf ${NAME}_sim.elf: $(APP_SRC) bench.h startup.S link.ld Makefile $(DEC_SRC) $(DEC_ASM) $(DEC_HDR) $(BSP_DIR)/led_key_sw.c
	${CC} ${CFLAGS} -T link.ld startup.S $(APP_SRC) $(DEC_ASM) $(DEC_SRC) $(BSP_DIR)/led_key_sw.c -o $@

%.ihex: %.elf
	${OBJCOPY} -O ihex $^ $@

%.lst: %.elf
	${OBJDUMP} -dSt $^ >$@

%.size: %.elf
	${OBJSIZE}  $^ >$@

# The host reference: the same decoders and media built natively, the
# checksums printed in the form of main.c's expect table (build/host_ref)
HOST_CC ?= cc

build/host_ref: host_ref.c bench.c bench.h media.c $(DEC_SRC) $(DEC_HDR) Makefile
	mkdir -p build
	$(HOST_CC) -O2 -fwrapv -Wall -I$(AUDIO_DIR) -I$(PICT_DIR) host_ref.c bench.c media.c $(DEC_SRC) -o $@

host_ref: build/host_ref
	./build/host_ref

# The same phases on the spike instruction-set simulator: the checksums
# and each phase's instruction count (minstret)
SPIKE     ?= spike
SPIKE_ISA ?= $(subst _zicsr,,$(MARCH))_zicntr_zicsr

${NAME}_spike.elf: $(APP_SRC) bench.h startup.S link.ld Makefile $(DEC_SRC) $(DEC_ASM) $(DEC_HDR)
	${CC} ${CFLAGS} -DSPIKE -T link.ld startup.S $(APP_SRC) $(DEC_ASM) $(DEC_SRC) -o $@

spike: ${NAME}_spike.elf
	$(SPIKE) --isa=$(SPIKE_ISA) --priv=m -m0x40000000:0x2000000,0x80000000:0x8000 $<

# The media (needs lame and Pillow): media.c is committed, the build does not need them
media:
	python3 gen_media.py media.c

clean:
	rm -f ${NAME}.elf ${NAME}.ihex ${NAME}.lst ${NAME}.size ${NAME}_sim.elf ${NAME}_sim.ihex ${NAME}_sim.lst \
	      ${NAME}_spike.elf $(SIM_STAMP)
	rm -rf build

.PHONY: all clean host_ref spike media
