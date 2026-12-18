//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    cache_ram_bsram
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : cache_ram_bsram.v
// Module Description : The tag and data RAMs of one arv_icache / arv_dcache
//                      (their RAM ports, arv_cache.md), written for Gowin
//                      block-RAM inference: per way one tag RAM and one data
//                      RAM, single port, address and write data shared by the
//                      ways, one enable per way (a read enables every way, a
//                      write the written way only).
//                        + read: address and enable in a cycle, data on the
//                          output in the next cycle (READ_MODE bypass)
//                        + the output holds while the RAM is not enabled and
//                          during a write (WRITE_MODE normal: no write-through,
//                          no read-before-write; the enable gates the output
//                          register)
//                        + data writes byte-masked per way, tag writes per way
//                      No initial contents (the caches' valid bits are flops).
//----------------------------------------------------------------------------

module cache_ram_bsram #(
    parameter               WAYS     = 2,                 // ways (one tag RAM and one data RAM each)
    parameter               TAG_W    = 19,                // tag width
    parameter               SET_AW   = 8,                 // tag RAM address width (sets)
    parameter               DATA_AW  = 11                 // data RAM address width ({set, word})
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

genvar gw;
generate
for (gw = 0; gw < WAYS; gw = gw + 1) begin : g_way

    reg  [TAG_W-1:0] tag_mem  [0:(1<<SET_AW)-1];
    reg  [TAG_W-1:0] tag_q;
    reg        [7:0] data_mem0 [0:(1<<DATA_AW)-1];
    reg        [7:0] data_mem1 [0:(1<<DATA_AW)-1];
    reg        [7:0] data_mem2 [0:(1<<DATA_AW)-1];
    reg        [7:0] data_mem3 [0:(1<<DATA_AW)-1];
    reg       [31:0] data_q;

    wire       [3:0] dwe = data_we_i[gw*4 +: 4];

    // Tag RAM: a write leaves the output as it was
    always @(posedge clk_i)
        if (tag_en_i[gw]) begin
            if (tag_we_i[gw]) tag_mem[tag_addr_i] <= tag_wdata_i;
            else              tag_q               <= tag_mem[tag_addr_i];
        end

    // Data RAM, one array per byte lane (byte write enables); a cycle with
    // any byte written is a write cycle for the whole word: no output change
    always @(posedge clk_i)
        if (data_en_i[gw]) begin
            if (dwe[0]) data_mem0[data_addr_i] <= data_wdata_i[ 7: 0];
            if (dwe[1]) data_mem1[data_addr_i] <= data_wdata_i[15: 8];
            if (dwe[2]) data_mem2[data_addr_i] <= data_wdata_i[23:16];
            if (dwe[3]) data_mem3[data_addr_i] <= data_wdata_i[31:24];
            if (dwe == 4'b0000)
                data_q <= {data_mem3[data_addr_i], data_mem2[data_addr_i],
                           data_mem1[data_addr_i], data_mem0[data_addr_i]};
        end

    assign tag_rdata_o [gw*TAG_W +: TAG_W] = tag_q;
    assign data_rdata_o[gw*32    +: 32   ] = data_q;

end
endgenerate

endmodule // cache_ram_bsram
