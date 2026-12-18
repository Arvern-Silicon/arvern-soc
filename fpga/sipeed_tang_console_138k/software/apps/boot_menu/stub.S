#
# stub.S - launch routine of the boot menu.
#
#   boot_launch()
#
# The program image is in the SDRAM (loader.c wrote it through the D-cache,
# write-through): FENCE.I waits for the D-cache's write buffer to drain
# (cache_data_wbuf_empty) and invalidates the I-cache, then the program
# starts at 0x40000000. Interrupts must be off. The simulation build with
# SIM_PERF first ends the bench's "load" and "launch" events (trace_mark).
#

.section .text.boot_launch, "ax"
.globl boot_launch
boot_launch:
    fence                            # the image's stores done
    .word 0x0000100f                 # fence.i: fetch the new code
#ifdef SIM_PERF
    la   t1, trace_mark              # the bench's events end (perf_marks.v):
    li   t2, 0xC0000001              # the load (loader_run) and the launch
    sw   t2, 0(t1)                   # (main.c's launch), up to the jump
    li   t2, 0xC0000002
    sw   t2, 0(t1)
#endif
    li   t0, 0x40000000
    jr   t0
