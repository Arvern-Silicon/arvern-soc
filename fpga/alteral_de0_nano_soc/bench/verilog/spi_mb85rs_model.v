//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    spi_mb85rs_model
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : spi_mb85rs_model.v
// Module Description : Behavioural model of the MB85RS2MTA 256 KB SPI FRAM
//                      (simulation only).
//
//   Serial interface (MB85RS2MTA data sheet):
//     - SPI mode 0 or 3, chosen by the SCK level when CS_N falls; MSB first,
//       SI latched on the rising edge of SCK, SO driven T_ODV_NS after the
//       falling edge. SO is high-Z while CS_N is high and outside the data
//       phase of RDSR, READ, FSTRD and RDID.
//     - Op-codes WREN 06, WRDI 04, RDSR 05, WRSR 01, READ 03, WRITE 02,
//       FSTRD 0B (8 dummy bits), RDID 9F (04 7F 48 03, last bit held) and
//       SLEEP B9. A 24-bit address follows READ/WRITE/FSTRD, the upper 6 bits
//       are ignored; the address increments per byte and rolls over at 3FFFFh.
//     - WEL is set by WREN, cleared at power-up, by WRDI and on the return
//       from SLEEP, and kept after WRITE and WRSR. WRITE and WRSR need WEL;
//       BP1/BP0 protect array blocks, WPEN with WP_N low protects the status
//       register. A WRITE byte is committed on its 8th bit; a partial byte at
//       CS_N rising is dropped.
//     - SLEEP is entered when CS_N rises right after the op-code (no further
//       SCK clock), and left on the next CS_N falling edge.
//   Deviations: WREN, WRDI and WRSR act on their last bit instead of at CS_N
//   rising; the CS_N low period that wakes the part is ignored as a whole;
//   tREC is not modelled beyond counting an error when CS_N falls again within
//   400 us of the wake-up; HOLD_N is not modelled. The non-volatile status
//   bits start at 0 and the array at 00h.
//   err_cnt_o counts invalid op-codes and tREC violations; CS_N rising inside
//   an op-code drops the command without an error.
//----------------------------------------------------------------------------
`timescale 1ns / 100ps

module spi_mb85rs_model (
    input  wire        en_i,                // 0: the part is absent (all inputs ignored, SO released)
    input  wire        cs_n_i,
    input  wire        sck_i,
    input  wire        mosi_i,              // SI
    output wire        miso_o,              // SO, valid while miso_oe_o is 1
    output wire        miso_oe_o,           // SO driven
    input  wire        wp_n_i,              // write protect of the status register (with WPEN)

    output reg  [31:0] err_cnt_o,           // invalid op-codes and tREC violations
    output reg  [31:0] wr_byte_cnt_o        // bytes written into the array
);

localparam T_ODV_NS  = 10;                  // SCK falling edge to SO valid (tODV <= 13 ns)
localparam T_REC_NS  = 400000;              // SLEEP recovery time

localparam [7:0] OP_WREN  = 8'h06,
                 OP_WRDI  = 8'h04,
                 OP_RDSR  = 8'h05,
                 OP_WRSR  = 8'h01,
                 OP_READ  = 8'h03,
                 OP_WRITE = 8'h02,
                 OP_RDID  = 8'h9F,
                 OP_FSTRD = 8'h0B,
                 OP_SLEEP = 8'hB9;

localparam [31:0] DEVICE_ID = 32'h047F4803;

localparam [3:0] PH_IDLE  = 4'd0,           // CS_N high
                 PH_OP    = 4'd1,           // op-code
                 PH_ADDR  = 4'd2,           // 24-bit address
                 PH_DUMMY = 4'd3,           // FSTRD dummy byte
                 PH_RDATA = 4'd4,           // READ/FSTRD data out
                 PH_WDATA = 4'd5,           // WRITE data in
                 PH_SRD   = 4'd6,           // RDSR data out
                 PH_SWR   = 4'd7,           // WRSR data in
                 PH_ID    = 4'd8,           // RDID data out
                 PH_SLEEP = 4'd9,           // SLEEP op-code received, waiting for CS_N high
                 PH_IGN   = 4'd10;          // rest of the frame ignored

// Array and status register
reg  [7:0] mem [0:262143];
reg        wel;
reg        wpen;
reg  [2:0] sr_free;                         // status bits 6..4
reg  [1:0] bp;

// Serial state
reg  [3:0] ph;
reg        mode3;                           // SCK high when CS_N fell
reg  [2:0] bcnt;                            // bit within the byte
reg  [4:0] acnt;                            // address bits received
reg  [5:0] idcnt;                           // RDID bits sent
reg  [7:0] cmd;
reg  [6:0] sh;                              // first 7 bits of a byte in
reg  [6:0] osh;                             // last 7 bits of a byte out
reg [17:0] addr;
reg        so_r;
reg        oe_r;

// Sleep
reg        asleep;
reg        rec_chk;                         // next CS_N fall is checked against tREC
real       wake_t;

integer    i;

initial
  begin
     for (i = 0; i < 262144; i = i + 1)
       mem[i] = 8'h00;
     wel           = 1'b0;
     wpen          = 1'b0;
     sr_free       = 3'b000;
     bp            = 2'b00;
     ph            = PH_IDLE;
     mode3         = 1'b0;
     bcnt          = 3'd0;
     acnt          = 5'd0;
     idcnt         = 6'd0;
     cmd           = 8'h00;
     sh            = 7'h00;
     osh           = 7'h00;
     addr          = 18'h00000;
     so_r          = 1'b0;
     oe_r          = 1'b0;
     asleep        = 1'b0;
     rec_chk       = 1'b0;
     wake_t        = 0.0;
     err_cnt_o     = 32'd0;
     wr_byte_cnt_o = 32'd0;
  end

wire [7:0] status   = {wpen, sr_free, bp, wel, 1'b0};
wire [7:0] byte_in  = {sh, mosi_i};
wire       sr_wr_ok = wel & ~(wpen & ~wp_n_i);
wire       arr_prot = (bp == 2'b11) |
                      ((bp == 2'b10) & addr[17]) |
                      ((bp == 2'b01) & (addr[17:16] == 2'b11));

// Serial engine: CS_N high ends the frame (and enters SLEEP), CS_N falling
// starts one, rising SCK takes SI, falling SCK drives SO
always @(posedge sck_i or negedge sck_i or posedge cs_n_i or negedge cs_n_i)
  if (cs_n_i)
    begin
       if (en_i & (ph == PH_SLEEP))
         asleep <= 1'b1;
       ph   <= PH_IDLE;
       oe_r <= #(T_ODV_NS) 1'b0;
    end
  else if (!en_i)
    begin
       ph   <= PH_IGN;
       oe_r <= #(T_ODV_NS) 1'b0;
    end
  else if (ph == PH_IDLE)
    begin
       mode3 <= sck_i;
       bcnt  <= 3'd0;
       acnt  <= 5'd0;
       idcnt <= 6'd0;
       if (asleep)
         begin
            asleep  <= 1'b0;
            wel     <= 1'b0;
            rec_chk <= 1'b1;
            wake_t  <= $realtime;
            ph      <= PH_IGN;
         end
       else
         begin
            rec_chk <= 1'b0;
            if (rec_chk && (($realtime - wake_t) < T_REC_NS))
              begin
                 err_cnt_o <= err_cnt_o + 32'd1;
                 $display("  spi_mb85rs_model: [%0t] CS_N fell %0t ns after a wake (tREC %0d ns)",
                          $time, $realtime - wake_t, T_REC_NS);
              end
            ph      <= PH_OP;
         end
    end
  else if (sck_i)
    begin
       bcnt <= bcnt + 3'd1;
       sh   <= byte_in[6:0];
       case (ph)
         PH_OP:
           if (bcnt == 3'd7)
             begin
                cmd <= byte_in;
                case (byte_in)
                  OP_WREN:  begin wel <= 1'b1; ph <= PH_IGN;   end
                  OP_WRDI:  begin wel <= 1'b0; ph <= PH_IGN;   end
                  OP_RDSR:                     ph <= PH_SRD;
                  OP_WRSR:                     ph <= PH_SWR;
                  OP_READ,
                  OP_WRITE,
                  OP_FSTRD:                    ph <= PH_ADDR;
                  OP_RDID:                     ph <= PH_ID;
                  OP_SLEEP:                    ph <= PH_SLEEP;
                  default:
                    begin
                       err_cnt_o <= err_cnt_o + 32'd1;
                       ph        <= PH_IGN;
                       $display("  spi_mb85rs_model: [%0t] invalid op-code %b", $time, byte_in);
                    end
                endcase
             end
         PH_ADDR:
           begin
              addr <= {addr[16:0], mosi_i};
              acnt <= acnt + 5'd1;
              if (acnt == 5'd23)
                ph <= (cmd == OP_WRITE) ? PH_WDATA :
                      (cmd == OP_FSTRD) ? PH_DUMMY : PH_RDATA;
           end
         PH_DUMMY:
           if (bcnt == 3'd7)
             ph <= PH_RDATA;
         PH_WDATA:
           if (bcnt == 3'd7)
             begin
                if (wel & ~arr_prot)
                  begin
                     mem[addr]     <= byte_in;
                     wr_byte_cnt_o <= wr_byte_cnt_o + 32'd1;
                  end
                addr <= addr + 18'd1;
             end
         PH_SWR:
           if (bcnt == 3'd7)
             begin
                if (sr_wr_ok)
                  begin
                     wpen    <= byte_in[7];
                     sr_free <= byte_in[6:4];
                     bp      <= byte_in[3:2];
                  end
                ph <= PH_IGN;
             end
         PH_SLEEP:
           if (!mode3)
             ph <= PH_IGN;                  // a further SCK clock cancels SLEEP
         default: ;
       endcase
    end
  else
    case (ph)
      PH_RDATA:
        if (bcnt == 3'd0)
          begin
             so_r <= #(T_ODV_NS) mem[addr][7];
             oe_r <= #(T_ODV_NS) 1'b1;
             osh  <= mem[addr][6:0];
             addr <= addr + 18'd1;
          end
        else
          begin
             so_r <= #(T_ODV_NS) osh[6];
             osh  <= {osh[5:0], 1'b0};
          end
      PH_SRD:
        if (bcnt == 3'd0)
          begin
             so_r <= #(T_ODV_NS) status[7];
             oe_r <= #(T_ODV_NS) 1'b1;
             osh  <= status[6:0];
          end
        else
          begin
             so_r <= #(T_ODV_NS) osh[6];
             osh  <= {osh[5:0], 1'b0};
          end
      PH_ID:
        if (idcnt < 6'd32)
          begin
             so_r  <= #(T_ODV_NS) DEVICE_ID[5'd31 - idcnt[4:0]];
             oe_r  <= #(T_ODV_NS) 1'b1;
             idcnt <= idcnt + 6'd1;
          end
      PH_SLEEP:
        if (mode3)
          ph <= PH_IGN;                     // a further SCK clock cancels SLEEP
      default: ;
    endcase

assign miso_o    = so_r;
assign miso_oe_o = oe_r & en_i;

endmodule
