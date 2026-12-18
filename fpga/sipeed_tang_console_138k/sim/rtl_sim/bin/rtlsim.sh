#!/bin/bash
# ----------------------------------------------------------------------------
#          _    _           Family:    aRVern System IPs
#         / \__/ \          File:      rtlsim.sh
#        /   /\   \         --------------------------------------------
#    ===/   /=========      Copyright: (c) 2026, aRVern-dev
#      /   / RV \   \       Contact:   arvernsilicon@gmail.com
#     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
#
# SPDX-License-Identifier: BSD-3-Clause
# Full license text is available in the LICENSE file at the repository root.
# ----------------------------------------------------------------------------

###############################################################################
#                            Parameter Check                                  #
###############################################################################
#----------------------------------------------------------------------------
# Memory guard: the simulator is killed above ARV_SIM_MEM_MB of resident memory
# (default 4096). A zero-delay loop in the design makes the simulator's event
# queue grow without bound; this turns it into a failing test instead of an
# exhausted machine. Ctrl-C still stops the simulation.
#----------------------------------------------------------------------------
arv_sim_guard() {
    local lim_mb=${ARV_SIM_MEM_MB:-4096}
    "$@" &
    local pid=$!
    ( peak=0
      while kill -0 $pid 2>/dev/null; do
          rss=$(ps -o rss= -p $pid 2>/dev/null | tr -d ' ')
          if [ -n "$rss" ] && [ "$rss" -gt "$peak" ]; then peak=$rss; fi
          if [ -n "$rss" ] && [ "$rss" -gt $(( lim_mb * 1024 )) ]; then
              kill -9 $pid 2>/dev/null
              echo "ERROR: simulation killed by the memory guard: $(( rss / 1024 )) MB resident (limit ${lim_mb} MB, ARV_SIM_MEM_MB)"
              exit 0
          fi
          sleep 1
      done
      echo "SIM_PEAK_RSS: $(( peak / 1024 )) MB" ) &
    local wd=$!
    trap "kill -9 $pid $wd 2>/dev/null; exit 130" INT TERM
    wait $pid
    local st=$?
    trap - INT TERM
    wait $wd 2>/dev/null
    return $st
}

