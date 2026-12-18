# render_music (host): Chocolate Doom's OPL music player and the Nuked OPL3
# emulator (fetched into choco/ by ../fetch_opl.py, unmodified) with this
# folder's driver and shims. GPL-2.0 as a whole (it links the player).
#
#   make                     fetches choco/ when missing, builds render_music
#   make music IWAD=../../data/FDOOM1.WAD OUT=out/phase1    renders the songs (and WAVs)
CHOCO    = choco
CFLAGS   = -O2 -w -Iinc -I$(CHOCO)/src -I$(CHOCO)/opl
SRC      = render_music.c $(CHOCO)/src/i_oplmusic.c $(CHOCO)/src/midifile.c $(CHOCO)/src/mus2mid.c \
           $(CHOCO)/src/memio.c $(CHOCO)/opl/opl3.c $(CHOCO)/opl/opl_queue.c

render_music: $(CHOCO)/.fetched render_music.c inc/config.h inc/SDL_endian.h
	$(CC) $(CFLAGS) $(SRC) -lm -o $@

$(CHOCO)/.fetched: ../fetch_opl.py
	python3 ../fetch_opl.py $(abspath $(CHOCO))

music: render_music
	mkdir -p $(OUT)
	./render_music $(IWAD) $(OUT) --wav

clean: ; rm -rf $(CHOCO) render_music
.PHONY: music clean
