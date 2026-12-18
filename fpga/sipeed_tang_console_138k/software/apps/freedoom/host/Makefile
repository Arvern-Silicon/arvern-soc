# doomgeneric on the host, headless (dg_host.c): the same engine, patch and
# defines as the Tang build, compiled with the host's cc
DG       = ../doomgeneric/doomgeneric
DG_DEFS  = -DNORMALUNIX -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -DDG_DIRECT_FB -DDG_INLINE_FIXEDMUL \
           -DDG_ARV_SOUND -DDG_CONFIG_FILE
CFLAGS   = -O2 -g $(DG_DEFS) -I$(DG) -w -MMD -MP
DG_SRC   = dummy am_map doomdef doomstat dstrings d_event d_items d_iwad d_loop d_main d_mode d_net \
           f_finale f_wipe g_game hu_lib hu_stuff info i_cdmus i_endoom i_joystick i_scale i_sound \
           i_system i_timer memio m_argv m_bbox m_cheat m_config m_controls m_fixed m_menu m_misc \
           m_random p_ceilng p_doors p_enemy p_floor p_inter p_lights p_map p_maputl p_mobj p_plats \
           p_pspr p_saveg p_setup p_sight p_spec p_switch p_telept p_tick p_user r_bsp r_data r_draw \
           r_main r_plane r_segs r_sky r_things sha1 sounds statdump st_lib st_stuff s_sound tables \
           v_video wi_stuff w_checksum w_file w_main w_wad z_zone w_file_stdc i_input i_video doomgeneric
OBJS     = $(addprefix obj/,$(addsuffix .o,$(DG_SRC))) obj/dg_host.o obj/i_sound_arv.o

dg_host: $(OBJS)
	$(CC) $(OBJS) -lm -o $@
obj/w_file_stdc.o: $(DG)/w_file_stdc.c host_fread.h | obj ; $(CC) $(CFLAGS) -include host_fread.h -c $< -o $@
obj/%.o: $(DG)/%.c | obj ; $(CC) $(CFLAGS) -c $< -o $@
obj/dg_host.o: dg_host.c | obj ; $(CC) $(CFLAGS) -Wall -c $< -o $@
# the Tang build's sound module, its WAV output (-wav)
obj/i_sound_arv.o: ../arv/i_sound_arv.c | obj ; $(CC) $(CFLAGS) -DDG_SOUND_HOST -Wall -c $< -o $@
# the Tang build's game picker, its frames as PPM files
pick_preview: pick_preview.c ../arv/wad_pick.c ../arv/wad_pick.h
	$(CC) -O2 -Wall -o $@ pick_preview.c ../arv/wad_pick.c
obj: ; mkdir -p obj
clean: ; rm -rf obj dg_host pick_preview
.PHONY: clean
-include $(OBJS:.o=.d)
