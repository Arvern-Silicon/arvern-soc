# doomgeneric for the Tang Console 138K (the engine fetched into ../doomgeneric)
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
DG       = ../doomgeneric/doomgeneric

CC       = riscv-none-elf-gcc
SIZE     = riscv-none-elf-size
MARCH    = rv32emc_zbb_zba_zbs_zbc_zicsr_zcb
MABI     = ilp32e
# The engine at 8 bpp (palette indices: the Belenos frame format), 320 x 200,
# drawing straight into VRAM frame B (DG_DIRECT_FB, link.ld), its light tables
# in the scratch SRAM (DG_COLORMAPS_SECTION, link.ld), the spans drawn by
# Belenos (DG_DRAW_HOOKS, dg_gpu.c), without the engine's debugging range checks
# (DG_NO_RANGECHECK: the host build keeps them), FixedMul inline (DG_INLINE_FIXEDMUL), the
# sound effects and music on the I2S master (DG_ARV_SOUND, i_sound_arv.c), the saved games in
# the game's folder under an 8.3 name (DG_SAVEGAME_DIR: the card has no long names), an empty save
# slot named after the map so that the gamepad saves with Enter (DG_SAVE_DEFAULT_NAME), the settings
# file read at start and written with each saved game, without the key bindings (DG_CONFIG_FILE), the
# game's Quit an exit(0), back to the boot menu (DG_QUIT_EXIT, syscalls.c _exit)
DG_DEFS  = -DNORMALUNIX -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -DDG_DIRECT_FB \
           -DDG_COLORMAPS_SECTION='".sram_colormaps"' -DDG_DRAW_HOOKS -DDG_NO_RANGECHECK \
           -DDG_INLINE_FIXEDMUL -DDG_ARV_SOUND -DDG_SAVEGAME_DIR='"SAVEGAME/"' \
           -DDG_SAVE_DEFAULT_NAME -DDG_CONFIG_FILE -DDG_QUIT_EXIT
# OUT: image name; FLAVOR: extra defines (-DSIMULATION for the board-level simulation)
OUT     ?= freedoom
FLAVOR  ?=
O        = obj$(if $(FLAVOR),_sim)
INC      = -I. -I$(DG) -I$(FATFS) -I$(BSP) -I$(SPI_SW)/include -I$(SPI_SW)/sd -I$(BLNS_SW)/include $(BLNS_PLATFORM) \
           -I$(ACLINT_SW)/include -I$(USB_SW)/include -I$(USB_SW)/hid -I$(I2S_SW)/include -I$(PLIC_SW)/include
# Link-time optimisation over the whole program (the engine's small functions
# inline across files); -Wno-lto-type-mismatch: info.c declares the action
# functions without their parameters, as the original source does
LTO     ?= -flto
CFLAGS   = -march=$(MARCH) -mabi=$(MABI) -g -O2 -ffunction-sections -fdata-sections $(LTO) $(DG_DEFS) $(FLAVOR) -MMD -MP $(INC)
LDFLAGS  = -march=$(MARCH) -mabi=$(MABI) -O2 $(LTO) -Wno-lto-type-mismatch -nostartfiles -T link.ld -Wl,--gc-sections -Wl,-Map,$(OUT).map

# The engine: the DE25 port's set (no network; sound effects and music through i_sound_arv.c)
DG_SRC   = dummy am_map doomdef doomstat dstrings d_event d_items d_iwad d_loop d_main d_mode d_net \
           f_finale f_wipe g_game hu_lib hu_stuff info i_cdmus i_endoom i_joystick i_scale i_sound \
           i_system i_timer memio m_argv m_bbox m_cheat m_config m_controls m_fixed m_menu m_misc \
           m_random p_ceilng p_doors p_enemy p_floor p_inter p_lights p_map p_maputl p_mobj p_plats \
           p_pspr p_saveg p_setup p_sight p_spec p_switch p_telept p_tick p_user r_bsp r_data r_draw \
           r_main r_plane r_segs r_sky r_things sha1 sounds statdump st_lib st_stuff s_sound tables \
           v_video wi_stuff w_checksum w_file w_main w_wad z_zone w_file_stdc i_input i_video doomgeneric
OBJS     = $(addprefix $(O)/dg_,$(addsuffix .o,$(DG_SRC))) \
           $(O)/dg_tang.o $(O)/dg_gpu.o $(O)/syscalls.o $(O)/startup.o $(O)/ff.o $(O)/sd_diskio.o \
           $(O)/apb_spi.o $(O)/apb_spi_sd.o \
           $(O)/belenos.o $(O)/blns_dpi.o $(O)/blns_gpu.o $(O)/blns_ddc.o $(O)/blns_hotplug.o \
           $(O)/ahb_aclint.o $(O)/led_key_sw.o $(O)/tang_video.o $(O)/apb_usb_host.o $(O)/apb_usb_host_hid.o \
           $(O)/i_sound_arv.o $(O)/apb_i2s.o $(O)/ahb_plic.o $(O)/wad_pick.o

$(OUT).elf: $(OBJS) link.ld
	$(CC) $(LDFLAGS) $(OBJS) -lm -o $@
	$(SIZE) $@
	riscv-none-elf-objcopy -O ihex $@ $(OUT).ihex

$(O)/dg_%.o: $(DG)/%.c | $(O) ; $(CC) $(CFLAGS) -w -c $< -o $@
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
$(O)/startup.o: startup.S sim_ckpt.h | $(O) ; $(CC) -march=$(MARCH) -mabi=$(MABI) $(FLAVOR) -c $< -o $@
$(O): ; mkdir -p $(O)
# Each object also depends on the headers it includes (-MMD: $(O)/*.d)
$(OBJS): Makefile
-include $(OBJS:.o=.d)

clean: ; rm -rf obj obj_sim *.elf *.map *.ihex
