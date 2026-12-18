# ----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          File:      Makefile (bench_lvgl)
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
# ----------------------------------------------------------------------------
# The LVGL cache benchmark: the LVGL demo (../lvgl_demo: its sources, LVGL
# configuration, start-up and linker script, as they are) built for the
# simulation in its benchmark mode (LVGL_SIM_BENCH: LVGL's clock moves one
# refresh period per main-loop pass, so every build renders the same frames;
# SIM_PERF: the bench's per-frame marker and wait marker). Simulation image
# only (bench_lvgl_sim.*). BENCH_FRAMES: the frames rendered.
# ----------------------------------------------------------------------------
NAME      = bench_lvgl
DEMO      = ../lvgl_demo
ROOT      = $(abspath ../../../../../..)
BSP       = ../../bsp
LVGL      = ../../lib/lvgl
BLNS_SW   = $(ROOT)/arvern-belenos/sw
BLNS_PLATFORM = -I$(abspath ../../bsp) -DBLNS_PLATFORM_HEADER='"tang_blns.h"'
ACLINT_SW = $(ROOT)/arvern-ips/ahb_aclint/sw
USB_SW    = $(ROOT)/arvern-ips/apb_usb_host/sw

CC        = riscv-none-elf-gcc
SIZE      = riscv-none-elf-size
OBJCOPY   = riscv-none-elf-objcopy
MARCH     = rv32emc_zbb_zba_zbs_zbc_zicsr_zcb
MABI      = ilp32e
MAKEFLAGS += -j8

BENCH_FRAMES ?= 48
SIM_FW_DEFINES ?=
INC       = -I$(DEMO) -I$(LVGL) -I$(BSP) -I$(BLNS_SW)/include -I$(BLNS_SW)/lvgl $(BLNS_PLATFORM) \
            -I$(ACLINT_SW)/include -I$(USB_SW)/include -I$(USB_SW)/hid
BASE      = -march=$(MARCH) -mabi=$(MABI) -g -Os -flto -msave-restore -std=gnu11 \
            -ffunction-sections -fdata-sections -DLV_CONF_INCLUDE_SIMPLE $(INC) -MMD -MP
LDFLAGS   = -march=$(MARCH) -mabi=$(MABI) -Os -flto=auto -msave-restore -nostartfiles -T $(DEMO)/link.ld \
            -Wl,--gc-sections --specs=nano.specs
BENCH_DEFS = -DSIMULATION -DLVGL_SIM_BENCH -DSIM_PERF -DBENCH_FRAMES=$(BENCH_FRAMES)u $(SIM_FW_DEFINES)

APP       = main.c board.c
LV_SRCS   = $(shell find $(LVGL)/src -name '*.c') $(wildcard $(LVGL)/*.c)
DRV_SRCS  = $(BLNS_SW)/lvgl/lv_belenos.c $(BLNS_SW)/src/belenos.c $(BLNS_SW)/src/blns_gpu.c $(BLNS_SW)/src/blns_dpi.c \
            $(BLNS_SW)/src/blns_ddc.c $(BLNS_SW)/src/blns_hotplug.c \
            $(ACLINT_SW)/src/ahb_aclint.c $(BSP)/led_key_sw.c $(BSP)/tang_video.c \
            $(USB_SW)/src/apb_usb_host.c $(USB_SW)/hid/apb_usb_host_hid.c
LV_OBJS   = $(patsubst $(LVGL)/%.c,obj/lib/lvgl/%.o,$(LV_SRCS))
DRV_OBJS  = $(addprefix obj/lib/drv/,$(notdir $(DRV_SRCS:.c=.o)))
LIB_OBJS  = $(LV_OBJS) $(DRV_OBJS) obj/lib/startup.o

all: $(NAME)_sim.elf

# The defines: a change rebuilds the application
STAMP := obj/.defines
$(shell mkdir -p obj; printf '%s\n' '$(BENCH_DEFS)' | cmp -s - $(STAMP) || printf '%s\n' '$(BENCH_DEFS)' > $(STAMP))

$(NAME)_sim.elf: $(addprefix obj/sim/,$(APP:.c=.o)) $(LIB_OBJS) $(DEMO)/link.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$(NAME)_sim.map $(filter %.o,$^) -lm -o $@
	$(SIZE) $@
	$(OBJCOPY) -O ihex $@ $(NAME)_sim.ihex

obj/sim/%.o: $(DEMO)/%.c Makefile $(STAMP)
	@mkdir -p $(@D)
	$(CC) $(BASE) -Wall -Wextra $(BENCH_DEFS) -c $< -o $@
obj/lib/lvgl/%.o: $(LVGL)/%.c $(DEMO)/lv_conf.h Makefile
	@mkdir -p $(@D)
	$(CC) $(BASE) -c $< -o $@
obj/lib/startup.o: $(DEMO)/startup.S
	@mkdir -p $(@D)
	$(CC) -march=$(MARCH) -mabi=$(MABI) -c $< -o $@

define drv_rule
obj/lib/drv/$(notdir $(1:.c=.o)): $(1) Makefile
	@mkdir -p $$(@D)
	$$(CC) $$(BASE) -Wall -c $$< -o $$@
endef
$(foreach s,$(DRV_SRCS),$(eval $(call drv_rule,$(s))))

-include $(shell find obj -name '*.d' 2>/dev/null)

clean:
	rm -rf obj $(NAME)_sim.elf $(NAME)_sim.ihex $(NAME)_sim.map

.PHONY: all clean
