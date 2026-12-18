//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    tst_touch
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : tst_touch.v
// Module Description : arvern FPGA test stimulus for the LT24 touch panel
//                      (firmware: software/apps/tst_touch).
//
//   The bench's AD7843 model answers on GPIO_0. The stimulus:
//     1) waits for LEDs 0x11 (pen up checked), then touches the panel at
//        X 0x5A3 / Y 0x2C7: the firmware takes the pen interrupt and checks
//        the sample
//     2) at LEDs 0x12 lifts the pen: the firmware refuses a read
//     3) at LEDs 0x13 touches again and lifts the pen after four conversions:
//        the firmware refuses that read
//   and checks the firmware verdict (0xA5), that every conversion used a
//   ratiometric 12-bit control word with the pen interrupt enabled, that the
//   chip select ended high and the serial clock low.
// vscreen: no_input   (the stimulus drives the touch panel)
//----------------------------------------------------------------------------

integer      perrors;
reg          abort;
reg          ok;
integer      conv0;

// Every control word the ADC latches: X or Y, 12-bit, differential, PD = 00
reg          ctrl_bad;
initial ctrl_bad = 1'b0;
always @(tch_last_ctrl)
   if ((tch_conv_cnt !== 32'd0 || tch_last_ctrl !== 8'h00) &&
       (tch_last_ctrl !== 8'hD0) && (tch_last_ctrl !== 8'h90))
      begin
         if (!ctrl_bad)
            $display("  FAIL: control word 0x%02h (expected 0xD0 or 0x90)", tch_last_ctrl);
         ctrl_bad = 1'b1;
      end

// Wait for an LED code; stops early on a firmware failure code
task wait_led;
   input  [7:0] code;
   input integer cycles;
   output       found;
   integer      n;
   begin
      found = 1'b0;
      for (n = 0; (n < cycles) && !found && (LED[7:4] !== 4'hE); n = n + 1)
         begin
            @(posedge FPGA_CLK1_50);
            if (LED === code) found = 1'b1;
         end
      if (!found)
         begin
            if (LED[7:4] === 4'hE)
               $display("  FAIL: firmware reported failure in phase %0d (LED=0x%02h)", LED[3:0], LED);
            else
               $display("  FAIL: LED code 0x%02h not reached (LED=0x%02h)", code, LED);
            perrors = perrors + 1;
            abort   = 1'b1;
         end
   end
endtask

initial
   begin
      perrors = 0;
      abort   = 1'b0;
      @(posedge FPGA_CLK1_50);

      // 1) touch
      wait_led(8'h11, 400000, ok);
      if (!abort)
         begin
            if (GPIO_0[0] !== 1'b1)
               begin
                  $display("  FAIL: PENIRQ_N 0b%b with the pen up", GPIO_0[0]);
                  perrors = perrors + 1;
               end
            $display("  [%0t] touch at X 0x5a3, Y 0x2c7 (%0d conversions so far)", $time, tch_conv_cnt);
            tch_x     = 12'h5A3;
            tch_y     = 12'h2C7;
            tch_touch = 1'b1;
            wait_led(8'h12, 400000, ok);
         end

      // 2) release
      if (!abort)
         begin
            $display("  [%0t] pen up (%0d conversions so far)", $time, tch_conv_cnt);
            tch_touch = 1'b0;
            wait_led(8'h13, 400000, ok);
         end

      // 3) touch, lifted during the conversions
      if (!abort)
         begin
            conv0     = tch_conv_cnt;
            tch_x     = 12'h123;
            tch_y     = 12'hEDC;
            tch_touch = 1'b1;
            $display("  [%0t] touch, lifted after four conversions", $time);
            while (tch_conv_cnt < conv0 + 4)
               @(posedge FPGA_CLK1_50);
            tch_touch = 1'b0;
            wait_led(8'hA5, 400000, ok);
            if (!abort)
               $display("  PASS: firmware checks (pen interrupt, X / Y, pen-up and lift refusals, calibration map)");
         end

      repeat (50) @(posedge FPGA_CLK1_50);
      if (ctrl_bad)
         perrors = perrors + 1;
      else
         $display("  PASS: %0d conversions, every control word 0xD0 / 0x90", tch_conv_cnt);
      if (GPIO_0[34] !== 1'b1 || GPIO_0[4] !== 1'b0)
         begin
            $display("  FAIL: ADC_CS_N %b, DCLK %b at the end (expected 1, 0)", GPIO_0[34], GPIO_0[4]);
            perrors = perrors + 1;
         end

      $display("");
      if (perrors == 0)
         $display("|                  TOUCH PANEL TEST PASSED                  |");
      else
         $display("|             TOUCH PANEL TEST FAILED (%0d error(s))        |", perrors);
      $display("");

      error = error + perrors;
      stimulus_done = 1;
   end
