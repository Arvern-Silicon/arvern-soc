# Prince of Persia port: the hardware and simulation images under the app name
# the Tang scripts expect (prince.*, prince_sim.*); built in arv/. `make data`
# fetches the game data and makes the card's files (tools/fetch_data.py).
# DEFS: extra defines for both images, e.g. DEFS=-DARV_PRESENT_COPY (the
# single displayed frame's present, for comparison; make clean first: the
# objects do not depend on it).
NAME = prince
DEFS ?=
# SIM_FW_DEFINES: extra defines for the simulation image only (run/run's
# SIMULATION_FW_DEFINES, e.g. -DSIM_PERF); .sim_defines records those of the
# last build, and a change rebuilds the simulation objects
SIM_FW_DEFINES ?=
SIM_STAMP      := .sim_defines
$(shell printf '%s\n' '$(SIM_FW_DEFINES)' | cmp -s - $(SIM_STAMP) || { printf '%s\n' '$(SIM_FW_DEFINES)' > $(SIM_STAMP); rm -rf arv/obj_sim $(NAME)_sim.elf; })
all:
	$(MAKE) -C arv OUT=../$(NAME) DEFS="$(DEFS)"
	$(MAKE) -C arv OUT=../$(NAME)_sim FLAVOR="-DSIMULATION $(SIM_FW_DEFINES)" DEFS="$(DEFS)"
data:
	python3 tools/fetch_data.py data
clean:
	$(MAKE) -C arv clean
	rm -f $(NAME).* $(NAME)_sim.* $(SIM_STAMP)
.PHONY: all data clean
