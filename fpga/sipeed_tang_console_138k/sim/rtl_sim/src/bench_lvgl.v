//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    bench_lvgl
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : bench_lvgl.v
// Module Description : arvern FPGA test stimulus for the LVGL cache benchmark
//                      (software/apps/bench_lvgl: the LVGL demo in its
//                      benchmark mode, LVGL_SIM_BENCH).
//
//   The firmware renders the demo screen with its attract mode (the button,
//   the switch, the slider), LVGL's clock moving one refresh period per
//   main-loop pass, so every cache configuration renders the same frames;
//   after each rendered frame it waits for the GPU (perf_marks trace_wait),
//   and shows the frame count on the LEDs. At the end of that wait this
//   stimulus prints "FRAMESUM <n> <sum>", a signature of the frame in the
//   VRAM (480 x 272 RGB565 from word 0). It passes on "lvgl_demo: bench
//   done" with no trap reported.
// vscreen: no_input
// defines: -D TIMEOUT_MS=8000
//----------------------------------------------------------------------------

integer    ierrors, faults;
wire [7:0] led = LED;

// The frame in the VRAM (65280 words from word 0, banks of 2048 words)
function [31:0] frame_sum;
   input dummy;
   integer    i;
   reg [31:0] s, w;
   begin
      s = 32'h0;
      for (i = 0; i < 65280; i = i + 1) begin
         case (i >> 11)
             0: w = dut.vram_inst.g_bank[0].u_ram.mem[i & 2047];
             1: w = dut.vram_inst.g_bank[1].u_ram.mem[i & 2047];
             2: w = dut.vram_inst.g_bank[2].u_ram.mem[i & 2047];
             3: w = dut.vram_inst.g_bank[3].u_ram.mem[i & 2047];
             4: w = dut.vram_inst.g_bank[4].u_ram.mem[i & 2047];
             5: w = dut.vram_inst.g_bank[5].u_ram.mem[i & 2047];
             6: w = dut.vram_inst.g_bank[6].u_ram.mem[i & 2047];
             7: w = dut.vram_inst.g_bank[7].u_ram.mem[i & 2047];
             8: w = dut.vram_inst.g_bank[8].u_ram.mem[i & 2047];
             9: w = dut.vram_inst.g_bank[9].u_ram.mem[i & 2047];
            10: w = dut.vram_inst.g_bank[10].u_ram.mem[i & 2047];
            11: w = dut.vram_inst.g_bank[11].u_ram.mem[i & 2047];
            12: w = dut.vram_inst.g_bank[12].u_ram.mem[i & 2047];
            13: w = dut.vram_inst.g_bank[13].u_ram.mem[i & 2047];
            14: w = dut.vram_inst.g_bank[14].u_ram.mem[i & 2047];
            15: w = dut.vram_inst.g_bank[15].u_ram.mem[i & 2047];
            16: w = dut.vram_inst.g_bank[16].u_ram.mem[i & 2047];
            17: w = dut.vram_inst.g_bank[17].u_ram.mem[i & 2047];
            18: w = dut.vram_inst.g_bank[18].u_ram.mem[i & 2047];
            19: w = dut.vram_inst.g_bank[19].u_ram.mem[i & 2047];
            20: w = dut.vram_inst.g_bank[20].u_ram.mem[i & 2047];
            21: w = dut.vram_inst.g_bank[21].u_ram.mem[i & 2047];
            22: w = dut.vram_inst.g_bank[22].u_ram.mem[i & 2047];
            23: w = dut.vram_inst.g_bank[23].u_ram.mem[i & 2047];
            24: w = dut.vram_inst.g_bank[24].u_ram.mem[i & 2047];
            25: w = dut.vram_inst.g_bank[25].u_ram.mem[i & 2047];
            26: w = dut.vram_inst.g_bank[26].u_ram.mem[i & 2047];
            27: w = dut.vram_inst.g_bank[27].u_ram.mem[i & 2047];
            28: w = dut.vram_inst.g_bank[28].u_ram.mem[i & 2047];
            29: w = dut.vram_inst.g_bank[29].u_ram.mem[i & 2047];
            30: w = dut.vram_inst.g_bank[30].u_ram.mem[i & 2047];
            default: w = dut.vram_inst.g_bank[31].u_ram.mem[i & 2047];
         endcase
         s = {s[30:0], s[31]} ^ w;
      end
      frame_sum = s;
   end
endfunction

reg [7:0] summed;
initial summed = 8'h0;
always @(negedge perf.waiting)
   if (led != summed) begin
      $display("  FRAMESUM %0d %h", led, frame_sum(0));
      summed = led;
   end

// The TTY: echoed; its lines checked
reg [8*80-1:0] tty_line;
integer        tty_n, done;
initial begin tty_line = 0; tty_n = 0; done = 0; faults = 0; end
always @(posedge dut.clk_sys)
  if (dut.ahb_bus_system_inst.apb_board_io_inst.tty_data_wr[0]) begin
     $write("%c", dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0]);
     if (dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0] == 8'h0A) begin
        if ((tty_line[8*80-1 -: 8*15] == "lvgl_demo: trap") || (tty_line[8*80-1 -: 8*14] == "lvgl_demo: no "))
           faults = faults + 1;
        else if (tty_line[8*80-1 -: 8*21] == "lvgl_demo: bench done")
           done = 1;
        tty_line = 0;
        tty_n    = 0;
     end else if (tty_n < 80) begin
        tty_line[8*(79 - tty_n) +: 8] = dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0];
        tty_n = tty_n + 1;
     end
  end

initial
   begin
      ierrors = 0;
      @(posedge SYS_CLK);
      @(posedge dut.hresetn);

      $display("");
      $display(" ====================================================================");
      $display("|               arvern FPGA LVGL SDRAM BENCHMARK                     |");
      $display(" ====================================================================");
      $display("");

      wait (done || faults);
      repeat (100) @(posedge dut.clk_sys);
      if (faults) begin
         $display("  FAIL: the firmware reports a fault");
         ierrors = ierrors + 1;
      end else
         $display("  PASS: every frame rendered, no fault");

      $display("");
      if (ierrors == 0)
         $display("|                LVGL BENCH PASSED                   |");
      else
         $display("|           LVGL BENCH FAILED  (%0d error(s))        |", ierrors);
      $display("");

      error = error + ierrors;
      stimulus_done = 1;
   end
