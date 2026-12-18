//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    ow_ds18b20_model
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : ow_ds18b20_model.v
// Module Description : Behavioural model of the DS18B20 1-Wire thermometer,
//                      externally powered (simulation only).
//
//   1-Wire signalling (DS18B20 data sheet), DQ open drain:
//     - A low of at least 480 us is a reset: T_PDH_NS after DQ rises the
//       device drives the presence pulse for T_PDL_NS.
//     - Each other falling edge starts a time slot. A write slot is sampled
//       T_SAMPLE_NS after the edge; in a read slot a 0 holds DQ low for
//       T_RDV_NS after the edge (tRDV), a 1 leaves it released.
//   Commands: ROM 33, 55, CC, F0, EC (single device; EC answers only with the
//   alarm flag set), then functions 44, 4E, BE, 48, B8, B4. Read slots after
//   44 return the conversion busy flag (0 busy), after 48 the copy busy flag,
//   after B8 and B4 a 1 (recall done, external power). A conversion lasts
//   CONV_NS at 12 bits (/2, /4, /8 for 11, 10, 9 bits) and loads temp_i with
//   the bits below the resolution cleared; the alarm flag compares its integer
//   part with the EEPROM TH/TL (strictly above TH or below TL).
//   Power-up: temperature 0550h, TH 4Bh, TL 46h, configuration 7Fh.
//   Deviations: scratchpad bytes 5-7 read FFh, 0Ch, 10h; Write Scratchpad
//   stores each byte as it completes; the EEPROM copy is busy for CONV_NS/75
//   (10 ms at 750 ms) and a recall is immediate; a 44h during a conversion is
//   ignored; parasite power and strong pull-up are not modelled.
//   err_cnt_o counts slots starting less than 60 us after the previous one,
//   recovery below 1 us, write slots whose low lasts 15-60 us, lows of
//   120-480 us, a new slot inside the sample window, the master holding DQ low
//   at the end of the presence pulse, and unknown commands.
//----------------------------------------------------------------------------
`timescale 1ns / 100ps

module ow_ds18b20_model #(
    parameter [63:0] ROM     = 64'h0,       // 0: A600000A1B2C3D28h (family 28h, serial 00000A1B2C3Dh, CRC A6h)
    parameter        CONV_NS = 750000000    // 12-bit conversion time (11/10/9 bits: /2, /4, /8)
) (
    input  wire        en_i,                // 0: the device is absent (no presence, bus released)
    input  wire        dq_i,                // DQ bus level
    output wire        dq_low_o,            // pull DQ low (open drain)
    input  wire [15:0] temp_i,              // temperature, signed, 1/16 C (12-bit register format)

    output reg  [31:0] err_cnt_o,           // timing errors and unknown commands
    output reg  [31:0] conv_cnt_o,          // completed conversions
    output reg   [7:0] last_cmd_o           // last ROM or function command
);

localparam T_RSTL_NS   = 480000;            // reset low minimum (tRSTL)
localparam T_PDH_NS    = 30000;             // DQ rising to presence (tPDHIGH 15-60 us)
localparam T_PDL_NS    = 120000;            // presence low (tPDLOW 60-240 us)
localparam T_SAMPLE_NS = 30000;             // write slot sample point (15-60 us)
localparam T_RDV_NS    = 15000;             // read 0 hold after the falling edge (tRDV)
localparam T_LOW1_NS   = 15000;             // write 1 low maximum (tLOW1)
localparam T_SLOT_NS   = 60000;             // slot and write 0 low minimum
localparam T_SLOTX_NS  = 120000;            // slot low maximum (tLOW0)
localparam T_REC_NS    = 1000;              // recovery minimum (tREC)
localparam COPY_NS     = CONV_NS / 75;      // EEPROM write (twr <= 10 ms)

localparam [3:0] ST_IDLE  = 4'd0,           // waiting for a reset
                 ST_ROM   = 4'd1,           // ROM command in
                 ST_RDROM = 4'd2,           // ROM code out
                 ST_MATCH = 4'd3,           // ROM code in
                 ST_SRCH  = 4'd4,           // search: bit, complement, direction
                 ST_FUNC  = 4'd5,           // function command in
                 ST_CONV  = 4'd6,           // conversion busy flag out
                 ST_COPY  = 4'd7,           // copy busy flag out
                 ST_ONES  = 4'd8,           // read slots return 1 (recall done, power supply)
                 ST_WRSP  = 4'd9,           // TH, TL, configuration in
                 ST_RDSP  = 4'd10,          // scratchpad out
                 ST_DONE  = 4'd11;          // transaction over

// Dallas CRC8, x^8 + x^5 + x^4 + 1, LSB first, initial value 0
function [7:0] crc8;
   input [71:0] data;
   input  [6:0] nbits;
   integer      k;
   reg    [7:0] c;
   begin
      c = 8'h00;
      for (k = 0; k < 72; k = k + 1)
        if (k < nbits)
          c = (c[0] ^ data[k]) ? ((c >> 1) ^ 8'h8C) : (c >> 1);
      crc8 = c;
   end
endfunction

localparam [55:0] DEF_ID  = 56'h00000A1B2C3D28;
localparam [63:0] ROM_VAL = (ROM != 64'h0) ? ROM : {crc8({16'h0000, DEF_ID}, 7'd56), DEF_ID};

// Protocol state (main process)
reg        dq_low;
reg  [3:0] state;
reg  [6:0] idx;                             // bit index in the current field
reg  [1:0] sub;                             // search step
reg  [7:0] rx;                              // byte in, LSB first
reg  [7:0] sp_th;
reg  [7:0] sp_tl;
reg  [7:0] sp_cfg;
reg  [7:0] ee_th;
reg  [7:0] ee_tl;
reg  [7:0] ee_cfg;
reg [71:0] sp_snap;                         // scratchpad and CRC, latched by BEh
reg  [1:0] conv_res;                        // resolution of the running conversion
reg        conv_req;
real       copy_end;
real       t_fall;
real       t_rise;
real       t_prev_fall;
real       t_prev_rise;
real       dur;
reg        slot_seen;                       // a slot followed the last reset
reg        rd_slot;
reg        tx_bit;
reg        smp;

// Conversion (conversion process)
reg        conv_ack;
reg [15:0] temp_reg;
reg        alarm;

// DQ edge times (recorder)
real       t_fall_rec;
real       t_rise_rec;

wire       conv_busy = conv_req ^ conv_ack;

always @(negedge dq_i)
  t_fall_rec <= $realtime;

always @(posedge dq_i)
  t_rise_rec <= $realtime;

initial
  begin
     t_fall_rec = 0.0;
     t_rise_rec = 0.0;
  end

// Main process: one iteration per master falling edge
initial
  begin
     dq_low      = 1'b0;
     state       = ST_IDLE;
     idx         = 7'd0;
     sub         = 2'd0;
     rx          = 8'h00;
     ee_th       = 8'h4B;
     ee_tl       = 8'h46;
     ee_cfg      = 8'h7F;
     sp_th       = 8'h4B;
     sp_tl       = 8'h46;
     sp_cfg      = 8'h7F;
     sp_snap     = 72'h0;
     conv_res    = 2'b11;
     conv_req    = 1'b0;
     copy_end    = 0.0;
     t_fall      = 0.0;
     t_rise      = 0.0;
     t_prev_fall = 0.0;
     t_prev_rise = 0.0;
     dur         = 0.0;
     slot_seen   = 1'b0;
     rd_slot     = 1'b0;
     tx_bit      = 1'b1;
     smp         = 1'b1;
     err_cnt_o   = 32'd0;
     last_cmd_o  = 8'h00;
     forever
       begin
          @(negedge dq_i);
          if (!en_i)
            state = ST_IDLE;
          else if (dq_i === 1'b0)
            begin
               t_fall = $realtime;
               if (slot_seen && ((t_fall - t_prev_fall) < T_SLOT_NS))
                 err_cnt_o = err_cnt_o + 32'd1;
               if (slot_seen && ((t_fall - t_prev_rise) < T_REC_NS))
                 err_cnt_o = err_cnt_o + 32'd1;

               // Read slot: bit sent; write slot: bit sampled
               rd_slot = 1'b1;
               case (state)
                 ST_RDROM: tx_bit = ROM_VAL[idx[5:0]];
                 ST_SRCH:  begin
                              tx_bit  = ROM_VAL[idx[5:0]] ^ sub[0];
                              rd_slot = (sub != 2'd2);
                           end
                 ST_CONV:  tx_bit = ~conv_busy;
                 ST_COPY:  tx_bit = ($realtime >= copy_end);
                 ST_RDSP:  tx_bit = sp_snap[idx];
                 default:  begin
                              tx_bit  = 1'b1;
                              rd_slot = (state == ST_ONES);
                           end
               endcase
               smp = 1'b1;
               if (rd_slot)
                 begin
                    if (!tx_bit)
                      begin
                         dq_low = 1'b1;
                         #(T_RDV_NS);
                         dq_low = 1'b0;
                      end
                 end
               else
                 begin
                    #(T_SAMPLE_NS);
                    smp = dq_i;
                    if (t_fall_rec > t_fall)
                      err_cnt_o = err_cnt_o + 32'd1;
                 end

               // Wait for the end of the low
               if (dq_i !== 1'b1)
                 begin
                    @(posedge dq_i);
                    t_rise = $realtime;
                 end
               else if (t_rise_rec > t_fall)
                 t_rise = t_rise_rec;
               else
                 t_rise = $realtime;
               dur = t_rise - t_fall;

               if (!en_i)
                 state = ST_IDLE;
               else if (dur >= T_RSTL_NS)
                 begin
                    // Reset and presence
                    state     = ST_ROM;
                    idx       = 7'd0;
                    slot_seen = 1'b0;
                    #(T_PDH_NS);
                    if (en_i)
                      begin
                         dq_low = 1'b1;
                         #(T_PDL_NS);
                         dq_low = 1'b0;
                         #1;
                         if (dq_i !== 1'b1)
                           err_cnt_o = err_cnt_o + 32'd1;
                      end
                 end
               else if (dur > T_SLOTX_NS)
                 begin
                    err_cnt_o   = err_cnt_o + 32'd1;
                    slot_seen   = 1'b1;
                    t_prev_fall = t_fall;
                    t_prev_rise = t_rise;
                 end
               else
                 begin
                    slot_seen   = 1'b1;
                    t_prev_fall = t_fall;
                    t_prev_rise = t_rise;
                    if (!rd_slot && (dur > T_LOW1_NS) && (dur < T_SLOT_NS))
                      err_cnt_o = err_cnt_o + 32'd1;

                    rx = {smp, rx[7:1]};
                    case (state)
                      ST_ROM:
                        begin
                           idx = idx + 7'd1;
                           if (idx == 7'd8)
                             begin
                                idx        = 7'd0;
                                sub        = 2'd0;
                                last_cmd_o = rx;
                                case (rx)
                                  8'h33: state = ST_RDROM;
                                  8'h55: state = ST_MATCH;
                                  8'hCC: state = ST_FUNC;
                                  8'hF0: state = ST_SRCH;
                                  8'hEC: state = alarm ? ST_SRCH : ST_IDLE;
                                  default:
                                    begin
                                       err_cnt_o = err_cnt_o + 32'd1;
                                       state     = ST_IDLE;
                                    end
                                endcase
                             end
                        end
                      ST_RDROM:
                        begin
                           idx = idx + 7'd1;
                           if (idx == 7'd64)
                             begin
                                idx   = 7'd0;
                                state = ST_FUNC;
                             end
                        end
                      ST_MATCH:
                        if (smp != ROM_VAL[idx[5:0]])
                          state = ST_IDLE;
                        else
                          begin
                             idx = idx + 7'd1;
                             if (idx == 7'd64)
                               begin
                                  idx   = 7'd0;
                                  state = ST_FUNC;
                               end
                          end
                      ST_SRCH:
                        if (sub != 2'd2)
                          sub = sub + 2'd1;
                        else if (smp != ROM_VAL[idx[5:0]])
                          state = ST_IDLE;
                        else
                          begin
                             sub = 2'd0;
                             idx = idx + 7'd1;
                             if (idx == 7'd64)
                               begin
                                  idx   = 7'd0;
                                  state = ST_FUNC;
                               end
                          end
                      ST_FUNC:
                        begin
                           idx = idx + 7'd1;
                           if (idx == 7'd8)
                             begin
                                idx        = 7'd0;
                                last_cmd_o = rx;
                                case (rx)
                                  8'h44:
                                    begin
                                       if (!conv_busy)
                                         begin
                                            conv_res = sp_cfg[6:5];
                                            conv_req = ~conv_req;
                                         end
                                       state = ST_CONV;
                                    end
                                  8'h4E: state = ST_WRSP;
                                  8'hBE:
                                    begin
                                       sp_snap[63:0] = {8'h10, 8'h0C, 8'hFF, sp_cfg, sp_tl, sp_th, temp_reg};
                                       sp_snap[71:64] = crc8({8'h00, sp_snap[63:0]}, 7'd64);
                                       state = ST_RDSP;
                                    end
                                  8'h48:
                                    begin
                                       ee_th    = sp_th;
                                       ee_tl    = sp_tl;
                                       ee_cfg   = sp_cfg;
                                       copy_end = $realtime + COPY_NS;
                                       state    = ST_COPY;
                                    end
                                  8'hB8:
                                    begin
                                       sp_th  = ee_th;
                                       sp_tl  = ee_tl;
                                       sp_cfg = ee_cfg;
                                       state  = ST_ONES;
                                    end
                                  8'hB4: state = ST_ONES;
                                  default:
                                    begin
                                       err_cnt_o = err_cnt_o + 32'd1;
                                       state     = ST_IDLE;
                                    end
                                endcase
                             end
                        end
                      ST_WRSP:
                        begin
                           idx = idx + 7'd1;
                           if (idx == 7'd8)  sp_th  = rx;
                           if (idx == 7'd16) sp_tl  = rx;
                           if (idx == 7'd24)
                             begin
                                sp_cfg = {1'b0, rx[6:5], 5'b11111};
                                state  = ST_DONE;
                             end
                        end
                      ST_RDSP:
                        begin
                           idx = idx + 7'd1;
                           if (idx == 7'd72)
                             state = ST_DONE;
                        end
                      default: ;
                    endcase
                 end
            end
       end
  end

// Conversion process: started by a conv_req toggle, acknowledged when the
// temperature register is loaded
initial
  begin
     conv_ack   = 1'b0;
     temp_reg   = 16'h0550;
     alarm      = 1'b0;
     conv_cnt_o = 32'd0;
     forever
       begin
          wait ((conv_req ^ conv_ack) === 1'b1);  // the regs, not conv_busy: its assign lags conv_ack
          case (conv_res)
            2'b00:   #(CONV_NS / 8);
            2'b01:   #(CONV_NS / 4);
            2'b10:   #(CONV_NS / 2);
            default: #(CONV_NS);
          endcase
          case (conv_res)
            2'b00:   temp_reg = {temp_i[15:3], 3'b000};
            2'b01:   temp_reg = {temp_i[15:2], 2'b00};
            2'b10:   temp_reg = {temp_i[15:1], 1'b0};
            default: temp_reg = temp_i;
          endcase
          alarm      = ($signed(temp_reg[11:4]) > $signed(ee_th)) |
                       ($signed(temp_reg[11:4]) < $signed(ee_tl));
          conv_cnt_o = conv_cnt_o + 32'd1;
          conv_ack   = conv_req;
       end
  end

assign dq_low_o = dq_low & en_i;

endmodule
