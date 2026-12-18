# Timing review report (run on $RTC_DIR/chip_example.ddc): for each cache block, its RAMs and the SDRAM
# controller, the worst internal paths, the worst paths into and out of the block, the number of violating
# endpoints, and full paths (every cell) for the worst of each kind.
source ./library.tcl
set rd results
if {[info exists ::env(RTC_DIR)]} { set rd $::env(RTC_DIR) }
read_ddc $rd/chip_example.ddc
current_design chip_example
link
source ./constraints.tcl
set H ahb_bus_system_inst/sdram_mem_inst
set fo $rd/rt_timing_review.txt
set blocks [list icache ${H}/g_cache?u_icache dcache ${H}/g_cache?u_dcache sdram_ctrl ${H}/u_ctrl \
                 icram ${H}/g_cache?u_icram dcram ${H}/g_cache?u_dcram core dut]
set ckp [all_registers -clock_pins]
set dtp [all_registers -data_pins]
redirect $fo { echo "=== timing review report: $rd" }
redirect -append $fo { report_timing -max_paths 1 -path_type short }
foreach {nm inst} $blocks {
    set fr [filter_collection $ckp "full_name =~ ${inst}/*"]
    set to [filter_collection $dtp "full_name =~ ${inst}/*"]
    if {[string match *ram $nm]} {
        # memory macros: from their clock pins, to their other inputs
        set mc [get_cells -hier * -filter "full_name =~ ${inst}/* && is_hierarchical == false && ref_name =~ ts130*"]
        set fr [get_pins -of_objects $mc -filter "name == CLK"]
        set to [get_pins -of_objects $mc -filter "direction == in && name != CLK"]
    }
    set n  [sizeof_collection $fr]
    redirect -append $fo { echo "" ; echo "################ $nm ($inst): $n start pins, [sizeof_collection $to] end pins" }
    if {$n == 0} { continue }
    set rg $fr
    set vin  [sizeof_collection [get_timing_paths -to   $to -max_paths 100000 -nworst 1 -slack_lesser_than 0]]
    set vout [sizeof_collection [get_timing_paths -from $fr -max_paths 100000 -nworst 1 -slack_lesser_than 0]]
    set vint [sizeof_collection [get_timing_paths -from $fr -to $to -max_paths 100000 -nworst 1 -slack_lesser_than 0]]
    redirect -append $fo { echo "=== $nm violating endpoints: into $vin, from $vout, internal $vint" }
    redirect -append $fo { echo "=== $nm internal (worst 25)" ; report_timing -from $fr -to $to -max_paths 25 -nworst 1 -path_type short }
    redirect -append $fo { echo "=== $nm into (worst 25)"     ; report_timing -to   $to -max_paths 25 -nworst 1 -path_type short }
    redirect -append $fo { echo "=== $nm out of (worst 25)"   ; report_timing -from $fr -max_paths 25 -nworst 1 -path_type short }
    redirect -append $fo { echo "=== $nm near-critical endpoints (slack < 0.3, short)" ; report_timing -to $to -max_paths 3000 -nworst 1 -slack_lesser_than 0.3 -path_type short }
    redirect -append $fo { echo "=== $nm internal worst, full" ; report_timing -from $fr -to $to -max_paths 2 -nworst 1 -input_pins -nets -transition_time }
    redirect -append $fo { echo "=== $nm into worst, full"     ; report_timing -to   $to -max_paths 2 -nworst 1 -input_pins -nets -transition_time }
    redirect -append $fo { echo "=== $nm out of worst, full"   ; report_timing -from $fr -max_paths 2 -nworst 1 -input_pins -nets -transition_time }
}
quit
