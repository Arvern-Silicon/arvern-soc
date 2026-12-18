# Freedoom on the Tang: the hardware and simulation images under the app name
# the Tang scripts expect (freedoom.*, freedoom_sim.*); built in arv/ from the
# engine that tools/fetch_engine.py fetches and patches into doomgeneric/
NAME = freedoom
ENGINE_STAMP = doomgeneric/.fetched
# SIM_FW_DEFINES: extra defines for the simulation image only (run/run's
# SIMULATION_FW_DEFINES); .sim_defines records those of the last build, and a
# change rebuilds the simulation objects
SIM_FW_DEFINES ?=
SIM_STAMP      := .sim_defines
$(shell printf '%s\n' '$(SIM_FW_DEFINES)' | cmp -s - $(SIM_STAMP) || { printf '%s\n' '$(SIM_FW_DEFINES)' > $(SIM_STAMP); rm -rf arv/obj_sim $(NAME)_sim.elf; })
all: $(ENGINE_STAMP)
	$(MAKE) -C arv OUT=../$(NAME)
	$(MAKE) -C arv OUT=../$(NAME)_sim FLAVOR="-DSIMULATION $(SIM_FW_DEFINES)"
# The engine: fetched again (and every object rebuilt) when the port's patch changes
$(ENGINE_STAMP): port/doomgeneric.patch tools/fetch_engine.py
	python3 tools/fetch_engine.py
	rm -rf arv/obj arv/obj_sim
# The simulation's card (sim/sd_image.*): the Phase 1 IWAD trimmed to the
# lumps the host build reads in the simulation's run (the first demo as a
# timedemo, to its end: a run may start anywhere in it from a checkpoint;
# SIM_FRAMES=<n> for the first n frames only)
SIM_FRAMES ?=
data/FDOOM1.WAD:
	python3 tools/fetch_data.py
sim-card: data/FDOOM1.WAD $(ENGINE_STAMP)
	$(MAKE) -C host
	rm -rf sim/wad_sim && mkdir -p sim/wad_sim/run
	cd sim/wad_sim/run && ../../../host/dg_host $(if $(SIM_FRAMES),-frames $(SIM_FRAMES)) -lumplog ../lumps.txt \
	    -iwad ../../../data/FDOOM1.WAD -timedemo demo1 > ../host.log || test -s ../lumps.txt
	python3 tools/make_sim_wad.py data/FDOOM1.WAD sim/wad_sim/lumps.txt sim/wad_sim/FDOOM1.WAD
	python3 sim/gen_sdimage.py sim sim/wad_sim/FDOOM1.WAD
clean:
	$(MAKE) -C arv clean
	$(MAKE) -C host clean
	rm -f $(NAME).* $(NAME)_sim.* $(SIM_STAMP)
.PHONY: all clean sim-card
