//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    sdram_mem_system
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : sdram_mem_system.v
// Module Description : An SDR SDRAM (W9825G6KH-6 class: 8192 rows x 512
//                      columns x 4 banks x 16 bits) behind the core's two
//                      buses, for the chip_example synthesis trial:
//                        + arv_sdram_controller, two request ports, memory
//                          clock = hclk_i (CLK_RATIO 1)
//                        + CACHE_EN = 1: arv_icache on the instruction bus and
//                          arv_dcache on the data bus (16 KB, 2 ways, 8-word
//                          lines each), one controller port each, their APB4
//                          register blocks, the core's cache sideband, and
//                          their tag and data RAMs (cache_ram_macro: the
//                          chip's 2048 x 32 macro)
//                        + CACHE_EN = 0: one arv_sdram_ahb_port per bus
//                          (uncached), the APB register windows answer 0
//                      The region decode is the bus system's: haddr_i bit 28
//                      marks the uncached alias (0x5000_0000), the word
//                      address is haddr_i[AW+1:2].
//----------------------------------------------------------------------------

module sdram_mem_system #(
    parameter               CACHE_EN     = 1,        // 1: I/D caches, 0: uncached AHB ports
    parameter               NR_CS        = 1,        // SDRAM chips addressed (see arvern_fpga.v SDRAM_NR_CS)
    parameter               RD_LAT       = 2,        // read capture: READ to beat 0 in the capture register (clk_sys cycles)
    parameter               ICACHE_KB    = 16,       // I-cache size (experiments; the D-cache is 16 KB)
    parameter               DC_WB        = 0,        // D-cache: 1 write-back capable (WRITE_BACK; software sets CTRL.WB)
    parameter               IC_PREFETCH  = 0,        // I-cache: next-line prefetch into the cache (FEAT.PF_EN)
    parameter               DC_PREFETCH  = 1,        // D-cache: next-line prefetch into the cache (FEAT.PF_EN)
    parameter               IC_HIT_MODE  = "LATE",   // I-cache hit timing: "LATE", "REG"
    parameter               IC_MICROTAG_N = 0,       // I-cache micro-tags ("REG": 0, 8, 16)
    parameter               DC_HIT_MODE  = "LATE",   // D-cache hit timing: "LATE", "REG"
    parameter               DC_MICROTAG_N = 0,       // D-cache micro-tags ("REG": 0, 8, 16)
    parameter               SU_MODE_EN   = 0,        // core S/U modes (0: M-only)
    parameter               ASYNC_RST_EN = 1         // Reset style: 1=async active-low reset, 0=synchronous reset
) (
    input  wire             hclk_i,                  // system clock = memory clock
    input  wire             hresetn_i,               // hart / system reset
    input  wire             porst_n_i,               // power-on reset (controller, cache memory-port state)
    output wire             hclk_en_o,               // clock request (caches)

// INSTRUCTION BUS SUBORDINATE (0x4000_0000 / 0x5000_0000)
    input  wire             i_hsel_i,
    input  wire      [31:0] i_haddr_i,
    input  wire       [1:0] i_htrans_i,
    input  wire       [2:0] i_hsize_i,
    input  wire             i_hwrite_i,
    input  wire       [3:0] i_hprot_i,
    input  wire             i_hready_i,
    output wire             i_hreadyout_o,
    output wire      [31:0] i_hrdata_o,
    output wire             i_hresp_o,

// DATA BUS SUBORDINATE
    input  wire             d_hsel_i,
    input  wire      [31:0] d_haddr_i,
    input  wire       [1:0] d_htrans_i,
    input  wire       [2:0] d_hsize_i,
    input  wire             d_hwrite_i,
    input  wire       [3:0] d_hprot_i,
    input  wire       [3:0] d_hmaster_i,
    input  wire      [31:0] d_hwdata_i,
    input  wire             d_hready_i,
    output wire             d_hreadyout_o,
    output wire      [31:0] d_hrdata_o,
    output wire             d_hresp_o,

// APB4 COMPLETERS: I-cache and D-cache registers (PCLK = HCLK)
    input  wire             ic_psel_i,
    input  wire             dc_psel_i,
    input  wire             penable_i,
    input  wire       [7:0] paddr_i,
    input  wire             pwrite_i,
    input  wire      [31:0] pwdata_i,
    input  wire       [3:0] pstrb_i,
    input  wire       [2:0] pprot_i,
    input  wire             psmode_i,
    output wire      [31:0] ic_prdata_o,
    output wire             ic_pready_o,
    output wire             ic_pslverr_o,
    output wire      [31:0] dc_prdata_o,
    output wire             dc_pready_o,
    output wire             dc_pslverr_o,

// CORE CACHE SIDEBAND (arvern CACHE_IF_EN = 1)
    input  wire             cache_inst_discard_i,
    input  wire             cache_inst_inval_i,
    output wire             cache_data_wbuf_empty_o,
    input  wire             cache_data_clean_req_i,
    output wire             cache_data_clean_ack_o,
    input  wire             cache_data_wfi_clean_i,  // the core's cache_data_wfi_clean_o (D-cache FEAT.WC_EN)
    output wire       [1:0] hpm_event_o,             // [0] I-cache, [1] D-cache (CTRL.HPM_SEL)

// SDRAM PINS (registers; the DQ tristate is the chip top's)
    output wire             sdram_cke_o,
    output wire [NR_CS-1:0] sdram_cs_n_o,
    output wire             sdram_ras_n_o,
    output wire             sdram_cas_n_o,
    output wire             sdram_we_n_o,
    output wire       [1:0] sdram_ba_o,
    output wire      [12:0] sdram_a_o,
    output wire       [1:0] sdram_dqm_o,
    output wire      [15:0] sdram_dq_o,
    output wire      [15:0] sdram_dq_oe_o,
    input  wire      [15:0] sdram_dq_i
);

