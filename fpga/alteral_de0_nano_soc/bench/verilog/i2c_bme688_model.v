//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    i2c_bme688_model
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : i2c_bme688_model.v
// Module Description : Behavioural model of the BME688 gas, pressure,
//                      humidity and temperature sensor on I2C (simulation
//                      only).
//
//   I2C slave (BME688 data sheet, Rev. 1.3, section 6.2):
//     - Data is sampled on the rising SCL edge. START/STOP is an SDA edge
//       during SCL high with SCL still high T_FILT_NS later, so an SDA
//       change in the same instant as the falling SCL edge is data
//       (tHD;DAT = 0). The model changes its SDA drive T_HOLD_NS after a
//       falling SCL edge.
//     - Write: register address / data pairs, not auto-incremented
//       (Picture 7). Read: from the last register address with
//       auto-increment, wrapping 0xFF -> 0x00; a master NACK ends it.
//     - err_cnt_o counts a START or STOP after two or more bits of a received
//       byte (a legal repeated START or STOP follows one rising SCL edge), a
//       START or STOP while the model transmits (no master NACK first), and a
//       transmitted 1 read back as 0.
//   Register file: the 256-byte I2C view of Table 22. Fixed bytes (calibration,
//   chip_id 0x61, variant_id 0x01, data reset values) come from regs_init,
//   which also restores the file on a soft reset (0xB6 written to 0xE0).
//   Control registers 0x50-0x6E and 0x70-0x75 are read/write (unimplemented
//   bits read 0); every other register is read-only.
//   Forced mode: writing mode = 01 to ctrl_meas clears new_data_0 and sets
//   measuring; with run_gas (ctrl_gas_1 bit 5) set, gas_measuring is set for
//   the second half of MEAS_NS. At MEAS_NS field 0 receives PRESS_ADC,
//   TEMP_ADC and HUM_ADC (0x80000 / 0x8000 when osrs_x = 000) and, with
//   run_gas, GAS_ADC / GAS_RANGE with gas_valid = 1 and heat_stab = 1 when the
//   heater step nb_conv (9 above 9) has a non-zero res_heat_x and heat_off = 0;
//   without run_gas, gas_valid = heat_stab = 0. new_data_0 = 1,
//   gas_meas_index_0 = nb_conv, mode returns to 00. Reads do not clear
//   new_data_0.
//   Control register writes are ignored while a measurement runs (a mode
//   change is not deferred). Not modelled: parallel mode (mode = 10 is only
//   stored), oversampling resolution and timing, the IIR filter, heater
//   timing, SPI.
//   en_i = 0: the bus is ignored and SDA released; a running measurement
//   completes.
//----------------------------------------------------------------------------
`timescale 1ns / 100ps

/* verilator lint_off BLKSEQ */
/* verilator lint_off ZERODLY */
module i2c_bme688_model #(
    parameter [6:0] ADDR    = 7'h76,        // 7-bit I2C slave address (SDO low)
    parameter       MEAS_NS = 200000        // forced measurement duration, scaled for simulation
) (
    input  wire        en_i,                // 0: bus ignored, SDA released
    input  wire        scl_i,
    input  wire        sda_i,
    output wire        sda_low_o,           // open drain: 1 pulls SDA low

    output reg  [31:0] err_cnt_o,           // I2C protocol violations
    output reg  [31:0] meas_cnt_o,          // forced measurements completed
    output reg   [7:0] last_res_heat_o,     // res_heat_x used by the last gas measurement
    output reg   [7:0] last_gas_wait_o      // gas_wait_x used by the last gas measurement
);

// Raw measurement results
localparam [19:0] TEMP_ADC = 20'h7778A;
localparam [19:0] PRESS_ADC = 20'h5811C;
localparam [15:0] HUM_ADC = 16'h4F46;
localparam [9:0] GAS_ADC = 10'h258;
localparam [3:0] GAS_RANGE = 4'hA;

localparam        T_HOLD_NS  = 300;         // falling SCL edge to SDA drive change
localparam        T_FILT_NS  = 50;          // SCL high time after an SDA edge for START/STOP
localparam [63:0] GAS_AT_NS  = MEAS_NS / 2; // gas phase start after the trigger
localparam [63:0] POLL_NS    = (MEAS_NS >= 128) ? (MEAS_NS / 64) : 1;

localparam  [2:0] S_IDLE     = 3'd0;        // released, waiting for START
localparam  [2:0] S_ADDR     = 3'd1;        // receiving the address byte
localparam  [2:0] S_WR       = 3'd2;        // receiving address / data pairs
localparam  [2:0] S_RD       = 3'd3;        // transmitting data bytes
localparam  [2:0] S_SKIP     = 3'd4;        // not addressed or read ended

reg  [7:0] regs_init [0:255];
reg  [7:0] regs      [0:255];

// I2C slave state
reg  [2:0] state;
reg  [3:0] bitn;                            // rising SCL edges in the current byte frame
reg  [7:0] shreg;
reg  [7:0] tx;
reg  [7:0] ptr;
reg        rw;
reg        wr_addr;                         // the next received byte is a register address
reg        mack;                            // master acknowledged the last byte
reg        sda_req;                         // requested SDA drive
reg        sda_low;
reg        scl_q;
reg        sda_q;
reg        scl_n;
reg        sda_n;
reg        sda_dly;                         // SDA T_FILT_NS later
reg        sdd_q;
reg        cond_pend;                       // SDA moved while SCL high

// Forced measurement
reg  [1:0] meas_phase;                      // 0 idle, 1 T/P/H, 2 gas
reg [63:0] meas_t0;
reg [63:0] meas_due;                        // absolute time of the next phase event, 0 = none
reg [63:0] due_done;
reg        tmr_tgl;
reg        tmr_q;
reg  [3:0] heat_idx;

integer    i;
integer    j;

initial
  begin
      for (i = 0; i < 256; i = i + 1)
        regs_init[i] = 8'h00;
      regs_init[8'h00] = 8'h28;   // res_heat_val = 40
      regs_init[8'h02] = 8'h10;   // res_heat_range<5:4> = 1
      regs_init[8'h04] = 8'h00;   // range_sw_err<7:4> = 0 (BME680 field)
      regs_init[8'h1F] = 8'h80;   // press_msb[0] reset
      regs_init[8'h22] = 8'h80;   // temp_msb[0] reset
      regs_init[8'h25] = 8'h80;   // hum_msb[0] reset
      regs_init[8'h30] = 8'h80;   // press_msb[1] reset
      regs_init[8'h33] = 8'h80;   // temp_msb[1] reset
      regs_init[8'h36] = 8'h80;   // hum_msb[1] reset
      regs_init[8'h41] = 8'h80;   // press_msb[2] reset
      regs_init[8'h44] = 8'h80;   // temp_msb[2] reset
      regs_init[8'h47] = 8'h80;   // hum_msb[2] reset
      regs_init[8'h8A] = 8'hBC;   // par_t2 LSB (26300)
      regs_init[8'h8B] = 8'h66;   // par_t2 MSB
      regs_init[8'h8C] = 8'h03;   // par_t3 = 3
      regs_init[8'h8E] = 8'h30;   // par_p1 LSB (36400)
      regs_init[8'h8F] = 8'h8E;   // par_p1 MSB
      regs_init[8'h90] = 8'hC4;   // par_p2 LSB (-10300)
      regs_init[8'h91] = 8'hD7;   // par_p2 MSB
      regs_init[8'h92] = 8'h58;   // par_p3 = 88
      regs_init[8'h94] = 8'h20;   // par_p4 LSB (7200)
      regs_init[8'h95] = 8'h1C;   // par_p4 MSB
      regs_init[8'h96] = 8'h88;   // par_p5 LSB (-120)
      regs_init[8'h97] = 8'hFF;   // par_p5 MSB
      regs_init[8'h98] = 8'h2D;   // par_p7 = 45
      regs_init[8'h99] = 8'h1E;   // par_p6 = 30
      regs_init[8'h9C] = 8'h48;   // par_p8 LSB (-3000)
      regs_init[8'h9D] = 8'hF4;   // par_p8 MSB
      regs_init[8'h9E] = 8'h68;   // par_p9 LSB (-2200)
      regs_init[8'h9F] = 8'hF7;   // par_p9 MSB
      regs_init[8'hA0] = 8'h1E;   // par_p10 = 30
      regs_init[8'hD0] = 8'h61;   // chip_id
      regs_init[8'hE1] = 8'h3F;   // par_h2<11:4> (1020)
      regs_init[8'hE2] = 8'hC2;   // par_h2<3:0> / par_h1<3:0>
      regs_init[8'hE3] = 8'h2D;   // par_h1<11:4> (722)
      regs_init[8'hE4] = 8'h00;   // par_h3 = 0
      regs_init[8'hE5] = 8'h2D;   // par_h4 = 45
      regs_init[8'hE6] = 8'h14;   // par_h5 = 20
      regs_init[8'hE7] = 8'h78;   // par_h6 = 120
      regs_init[8'hE8] = 8'h9C;   // par_h7 = -100
      regs_init[8'hE9] = 8'h90;   // par_t1 LSB (26000)
      regs_init[8'hEA] = 8'h65;   // par_t1 MSB
      regs_init[8'hEB] = 8'hD8;   // par_g2 LSB (-9000)
      regs_init[8'hEC] = 8'hDC;   // par_g2 MSB
      regs_init[8'hED] = 8'hD8;   // par_g1 = -40
      regs_init[8'hEE] = 8'h12;   // par_g3 = 18
      regs_init[8'hF0] = 8'h01;   // variant_id (BME688)
      for (i = 0; i < 256; i = i + 1)
        regs[i] = regs_init[i];
      state           = S_IDLE;
      bitn            = 4'd0;
      shreg           = 8'h00;
      tx              = 8'h00;
      ptr             = 8'h00;
      rw              = 1'b0;
      wr_addr         = 1'b0;
      mack            = 1'b0;
      sda_req         = 1'b0;
      sda_low         = 1'b0;
      scl_q           = 1'b1;
      sda_q           = 1'b1;
      scl_n           = 1'b1;
      sda_n           = 1'b1;
      sda_dly         = 1'b1;
      sdd_q           = 1'b1;
      cond_pend       = 1'b0;
      meas_phase      = 2'd0;
      meas_t0         = 64'd0;
      meas_due        = 64'd0;
      tmr_q           = 1'b0;
      heat_idx        = 4'd0;
      err_cnt_o       = 32'd0;
      meas_cnt_o      = 32'd0;
      last_res_heat_o = 8'h00;
      last_gas_wait_o = 8'h00;
  end

//----------------------------------------------------------------------------
// Register write: control registers only, ignored while measuring
//----------------------------------------------------------------------------
task reg_write;
   input [7:0] a;
   input [7:0] d;
   reg   [7:0] m;
   begin
      if ((a == 8'hE0) && (d == 8'hB6))
        begin
           for (j = 0; j < 256; j = j + 1)
             regs[j] = regs_init[j];
           meas_phase = 2'd0;
           meas_due   = 64'd0;
        end
      else if (meas_phase == 2'd0)
        begin
           case (a)
             8'h6F:   m = 8'h00;
             8'h70:   m = 8'h08;            // heat_off
             8'h71:   m = 8'h3F;            // run_gas<5:4> (bit 5 enables gas), nb_conv
             8'h72:   m = 8'h47;            // spi_3w_int_en, osrs_h
             8'h73:   m = 8'h10;            // spi_mem_page
             8'h74:   m = 8'hFF;            // osrs_t, osrs_p, mode
             8'h75:   m = 8'h1D;            // filter, spi_3w_en
             default: m = ((a >= 8'h50) && (a <= 8'h6E)) ? 8'hFF : 8'h00;
           endcase
           if (m != 8'h00)
             regs[a] = d & m;
           if ((a == 8'h74) && (d[1:0] == 2'b01))
             begin
                regs[8'h1D] = {3'b001, 1'b0, regs[8'h1D][3:0]};
                meas_phase  = 2'd1;
                meas_t0     = $time;
                meas_due    = $time + GAS_AT_NS;
             end
        end
   end
endtask

// Measurement phase events from the timer
task meas_event;
   begin
      if (meas_phase == 2'd1)
        begin
           if (regs[8'h71][5])
             regs[8'h1D] = regs[8'h1D] | 8'h40;
           meas_phase = 2'd2;
           meas_due   = meas_t0 + MEAS_NS;
        end
      else if (meas_phase == 2'd2)
        begin
           heat_idx = (regs[8'h71][3:0] > 4'd9) ? 4'd9 : regs[8'h71][3:0];
           if (regs[8'h74][4:2] == 3'b000)
             begin
                regs[8'h1F] = 8'h80;
                regs[8'h20] = 8'h00;
                regs[8'h21] = 8'h00;
             end
           else
             begin
                regs[8'h1F] = PRESS_ADC[19:12];
                regs[8'h20] = PRESS_ADC[11:4];
                regs[8'h21] = {PRESS_ADC[3:0], 4'h0};
             end
           if (regs[8'h74][7:5] == 3'b000)
             begin
                regs[8'h22] = 8'h80;
                regs[8'h23] = 8'h00;
                regs[8'h24] = 8'h00;
             end
           else
             begin
                regs[8'h22] = TEMP_ADC[19:12];
                regs[8'h23] = TEMP_ADC[11:4];
                regs[8'h24] = {TEMP_ADC[3:0], 4'h0};
             end
           if (regs[8'h72][2:0] == 3'b000)
             begin
                regs[8'h25] = 8'h80;
                regs[8'h26] = 8'h00;
             end
           else
             begin
                regs[8'h25] = HUM_ADC[15:8];
                regs[8'h26] = HUM_ADC[7:0];
             end
           if (regs[8'h71][5])
             begin
                regs[8'h2C] = GAS_ADC[9:2];
                regs[8'h2D] = {GAS_ADC[1:0], 1'b1,
                               (regs[8'h5A + {4'h0, heat_idx}] != 8'h00) & ~regs[8'h70][3],
                               GAS_RANGE};
                last_res_heat_o = regs[8'h5A + {4'h0, heat_idx}];
                last_gas_wait_o = regs[8'h64 + {4'h0, heat_idx}];
             end
           else
             regs[8'h2D] = regs[8'h2D] & 8'hCF;
           regs[8'h1D] = {4'b1000, regs[8'h71][3:0]};
           regs[8'h74] = regs[8'h74] & 8'hFC;
           meas_phase  = 2'd0;
           meas_due    = 64'd0;
           meas_cnt_o  = meas_cnt_o + 32'd1;
        end
   end
endtask

//----------------------------------------------------------------------------
// I2C slave and register file
//----------------------------------------------------------------------------
always @(posedge scl_i or negedge scl_i or posedge sda_i or negedge sda_i or
         posedge sda_dly or negedge sda_dly or
         posedge en_i or negedge en_i or posedge tmr_tgl or negedge tmr_tgl)
  begin
     scl_n = (scl_i !== 1'b0);              // pulled-up bus: Z reads 1
     sda_n = (sda_i !== 1'b0);
     if (tmr_tgl != tmr_q)
       begin
          tmr_q = tmr_tgl;
          meas_event;
       end

     if (en_i !== 1'b1)
       begin
          state   = S_IDLE;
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
                             sda_req = 1'b1;
                          end
                        else
                          begin
                             state   = S_SKIP;
                             sda_req = 1'b0;
                          end
                      S_WR:
                        begin
                           if (wr_addr)
                             ptr = shreg;
                           else
                             reg_write(ptr, shreg);
                           wr_addr = ~wr_addr;
                           sda_req = 1'b1;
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
                         tx      = regs[ptr];
                         ptr     = ptr + 8'h01;
                         sda_req = ~tx[7];
                      end
                    else if (state == S_ADDR)
                      begin
                         state   = S_WR;
                         wr_addr = 1'b1;
                         sda_req = 1'b0;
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
          state   = sda_dly ? S_IDLE : S_ADDR; // STOP : START or repeated START
       end

     scl_q = scl_n;
     sda_q = sda_n;
     sdd_q = sda_dly;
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
// Measurement timer: toggles tmr_tgl when meas_due is reached
//----------------------------------------------------------------------------
initial
  begin
     tmr_tgl  = 1'b0;
     due_done = 64'd0;
  end

always
  begin
     wait ((meas_due != 64'd0) && (meas_due != due_done));
     if ($time >= meas_due)
       begin
          due_done = meas_due;
          tmr_tgl  = ~tmr_tgl;
       end
     else if ((meas_due - $time) < POLL_NS)
       #(meas_due - $time);
     else
       #(POLL_NS);
  end

endmodule
/* verilator lint_on ZERODLY */
/* verilator lint_on BLKSEQ */
