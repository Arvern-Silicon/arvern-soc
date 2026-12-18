//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      air_quality.v
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : air_quality.v
// Module Description : arvern FPGA test stimulus for the air-quality station
//                      (firmware: software/apps/air_quality).
//
//   Before the firmware starts, the FRAM model is loaded with a settings
//   block (log every minute, 200 m, 48.1 N) and seven days of records every
//   5 minutes, the newest at 2026-12-07 10:40; the firmware sets the stopped
//   RTC model to 10:41:50 that day. The sensor models are connected, the
//   probe at +21.5 C. Once the firmware shows a measurement (LEDs 0x01),
//   the stimulus works the touch panel:
//     Home, Weather, Graph (a touched point, then 7 days), Air, Setup, the
//     clock editor (Cancel), the location editor (+10 m, Save)
//   and saves one panel image of each (frame_log/fb_<n>.hex, the log names
//   them). It checks:
//     - the first record the firmware logs (from 10:42 on): its time, the probe's
//       temperature, the humidity corrected from the BME688's 23.00 C to the
//       probe's, the sea-level pressure for 200 m, the gas resistance
//     - the settings written back: a valid copy, 2017 records, the altitude
//       210 m from the editor
//     - no protocol error in any sensor model or the panel model
// defines: -D TIMEOUT_MS=900
// fb2png: --transpose
// vscreen: no_input   (the stimulus drives the sensors and the touch panel)
//----------------------------------------------------------------------------

// LT24 panel (ILI9341 model on the 8080 bus of GPIO_0)
wire [15:0] lt24_d_host = {GPIO_0[24], GPIO_0[23], GPIO_0[22], GPIO_0[21],
                           GPIO_0[20], GPIO_0[19], GPIO_0[18], GPIO_0[17],
                           GPIO_0[16], GPIO_0[15], GPIO_0[14], GPIO_0[13],
                           GPIO_0[5],  GPIO_0[6],  GPIO_0[7],  GPIO_0[8]};
wire [15:0] lt24_d_panel;
wire        lt24_rd_drive = (GPIO_0[25] === 1'b0) && (GPIO_0[10] === 1'b0);

assign {GPIO_0[24], GPIO_0[23], GPIO_0[22], GPIO_0[21],
        GPIO_0[20], GPIO_0[19], GPIO_0[18], GPIO_0[17],
        GPIO_0[16], GPIO_0[15], GPIO_0[14], GPIO_0[13],
        GPIO_0[5],  GPIO_0[6],  GPIO_0[7],  GPIO_0[8]} = lt24_rd_drive ? lt24_d_panel : 16'hzzzz;

ili9341_8080_model #(.W(240), .H(320), .LOG_NR(64)) lt24 (
    .reset_n_i ( GPIO_0[33]        ),
    .cs_n_i    ( GPIO_0[25]        ),
    .dc_i      ( GPIO_0[12]        ),
    .wr_n_i    ( GPIO_0[11]        ),
    .rd_n_i    ( GPIO_0[10]        ),
    .d_i       ( lt24_d_host       ),
    .d_oe_i    ( dut.lcd_d_oe      ),
    .d_o       ( lt24_d_panel      )
);

localparam integer N_REC    = 2016;          // seven days every 5 minutes
localparam integer NOW_MIN  = 14165920;      // 2026-12-07 10:40, minutes since 2000
localparam integer REC_BASE = 256;
localparam integer FRAME_PX = 240 * 320;

integer      perrors;
integer      k, i, m, day, hour, wd;
integer      t, rh, p, g, e;
integer      frame_nr, dump_nr;
reg          dump_req;
reg  [255:0] dump_name;
reg  [255:0] fname;
reg   [31:0] crc;
reg   [31:0] v32;
reg    [7:0] b;

initial begin dump_req = 1'b0; frame_nr = 0; dump_nr = 0; end

//==========================================================
// FRAM image
//==========================================================

task put8;  input integer a; input [7:0]  v; u_mb85rs.mem[a] = v; endtask
task put16; input integer a; input [15:0] v; begin put8(a, v[7:0]); put8(a + 1, v[15:8]); end endtask
task put32; input integer a; input [31:0] v; begin put16(a, v[15:0]); put16(a + 2, v[31:16]); end endtask

function [31:0] get32;
   input integer a;
   get32 = {u_mb85rs.mem[a + 3], u_mb85rs.mem[a + 2], u_mb85rs.mem[a + 1], u_mb85rs.mem[a]};
endfunction

function [15:0] get16;
   input integer a;
   get16 = {u_mb85rs.mem[a + 1], u_mb85rs.mem[a]};
endfunction

