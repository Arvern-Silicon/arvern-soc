#!/bin/bash
#------------------------------------------------------------------------------
# Build the FPGA bitstream for one firmware app:
#   ./0_create_bitstream.sh [options] <app> [hdmi|lcd]
# The firmware (software/apps/<app>, hardware build) is the program memory's
# initial image. Gowin EDA: gw_sh on PATH, or GOWIN_HOME set to the install
# (on macOS: /Applications/GowinIDE.app/Contents/Resources/Gowin_EDA).
# The display: "hdmi" (the default: BOARD_HDMI=1, TV or monitor on J13, 720 x 480)
# or "lcd" (the RGB panel); the same firmware runs on both.
#
# Gowin's place & route has no seed and is deterministic: the same design and
# options give the same result, run after run. A configuration is a placement
# option, a route option, a seed and a seed length (the top's PNR_SEED and
# PNR_SEED_LEN: an LFSR of that many flops that changes the netlist, so the
# placement; the length moves the result as a whole, the seed spreads it). HDMI
# builds also fix the block RAM sites of the program memory and the I-cache
# (scripts/hdmi_ram_loc.cst; GOWIN_RAM_LOC=0 leaves them to the placer). The builds:
#   (default)     the configuration that last met timing for this display
#                 (last_pass_<display>.txt); if it no longer does, the recipe
#   --recipe      the recipe: placement options 4 and 1 x four seeds x the seed
#                 lengths, route option 0, stopping at the first build that meets timing;
#                 if none does, the near misses (sys_clk short by less than
#                 0.75 MHz) again with route option 2
#   --full        the whole recipe, without stopping at a pass: the best is kept
#   --config po=<0-4>,seed=<hex, 0 = none>[,route=<0-2>][,len=<flops, default 32>]
#                 that one configuration
# Options:
#   --jobs <n>        builds in parallel (default 4)
#   --place <a,b>     the recipe's placement options (default 4,1)
#   --seeds <a,b,..>  the recipe's seeds (default C2B2AE35,85EBCA6B,3A6F2F6E,9E3779B9)
#   --lens <a,b,..>   the recipe's seed lengths (default 256)
# The build kept, when it meets timing with the default settings (none of the
# GOWIN_* experiment variables of scripts/synthesis.tcl set), becomes the
# display's last_pass_<display>.txt. Each build runs in ./WORK_p<po>_s<seed>_r<route>_l<len>;
# the one kept becomes ./WORK. A build that runs longer than GOWIN_RUN_MINUTES
# (default 180) is stopped; a Gowin licence failure is retried every minute.
#
# Result: ./bitstreams/<app>.fs (<app>_hdmi.fs), written only by a build that meets
# timing (a failing one leaves it as it was), reports in ./WORK/arvern_fpga/impl/pnr/;
# the Gowin IDE opens the run as ./WORK/arvern_fpga/arvern_fpga.gprj.
# ./WORK/timing_wires.txt: where the failing paths lose their time
# (scripts/timing_wires.py). Exit status 0: timing met; 2: a bitstream that
# fails timing (the best build); 1: no bitstream.
#------------------------------------------------------------------------------

