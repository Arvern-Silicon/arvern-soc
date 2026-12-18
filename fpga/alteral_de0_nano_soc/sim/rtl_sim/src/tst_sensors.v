//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      tst_sensors.v
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : tst_sensors.v
// Module Description : arvern FPGA test stimulus for the air-quality sensors
//                      on the Arduino header (firmware: software/apps/tst_sensors).
//
//   The bench's PCF8523, BME688, MB85RS2MTA and DS18B20 models are connected
//   from the start, the RTC's backup cell low, the probe at +23.5625 C. The
//   firmware runs the I2C and SPI on the Arduino controllers, then in software
//   on the same pins. The stimulus:
//     1) at LEDs 0x11 holds SDA low until SCL has clocked three times: the
//        firmware's bus recovery
//     2) at LEDs 0x15 sets the probe to -10.125 C
//     3) at LEDs 0x16 disconnects the probe
//   and checks the firmware verdict (0xA5), that no model saw a protocol or
//   timing error, the BME688 heater registers against Bosch's API, the
//   measurement and conversion counts, and the lines idle at the end.
// defines: -D TIMEOUT_MS=200
// vscreen: no_input   (the stimulus drives the sensors)
//----------------------------------------------------------------------------

// Bosch BME68x Sensor API v4.4.8 on the model's data (tools/bme68x_ref.py)
localparam [7:0] BME_RES_HEAT = 8'h73;
localparam [7:0] BME_GAS_WAIT = 8'h65;

integer      perrors;
reg          abort;
reg          ok;
integer      n;
integer      rtc_err0, bme_err0;            // model errors once the bus recovery has ended
initial begin rtc_err0 = 0; bme_err0 = 0; end

// Wait for an LED code; stops early on a firmware failure code
task wait_led;
   input  [7:0] code;
   input integer cycles;
   output       found;
   integer      i;
   begin
      found = 1'b0;
      for (i = 0; (i < cycles) && !found && (LED[7:4] !== 4'hE); i = i + 1)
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

task check;
   input        cond;
   input [8*48-1:0] what;
   begin
      if (!cond)
         begin
            $display("  FAIL: %0s", what);
            perrors = perrors + 1;
         end
   end
endtask

initial
   begin
      perrors      = 0;
      abort        = 1'b0;
      @(posedge FPGA_CLK1_50);              // after the bench's own time-0 settings
      sens_en      = 1'b1;
      sens_ds_en   = 1'b1;
      sens_bat_low = 1'b1;
      sens_ds_temp = 16'h0179;

      // 1) a target holding SDA low
      wait_led(8'h11, 5000000, ok);
      if (!abort)
         begin
            $display("  [%0t] SDA held low", $time);
            check(sens_rtc_err == 0 && sens_bme_err == 0, "I2C model errors before the recovery");
            sens_sda_hold = 1'b1;
            for (n = 0; n < 3; n = n + 1)
               @(posedge ARDUINO_IO[3]);
            @(negedge ARDUINO_IO[3]);
            sens_sda_hold = 1'b0;
            $display("  [%0t] SDA released after three clocks", $time);
            // Pulling SDA low on an idle bus is itself a START: both targets then
            // take the recovery's clocks as an address, which its STOP cuts short
            // (one error each at most). None may follow.
            #200000;
            rtc_err0 = sens_rtc_err;
            bme_err0 = sens_bme_err;
            check(rtc_err0 <= 1 && bme_err0 <= 1, "I2C model errors during the recovery");
         end

      // 2) the probe changes
      if (!abort)
         begin
            wait_led(8'h15, 5000000, ok);
            sens_ds_temp = 16'hFF5E;
            $display("  [%0t] probe at -10.125 C", $time);
         end

      // 3) the probe is disconnected
      if (!abort)
         begin
            wait_led(8'h16, 5000000, ok);
            sens_ds_en = 1'b0;
            $display("  [%0t] probe disconnected", $time);
         end

      if (!abort)
         begin
            wait_led(8'hA5, 5000000, ok);
            if (!abort)
               $display("  PASS: firmware checks (I2C scan and recovery, RTC, BME688, FRAM, DS18B20, buses in software)");
         end

      repeat (50) @(posedge FPGA_CLK1_50);
      check(sens_rtc_err  == rtc_err0, "PCF8523 model protocol errors");
      check(sens_bme_err  == bme_err0, "BME688 model protocol errors");
      check(sens_fram_err == 0, "FRAM model protocol errors");
      check(sens_ds_err   == 0, "DS18B20 model timing errors");
      if (!abort)
         begin
            check(sens_bme_meas == 2, "BME688: two forced measurements");
            check(sens_bme_res_heat === BME_RES_HEAT, "BME688: res_heat_0 as Bosch's API");
            check(sens_bme_gas_wait === BME_GAS_WAIT, "BME688: gas_wait_0 as Bosch's API");
            if (sens_ds_conv != 3)
               $display("  FAIL: DS18B20: %0d conversions (expected 3)", sens_ds_conv);
            if (sens_ds_conv != 3)
               perrors = perrors + 1;
            check(sens_rtc_sec != 0, "PCF8523: seconds ticked");
         end
      check(ARDUINO_IO[10] === 1'b1 && ARDUINO_IO[13] === 1'b0, "FRAM CS_N high, SCK low at the end");
      check(ARDUINO_IO[2] === 1'b1 && ARDUINO_IO[3] === 1'b1, "I2C idle at the end");
      if (perrors == 0)
         $display("  PASS: models error-free, BME688 heater = %02h / %02h, %0d probe conversions",
                  sens_bme_res_heat, sens_bme_gas_wait, sens_ds_conv);

      $display("");
      if (perrors == 0)
         $display("|                  SENSOR TEST PASSED                  |");
      else
         $display("|             SENSOR TEST FAILED (%0d error(s))        |", perrors);
      $display("");

      error = error + perrors;
      stimulus_done = 1;
   end