// CRC-32 (reflected, 0xEDB88320) of n bytes from a
task crc32;
   input  integer a;
   input  integer n;
   output [31:0]  c;
   integer        j, q;
   begin
      c = 32'hFFFFFFFF;
      for (j = 0; j < n; j = j + 1)
         begin
            c = c ^ {24'h0, u_mb85rs.mem[a + j]};
            for (q = 0; q < 8; q = q + 1)
               c = c[0] ? ((c >> 1) ^ 32'hEDB88320) : (c >> 1);
         end
      c = ~c;
   end
endtask

// m << e with m 12 bits, as the firmware's gas_encode
function [15:0] gas_code;
   input integer ohm;
   integer       ee, oo;
   begin
      oo = ohm;
      ee = 0;
      while (oo >= 4096 && ee < 15)
         begin
            oo = (oo + 1) >> 1;
            ee = ee + 1;
         end
      gas_code = (ee << 12) | oo;
   end
endfunction

task load_fram;
   begin
      for (k = 0; k < 256; k = k + 1)
         put8(k, 8'h00);
      // settings, slot 1 (sequence 1): layout of settings_t (log.h)
      put32(128 + 0,  32'h31535141);         // magic
      put32(128 + 4,  32'd1);                // seq
      put8 (128 + 8,  8'd1);                 // log every minute
      put8 (128 + 9,  8'd0);                 // Celsius
      put8 (128 + 10, 8'd0);                 // RTC on standard time
      put8 (128 + 11, 8'd0);                 // no touch calibration
      put16(128 + 12, 16'd200);              // altitude
      put16(128 + 14, 16'd481);              // latitude 48.1 N
      put32(128 + 16, N_REC);                // head
      put32(128 + 20, N_REC);                // count
      crc32(128, 64, crc);
      put32(128 + 64, crc);
      // records, oldest first: a working week's office climate
      for (k = 0; k < N_REC; k = k + 1)
         begin
            m    = NOW_MIN - (N_REC - 1 - k) * 5;
            day  = m / 1440;
            hour = (m % 1440) / 60;
            wd   = (day + 5) % 7;              // 0 = Monday
            t    = 1960 + (((wd < 5) && (hour >= 7) && (hour < 19)) ? 230 : 0) + ((m / 5) % 7) * 4;
            rh   = 4300 + ((m / 5) % 11) * 25 - (((wd < 5) && (hour >= 9) && (hour < 17)) ? 350 : 0);
            p    = (m / 30) % 192;
            p    = 10110 + ((p < 96) ? p : (192 - p)) / 2;
            g    = 72000 + (((hour >= 9) && (hour < 17)) ? 0 : 18000) + ((m / 5) % 13) * 400;
            put32(REC_BASE + k * 12 + 0,  m);
            put16(REC_BASE + k * 12 + 4,  t);
            put16(REC_BASE + k * 12 + 6,  rh);
            put16(REC_BASE + k * 12 + 8,  p);
            put16(REC_BASE + k * 12 + 10, gas_code(g));
         end
   end
endtask

//==========================================================
// Panel images and touch
//==========================================================

// The panel image at the end of the first frame completed after a request
always @(posedge GPIO_0[25])
  if ((lt24.last_cmd === 8'h2C) && (lt24.px_count >= (frame_nr + 1) * FRAME_PX))
    begin
       frame_nr = frame_nr + 1;
       if (dump_req)
         begin
            $sformat(fname, "frame_log/fb_%0d.hex", dump_nr);
            $writememh(fname, lt24.fb);
            $display("  [%0t] image %0d: %0s", $time, dump_nr, dump_name);
            dump_nr  = dump_nr + 1;
            dump_req = 1'b0;
         end
    end

// The firmware's variable addresses (`FW_<name>, written by run from the ELF)
`include "firmware_syms.vh"

// The presses the firmware reads (its sim_press): address phase, then data
reg  [31:0] sp_a;
reg         sp_w;
initial sp_w = 1'b0;
always @(posedge dut.ahb_bus_system_inst.hclk_i)
  if (dut.ahb_bus_system_inst.s_sram_nx_hready) begin
     if (sp_w && (sp_a == `FW_sim_press))
        $display("  [%0t] press read at (%0d, %0d)%0s", $time,
                 dut.ahb_bus_system_inst.s_sram_nx_hwdata[30:16], dut.ahb_bus_system_inst.s_sram_nx_hwdata[15:0],
                 dut.ahb_bus_system_inst.s_sram_nx_hwdata[31] ? ", held" : "");
     sp_w = dut.ahb_bus_system_inst.s_sram_nx_hsel & dut.ahb_bus_system_inst.s_sram_nx_htrans[1] &
            dut.ahb_bus_system_inst.s_sram_nx_hwrite;
     sp_a = dut.ahb_bus_system_inst.s_sram_nx_haddr;
  end

task frames;
   input integer n;
   integer       f0;
   begin
      f0 = frame_nr;
      wait (frame_nr >= f0 + n);
   end
endtask

task snap;
   input [255:0] name;
   begin
      frames(2);                               // the redraw is on the panel
      dump_name = name;
      dump_req  = 1'b1;
      wait (!dump_req);
   end
endtask

// A tap at screen (x, y) through the default calibration (raw 0-4095 over
// 320 x 240): the pen stays down until the firmware has read a sample (16
// conversions), then a little longer
task tap;
   input integer x;
   input integer y;
   integer       c0, w;
   begin
      tch_x     = x * 4096 / 320;
      tch_y     = y * 4096 / 240;
      c0        = tch_conv_cnt;
      tch_touch = 1'b1;
      $display("  [%0t] tap at (%0d, %0d)", $time, x, y);
      for (w = 0; (w < 600) && (tch_conv_cnt < c0 + 16); w = w + 1)
         #100000;
      if (tch_conv_cnt < c0 + 16)
         begin
            $display("  FAIL: tap at (%0d, %0d) not read", x, y);
            perrors = perrors + 1;
         end
      #1000000;
      tch_touch = 1'b0;
      #1000000;
   end
endtask

task check;
   input        cond;
   input [8*56-1:0] what;
   begin
      if (!cond)
         begin
            $display("  FAIL: %0s", what);
            perrors = perrors + 1;
         end
   end
endtask

//==========================================================
// Stimulus
//==========================================================

integer slot, newest, alt;

initial
   begin
      perrors = 0;
      load_fram;
      @(posedge FPGA_CLK1_50);                // after the bench's own time-0 settings
      sens_en      = 1'b1;
      sens_ds_en   = 1'b1;
      sens_ds_temp = 16'h0158;                // +21.5 C

      $display("");
      $display(" ====================================================================");
      $display("|               arvern FPGA AIR-QUALITY STATION                      |");
      $display(" ====================================================================");
      $display("");

      // Home once drawn with a measurement (LEDs 0x01)
      wait (LED === 8'h01);
      snap("home");
      tap(96, 220);   snap("weather");
      frames(6);      snap("weather, later frame");
      tap(160, 220);  snap("graph, 24 h");
      tap(200, 100);  snap("graph, touched point");
      tap(75, 183);   frames(6);   snap("graph, 7 days");   // the week takes a few frames to read
      tap(224, 220);  snap("air");
      tap(288, 220);  snap("setup");
      tap(276, 42);   snap("clock editor");
      tap(86, 179);   snap("setup after Cancel");
      tap(276, 147);  snap("location editor");
      tap(286, 71);   snap("location editor, altitude +10 m");
      tap(234, 179);  snap("setup after Save");
      tap(32, 220);

      // the record of 10:42 (the firmware logs every minute)
      newest = REC_BASE + N_REC * 12;
      for (k = 0; (k < 2000) && (get32(newest) < NOW_MIN + 2); k = k + 1)
         #100000;
      slot   = (get32(0 + 4) > get32(128 + 4)) ? 0 : 128;
      crc32(slot, 64, crc);
      check(get32(slot) === 32'h31535141 && get32(slot + 64) === crc, "settings: a valid copy written back");
      check(get32(slot + 20) >= N_REC + 1, "settings: the new record counted");
      alt = get16(slot + 12);
      check(alt == 210, "settings: altitude 210 m from the editor");
      v32 = get32(newest);
      check(v32 >= NOW_MIN + 2 && v32 <= NOW_MIN + 4, "record: a minute from 10:42 on");
      t = get16(newest + 4);
      check(t == 2150, "record: the probe's 21.50 C");
      rh = get16(newest + 6);
      check(rh >= 4850 && rh <= 4960, "record: RH 44.8 % at 23.0 C corrected to 21.5 C");
      p = get16(newest + 8);
      check(p >= 10033 && p <= 10037, "record: 979.93 hPa at 200 m = 1003.5 hPa");
      g = get16(newest + 10);
      e = g >> 12;
      g = (g & 4095) << e;
      check(g >= 58000 && g <= 59400, "record: gas 58.7 kOhm");
      $display("  record: min %0d, %0d.%02d C, RH %0d.%02d %%, %0d.%0d hPa, gas %0d ohm",
               v32, t / 100, t % 100, rh / 100, rh % 100, p / 10, p % 10, g);

      check(sens_rtc_err  == 0, "PCF8523 model protocol errors");
      check(sens_bme_err  == 0, "BME688 model protocol errors");
      check(sens_fram_err == 0, "FRAM model protocol errors");
      check(sens_ds_err   == 0, "DS18B20 model timing errors");
      check(lt24.anomaly_count === 0, "8080 protocol anomalies");

      $display("");
      if (perrors == 0)
         $display("|                AIR-QUALITY STATION PASSED                |");
      else
         $display("|           AIR-QUALITY STATION FAILED (%0d error(s))      |", perrors);
      $display("");

      error = error + perrors;
      stimulus_done = 1;
   end
