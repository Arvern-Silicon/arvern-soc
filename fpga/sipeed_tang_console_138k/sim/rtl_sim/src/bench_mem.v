//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    bench_mem
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : bench_mem.v
// Module Description : arvern FPGA test stimulus for the memory microbenchmarks
//                      (software/apps/bench_mem).
//
//   The firmware (linked for the SDRAM, preloaded by the bench) runs its
//   memory tests (latency against the working set, bandwidth, instruction
//   fetch against the code size), each set-up with the LEDs at 0x80 | n and
//   measured with the LEDs at n (+perf_led: one cache_perf.csv row each),
//   compares each checksum with the host reference's and shows 0x55 when
//   every result matched, 0xE0 | n at the first mismatch. This stimulus
//   echoes the TTY and checks the verdict.
// vscreen: no_input
// defines: -D TIMEOUT_MS=3000
//----------------------------------------------------------------------------

integer    ierrors;
wire [7:0] led = LED;

// TTY echo
always @(posedge dut.clk_sys)
  if (dut.ahb_bus_system_inst.apb_board_io_inst.tty_data_wr[0])
    $write("%c", dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0]);

initial
   begin
      ierrors = 0;
      @(posedge SYS_CLK);
      @(posedge dut.hresetn);

      $display("");
      $display(" ====================================================================");
      $display("|               arvern FPGA MEMORY MICROBENCHMARKS                   |");
      $display(" ====================================================================");
      $display("");

      wait ((led == 8'h55) || (led[7:5] == 3'b111));
      repeat (100) @(posedge dut.clk_sys);
      if (led !== 8'h55) begin
         $display("  FAIL: the firmware reports a failure at test %0d (LED 0x%02x)", led[4:0], led);
         ierrors = ierrors + 1;
      end else
         $display("  PASS: every test result of the firmware");

      $display("");
      if (ierrors == 0)
         $display("|                MEMORY BENCH PASSED                  |");
      else
         $display("|           MEMORY BENCH FAILED (%0d error(s))       |", ierrors);
      $display("");

      error = error + ierrors;
      stimulus_done = 1;
   end