//=============================================================================
// 1)  CONTROLLER
//=============================================================================
//
// W9825G6KH-6 (8192 rows x 512 columns x 4 banks x 16 bits) at the memory
// clock = clk_sys, 33.854 MHz (29.54 ns). Datasheet times / period, rounded up:
// tRCD 15 ns, tRP 15 ns -> 1; tRC 60 ns -> 3; tRAS 42 ns -> 2; tRRD, tWR,
// tRSC (tMRD) 2 tCK; tRFC (= tRC) 3; tREFI 64 ms / 8192 = 7.81 us -> 264 (down);
// power-up 200 us -> 6771. CAS latency 2 (tCK >= 7.5 ns at CL 2).
// Read capture (arvern_fpga.v, SDRAM clock): the SDRAM clock is clk_sys
// inverted, the device samples a command half a period after its pin
// register loads it; the first beat is valid T/2 + T + tAC (6 ns) after that
// edge and held to T/2 + 2T + tOH (3 ns), i.e. [50.3, 76.9] ns + the pin and
// board delays: the capture register two clk_sys edges after the READ (59.1 ns)
// sits in it, RD_LAT = 2. The device releases DQ T/2 + 3T + tHZ (6 ns) =
// 109.4 ns after the READ: a WRITE four cycles later (118 ns) is clear,
// T_RDWR = 5 keeps a cycle of margin.
localparam  ROW_W   = 13;
localparam  COL_W   = 9;
localparam  AW      = ((NR_CS > 1) ? 1 : 0) + 2 + ROW_W + COL_W - 1;

wire       [1:0] req_valid, req_ready, req_write, req_wrap, wvalid, wready, rvalid, rlast, rerr;
wire       [1:0] rtrunc;                         // truncate hints (the caches; low with the AHB ports)
wire  [2*AW-1:0] req_addr;
wire      [9:0] req_len;
wire     [63:0] wdata, rdata;
wire      [7:0] wstrb;
wire            init_done_unused;
wire            sd_pready_unused, sd_pslverr_unused;
wire     [31:0] sd_prdata_unused;

