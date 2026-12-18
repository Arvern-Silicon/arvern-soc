# REminiscence (Flashback) for the Tang Console 138K (the engine fetched into ../reminiscence)
ROOT     = $(abspath ../../../../../../..)
BSP      = ../../../bsp
FATFS    = ../../../lib/fatfs
SPI_SW   = $(ROOT)/arvern-ips/apb_spi/sw
BLNS_SW  = $(ROOT)/arvern-belenos/sw
BLNS_PLATFORM = -I$(abspath ../../../bsp) -DBLNS_PLATFORM_HEADER='"tang_blns.h"'   # the board's Belenos features (belenos_hw.h)
ACLINT_SW = $(ROOT)/arvern-ips/ahb_aclint/sw
USB_SW   = $(ROOT)/arvern-ips/apb_usb_host/sw
I2S_SW   = $(ROOT)/arvern-ips/apb_i2s/sw
PLIC_SW  = $(ROOT)/arvern-ips/ahb_plic/sw
ENGINE   = ../reminiscence

CC       = riscv-none-elf-gcc
CXX      = riscv-none-elf-g++
SIZE     = riscv-none-elf-size
MARCH    = rv32emc_zbb_zba_zbs_zbc_zicsr_zcb
MABI     = ilp32e
# The engine's defines: no copy protection screen (BYPASS_PROTECTION), its
# debugging messages and assertions compiled out (NDEBUG, the port's patch)
FB_DEFS  = -DBYPASS_PROTECTION -DNDEBUG
# OUT: image name; FLAVOR: extra defines (-DSIMULATION for the board-level simulation)
OUT     ?= flashback
FLAVOR  ?=
O        = obj$(if $(FLAVOR),_sim)
INC      = -Iinclude -I. -I$(ENGINE) -I$(FATFS) -I$(BSP) -I$(SPI_SW)/include -I$(SPI_SW)/sd -I$(BLNS_SW)/include \
           $(BLNS_PLATFORM) -I$(ACLINT_SW)/include -I$(USB_SW)/include -I$(USB_SW)/hid -I$(I2S_SW)/include \
           -I$(PLIC_SW)/include
COMMON   = -march=$(MARCH) -mabi=$(MABI) -g -Os -mstrict-align -ffunction-sections -fdata-sections \
           $(FB_DEFS) $(FLAVOR) -MMD -MP $(INC)
CFLAGS   = $(COMMON)
# C++ without exceptions, run-time type information, guarded local statics
# or atexit-registered destructors: the engine uses none of them (cxxrt.cpp
# is the run-time it needs)
CXXFLAGS = $(COMMON) -std=gnu++11 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit \
           -Wno-multichar
LDFLAGS  = -march=$(MARCH) -mabi=$(MABI) --specs=nano.specs -nostartfiles -T link.ld -Wl,--gc-sections \
           -Wl,-Map,$(OUT).map

# The engine: its own list (its Makefile), without its SDL stub
FB_SRC   = collision cutscene file fs game graphics main menu mixer mod_player piege resource scaler \
           seq_player sfx_player staticres unpack util video
OBJS     = $(addprefix $(O)/fb_,$(addsuffix .o,$(FB_SRC))) \
           $(O)/systemstub_tang.o $(O)/cxxrt.o $(O)/audio_tang.o $(O)/dirent_fatfs.o $(O)/premain.o \
           $(O)/syscalls.o $(O)/startup.o $(O)/ff.o $(O)/sd_diskio.o $(O)/apb_spi.o $(O)/apb_spi_sd.o \
           $(O)/belenos.o $(O)/blns_dpi.o $(O)/blns_gpu.o $(O)/blns_ddc.o $(O)/blns_hotplug.o \
           $(O)/ahb_aclint.o $(O)/led_key_sw.o $(O)/tang_video.o $(O)/apb_usb_host.o $(O)/apb_usb_host_hid.o \
           $(O)/apb_i2s.o $(O)/ahb_plic.o

$(OUT).elf: $(OBJS) link.ld
	$(CC) $(LDFLAGS) $(OBJS) -lm -o $@
	$(SIZE) $@
	riscv-none-elf-objcopy -O ihex $@ $(OUT).ihex

$(O)/fb_%.o: $(ENGINE)/%.cpp | $(O) ; $(CXX) $(CXXFLAGS) -w -c $< -o $@
$(O)/%.o: %.cpp | $(O) ; $(CXX) $(CXXFLAGS) -Wall -c $< -o $@
$(O)/%.o: $(BLNS_SW)/src/%.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/ahb_aclint.o: $(ACLINT_SW)/src/ahb_aclint.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/led_key_sw.o: $(BSP)/led_key_sw.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/tang_video.o: $(BSP)/tang_video.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/ff.o: $(FATFS)/ff.c | $(O) ; $(CC) $(CFLAGS) -w -c $< -o $@
$(O)/sd_diskio.o: $(FATFS)/sd_diskio.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/apb_spi.o: $(SPI_SW)/src/apb_spi.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/apb_spi_sd.o: $(SPI_SW)/sd/apb_spi_sd.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/apb_usb_host.o: $(USB_SW)/src/apb_usb_host.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/apb_usb_host_hid.o: $(USB_SW)/hid/apb_usb_host_hid.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/apb_i2s.o: $(I2S_SW)/src/apb_i2s.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/ahb_plic.o: $(PLIC_SW)/src/ahb_plic.c | $(O) ; $(CC) $(CFLAGS) -c $< -o $@
$(O)/%.o: %.c | $(O) ; $(CC) $(CFLAGS) -Wall -c $< -o $@
$(O)/startup.o: startup.S | $(O) ; $(CC) -march=$(MARCH) -mabi=$(MABI) -c $< -o $@
$(O): ; mkdir -p $(O)
# Each object also depends on the headers it includes (-MMD: $(O)/*.d)
$(OBJS): Makefile
-include $(OBJS:.o=.d)

clean: ; rm -rf obj obj_sim *.elf *.map *.ihex
