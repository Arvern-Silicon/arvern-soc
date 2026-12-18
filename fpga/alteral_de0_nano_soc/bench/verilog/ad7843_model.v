//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    ad7843_model
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : ad7843_model.v
// Module Description : Behavioural model of the AD7843 touch-screen ADC on
//                      the Terasic LT24 (simulation only).
//
//   Serial interface (AD7843 data sheet, Rev. B):
//     - DIN is latched on the rising edge of DCLK; the control word starts
//       with the first 1 (the START bit) on DIN while CS_N is low:
//       S A2 A1 A0 MODE SER/DFR PD1 PD0.
//     - BUSY goes high on the falling edge of the 8th DCLK and low on the
//       next one; the MSB leaves on the falling edge of the 9th DCLK, so a
//       24-clock frame reads 9 zeros, 12 data bits and 3 zeros (MODE = 1:
//       8 data bits).
//     - DOUT and BUSY are high-Z while CS_N is high; CS_N high aborts a
//       conversion.
//   Channels: A2-A0 = 101 measures the X position, 001 the Y position, other
//   channels read aux_i.
//   PENIRQ_N (open drain, the pull-up is on the module): low while the panel
//   is touched and the pen interrupt is enabled. It is enabled at power-up and
//   after a conversion whose PD1/PD0 is 00 or 10, disabled from the 4th falling
//   DCLK edge after a START bit to the end of the conversion; once enabled it
//   follows a touch after T_PEN_CYC clk_i cycles (tPEN, about 5 us).
//   A conversion returns the position held when its 8th DCLK fell; the bench
//   counts conversions and checks the format with err_o.
//----------------------------------------------------------------------------
`timescale 1ns / 100ps

module ad7843_model #(
    parameter T_PEN_CYC = 250,              // tPEN in clk_i cycles (5 us at 50 MHz)
    parameter T_DOUT_NS = 100               // DCLK falling edge to DOUT valid (t9 <= 200 ns)
) (
    input  wire        clk_i,               // free-running bench clock (tPEN counter)
    input  wire        touch_i,             // the panel is touched
    input  wire [11:0] x_i,                 // X position result (A2-A0 = 101)
    input  wire [11:0] y_i,                 // Y position result (A2-A0 = 001)
    input  wire [11:0] aux_i,               // result of the other channels

    input  wire        cs_n_i,
    input  wire        dclk_i,
    input  wire        din_i,
    output wire        dout_o,              // high-Z while CS_N is high
    output wire        busy_o,              // high-Z while CS_N is high
    output wire        penirq_n_o,          // open drain: 0 or high-Z

    output reg  [31:0] conv_cnt_o,          // completed conversions
    output reg   [7:0] last_ctrl_o          // last control word latched
);

// Serial state
reg        active;                          // a START bit was seen: clocks 1..24 of a frame
reg  [4:0] clk_nr;                          // rising DCLK edges since the START bit (START = 1)
reg  [7:0] ctrl;
reg [11:0] result;
reg        dout_r;
reg        busy_r;
reg        pen_en;                          // PENIRQ function enabled
reg        conv;                            // between the 4th falling edge and the end of conversion

initial
  begin
     active      = 1'b0;
     clk_nr      = 5'd0;
     ctrl        = 8'h00;
     result      = 12'h000;
     dout_r      = 1'b0;
     busy_r      = 1'b0;
     pen_en      = 1'b1;                    // enabled at power-up
     conv        = 1'b0;
     conv_cnt_o  = 32'd0;
     last_ctrl_o = 8'h00;
  end

// Data bits after the control word: 12 in 12-bit mode, 8 in 8-bit mode
wire [4:0] data_bits = ctrl[3] ? 5'd8 : 5'd12;

// Serial engine: rising DCLK takes the START bit and the control word, falling
// DCLK drives BUSY and DOUT and ends the conversion, CS_N high aborts it (the
// pen interrupt keeps its last setting)
always @(posedge dclk_i or negedge dclk_i or posedge cs_n_i)
  if (cs_n_i)
    begin
       active <= 1'b0;
       conv   <= 1'b0;
       dout_r <= 1'b0;
       busy_r <= 1'b0;
    end
  else if (dclk_i)
    begin
       if (!active)
         begin
            if (din_i)
              begin
                 active <= 1'b1;
                 clk_nr <= 5'd1;
                 ctrl   <= 8'h01;
              end
         end
       else
         begin
            clk_nr <= clk_nr + 5'd1;
            if (clk_nr < 5'd8)
              ctrl <= {ctrl[6:0], din_i};
         end
    end
  else if (active)
    begin
       if (clk_nr == 5'd4)
         conv <= 1'b1;
       if (clk_nr == 5'd8)
         begin
            busy_r      <= #(T_DOUT_NS) 1'b1;
            last_ctrl_o <= ctrl;
            case (ctrl[6:4])
               3'b101:  result <= ctrl[3] ? {x_i[11:4], 4'h0} : x_i;
               3'b001:  result <= ctrl[3] ? {y_i[11:4], 4'h0} : y_i;
               default: result <= ctrl[3] ? {aux_i[11:4], 4'h0} : aux_i;
            endcase
         end
       if (clk_nr == 5'd9)
         begin
            busy_r <= #(T_DOUT_NS) 1'b0;
            dout_r <= #(T_DOUT_NS) result[11];
         end
       else if ((clk_nr > 5'd9) && (clk_nr < 5'd9 + data_bits))
         dout_r <= #(T_DOUT_NS) result[5'd20 - clk_nr];
       else if (clk_nr == 5'd9 + data_bits)
         begin
            dout_r     <= #(T_DOUT_NS) 1'b0;
            active     <= 1'b0;             // a new START bit may follow
            conv       <= 1'b0;
            pen_en     <= ~ctrl[0];         // PD1/PD0 = 00 or 10: enabled
            conv_cnt_o <= conv_cnt_o + 32'd1;
         end
    end

assign dout_o = cs_n_i ? 1'bz : dout_r;
assign busy_o = cs_n_i ? 1'bz : busy_r;

// PENIRQ_N: a touch reaches the pin T_PEN_CYC clk_i cycles after the
// function is enabled and the panel touched; it is released at once
wire       pen_req = touch_i & pen_en & ~conv;
reg [15:0] pen_dly;
reg        pen_low;

initial
  begin
     pen_dly = 16'd0;
     pen_low = 1'b0;
  end

always @(posedge clk_i)
  if (!pen_req)
    begin
       pen_dly <= 16'd0;
       pen_low <= 1'b0;
    end
  else if (pen_dly < T_PEN_CYC)
    pen_dly <= pen_dly + 16'd1;
  else
    pen_low <= 1'b1;

assign penirq_n_o = (pen_low & pen_req) ? 1'b0 : 1'bz;

endmodule
