//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    bench_media
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : bench_media.v
// Module Description : arvern FPGA test stimulus for the media benchmark
//                      (software/apps/bench_media).
//
//   The firmware (linked for the SDRAM, preloaded by the bench) decodes
//   three media held in the image (MP3, baseline JPEG, PNG) as fast as it
//   can, compares each output checksum with the host reference's, and
//   shows 0x10 + n while phase n runs, 0x55 when every result matched,
//   0xE0 | n at the first mismatch or decoder error. This stimulus echoes
//   the TTY and checks the verdict.
// vscreen: no_input
// defines: -D TIMEOUT_MS=5000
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
      $display("|               arvern FPGA MEDIA SDRAM BENCHMARK                    |");
      $display(" ====================================================================");
      $display("");

      wait ((led == 8'h55) || (led[7:4] == 4'hE));
      repeat (100) @(posedge dut.clk_sys);
      if (led !== 8'h55) begin
         $display("  FAIL: the firmware reports a failure at phase %0d (LED 0x%02x)", led[3:0], led);
         ierrors = ierrors + 1;
      end else
         $display("  PASS: every phase result of the firmware");

      $display("");
      if (ierrors == 0)
         $display("|                MEDIA BENCH PASSED                  |");
      else
         $display("|           MEDIA BENCH FAILED  (%0d error(s))       |", ierrors);
      $display("");

      error = error + ierrors;
      stimulus_done = 1;
   end
