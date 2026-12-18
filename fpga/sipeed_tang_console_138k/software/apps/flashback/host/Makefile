#----------------------------------------------------------------------------
# flashback host build: the patched engine with the headless SystemStub
# (systemstub_host.cpp), to check the port with the real game data on the
# development machine.
#
#   make                 flashback_host
#   make asan            flashback_host_asan (address + alignment checks)
#   FB_MS=20000 FB_DUMP=frames ./flashback_host   (run from the folder that
#                        holds DATA/, the game's files)
#----------------------------------------------------------------------------
ENGINE   = ../reminiscence
# the engine's own list (its Makefile), without the SDL stub
ENGINE_SRCS = collision cutscene file fs game graphics main menu mixer mod_player piege resource scaler \
              seq_player sfx_player staticres unpack util video
SRCS     = $(ENGINE_SRCS:%=$(ENGINE)/%.cpp) systemstub_host.cpp
CXX      = c++
CXXFLAGS = -std=gnu++11 -O1 -g -funsigned-char -DNDEBUG -DBYPASS_PROTECTION -I$(ENGINE) \
           -Wno-multichar -Wno-write-strings -w

all: flashback_host

flashback_host: $(SRCS) $(ENGINE)/.fetched
	$(CXX) $(CXXFLAGS) $(SRCS) -o $@

flashback_host_asan: $(SRCS) $(ENGINE)/.fetched
	$(CXX) $(CXXFLAGS) -fsanitize=address,alignment -fno-sanitize-recover=alignment $(SRCS) -o $@

asan: flashback_host_asan

$(ENGINE)/.fetched: ../port/reminiscence.patch ../tools/fetch_engine.py
	python3 ../tools/fetch_engine.py

clean:
	rm -rf flashback_host flashback_host_asan *.dSYM

.PHONY: all asan clean