arv_sdram_controller #(
    .NR_PORTS     ( 2            ),
    .CLK_RATIO    ( 1            ),
    .NR_CS        ( NR_CS        ),
    .ROW_W        ( ROW_W        ),
    .COL_W        ( COL_W        ),
    .T_CL         ( 2            ),
    .T_RCD        ( 1            ),
    .T_RP         ( 1            ),
    .T_RC         ( 3            ),
    .T_RAS        ( 2            ),
    .T_RRD        ( 2            ),
    .T_WR         ( 2            ),
    .T_RFC        ( 3            ),
    .T_MRD        ( 2            ),
    .T_RDWR       ( 5            ),
    .T_REFI       ( 264          ),
    .INIT_WAIT    ( 6771         ),
    .RD_LAT       ( RD_LAT       ),
    .EMRS_EN      ( 0            ),
    .ASYNC_RST_EN ( ASYNC_RST_EN )
) u_ctrl /* synthesis syn_preserve=1 */ (
    .hclk_i        ( hclk_i           ),
    .hrst_n_i      ( porst_n_i        ),
    .clk_mem_i     ( hclk_i           ),
    .mrst_n_i      ( porst_n_i        ),
    .init_done_o   ( init_done_unused ),
    .req_valid_i   ( req_valid        ),
    .req_ready_o   ( req_ready        ),
    .req_addr_i    ( req_addr         ),
    .req_len_i     ( req_len          ),
    .req_write_i   ( req_write        ),
    .req_wrap_i    ( req_wrap         ),
    .wvalid_i      ( wvalid           ),
    .wready_o      ( wready           ),
    .wdata_i       ( wdata            ),
    .wstrb_i       ( wstrb            ),
    .rvalid_o      ( rvalid           ),
    .rdata_o       ( rdata            ),
    .rlast_o       ( rlast            ),
    .rerr_o        ( rerr             ),
    .rtrunc_i      ( rtrunc           ),
    .sdram_cke_o   ( sdram_cke_o      ),
    .sdram_cs_n_o  ( sdram_cs_n_o     ),
    .sdram_ras_n_o ( sdram_ras_n_o    ),
    .sdram_cas_n_o ( sdram_cas_n_o    ),
    .sdram_we_n_o  ( sdram_we_n_o     ),
    .sdram_ba_o    ( sdram_ba_o       ),
    .sdram_a_o     ( sdram_a_o        ),
    .sdram_dqm_o   ( sdram_dqm_o      ),
    .sdram_dq_o    ( sdram_dq_o       ),
    .sdram_dq_oe_o ( sdram_dq_oe_o    ),
    .sdram_dq_i    ( sdram_dq_i       ),
    // configuration: the reset values (APB not connected)
    .psel_i        ( 1'b0             ),
    .penable_i     ( 1'b0             ),
    .paddr_i       ( 8'h00            ),
    .pwrite_i      ( 1'b0             ),
    .pwdata_i      ( 32'h0            ),
    .pstrb_i       ( 4'h0             ),
    .pprot_i       ( 3'b000           ),
    .pready_o      ( sd_pready_unused ),
    .prdata_o      ( sd_prdata_unused ),
    .pslverr_o     ( sd_pslverr_unused )
);
wire            sd_apb_unused = sd_pready_unused | sd_pslverr_unused | (|sd_prdata_unused);

//=============================================================================
// 2)  PORT 0: INSTRUCTION SIDE, PORT 1: DATA SIDE
//=============================================================================

generate
if (CACHE_EN != 0) begin : g_cache

    wire  [29:0] i_maddr;
    wire  [29:0] d_maddr;
    wire  [31:0] i_mwdata_unused;
    wire   [3:0] i_mwstrb_unused;
    wire         i_mwvalid_unused;
    wire         i_mwrite_unused;
    wire         ic_hclk_en, dc_hclk_en;
    wire         snoop_valid;
    wire  [31:0] snoop_addr;
    wire         late_err_unused;

    // The caches' RAMs (16 KB, 2 ways, 8-word lines: 256 sets, 19-bit tags,
    // 2048 words per way): cache_ram_macro. The read data reaches the hit
    // logic combinationally (HIT_MODE "LATE"): no register stage in between.
    localparam C_WAYS   = 2;
    localparam C_SETAW  = 8;                    // D-cache: 256 sets
    localparam C_TAGW   = 19;
    localparam C_DATAW  = 11;
    localparam IC_SETAW = $clog2(ICACHE_KB * 1024 / (4 * 8 * C_WAYS));   // I-cache (ICACHE_KB)
    localparam IC_TAGW  = 32 - IC_SETAW - 3 - 2;
    localparam IC_DATAW = IC_SETAW + 3;

    wire       [C_WAYS-1:0] ic_ten, ic_den, dc_ten, dc_den;
    wire       [C_WAYS-1:0] ic_twe, dc_twe;
    wire     [IC_SETAW-1:0] ic_ta;
    wire      [C_SETAW-1:0] dc_ta;
    wire      [IC_TAGW-1:0] ic_twd;
    wire       [C_TAGW-1:0] dc_twd;
    wire [C_WAYS*IC_TAGW-1:0] ic_trd;
    wire [C_WAYS*C_TAGW-1:0] dc_trd;
    wire     [C_WAYS*4-1:0] ic_dwe, dc_dwe;
    wire     [IC_DATAW-1:0] ic_da;
    wire      [C_DATAW-1:0] dc_da;
    wire             [31:0] ic_dwd, dc_dwd;
    wire    [C_WAYS*32-1:0] ic_drd, dc_drd;

    cache_ram_macro #(.WAYS(C_WAYS), .TAG_W(IC_TAGW), .SET_AW(IC_SETAW), .DATA_AW(IC_DATAW)) u_icram (
        .clk_i        ( hclk_i ),
        .tag_en_i     ( ic_ten ),
        .tag_we_i     ( ic_twe ),
        .tag_addr_i   ( ic_ta  ),
        .tag_wdata_i  ( ic_twd ),
        .tag_rdata_o  ( ic_trd ),
        .data_en_i    ( ic_den ),
        .data_we_i    ( ic_dwe ),
        .data_addr_i  ( ic_da  ),
        .data_wdata_i ( ic_dwd ),
        .data_rdata_o ( ic_drd )
    );

    cache_ram_macro #(.WAYS(C_WAYS), .TAG_W(C_TAGW), .SET_AW(C_SETAW), .DATA_AW(C_DATAW)) u_dcram (
        .clk_i        ( hclk_i ),
        .tag_en_i     ( dc_ten ),
        .tag_we_i     ( dc_twe ),
        .tag_addr_i   ( dc_ta  ),
        .tag_wdata_i  ( dc_twd ),
        .tag_rdata_o  ( dc_trd ),
        .data_en_i    ( dc_den ),
        .data_we_i    ( dc_dwe ),
        .data_addr_i  ( dc_da  ),
        .data_wdata_i ( dc_dwd ),
        .data_rdata_o ( dc_drd )
    );

    arv_icache #(
        .SIZE_KB        ( ICACHE_KB          ),
        .WAYS           ( C_WAYS             ),
        .LINE_WORDS     ( 8                  ),
        .UC_ALIAS_BIT   ( 28                 ),
        .FETCH_HMASTER  ( 4'h0               ),
        .HIT_MODE       ( IC_HIT_MODE        ),
        .MICROTAG_N     ( IC_MICROTAG_N      ),
        .PREFETCH       ( IC_PREFETCH        ),
        .SU_MODE_EN     ( SU_MODE_EN         ),
        .ASYNC_RST_EN   ( ASYNC_RST_EN       )
    ) u_icache (
        .hclk_i               ( hclk_i               ),
        .hrst_n_i             ( hresetn_i            ),
        .porst_n_i            ( porst_n_i            ),
        .hclk_en_o            ( ic_hclk_en           ),
        .hsel_i               ( i_hsel_i             ),
        .haddr_i              ( i_haddr_i            ),
        .htrans_i             ( i_htrans_i           ),
        .hsize_i              ( i_hsize_i            ),
        .hwrite_i             ( i_hwrite_i           ),
        .hprot_i              ( i_hprot_i            ),
        .hmaster_i            ( 4'h0                 ),  // the fetch port: the instruction bus has no other manager
        .hwdata_i             ( 32'h0                ),
        .hready_i             ( i_hready_i           ),
        .hreadyout_o          ( i_hreadyout_o        ),
        .hrdata_o             ( i_hrdata_o           ),
        .hresp_o              ( i_hresp_o            ),
        .mreq_valid_o         ( req_valid[0]         ),
        .mreq_ready_i         ( req_ready[0]         ),
        .mreq_addr_o          ( i_maddr              ),
        .mreq_len_o           ( req_len[4:0]         ),
        .mreq_write_o         ( i_mwrite_unused      ),
        .mreq_wrap_o          ( req_wrap[0]          ),
        .mwvalid_o            ( i_mwvalid_unused     ),
        .mwready_i            ( wready[0]            ),
        .mwdata_o             ( i_mwdata_unused      ),
        .mwstrb_o             ( i_mwstrb_unused      ),
        .mrvalid_i            ( rvalid[0]            ),
        .mrdata_i             ( rdata[31:0]          ),
        .mrlast_i             ( rlast[0]             ),
        .mrerr_i              ( rerr[0]              ),
        .mrtrunc_o            ( rtrunc[0]            ),
        .tag_en_o             ( ic_ten               ),
        .tag_we_o             ( ic_twe               ),
        .tag_addr_o           ( ic_ta                ),
        .tag_wdata_o          ( ic_twd               ),
        .tag_rdata_i          ( ic_trd               ),
        .data_en_o            ( ic_den               ),
        .data_we_o            ( ic_dwe               ),
        .data_addr_o          ( ic_da                ),
        .data_wdata_o         ( ic_dwd               ),
        .data_rdata_i         ( ic_drd               ),
        .psel_i               ( ic_psel_i            ),
        .penable_i            ( penable_i            ),
        .paddr_i              ( paddr_i              ),
        .pwrite_i             ( pwrite_i             ),
        .pwdata_i             ( pwdata_i             ),
        .pstrb_i              ( pstrb_i              ),
        .pprot_i              ( pprot_i              ),
        .psmode_i             ( psmode_i             ),
        .pready_o             ( ic_pready_o          ),
        .prdata_o             ( ic_prdata_o          ),
        .pslverr_o            ( ic_pslverr_o         ),
        .cache_inst_discard_i ( cache_inst_discard_i ),
        .cache_inst_inval_i   ( cache_inst_inval_i   ),
        .snoop_valid_i        ( snoop_valid          ),
        .snoop_addr_i         ( snoop_addr           ),
        .hpm_event_o          ( hpm_event_o[0]       )
    );

    // The I-cache only reads
    assign req_write[0] = 1'b0;
    assign wvalid[0]    = 1'b0;
    assign wdata[31:0]  = 32'h0;
    assign wstrb[3:0]   = 4'h0;
    assign req_addr[AW-1:0] = i_maddr[AW-1:0];

    arv_dcache #(
        .SIZE_KB        ( 16                 ),
        .WAYS           ( C_WAYS             ),
        .LINE_WORDS     ( 8                  ),
        .UC_ALIAS_BIT   ( 28                 ),
        .WRITE_BACK     ( (DC_WB != 0) ? 1 : 0 ),
        .HIT_MODE       ( DC_HIT_MODE        ),
        .MICROTAG_N     ( DC_MICROTAG_N      ),
        .PREFETCH       ( DC_PREFETCH        ),
        .SU_MODE_EN     ( SU_MODE_EN         ),
        .ASYNC_RST_EN   ( ASYNC_RST_EN       )
    ) u_dcache (
        .hclk_i               ( hclk_i                  ),
        .hrst_n_i             ( hresetn_i               ),
        .porst_n_i            ( porst_n_i               ),
        .hclk_en_o            ( dc_hclk_en              ),
        .hsel_i               ( d_hsel_i                ),
        .haddr_i              ( d_haddr_i               ),
        .htrans_i             ( d_htrans_i              ),
        .hsize_i              ( d_hsize_i               ),
        .hwrite_i             ( d_hwrite_i              ),
        .hprot_i              ( d_hprot_i               ),
        .hmaster_i            ( d_hmaster_i             ),
        .hwdata_i             ( d_hwdata_i              ),
        .hready_i             ( d_hready_i              ),
        .hreadyout_o          ( d_hreadyout_o           ),
        .hrdata_o             ( d_hrdata_o              ),
        .hresp_o              ( d_hresp_o               ),
        .mreq_valid_o         ( req_valid[1]            ),
        .mreq_ready_i         ( req_ready[1]            ),
        .mreq_addr_o          ( d_maddr                 ),
        .mreq_len_o           ( req_len[9:5]            ),
        .mreq_write_o         ( req_write[1]            ),
        .mreq_wrap_o          ( req_wrap[1]             ),
        .mwvalid_o            ( wvalid[1]               ),
        .mwready_i            ( wready[1]               ),
        .mwdata_o             ( wdata[63:32]            ),
        .mwstrb_o             ( wstrb[7:4]              ),
        .mrvalid_i            ( rvalid[1]               ),
        .mrdata_i             ( rdata[63:32]            ),
        .mrlast_i             ( rlast[1]                ),
        .mrerr_i              ( rerr[1]                 ),
        .mrtrunc_o            ( rtrunc[1]               ),
        .tag_en_o             ( dc_ten                  ),
        .tag_we_o             ( dc_twe                  ),
        .tag_addr_o           ( dc_ta                   ),
        .tag_wdata_o          ( dc_twd                  ),
        .tag_rdata_i          ( dc_trd                  ),
        .data_en_o            ( dc_den                  ),
        .data_we_o            ( dc_dwe                  ),
        .data_addr_o          ( dc_da                   ),
        .data_wdata_o         ( dc_dwd                  ),
        .data_rdata_i         ( dc_drd                  ),
        .psel_i               ( dc_psel_i               ),
        .penable_i            ( penable_i               ),
        .paddr_i              ( paddr_i                 ),
        .pwrite_i             ( pwrite_i                ),
        .pwdata_i             ( pwdata_i                ),
        .pstrb_i              ( pstrb_i                 ),
        .pprot_i              ( pprot_i                 ),
        .psmode_i             ( psmode_i                ),
        .pready_o             ( dc_pready_o             ),
        .prdata_o             ( dc_prdata_o             ),
        .pslverr_o            ( dc_pslverr_o            ),
        .wbuf_empty_o         ( cache_data_wbuf_empty_o ),
        .snoop_valid_o        ( snoop_valid             ),
        .snoop_addr_o         ( snoop_addr              ),
        .late_err_o           ( late_err_unused         ),
        .clean_req_i          ( cache_data_clean_req_i  ),
        .clean_ack_o          ( cache_data_clean_ack_o  ),
        .wfi_clean_i          ( cache_data_wfi_clean_i  ),
        .hpm_event_o          ( hpm_event_o[1]          )
    );

    assign req_addr[2*AW-1:AW] = d_maddr[AW-1:0];
    assign hclk_en_o           = ic_hclk_en | dc_hclk_en;

    wire cache_ports_unused = |{1'b0, i_maddr, d_maddr, i_mwdata_unused, i_mwstrb_unused, i_mwvalid_unused,
                       i_mwrite_unused, late_err_unused, init_done_unused, rdata, rerr};

end else begin : g_uncached
    assign rtrunc = 2'b00;

    arv_sdram_ahb_port #(.AW(AW), .ASYNC_RST_EN(ASYNC_RST_EN)) u_iport (
        .hclk_i      ( hclk_i                ),
        .hresetn_i   ( hresetn_i             ),
        .porst_n_i   ( porst_n_i             ),
        .hsel_i      ( i_hsel_i              ),
        .haddr_i     ( i_haddr_i             ),
        .htrans_i    ( i_htrans_i            ),
        .hwrite_i    ( 1'b0                  ),  // fetches only
        .hsize_i     ( i_hsize_i             ),
        .hwdata_i    ( 32'h0                 ),
        .hready_i    ( i_hready_i            ),
        .hreadyout_o ( i_hreadyout_o         ),
        .hrdata_o    ( i_hrdata_o            ),
        .hresp_o     ( i_hresp_o             ),
        .req_valid_o ( req_valid[0]          ),
        .req_ready_i ( req_ready[0]          ),
        .req_addr_o  ( req_addr[AW-1:0]      ),
        .req_len_o   ( req_len[4:0]          ),
        .req_write_o ( req_write[0]          ),
        .req_wrap_o  ( req_wrap[0]           ),
        .wvalid_o    ( wvalid[0]             ),
        .wready_i    ( wready[0]             ),
        .wdata_o     ( wdata[31:0]           ),
        .wstrb_o     ( wstrb[3:0]            ),
        .rvalid_i    ( rvalid[0]             ),
        .rdata_i     ( rdata[31:0]           ),
        .rlast_i     ( rlast[0]              ),
        .rerr_i      ( rerr[0]               )
    );

    arv_sdram_ahb_port #(.AW(AW), .ASYNC_RST_EN(ASYNC_RST_EN)) u_dport (
        .hclk_i      ( hclk_i                ),
        .hresetn_i   ( hresetn_i             ),
        .porst_n_i   ( porst_n_i             ),
        .hsel_i      ( d_hsel_i              ),
        .haddr_i     ( d_haddr_i             ),
        .htrans_i    ( d_htrans_i            ),
        .hwrite_i    ( d_hwrite_i            ),
        .hsize_i     ( d_hsize_i             ),
        .hwdata_i    ( d_hwdata_i            ),
        .hready_i    ( d_hready_i            ),
        .hreadyout_o ( d_hreadyout_o         ),
        .hrdata_o    ( d_hrdata_o            ),
        .hresp_o     ( d_hresp_o             ),
        .req_valid_o ( req_valid[1]          ),
        .req_ready_i ( req_ready[1]          ),
        .req_addr_o  ( req_addr[2*AW-1:AW]   ),
        .req_len_o   ( req_len[9:5]          ),
        .req_write_o ( req_write[1]          ),
        .req_wrap_o  ( req_wrap[1]           ),
        .wvalid_o    ( wvalid[1]             ),
        .wready_i    ( wready[1]             ),
        .wdata_o     ( wdata[63:32]          ),
        .wstrb_o     ( wstrb[7:4]            ),
        .rvalid_i    ( rvalid[1]             ),
        .rdata_i     ( rdata[63:32]          ),
        .rlast_i     ( rlast[1]              ),
        .rerr_i      ( rerr[1]               )
    );

    // No buffered write the core must wait for beyond the controller's
    // ordering (a posted write reaches the device before any later request),
    // no dirty line: the sideband answers at once
    assign cache_data_wbuf_empty_o = 1'b1;
    assign cache_data_clean_ack_o  = cache_data_clean_req_i;
    assign hpm_event_o             = 2'b00;
    assign hclk_en_o               = 1'b0;

    // The cache register windows exist (the firmware is the same in both
    // builds): reads 0, writes ignored
    assign ic_prdata_o  = 32'h0;
    assign ic_pready_o  = 1'b1;
    assign ic_pslverr_o = 1'b0;
    assign dc_prdata_o  = 32'h0;
    assign dc_pready_o  = 1'b1;
    assign dc_pslverr_o = 1'b0;

    wire cache_ports_unused = |{1'b0, i_hwrite_i, i_hprot_i, d_hprot_i, d_hmaster_i, cache_inst_discard_i,
                       cache_inst_inval_i, ic_psel_i, dc_psel_i, penable_i, paddr_i, pwrite_i,
                       pwdata_i, pstrb_i, pprot_i, psmode_i, init_done_unused, rerr, cache_data_wfi_clean_i};
end
endgenerate

endmodule // sdram_mem_system
