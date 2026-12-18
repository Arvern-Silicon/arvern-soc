//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    i2c_pcf8523_model
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : i2c_pcf8523_model.v
// Module Description : Behavioural model of the PCF8523 real-time clock
//                      (simulation only).
//
//   I2C slave (PCF8523 data sheet, Rev. 6):
//     - Data is sampled on the rising SCL edge. START/STOP is an SDA edge
//       during SCL high with SCL still high T_FILT_NS later, so an SDA
//       change in the same instant as the falling SCL edge is data
//       (tHD;DAT = 0). The model changes its SDA drive T_HOLD_NS after a
//       falling SCL edge. Write: the first data byte
//       is the register pointer, the next bytes are written with
//       auto-increment. Read: from the pointer with auto-increment; a master
//       NACK ends it. The pointer wraps 13h -> 00h.
//     - A repeated START is accepted (the data sheet requires STOP + START).
//     - err_cnt_o counts a START or STOP after two or more bits of a received
//       byte (a legal repeated START or STOP follows one rising SCL edge), a
//       START or STOP while the model transmits (no master NACK first), and a
//       transmitted 1 read back as 0.
//   Registers 00h-13h (Table 6): unimplemented bits and T read 0, SR reads 0.
//   Power-up values per Table 10 with the X bits at 0 (OS = 1). Writing 58h
//   to Control_1 is the software reset: defined bits take their Table 10
//   values (OS and AEN_x set), the X bits (time, alarm values, T_A, T_B) are
//   kept. Control_2 and BSF flags can only be cleared, WTAF reads 0. BLF is
//   bat_low_i while battery low detection is enabled (PM[2] = 0).
//   Time keeping: a second ticks every TICK_NS while STOP = 0, the first one
//   TICK_NS/2 after STOP is released. Seconds to years count in BCD with month
//   lengths and leap years (years divisible by 4), in 24 h or 12 h mode. A
//   tick falling inside an access addressed to this device is applied after
//   its STOP; one tick is stored, more are lost, so TICK_NS must exceed the
//   longest access. sec_cnt_o counts the applied ticks.
//   INT1/CLKOUT (Table 35): COF = 000-101 give 32768, 16384, 8192, 4096, 1024
//   and 32 Hz in real time, 50:50; 110 gives 1 Hz scaled to TICK_NS, low for
//   the first half after each tick; 111 releases the pin. STOP = 1 releases it
//   for COF = 011-110.
//   Not modelled: interrupts (alarms, timers A/B, second, correction and
//   battery interrupts never assert INT1 nor set their flags), offset
//   correction (Offset is plain storage), battery switch-over (BSF stays 0).
//   en_i = 0: the bus is ignored and both pins released; time keeps running.
//----------------------------------------------------------------------------
`timescale 1ns / 100ps

/* verilator lint_off BLKSEQ */
/* verilator lint_off ZERODLY */
module i2c_pcf8523_model #(
    parameter [6:0] ADDR    = 7'h68,        // 7-bit I2C slave address
    parameter       TICK_NS = 100000        // one RTC second, scaled for simulation
) (
    input  wire        en_i,                // 0: bus ignored, outputs released
    input  wire        scl_i,
    input  wire        sda_i,
    output wire        sda_low_o,           // open drain: 1 pulls SDA low
    output wire        clkout_low_o,        // INT1/CLKOUT pin, open drain: 1 pulls it low
    input  wire        bat_low_i,           // battery below threshold (BLF source)

    output reg  [31:0] err_cnt_o,           // I2C protocol violations
    output reg  [31:0] sec_cnt_o            // seconds ticks applied to the time registers
);

localparam        T_HOLD_NS  = 300;         // falling SCL edge to SDA drive change
localparam        T_FILT_NS  = 50;          // SCL high time after an SDA edge for START/STOP
localparam        HALF_NS    = TICK_NS / 2;
localparam        POLL_NS    = (TICK_NS >= 128) ? (TICK_NS / 64) : 1;
localparam real   HALF32K_NS = 15258.789;   // half period of 32.768 kHz

localparam  [2:0] S_IDLE     = 3'd0;        // released, waiting for START
localparam  [2:0] S_ADDR     = 3'd1;        // receiving the address byte
localparam  [2:0] S_WR       = 3'd2;        // receiving data bytes
localparam  [2:0] S_RD       = 3'd3;        // transmitting data bytes
localparam  [2:0] S_SKIP     = 3'd4;        // not addressed or read ended

// Register file and the mirrors of its STOP and COF fields
reg  [7:0] regs [0:19];
reg        stop_bit;
reg  [2:0] cof;

// I2C slave state
reg  [2:0] state;
reg  [3:0] bitn;                            // rising SCL edges in the current byte frame
reg  [7:0] shreg;
reg  [7:0] tx;
reg  [7:0] ptr;
reg        rw;
reg        wr_first;                        // the next received byte is the pointer
reg        mack;                            // master acknowledged the last byte
reg        busy;                            // addressed access running (time registers blocked)
reg        sda_req;                         // requested SDA drive
reg        sda_low;
reg        scl_q;
reg        sda_q;
reg        scl_n;
reg        sda_n;
reg        sda_dly;                         // SDA T_FILT_NS later
reg        sdd_q;
reg        cond_pend;                       // SDA moved while SCL high

// Time keeping
reg        f14;                             // prescaler 1 Hz stage: 0 -> 1 ticks the time
reg        tick_tgl;
reg        tick_q;
reg        tick_pend;
reg [63:0] t_next;
reg [10:0] div32k;                          // real-time CLKOUT divider (bit 0 = 32.768 kHz)
reg        clk_low;

integer    i;

initial
  begin
     regs[5'h00] = 8'h00;
     regs[5'h01] = 8'h00;
     regs[5'h02] = 8'hE0;
     regs[5'h03] = 8'h80;
     for (i = 4; i < 10; i = i + 1)
       regs[i] = 8'h00;
     for (i = 10; i < 14; i = i + 1)
       regs[i] = 8'h80;
     regs[5'h0E] = 8'h00;
     regs[5'h0F] = 8'h00;
     regs[5'h10] = 8'h07;
     regs[5'h11] = 8'h00;
     regs[5'h12] = 8'h07;
     regs[5'h13] = 8'h00;
     stop_bit    = 1'b0;
     cof         = 3'b000;
     state       = S_IDLE;
     bitn        = 4'd0;
     shreg       = 8'h00;
     tx          = 8'h00;
     ptr         = 8'h00;
     rw          = 1'b0;
     wr_first    = 1'b0;
     mack        = 1'b0;
     busy        = 1'b0;
     sda_req     = 1'b0;
     sda_low     = 1'b0;
     scl_q       = 1'b1;
     sda_q       = 1'b1;
     scl_n       = 1'b1;
     sda_n       = 1'b1;
     sda_dly     = 1'b1;
     sdd_q       = 1'b1;
     cond_pend   = 1'b0;
     tick_q      = 1'b0;
     tick_pend   = 1'b0;
     err_cnt_o   = 32'd0;
     sec_cnt_o   = 32'd0;
  end

//----------------------------------------------------------------------------
// Helpers
//----------------------------------------------------------------------------
function [7:0] bcd_inc;
   input [7:0] v;
   bcd_inc = (v[3:0] >= 4'd9) ? {v[7:4] + 4'd1, 4'd0} : {v[7:4], v[3:0] + 4'd1};
endfunction

// Last day of the month in BCD; years divisible by 4 are leap years
function [7:0] month_len;
   input [7:0] mon;
   input [2:0] yr;                          // BCD year bits {4, 1, 0}
   reg   [1:0] y;                           // year modulo 4
   begin
      y = yr[1:0] + {yr[2], 1'b0};
      case (mon)
        8'h02:                      month_len = (y == 2'b00) ? 8'h29 : 8'h28;
        8'h04, 8'h06, 8'h09, 8'h11: month_len = 8'h30;
        default:                    month_len = 8'h31;
      endcase
   end
endfunction

// Implemented bits of each register
function [7:0] wmask;
   input [7:0] a;
   case (a)
     8'h00:                      wmask = 8'hAF;
     8'h04:                      wmask = 8'h7F;
     8'h05, 8'h06:               wmask = 8'h3F;
     8'h07:                      wmask = 8'h07;
     8'h08:                      wmask = 8'h1F;
     8'h0B, 8'h0C:               wmask = 8'hBF;
     8'h0D:                      wmask = 8'h87;
     8'h10:                      wmask = 8'h07;
     8'h12:                      wmask = 8'h77;
     default:                    wmask = (a > 8'h13) ? 8'h00 : 8'hFF;
   endcase
endfunction

task reg_write;
   input [7:0] a;
   input [7:0] d;
   begin
      if ((a == 8'h00) && (d == 8'h58))
        begin
           regs[5'h00] = 8'h00;
           regs[5'h01] = 8'h00;
           regs[5'h02] = 8'hE0;
           regs[5'h03] = regs[5'h03] | 8'h80;
           regs[5'h0A] = regs[5'h0A] | 8'h80;
           regs[5'h0B] = regs[5'h0B] | 8'h80;
           regs[5'h0C] = regs[5'h0C] | 8'h80;
           regs[5'h0D] = regs[5'h0D] | 8'h80;
           regs[5'h0E] = 8'h00;
           regs[5'h0F] = 8'h00;
           regs[5'h10] = 8'h07;
           regs[5'h12] = 8'h07;
           stop_bit    = 1'b0;
           cof         = 3'b000;
        end
      else if (a == 8'h01)
        regs[5'h01] = {1'b0, regs[5'h01][6:3] & d[6:3], d[2:0]};
      else if (a == 8'h02)
        regs[5'h02] = {d[7:5], 1'b0, regs[5'h02][3] & d[3], 1'b0, d[1:0]};
      else if (a <= 8'h13)
        begin
           regs[a[4:0]] = d & wmask(a);
           if (a == 8'h00) stop_bit = d[5];
           if (a == 8'h0F) cof      = d[5:3];
        end
   end
endtask

function [7:0] reg_read;
   input [7:0] a;
   begin
      reg_read = (a > 8'h13) ? 8'h00 : regs[a[4:0]];
      if (a == 8'h02)
        reg_read[2] = bat_low_i & ~regs[5'h02][7];
   end
endfunction

// One second: seconds to years with BCD carries
task rtc_tick;
   reg [7:0] v;
   reg       c;
   reg       pm;
   begin
      v = {1'b0, regs[5'h03][6:0]};
      c = (v >= 8'h59);
      v = c ? 8'h00 : bcd_inc(v);
      regs[5'h03] = {regs[5'h03][7], v[6:0]};
      if (c)
        begin
           v = {1'b0, regs[5'h04][6:0]};
           c = (v >= 8'h59);
           v = c ? 8'h00 : bcd_inc(v);
           regs[5'h04] = v & 8'h7F;
        end
      if (c)
        begin
           if (regs[5'h00][3])
             begin
                pm = regs[5'h05][5];
                v  = {3'b000, regs[5'h05][4:0]};
                if (v == 8'h11)
                  begin
                     regs[5'h05] = {2'b00, ~pm, 5'h12};
                     c           = pm;
                  end
                else
                  begin
                     v           = (v >= 8'h12) ? 8'h01 : bcd_inc(v);
                     regs[5'h05] = {2'b00, pm, v[4:0]};
                     c           = 1'b0;
                  end
             end
           else
             begin
                v = {2'b00, regs[5'h05][5:0]};
                c = (v >= 8'h23);
                v = c ? 8'h00 : bcd_inc(v);
                regs[5'h05] = v & 8'h3F;
             end
        end
      if (c)
        begin
           regs[5'h07] = (regs[5'h07][2:0] >= 3'd6) ? 8'h00 : {5'd0, regs[5'h07][2:0] + 3'd1};
           v = {2'b00, regs[5'h06][5:0]};
           c = (v >= month_len(regs[5'h08], {regs[5'h09][4], regs[5'h09][1:0]}));
           v = c ? 8'h01 : bcd_inc(v);
           regs[5'h06] = v & 8'h3F;
        end
      if (c)
        begin
           v = {3'b000, regs[5'h08][4:0]};
           c = (v >= 8'h12);
           v = c ? 8'h01 : bcd_inc(v);
           regs[5'h08] = v & 8'h1F;
        end
      if (c)
        regs[5'h09] = (regs[5'h09] >= 8'h99) ? 8'h00 : bcd_inc(regs[5'h09]);
   end
endtask

//----------------------------------------------------------------------------
// I2C slave and register file
//----------------------------------------------------------------------------
always @(posedge scl_i or negedge scl_i or posedge sda_i or negedge sda_i or
         posedge sda_dly or negedge sda_dly or
         posedge en_i or negedge en_i or posedge tick_tgl or negedge tick_tgl)
  begin
     scl_n = (scl_i !== 1'b0);              // pulled-up bus: Z reads 1
     sda_n = (sda_i !== 1'b0);
     if (tick_tgl != tick_q)
       begin
          tick_q    = tick_tgl;
          tick_pend = 1'b1;
       end

     if (en_i !== 1'b1)
       begin
          state   = S_IDLE;
          busy    = 1'b0;
          sda_req   = 1'b0;
          cond_pend = 1'b0;
       end
     else if (scl_n != scl_q)
       begin
          cond_pend = 1'b0;
          if (scl_n)
            begin
               if ((state == S_ADDR) || (state == S_WR))
                 begin
                    if (bitn < 4'd8)
                      shreg = {shreg[6:0], sda_n};
                    bitn = bitn + 4'd1;
                 end
               else if (state == S_RD)
                 begin
                    if (bitn < 4'd8)
                      begin
                         if (tx[3'd7 - bitn[2:0]] & ~sda_n)
                           err_cnt_o = err_cnt_o + 32'd1;
                      end
                    else
                      mack = ~sda_n;
                    bitn = bitn + 4'd1;
                 end
            end
          else if ((state == S_ADDR) || (state == S_WR) || (state == S_RD))
            begin
               if (bitn == 4'd8)
                 begin
                    case (state)
                      S_ADDR:
                        if (shreg[7:1] == ADDR)
                          begin
                             rw      = shreg[0];
                             busy    = 1'b1;
                             sda_req = 1'b1;
                          end
                        else
                          begin
                             state   = S_SKIP;
                             sda_req = 1'b0;
                          end
                      S_WR:
                        begin
                           if (wr_first)
                             ptr = shreg;
                           else
                             begin
                                reg_write(ptr, shreg);
                                ptr = (ptr == 8'h13) ? 8'h00 : ptr + 8'h01;
                             end
                           wr_first = 1'b0;
                           sda_req  = 1'b1;
                        end
                      default:
                        sda_req = 1'b0;
                    endcase
                 end
               else if (bitn == 4'd9)
                 begin
                    bitn = 4'd0;
                    if (((state == S_ADDR) && rw) || ((state == S_RD) && mack))
                      begin
                         state   = S_RD;
                         tx      = reg_read(ptr);
                         ptr     = (ptr == 8'h13) ? 8'h00 : ptr + 8'h01;
                         sda_req = ~tx[7];
                      end
                    else if (state == S_ADDR)
                      begin
                         state    = S_WR;
                         wr_first = 1'b1;
                         sda_req  = 1'b0;
                      end
                    else if (state == S_RD)
                      begin
                         state   = S_SKIP;
                         sda_req = 1'b0;
                      end
                    else
                      sda_req = 1'b0;
                 end
               else if ((state == S_RD) && (bitn != 4'd0))
                 sda_req = ~tx[3'd7 - bitn[2:0]];
            end
       end
     else if ((sda_n != sda_q) && scl_n)
       cond_pend = 1'b1;
     else if ((sda_dly != sdd_q) && cond_pend && scl_n)
       begin
          cond_pend = 1'b0;
          if ((state == S_RD) || (((state == S_ADDR) || (state == S_WR)) && (bitn > 4'd1)))
            err_cnt_o = err_cnt_o + 32'd1;
          bitn    = 4'd0;
          sda_req = 1'b0;
          if (!sda_dly)
            state = S_ADDR;                 // START or repeated START
          else
            begin
               state = S_IDLE;              // STOP
               busy  = 1'b0;
            end
       end

     scl_q = scl_n;
     sda_q = sda_n;
     sdd_q = sda_dly;

     if (tick_pend && !busy)
       begin
          tick_pend = 1'b0;
          rtc_tick;
          sec_cnt_o = sec_cnt_o + 32'd1;
       end
  end

// START/STOP filter: an SDA edge counts once SCL has stayed high T_FILT_NS
always @(sda_i)
  begin
     #(T_FILT_NS);
     sda_dly = (sda_i !== 1'b0);
  end

// SDA drive changes T_HOLD_NS after the request (a falling SCL edge)
always @(sda_req)
  begin
     #(T_HOLD_NS);
     sda_low = sda_req;
  end

assign sda_low_o = (en_i === 1'b1) & sda_low;

//----------------------------------------------------------------------------
// Prescaler: f14 toggles every TICK_NS/2, its rising edge requests a tick;
// STOP holds it at 0 and restarts the half period from its release
//----------------------------------------------------------------------------
initial
  begin
     f14      = 1'b1;
     tick_tgl = 1'b0;
     t_next   = HALF_NS;
  end

always
  begin
     if (stop_bit)
       begin
          f14    = 1'b0;
          t_next = $time + HALF_NS;
          #(POLL_NS);
       end
     else if ($time >= t_next)
       begin
          f14    = ~f14;
          t_next = t_next + HALF_NS;
          if (f14)
            tick_tgl = ~tick_tgl;
       end
     else if ((t_next - $time) < POLL_NS)
       #(t_next - $time);
     else
       #(POLL_NS);
  end

//----------------------------------------------------------------------------
// CLKOUT
//----------------------------------------------------------------------------
initial
  div32k = 11'd0;

always
  begin
     #(HALF32K_NS);
     div32k = div32k + 11'd1;
  end

always @*
  case (cof)
    3'b000:  clk_low = div32k[0];
    3'b001:  clk_low = div32k[1];
    3'b010:  clk_low = div32k[2];
    3'b011:  clk_low = div32k[3]  & ~stop_bit;
    3'b100:  clk_low = div32k[5]  & ~stop_bit;
    3'b101:  clk_low = div32k[10] & ~stop_bit;
    3'b110:  clk_low = f14        & ~stop_bit;
    default: clk_low = 1'b0;
  endcase

assign clkout_low_o = (en_i === 1'b1) & clk_low;

endmodule
/* verilator lint_on ZERODLY */
/* verilator lint_on BLKSEQ */