if [ $# -ne 3 ]; then
  echo "ERROR    : wrong number of arguments"
  echo "USAGE    : rtlsim.sh <top module> <stimulus file> <submit file>"
  echo "Example  : rtlsim.sh tb_arvern_fpga ./stimulus.v ../src/submit.f"
  exit 1
fi

###############################################################################
#                     Check if the required files exist                       #
###############################################################################

if [ ! -e $2 ]; then
    echo "Verilog stimulus file $2 doesn't exist"
    exit 1
fi
if [ ! -e $3 ]; then
    echo "Verilog submit file $3 doesn't exist"
    exit 1
fi

###############################################################################
#              Flatten the submit filelist (resolve nested -f)                #
###############################################################################
# Resolve the IPs' nested -f includes (e.g. the shared arv_primitives library) to
# absolute paths and drop duplicate sources, so the simulator sees a clean,
# self-contained list regardless of cwd. Falls back to the raw file if the
# flattener can't be found.
SCRIPT_DIR="$(dirname "$(realpath "$0")")"
FLATTEN="$SCRIPT_DIR/../../../../../../arvern/sim/rtl_sim/bin/flatten_filelist.py"
SUBMIT_FLAT="./submit_sim.f"
if [ -f "$FLATTEN" ]; then
    python3 "$FLATTEN" "$3" "$SUBMIT_FLAT"
else
    echo "Warning: flatten_filelist.py not found at $FLATTEN; using raw submit file."
    SUBMIT_FLAT="$3"
fi

# ARV_IPS_DIR: another copy of arvern-ips (e.g. a pinned export of a commit)
# in place of the sibling repository, for every IP source and model
if [ -n "${ARV_IPS_DIR:-}" ] && [ "$SUBMIT_FLAT" = "./submit_sim.f" ]; then
    IPS_REAL=$(cd "$SCRIPT_DIR/../../../../../../arvern-ips" && pwd -P)
    sed -i.bak "s#${IPS_REAL}/#${ARV_IPS_DIR%/}/#g" "$SUBMIT_FLAT" && rm -f "$SUBMIT_FLAT.bak"
    echo "arvern-ips from ARV_IPS_DIR: $ARV_IPS_DIR"
fi

###############################################################################
#                         Start verilog simulation                            #
###############################################################################

# Verilator by default: the board tests run millions of cycles.
# VERILOG_SIMULATOR=iverilog selects Icarus (four-state, X propagation).
VERILOG_SIMULATOR=${VERILOG_SIMULATOR:-verilator}

if [ "$VERILOG_SIMULATOR" = iverilog ]; then

    if [ "${SIMULATION_SCREEN:-0}" = 1 ]; then
        echo "ERROR: the virtual screen (-screen) needs Verilator (Icarus has no DPI)"
        exit 1
    fi

    rm -rf simv

    NODUMP=${SIMULATION_NODUMP-0}

    DEFINES=""
    if [ $NODUMP -eq 1 ]; then
        DEFINES="$DEFINES -D NODUMP"
    fi
    if [ -n "$SIMULATION_DEFINES" ]; then
        DEFINES="$DEFINES $SIMULATION_DEFINES"
    fi

    iverilog -o simv -s $1 -c $SUBMIT_FLAT $DEFINES

    echo "Running simulation with: Icarus Verilog (iverilog)"

    if [[ $(uname -s) == CYGWIN* ]]; then
        arv_sim_guard vvp.exe ./simv ${SIMULATION_PLUSARGS:-}
    else
        arv_sim_guard ./simv ${SIMULATION_PLUSARGS:-}
    fi

elif [ "$VERILOG_SIMULATOR" = verilator ]; then

    # Same bench as Icarus, compiled to a binary. The stimulus is `include`d by
    # the bench, hence +incdir+. for stimulus.v. SIMULATION_DEFINES uses the
    # Icarus "-D NAME[=VAL]" syntax and is translated to +define+.
    rm -rf obj_dir
    NODUMP=${SIMULATION_NODUMP-0}
    vargs=""
    if [ $NODUMP -eq 1 ]; then
        vargs="$vargs +define+NODUMP"
    else
        vargs="$vargs --trace"
    fi
    for d in $(echo "${SIMULATION_DEFINES:-}" | sed -e 's/-D */-D/g'); do
        case $d in
            -D*) vargs="$vargs +define+${d#-D}" ;;
        esac
    done
    # C++ optimisation of the model's fast path (ARV_VL_OPT=-O3; Verilator's default is -Os)
    if [ -n "${ARV_VL_OPT:-}" ]; then
        vargs="$vargs -MAKEFLAGS OPT_FAST=${ARV_VL_OPT}"
    fi
    # Virtual board window (SIMULATION_SCREEN=1, SIMULATION_SCREEN_INPUT=0|1)
    sdl_args=""
    if [ "${SIMULATION_SCREEN:-0}" = 1 ]; then
        command -v sdl2-config >/dev/null || { echo "ERROR: -screen needs SDL2 (sdl2-config not found)"; exit 1; }
        vargs="$vargs +define+ARV_VSCREEN +define+ARV_VSCREEN_INPUT=${SIMULATION_SCREEN_INPUT:-1}"
        sdl_args="$SCRIPT_DIR/../../../bench/verilog/vscreen.cpp -CFLAGS $(sdl2-config --cflags | sed 's/ / -CFLAGS /g') -LDFLAGS \"$(sdl2-config --libs)\""
    fi
    echo "Running simulation with: Verilator"
    eval verilator --binary --timing --x-initial unique -j 0 \
        -Wno-fatal -Wno-TIMESCALEMOD -Wno-LATCH -Wno-WIDTHEXPAND -Wno-WIDTHTRUNC --quiet-exit \
        $vargs $sdl_args +incdir+. -f $SUBMIT_FLAT \
        --top-module $1 --Mdir obj_dir -o simv > verilator_build.log 2>&1 \
        || { tail -40 verilator_build.log; exit 1; }
    arv_sim_guard ./obj_dir/simv +verilator+rand+reset+1 ${SIMULATION_PLUSARGS:-}

else

    NODUMP=${SIMULATION_NODUMP-0}
    vargs=""
    if [ $NODUMP -eq 1 ]; then
        vargs="$vargs +define+NODUMP"
    fi

   case $VERILOG_SIMULATOR in
    ncverilog* )
       rm -rf INCA_libs
       vargs="$vargs +access+r +nclicq +define+TRN_FILE" ;;
    vcs* )
       rm -rf csrc simv*
       vargs="$vargs -lca -debug_access+all -sverilog +define+VPD_FILE" ;;
    vsim* )
       if [ -d work ]; then vdel -all; fi
       vlib work
       echo "Running simulation with: Modelsim (vsim)"
       exec vlog +acc=prn -f $SUBMIT_FLAT $vargs -R -c -do "run -all" ;;
   esac

   echo "Running simulation with: $VERILOG_SIMULATOR"
   exec $VERILOG_SIMULATOR -f $SUBMIT_FLAT $vargs
fi