usage() {
    sed -n '3,31p' "$0" | sed 's/^# \{0,1\}//'
    echo "<app> one of:"
    for d in ../../software/apps/*/ ; do [ -f "$d/Makefile" ] && echo "    - $(basename $d)"; done
    exit 1
}

MODE=default
CONFIG=
JOBS=4
PLACES="4 1"
SEEDS="C2B2AE35 85EBCA6B 3A6F2F6E 9E3779B9"
LENS="256"
NEAR_MHZ=0.75
POS=()
while [ $# -gt 0 ]; do
    case $1 in
        --recipe) MODE=recipe ;;
        --full)   MODE=full ;;
        --config) MODE=config; CONFIG=$2; shift ;;
        --jobs)   JOBS=$2; shift ;;
        --place)  PLACES=$(echo "$2" | tr ',' ' '); shift ;;
        --seeds)  SEEDS=$(echo "$2" | tr ',' ' '); shift ;;
        --lens)   LENS=$(echo "$2" | tr ',' ' '); shift ;;
        -h|--help) usage ;;
        -*) echo "ERROR: unknown option $1"; usage ;;
        *) POS+=("$1") ;;
    esac
    shift
done
[ ${#POS[@]} -ge 1 ] && [ ${#POS[@]} -le 2 ] || usage
APP=${POS[0]}
DISP=${POS[1]:-hdmi}
[ "$DISP" = hdmi ] || [ "$DISP" = lcd ] || usage
SUFFIX=
OVR=${GOWIN_PARAM_OVERRIDES:-}
if [ $DISP = hdmi ]; then
    OVR="${OVR:+$OVR }BOARD_HDMI=1"
    SUFFIX=_hdmi
fi
SAVED=./last_pass_$DISP.txt
softdir=../../software/apps/$APP
if [ ! -d $softdir ]; then
    echo "ERROR: no app $APP"; exit 1
fi

# One configuration: "<po> <seed> <route> <len>" (seed 0: no seed block)
parse_config() {
    local po= seed=0 ro=0 len=32 kv
    for kv in $(echo "$1" | tr ',' ' '); do
        case $kv in
            po=*|place=*) po=${kv#*=} ;;
            seed=*)       seed=$(echo ${kv#*=} | tr 'a-f' 'A-F') ;;
            route=*)      ro=${kv#*=} ;;
            len=*)        len=${kv#*=} ;;
            *) echo "ERROR: --config: unknown item $kv" >&2; return 1 ;;
        esac
    done
    [ -n "$po" ] || { echo "ERROR: --config needs po=<0-4>" >&2; return 1; }
    echo "$po $seed $ro $len"
}
saved_config() {
    [ -f $SAVED ] || return 1
    local po seed ro len
    po=$(sed -n 's/^place_option=//p' $SAVED); seed=$(sed -n 's/^seed=//p' $SAVED)
    ro=$(sed -n 's/^route_option=//p' $SAVED); len=$(sed -n 's/^seed_len=//p' $SAVED)
    [ -n "$po" ] && [ -n "$seed" ] && [ -n "$ro" ] && echo "$po $seed $ro ${len:-32}"
}
if [ $MODE = config ]; then
    ONE=$(parse_config "$CONFIG") || exit 1
fi

# Gowin EDA: gw_sh and its libraries. The DYLD_* variables are always set: macOS
# strips them whenever a system binary (such as /bin/bash) starts
GOWIN_HOME=${GOWIN_HOME:-/Applications/GowinIDE.app/Contents/Resources/Gowin_EDA}
if ! command -v gw_sh >/dev/null 2>&1; then
    if [ ! -x "$GOWIN_HOME/IDE/bin/gw_sh" ]; then
        echo "ERROR: gw_sh not found (set GOWIN_HOME or put gw_sh on PATH)"; exit 1
    fi
    export PATH="$GOWIN_HOME/IDE/bin:$PATH"
fi
export DYLD_FRAMEWORK_PATH="$GOWIN_HOME/IDE/lib" DYLD_LIBRARY_PATH="$GOWIN_HOME/IDE/lib"
export LD_LIBRARY_PATH="$GOWIN_HOME/IDE/lib:$LD_LIBRARY_PATH"

echo " -----------------------------------------------"
echo "|  Firmware: $APP"
echo " -----------------------------------------------"
../../sim/rtl_sim/bin/gen_march_config.sh ../../rtl/verilog/arvern_fpga.v ../../sim/rtl_sim/run/march_config.sh || exit 1
( cd $softdir && make clean > /dev/null && make ) || { echo "ERROR: firmware build failed"; exit 1; }

# A run directory: the firmware image and the filelist
prepare_work() {
    rm -rf ./$1 && mkdir ./$1 && (
        cd ./$1 || exit 1
        IHEX2MEM=../../../../../../arvern/sim/rtl_sim/bin/ihex2mem.py
        ROM_KB=$(sed -n 's/^parameter  *ROM_SIZE  *= *\([0-9]*\)\*1024.*/\1/p' ../../../rtl/verilog/arvern_fpga.v)   # program memory size (arvern_fpga.v)
        [ -n "$ROM_KB" ] || { echo "ERROR: no ROM_SIZE in arvern_fpga.v"; exit 1; }
        python3 $IHEX2MEM -i ../$softdir/$APP.ihex -o pmem.mem -b 0x20000000 -s $((ROM_KB * 1024)) || exit 1
        python3 ../../../sim/rtl_sim/bin/mem_banks.py pmem.mem --banks $((ROM_KB / 8)) > /dev/null || exit 1
        FLATTEN=../../../../../../arvern/sim/rtl_sim/bin/flatten_filelist.py
        python3 "$FLATTEN" --format raw --relative-to "$(pwd)" ../../../rtl/verilog/filelist.f design_files.f || exit 1
        # ARV_IPS_DIR: another copy of arvern-ips (a pinned export) in place of
        # the sibling repository
        if [ -n "${ARV_IPS_DIR:-}" ]; then
            sed -i.bak "s#\(\.\./\)*arvern-ips/#${ARV_IPS_DIR%/}/#g" design_files.f && rm -f design_files.f.bak
        fi
    )
}

