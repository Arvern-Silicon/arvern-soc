NAME    = bench_video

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
# The decoder (pl_mpeg, MIT): fetched by tools/fetch_plm.py, not held here
PLM_HDR    = pl_mpeg/pl_mpeg.h
APP_SRC    = main.c bench.c video.c
INC        = -I$(BSP_DIR)

CFLAGS  = -march=$(MARCH) -mabi=$(MABI) -nostartfiles -g $(TC_OPT) -ffunction-sections -fdata-sections \
          -Wl,--gc-sections -Wall $(INC) $(EXTRA_CFLAGS) $(FLAVOR_CFLAGS)

all: ${NAME}.elf ${NAME}.ihex ${NAME}.lst ${NAME}.size ${NAME}_sim.elf ${NAME}_sim.ihex ${NAME}_sim.lst

SIM_FW_DEFINES ?=
SIM_STAMP      := .sim_defines
$(shell printf '%s\n' '$(SIM_FW_DEFINES)' | cmp -s - $(SIM_STAMP) || { printf '%s\n' '$(SIM_FW_DEFINES)' > $(SIM_STAMP); rm -f ${NAME}_sim.elf; })
${NAME}_sim.elf: FLAVOR_CFLAGS = -DSIMULATION $(SIM_FW_DEFINES)
${NAME}_sim.elf: $(SIM_STAMP)

$(PLM_HDR): tools/fetch_plm.py port/pl_mpeg.patch
	python3 tools/fetch_plm.py

${NAME}.elf ${NAME}_sim.elf: $(APP_SRC) bench.h startup.S link.ld Makefile $(PLM_HDR) $(BSP_DIR)/led_key_sw.c
	${CC} ${CFLAGS} -T link.ld startup.S $(APP_SRC) $(BSP_DIR)/led_key_sw.c -o $@

%.ihex: %.elf
	${OBJCOPY} -O ihex $^ $@

%.lst: %.elf
	${OBJDUMP} -dSt $^ >$@

%.size: %.elf
	${OBJSIZE}  $^ >$@

# The host reference: the same decoder and clip built natively, the
# checksums printed in the form of main.c's expect table (build/host_ref)
HOST_CC ?= cc

build/host_ref: host_ref.c bench.c bench.h video.c $(PLM_HDR) Makefile
	mkdir -p build
	$(HOST_CC) -O2 -fwrapv -Wall host_ref.c bench.c video.c -o $@

host_ref: build/host_ref
	./build/host_ref

# The same phases on the spike instruction-set simulator: the checksums
# and each phase's instruction count (minstret)
SPIKE     ?= spike
SPIKE_ISA ?= $(subst _zicsr,,$(MARCH))_zicntr_zicsr

${NAME}_spike.elf: $(APP_SRC) bench.h startup.S link.ld Makefile $(PLM_HDR)
	${CC} ${CFLAGS} -DSPIKE -T link.ld startup.S $(APP_SRC) -o $@

spike: ${NAME}_spike.elf
	$(SPIKE) --isa=$(SPIKE_ISA) --priv=m -m0x40000000:0x2000000,0x80000000:0x8000 $<

# The clip (needs ffmpeg and the freedoom app's host build and IWAD): video.c is
# committed, the build does not need them
video:
	python3 gen_video.py video.c

clean:
	rm -f ${NAME}.elf ${NAME}.ihex ${NAME}.lst ${NAME}.size ${NAME}_sim.elf ${NAME}_sim.ihex ${NAME}_sim.lst \
	      ${NAME}_spike.elf $(SIM_STAMP)
	rm -rf build

.PHONY: all clean host_ref spike video
