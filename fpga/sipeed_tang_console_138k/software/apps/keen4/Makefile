# Commander Keen 4 port: the hardware and simulation images under the app name
# the Tang scripts expect (keen4.*, keen4_sim.*); built in arv/
NAME = keen4
# SIM_FW_DEFINES: extra defines for the simulation image only (run/run's
# SIMULATION_FW_DEFINES, e.g. -DSIM_PERF); .sim_defines records those of the
# last build, and a change rebuilds the simulation objects
SIM_FW_DEFINES ?=
SIM_STAMP      := .sim_defines
$(shell printf '%s\n' '$(SIM_FW_DEFINES)' | cmp -s - $(SIM_STAMP) || { printf '%s\n' '$(SIM_FW_DEFINES)' > $(SIM_STAMP); rm -rf arv/obj_sim $(NAME)_sim.elf; })
all:
	$(MAKE) -C arv OUT=../$(NAME)
	$(MAKE) -C arv OUT=../$(NAME)_sim FLAVOR="-DSIMULATION $(SIM_FW_DEFINES)"
clean:
	$(MAKE) -C arv clean
	rm -f $(NAME).* $(NAME)_sim.* $(SIM_STAMP)
.PHONY: all clean
