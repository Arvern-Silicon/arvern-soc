//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      submit.f
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// Simulation submit file (testbench + RTL sources), mirroring the IP
// convention (bench/verilog/submit.f). Pulls the design-only RTL source of
// truth (rtl/verilog/filelist.f) and adds the testbench, the CPU trace probes,
// and the Altera altsyncram behavioural model (simulation only).
//----------------------------------------------------------------------------

//=============================================================================
// Testbench related (simulation only)
//=============================================================================

+incdir+.
+define+ARV_CPU_INST=dut.dut
+define+LONG_TIMEOUT
+define+BLNS_INST=dut.belenos_inst
+define+BLNS_TRACE_CYCLE=probes_instructions.trace_cycle
altsyncram.v
cyclonev_io.v
../../../../../arvern/bench/verilog/probes_cpu.v
../../../../../arvern/bench/verilog/probes_instructions.v
../../../../../arvern-belenos/bench/verilog/probes_gpu.v
../../../../../arvern-belenos/bench/verilog/ili9341_8080_model.v
vscreen.v
ad7843_model.v
i2c_pcf8523_model.v
i2c_bme688_model.v
spi_mb85rs_model.v
ow_ds18b20_model.v
tb_arvern_fpga.v

//=============================================================================
// Design RTL (single source of truth)
//=============================================================================

-f ../../rtl/verilog/filelist.f