# The builds: started, watched and judged here. RESULTS holds one line per
# finished build: "<tag> <po> <seed> <route> <len> <sys_clk Fmax> <met|FAILED|none|stopped> <requirement>"
RESULTS=()
R_PID=(); R_TAG=(); R_T0=()
LIMIT=$(( ${GOWIN_RUN_MINUTES:-180} * 60 ))
kill_tree() { local c; for c in $(pgrep -P $1); do kill_tree $c; done; kill $1 2>/dev/null; }
result_of() { local r; for r in "${RESULTS[@]}"; do [ "${r%% *}" = "$1" ] && { echo "$r"; return 0; }; done; return 1; }
start_build() {   # po seed route len
    local po=$1 seed=$2 ro=$3 tag="p$1_s$2_r$3_l$4" ovr=$OVR
    [ "$seed" = 0 ] || ovr="${ovr:+$ovr }PNR_SEED=32'h$seed PNR_SEED_LEN=$4"
    prepare_work WORK_$tag || return 1
    (
        cd ./WORK_$tag || exit 1
        while :; do
            GOWIN_PLACE_OPTION=$po GOWIN_ROUTE_OPTION=$ro GOWIN_PARAM_OVERRIDES="$ovr" \
                gw_sh ../scripts/synthesis.tcl > ./gowin_synthesis.log 2>&1
            grep -q "License verification failed" ./gowin_synthesis.log || break
            echo "$(date +%H:%M) licence failure, retrying" >> ./licence_retries.txt
            sleep 60
        done
    ) &
    R_PID+=($!); R_TAG+=($tag); R_T0+=($(date +%s))
    echo "  $(date +%H:%M) start  $tag (./WORK_$tag/gowin_synthesis.log)"
}
judge() {   # tag status-if-no-bitstream -> RESULTS line
    local tag=$1 pnr=./WORK_$1/arvern_fpga/impl/pnr sum fmax=- req=- st=$2 r
    r=(${tag//[psrl_]/ })
    if [ -f $pnr/arvern_fpga.fs ]; then
        sum=$(python3 ./scripts/timing_summary.py $pnr)
        fmax=$(echo "$sum" | sed -n 's/^ *sys_clk: Fmax \([0-9.]*\).*/\1/p')
        req=$(echo "$sum" | sed -n 's/^ *sys_clk: .*requirement \([0-9.]*\) MHz.*/\1/p')
        if echo "$sum" | grep -q FAILED; then st=FAILED; else st=met; fi
    fi
    RESULTS+=("$tag ${r[0]} ${r[1]} ${r[2]} ${r[3]} $fmax $st $req")
    echo "  $(date +%H:%M) done   $tag: sys_clk Fmax $fmax MHz, $st"
}
# run_set <stop at a pass: 1|0> "<po> <seed> <route> <len>"... : a build already
# judged in this run is not built again (same configuration, same result)
run_set() {
    local stop=$1 q i n pid tag running passed=
    shift
    local QUEUE=("$@")
    while :; do
        while [ ${#R_PID[@]} -lt $JOBS ] && [ ${#QUEUE[@]} -gt 0 ] && [ -z "$passed" ]; do
            q=(${QUEUE[0]}); QUEUE=("${QUEUE[@]:1}")
            tag="p${q[0]}_s${q[1]}_r${q[2]}_l${q[3]}"
            if result_of $tag > /dev/null; then
                echo "  $tag: built already in this run"
                [ $stop = 1 ] && result_of $tag | grep -q " met " && passed=$tag
                continue
            fi
            start_build ${q[0]} ${q[1]} ${q[2]} ${q[3]}
        done
        [ ${#R_PID[@]} -eq 0 ] && break
        sleep 20
        running=()
        for i in "${!R_PID[@]}"; do
            pid=${R_PID[$i]}; tag=${R_TAG[$i]}
            if [ -n "$passed" ]; then
                kill_tree $pid; wait $pid 2>/dev/null; RESULTS+=("$tag - - - - - stopped -")
                echo "  $(date +%H:%M) stop   $tag ($passed meets timing)"
            elif ! kill -0 $pid 2>/dev/null; then
                wait $pid 2>/dev/null; judge $tag none
                [ $stop = 1 ] && result_of $tag | grep -q " met " && passed=$tag
            elif [ $(( $(date +%s) - ${R_T0[$i]} )) -gt $LIMIT ]; then
                kill_tree $pid; wait $pid 2>/dev/null; judge $tag timeout
            else
                running+=($i)
            fi
        done
        local P2=() T2=() Z2=()
        for i in "${running[@]}"; do P2+=(${R_PID[$i]}); T2+=(${R_TAG[$i]}); Z2+=(${R_T0[$i]}); done
        R_PID=("${P2[@]}"); R_TAG=("${T2[@]}"); R_T0=("${Z2[@]}")
    done
}
any_met() { local r; for r in "${RESULTS[@]}"; do case $r in *" met "*) return 0 ;; esac; done; return 1; }
recipe() {   # stop at a pass: 1|0
    local s p l r f q NEAR=()
    local SET=()
    for l in $LENS; do for s in $SEEDS; do for p in $PLACES; do SET+=("$p $s 0 $l"); done; done; done
    echo "  recipe: placement options $PLACES x seeds $SEEDS x seed lengths $LENS, route option 0"
    run_set $1 "${SET[@]}"
    [ $1 = 1 ] && any_met && return
    # the near misses, best first, again with route option 2
    for r in "${RESULTS[@]}"; do
        f=($r)
        [ "${f[3]}" = 0 ] && [ "${f[6]}" = FAILED ] && [ "${f[5]}" != - ] && [ "${f[7]}" != - ] || continue
        awk -v a="${f[5]}" -v b="${f[7]}" -v n=$NEAR_MHZ 'BEGIN { exit !(b - a < n) }' && NEAR+=("${f[5]} ${f[1]} ${f[2]} ${f[4]}")
    done
    [ ${#NEAR[@]} -gt 0 ] || return
    SET=()
    while read -r f p s l; do SET+=("$p $s 2 $l"); done < <(printf '%s\n' "${NEAR[@]}" | sort -rn)
    echo "  near misses again with route option 2: ${#SET[@]}"
    run_set $1 "${SET[@]}"
}

echo " -----------------------------------------------"
echo "|  Synthesis, place & route, bitstream ($DISP)"
echo " -----------------------------------------------"
rm -rf ./WORK_p*_s*_r*
case $MODE in
    config) run_set 1 "$ONE" ;;
    recipe) recipe 1 ;;
    full)   recipe 0 ;;
    default)
        if CFG=$(saved_config); then
            echo "  the last configuration that met timing ($SAVED): $CFG"
            run_set 1 "$CFG"
            any_met || { echo "  it no longer meets timing: the recipe"; recipe 1; }
        else
            echo "  no $SAVED: the recipe"
            recipe 1
        fi ;;
esac

# The build kept: the first to meet timing (--full: the fastest that does), else the fastest
BEST=
if [ $MODE != full ]; then
    for r in "${RESULTS[@]}"; do case $r in *" met "*) BEST=$r; break ;; esac; done
fi
if [ -z "$BEST" ]; then   # the fastest, those meeting timing first
    BEST=$(for r in "${RESULTS[@]}"; do
               f=($r); [ "${f[5]}" != - ] || continue
               [ "${f[6]}" = met ] && m=1 || m=0
               echo "$m ${f[5]} $r"
           done | sort -k1,1n -k2,2n | tail -1 | cut -d' ' -f3-)
fi
echo ""
for r in "${RESULTS[@]}"; do f=($r); printf "  %-27s sys_clk Fmax %-8s %s\n" ${f[0]} ${f[5]} ${f[6]}; done
[ -n "$BEST" ] || { echo "ERROR: no build produced a bitstream (see ./WORK_*/gowin_synthesis.log)"; exit 1; }
f=($BEST)
echo "  kept: ${f[0]}"
rm -rf ./WORK && mv ./WORK_${f[0]} ./WORK

python3 ./scripts/timing_summary.py ./WORK/arvern_fpga/impl/pnr
python3 ./scripts/timing_wires.py ./WORK/arvern_fpga/impl/pnr > ./WORK/timing_wires.txt 2>&1
echo "Routing of the failing paths: ./WORK/timing_wires.txt"
echo ""

if [ "${f[6]}" != met ]; then
    echo "TIMING FAILED (sys_clk Fmax ${f[5]} MHz, requirement ${f[7]} MHz)"
    echo "./bitstreams/$APP$SUFFIX.fs left as it was; the failing bitstream: ./WORK/arvern_fpga/impl/pnr/arvern_fpga.fs"
    exit 2
fi
mkdir -p bitstreams
cp -f ./WORK/arvern_fpga/impl/pnr/arvern_fpga.fs ./bitstreams/$APP$SUFFIX.fs
echo "Bitstream: ./bitstreams/$APP$SUFFIX.fs"
# A configuration that meets timing becomes the display's saved one, when it
# was built with the default settings (no experiment variable set)
EXP=
for v in GOWIN_SYS_PERIOD GOWIN_EXTRA_OPTS GOWIN_PARAM_OVERRIDES GOWIN_MAP_OPTION GOWIN_RETIMING GOWIN_FP_ARGS GOWIN_RAM_LOC GOWIN_INC_PLACE GOWIN_RPT_PATHS; do
    [ -n "${!v:-}" ] && EXP="$EXP $v"
done
if [ -n "$EXP" ]; then
    echo "Not saved in $SAVED: built with$EXP"
elif [ "$(saved_config) $(sed -n 's/^sys_clk_fmax_mhz=//p' $SAVED 2>/dev/null)" != "${f[1]} ${f[2]} ${f[3]} ${f[4]} ${f[5]}" ]; then
    {
        echo "# The last configuration that met timing for the $DISP build (0_create_bitstream.sh"
        echo "# builds it first; --recipe searches again). Gowin's place & route is"
        echo "# deterministic: the same design and configuration give the same result."
        echo "place_option=${f[1]}"
        echo "route_option=${f[3]}"
        echo "seed=${f[2]}"
        echo "seed_len=${f[4]}"
        echo "sys_clk_fmax_mhz=${f[5]}"
        [ $DISP = hdmi ] && echo "ram_loc=scripts/hdmi_ram_loc.cst, $(grep -c '^INS_LOC' ./WORK/arvern_fpga/design.cst) sites applied"
    } > $SAVED
    echo "Saved configuration: $SAVED"
fi
exit 0
