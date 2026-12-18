//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    tst_sdram
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : tst_sdram.v
// Module Description : arvern FPGA test stimulus for the SDRAM and its caches
//                      (software/apps/tst_sdram).
//
//   The firmware runs its steps from the program memory (address bits,
//   sizes, patterns, copies, code run from the SDRAM with FENCE.I, and with
//   the caches the alias coherence, INV_ALL and the counters), showing
//   0x10 + step on the LED register, 0x55 at the end, 0xE0 | step on a
//   failure. The SDRAM models (tb_arvern_fpga.v) check the protocol and the
//   timing all along. This stimulus echoes the TTY, waits for the verdict
//   and checks it.
// vscreen: no_input
// defines: -D TIMEOUT_MS=200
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
      $display("|               arvern FPGA SDRAM AND CACHE TEST                     |");
      $display(" ====================================================================");
      $display("");

      wait ((led == 8'h55) || (led[7:4] == 4'hE));
      repeat (100) @(posedge dut.clk_sys);
      if (led !== 8'h55) begin
         $display("  FAIL: the firmware reports a failure at step %0d (LED 0x%02x)", led[3:0], led);
         ierrors = ierrors + 1;
      end else
         $display("  PASS: every step of the firmware");

      $display("");
      if (ierrors == 0)
         $display("|                 SDRAM TEST PASSED                  |");
      else
         $display("|            SDRAM TEST FAILED (%0d error(s))        |", ierrors);
      $display("");

      error = error + ierrors;
      stimulus_done = 1;
   end
