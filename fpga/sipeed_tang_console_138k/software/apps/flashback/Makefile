# Flashback on the Tang: the hardware and simulation images under the app
# name the Tang scripts expect (flashback.*, flashback_sim.*); built in arv/
# from the engine that tools/fetch_engine.py fetches and patches into
# reminiscence/
NAME = flashback
ENGINE_STAMP = reminiscence/.fetched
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
$(ENGINE_STAMP): port/reminiscence.patch tools/fetch_engine.py
	python3 tools/fetch_engine.py
	rm -rf arv/obj arv/obj_sim
clean:
	$(MAKE) -C arv clean
	$(MAKE) -C host clean
	rm -f $(NAME).* $(NAME)_sim.* $(SIM_STAMP)
.PHONY: all clean
