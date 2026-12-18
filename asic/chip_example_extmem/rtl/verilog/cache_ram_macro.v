//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    cache_ram_macro
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : cache_ram_macro.v
// Module Description : The tag and data RAMs of one arv_icache / arv_dcache
//                      from the chip's 2048 x 32 single-port macro
//                      (sram_8kb_wrapper): per way one tag macro (the set on
//                      the low address bits, the tag on the low data bits)
//                      and one data macro, a one-cycle synchronous read.
//                      Synthesis trial only: the macro's output follows a
//                      write, which the caches' RAM contract does not allow
//                      (the output must hold during a write).
//----------------------------------------------------------------------------
module cache_ram_macro #(
    parameter               WAYS     = 2,                 // ways (one tag RAM and one data RAM each)
    parameter               TAG_W    = 19,                // tag width (<= 32)
    parameter               SET_AW   = 8,                 // tag RAM address width (sets, <= 11)
    parameter               DATA_AW  = 11                 // data RAM address width ({set, word}, <= 11)
) (
    input  wire                  clk_i,
// TAG RAMS
    input  wire       [WAYS-1:0] tag_en_i,                // per-way read or write this cycle
    input  wire       [WAYS-1:0] tag_we_i,                // per-way write (0: read)
    input  wire     [SET_AW-1:0] tag_addr_i,
    input  wire      [TAG_W-1:0] tag_wdata_i,
    output wire [WAYS*TAG_W-1:0] tag_rdata_o,
// DATA RAMS
    input  wire       [WAYS-1:0] data_en_i,               // per-way read or write this cycle
    input  wire     [WAYS*4-1:0] data_we_i,               // per-way byte write enables (all 0: read)
    input  wire    [DATA_AW-1:0] data_addr_i,
    input  wire           [31:0] data_wdata_i,
    output wire    [WAYS*32-1:0] data_rdata_o
);

wire [10:0] tag_a  = {{(11-SET_AW){1'b0}}, tag_addr_i};
wire [10:0] data_a = {{(11-DATA_AW){1'b0}}, data_addr_i};
wire [31:0] tag_wd = {{(32-TAG_W){1'b0}}, tag_wdata_i};

genvar gw;
generate
for (gw = 0; gw < WAYS; gw = gw + 1) begin : g_way
    wire [31:0] tag_q;
    sram_8kb_wrapper u_tag (
        .dout_o ( tag_q                     ),
        .addr_i ( tag_a                     ),
        .cen_i  ( ~tag_en_i[gw]             ),
        .clk_i  ( clk_i                     ),
        .din_i  ( tag_wd                    ),
        .rst_i  ( 1'b1                      ),
        .wen_i  ( ~{4{tag_we_i[gw]}}        )
    );
    sram_8kb_wrapper u_data (
        .dout_o ( data_rdata_o[gw*32 +: 32] ),
        .addr_i ( data_a                    ),
        .cen_i  ( ~data_en_i[gw]            ),
        .clk_i  ( clk_i                     ),
        .din_i  ( data_wdata_i              ),
        .rst_i  ( 1'b1                      ),
        .wen_i  ( ~data_we_i[gw*4 +: 4]     )
    );
    assign tag_rdata_o[gw*TAG_W +: TAG_W] = tag_q[TAG_W-1:0];
    wire   tag_unused = |tag_q;
end
endgenerate

endmodule // cache_ram_macro
