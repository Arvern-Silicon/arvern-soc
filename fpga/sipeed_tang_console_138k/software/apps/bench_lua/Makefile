
NAME    = bench_lua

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
# build can drop it, e.g.  make debug TC_OPT=-Og  (or -O0 for the cleanest
# 1:1 source<->instruction mapping in the debugger's C & Assembler view).
TC_OPT    ?= -O2
MARCH      = $(MARCH_COMP)
BSP_DIR    = ../../bsp
LUA_SRC    = $(filter-out lua/lua.c lua/luac.c,$(wildcard lua/*.c))

# Lua: the C library's stdio for print(), a fixed hash seed (no clock: the
# runs are deterministic)
CFLAGS  = -march=$(MARCH) -mabi=$(MABI) -nostartfiles -g $(TC_OPT) -ffunction-sections -fdata-sections \
          -Wl,--gc-sections -Ilua -I$(BSP_DIR) '-Dluai_makeseed(L)=0x5EED1234u' \
          $(EXTRA_CFLAGS) $(FLAVOR_CFLAGS)

all: ${NAME}.elf ${NAME}.ihex ${NAME}.lst ${NAME}.size ${NAME}_sim.elf ${NAME}_sim.ihex ${NAME}_sim.lst

SIM_FW_DEFINES ?=
SIM_STAMP      := .sim_defines
$(shell printf '%s\n' '$(SIM_FW_DEFINES)' | cmp -s - $(SIM_STAMP) || { printf '%s\n' '$(SIM_FW_DEFINES)' > $(SIM_STAMP); rm -f ${NAME}_sim.elf; })
${NAME}_sim.elf: FLAVOR_CFLAGS = -DSIMULATION $(SIM_FW_DEFINES)
${NAME}_sim.elf: $(SIM_STAMP)

${NAME}.elf ${NAME}_sim.elf: main.c syscalls.c startup.S link.ld Makefile $(LUA_SRC) $(BSP_DIR)/led_key_sw.c
	${CC} ${CFLAGS} -Wall -T link.ld startup.S main.c syscalls.c $(BSP_DIR)/led_key_sw.c $(LUA_SRC) -lm -o $@

%.ihex: %.elf
	${OBJCOPY} -O ihex $^ $@

%.lst: %.elf
	${OBJDUMP} -dSt $^ >$@

%.size: %.elf
	${OBJSIZE}  $^ >$@

clean:
	rm -f ${NAME}.elf ${NAME}.ihex ${NAME}.lst ${NAME}.size ${NAME}_sim.elf ${NAME}_sim.ihex ${NAME}_sim.lst $(SIM_STAMP)

.PHONY: all clean
