//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    ahb_bus_system
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : ahb_bus_system.v
// Module Description : AHB system for arvern containing:
//
//                              - AHB interconnect (fused ROM / SRAM controllers)
//                              - ROM
//                              - SRAM X
//
//                              - SRAM NX
//                              - Periph #0
//                              - Periph #1
//                              - Periph #2
//                              - ACLINT
//                              - Belenos register and VRAM-window ports (the
//                                controller is in the top level)
//                              - SDRAM (executable, 0x40000000,
//                                uncached alias 0x50000000) behind the I/D
//                                caches (sdram_mem_system), the instruction
//                                bus split in front of the interconnect
//                                (ahb_x_split), the cache registers on an
//                                APB4 port
//----------------------------------------------------------------------------

module  ahb_bus_system #(

// PARAMETERs
//======================================
    parameter                ROM_SIZE     = 8*1024,  // Size of the ROM memory instance (in Bytes)
    parameter                SRAM_X_SIZE  = 8*1024,  // Size of the Executable SRAM memory instance (in Bytes)
    parameter                SRAM_NX_SIZE = 8*1024,  // Size of the Non-executable SRAM memory instance (in Bytes)
    parameter                VRAM_WORDS   = 32768,   // Belenos VRAM depth (32-bit words)
    parameter                SDRAM_NR_CS  = 1,       // SDRAM chips addressed (32 MB each)
    parameter                ASYNC_RST_EN = 1'b1     // Reset architecture: 1=async active-low reset (default), 0=synchronous reset

) (

// AHB CLOCK & RESET
//======================================
    input  wire              hclk_i,
    input  wire              hresetn_i,
    input  wire              porst_n_i,             // power-on reset (SDRAM controller, the caches' memory-port state)
    output wire              hclk_en_o,

// DFT
//======================================
    input  wire              scan_mode_i,           // 1 = test mode (ACLINT: reset-synchroniser and clock-as-data bypass)

// EXECUTABLE AHB BUS MANAGER INTERFACE
//========================================
    input  wire       [31:0] m_x_haddr_i,
    input  wire        [2:0] m_x_hburst_i,
    input  wire              m_x_hmastlock_i,
    input  wire        [3:0] m_x_hprot_i,
    input  wire        [2:0] m_x_hsize_i,
    input  wire              m_x_hsmode_i,
    input  wire        [1:0] m_x_htrans_i,
    input  wire       [31:0] m_x_hwdata_i,
    input  wire              m_x_hwrite_i,

    output wire       [31:0] m_x_hrdata_o,
    output wire              m_x_hready_o,
    output wire              m_x_hresp_o,

// NON-EXECUTABLE AHB MANAGER INTERFACES
//========================================
    input  wire       [31:0] m_nx_haddr_i,
    input  wire        [2:0] m_nx_hburst_i,
    input  wire              m_nx_hmastlock_i,
    input  wire        [3:0] m_nx_hprot_i,
    input  wire        [2:0] m_nx_hsize_i,
    input  wire              m_nx_hsmode_i,
    input  wire              m_nx_hmaster_i,
    input  wire        [1:0] m_nx_htrans_i,
    input  wire       [31:0] m_nx_hwdata_i,
    input  wire              m_nx_hwrite_i,

    output wire       [31:0] m_nx_hrdata_o,
    output wire              m_nx_hready_o,
    output wire              m_nx_hresp_o,

// AHB PERIPHERAL #0
//========================================
    input  wire       [31:0] periph0_reg_08_i,
    input  wire       [31:0] periph0_reg_09_i,
    input  wire       [31:0] periph0_reg_10_i,
    input  wire       [31:0] periph0_reg_11_i,
    input  wire       [31:0] periph0_reg_12_i,
    input  wire       [31:0] periph0_reg_13_i,
    input  wire       [31:0] periph0_reg_14_i,
    input  wire       [31:0] periph0_reg_15_i,

    output wire       [31:0] periph0_reg_00_o,
    output wire       [31:0] periph0_reg_01_o,
    output wire       [31:0] periph0_reg_02_o,
    output wire       [31:0] periph0_reg_03_o,
    output wire       [31:0] periph0_reg_04_o,
    output wire       [31:0] periph0_reg_05_o,
    output wire       [31:0] periph0_reg_06_o,
    output wire       [31:0] periph0_reg_07_o,

// AHB PERIPHERAL #1
//========================================
    input  wire       [31:0] periph1_reg_08_i,
    input  wire       [31:0] periph1_reg_09_i,
    input  wire       [31:0] periph1_reg_10_i,
    input  wire       [31:0] periph1_reg_11_i,
    input  wire       [31:0] periph1_reg_12_i,
    input  wire       [31:0] periph1_reg_13_i,
    input  wire       [31:0] periph1_reg_14_i,
    input  wire       [31:0] periph1_reg_15_i,

    output wire       [31:0] periph1_reg_00_o,
    output wire       [31:0] periph1_reg_01_o,
    output wire       [31:0] periph1_reg_02_o,
    output wire       [31:0] periph1_reg_03_o,
    output wire       [31:0] periph1_reg_04_o,
    output wire       [31:0] periph1_reg_05_o,
    output wire       [31:0] periph1_reg_06_o,
    output wire       [31:0] periph1_reg_07_o,

// AHB PERIPHERAL #2
//========================================
    input  wire       [31:0] periph2_reg_08_i,
    input  wire       [31:0] periph2_reg_09_i,
    input  wire       [31:0] periph2_reg_10_i,
    input  wire       [31:0] periph2_reg_11_i,
    input  wire       [31:0] periph2_reg_12_i,
    input  wire       [31:0] periph2_reg_13_i,
    input  wire       [31:0] periph2_reg_14_i,
    input  wire       [31:0] periph2_reg_15_i,

    output wire       [31:0] periph2_reg_00_o,
    output wire       [31:0] periph2_reg_01_o,
    output wire       [31:0] periph2_reg_02_o,
    output wire       [31:0] periph2_reg_03_o,
    output wire       [31:0] periph2_reg_04_o,
    output wire       [31:0] periph2_reg_05_o,
    output wire       [31:0] periph2_reg_06_o,
    output wire       [31:0] periph2_reg_07_o,

// ACLINT CLOCK & RESET
//========================================
    input  wire              clk_lf_i,                // Always-on low-frequency clock for the MTIME counter (async to hclk_i)
    input  wire              resetn_lf_i,             // Active-low LF-domain reset (sync-deasserted on clk_lf_i)
    input  wire              hclk_aon_i,              // Always-on AHB-frequency clock (same source as hclk_i, never gated)

// ACLINT INTERRUPTS & ZICNTR TIME INTERFACE
//========================================
    output wire              aclint_irq_m_software_o, // MSIP -> core irq_m_software_i
    output wire              aclint_irq_s_software_o, // SSIP -> core irq_s_software_i
    output wire              aclint_irq_m_timer_o,    // MTIP -> core irq_m_timer_i

    input  wire              aclint_time_req_i,       // core time_req_o
    output wire              aclint_time_gnt_o,       // -> core time_gnt_i
    output wire       [63:0] aclint_time_val_o,       // -> core time_val_i

// BELENOS GRAPHIC CONTROLLER (in the top level): register port
//========================================
    output wire              blnsr_hsel_o,            // select
    output wire       [31:0] blnsr_haddr_o,           // address
    output wire        [1:0] blnsr_htrans_o,          // transfer type
    output wire              blnsr_hwrite_o,          // write
    output wire        [2:0] blnsr_hsize_o,           // size
    output wire        [3:0] blnsr_hprot_o,           // protection
    output wire              blnsr_hsmode_o,          // S-mode access
    output wire              blnsr_hready_o,          // bus ready
    output wire       [31:0] blnsr_hwdata_o,          // write data
    input  wire       [31:0] blnsr_hrdata_i,          // read data
    input  wire              blnsr_hreadyout_i,       // slave ready
    input  wire              blnsr_hresp_i,           // slave error

// BELENOS GRAPHIC CONTROLLER (in the top level): VRAM-window port
//========================================
    output wire              blnsv_hsel_o,            // select
    output wire       [31:0] blnsv_haddr_o,           // address
    output wire        [1:0] blnsv_htrans_o,          // transfer type
    output wire              blnsv_hwrite_o,          // write
    output wire        [2:0] blnsv_hsize_o,           // size
    output wire        [3:0] blnsv_hprot_o,           // protection
    output wire              blnsv_hsmode_o,          // S-mode access
    output wire              blnsv_hready_o,          // bus ready
    output wire       [31:0] blnsv_hwdata_o,          // write data
    input  wire       [31:0] blnsv_hrdata_i,          // read data
    input  wire              blnsv_hreadyout_i,       // slave ready
    input  wire              blnsv_hresp_i,           // slave error

    input  wire              blns_hclk_en_i,          // Belenos clock-gate enable (into hclk_en_o)
// CORE CACHE SIDEBAND (arvern CACHE_IF_EN = 1)
//========================================
    input  wire              cache_inst_discard_i,
    input  wire              cache_inst_inval_i,
    output wire              cache_data_wbuf_empty_o,
    input  wire              cache_data_clean_req_i,
    output wire              cache_data_clean_ack_o,
    input  wire              cache_data_wfi_clean_i,
    output wire        [1:0] cache_hpm_event_o,       // [0] I-cache, [1] D-cache
// I/D-CACHE REGISTERS (APB4 completers, PCLK = HCLK)
//========================================
    input  wire              ic_psel_i,
    input  wire              dc_psel_i,
    input  wire              cpenable_i,
    input  wire        [7:0] cpaddr_i,
    input  wire              cpwrite_i,
    input  wire       [31:0] cpwdata_i,
    input  wire        [3:0] cpstrb_i,
    input  wire        [2:0] cpprot_i,
    input  wire              cpsmode_i,
    output wire       [31:0] ic_prdata_o,
    output wire              ic_pready_o,
    output wire              ic_pslverr_o,
    output wire       [31:0] dc_prdata_o,
    output wire              dc_pready_o,
    output wire              dc_pslverr_o,
// SDRAM pin registers
//========================================
    output wire                   sdram_cke_o,
    output wire [SDRAM_NR_CS-1:0] sdram_cs_n_o,
    output wire                   sdram_ras_n_o,
    output wire                   sdram_cas_n_o,
    output wire                   sdram_we_n_o,
    output wire             [1:0] sdram_ba_o,
    output wire            [12:0] sdram_a_o,
    output wire             [1:0] sdram_dqm_o,
    output wire            [15:0] sdram_dq_o,
    output wire            [15:0] sdram_dq_oe_o,
    input  wire            [15:0] sdram_dq_i
);


//=============================================================================
// 1)  WIRE & REGISTER DEFINITION
//=============================================================================

// Local parameters
localparam               ROM_ADDRW      = $clog2(ROM_SIZE)-2;     // Address width of the ROM memory instance (32b words)

localparam               SRAM_X_ADDRW   = $clog2(SRAM_X_SIZE)-2;  // Address width of the Executable SRAM memory instance (32b words)

localparam               SRAM_NX_ADDRW  = $clog2(SRAM_NX_SIZE)-2; // Address width of the Non-executable SRAM memory instance (32b words)
localparam               SRAM_NX_HADDRW = $clog2(SRAM_NX_SIZE);   // Address width of the Non-executable SRAM AHB interface (8b words)

localparam               HAUSER_W       = 1;                      // Width of the HAUSER bus (min value is 1)

localparam               VRAM_SIZE      = VRAM_WORDS*4;           // Belenos VRAM window size (in Bytes)
localparam               SDRAM_SIZE     = SDRAM_NR_CS*32*1024*1024; // SDRAM size (in Bytes)

// Arbiter Interface (a single non-executable manager: the grant is the request)
wire                     m_nx_grant;
wire                     m_nx_request;

// Address Decoder Interface (s_x_decoder_*: the executable-space decoder)
wire               [9:0] s_x_decoder_1hot;
wire              [31:0] s_x_decoder_addr;
wire               [9:0] s_decoder_1hot;
wire              [31:0] s_decoder_addr;

// SDRAM data side (decoder bit 9)
wire              [31:0] s_sdram_hrdata;
wire                     s_sdram_hreadyout;
wire                     s_sdram_hresp;
wire                     s_sdram_hsel;
wire              [31:0] s_sdram_haddr;
wire      [HAUSER_W-1:0] s_sdram_hauser;
wire               [2:0] s_sdram_hburst;
wire               [3:0] s_sdram_hmaster;
wire                     s_sdram_hmastlock;
wire               [3:0] s_sdram_hprot;
wire                     s_sdram_hready;
wire               [2:0] s_sdram_hsize;
wire               [1:0] s_sdram_htrans;
wire              [31:0] s_sdram_hwdata;
wire                     s_sdram_hwrite;
// Instruction bus: the fabric's executable manager port (ahb_x_split) and the
// SDRAM side (I-cache)
wire              [31:0] f_x_haddr;
wire               [2:0] f_x_hburst;
wire                     f_x_hmastlock;
wire               [3:0] f_x_hprot;
wire               [2:0] f_x_hsize;
wire      [HAUSER_W-1:0] f_x_hauser;
wire               [1:0] f_x_htrans;
wire                     f_x_hwrite;
wire              [31:0] f_x_hrdata;
wire                     f_x_hready;
wire                     f_x_hresp;
wire                     x_split_hclk_en;
wire                     i_sdram_sel;
wire                     i_sdram_hsel;
wire                     i_sdram_hready;
wire              [31:0] i_sdram_hrdata;
wire                     i_sdram_hreadyout;
wire                     i_sdram_hresp;
wire                     s_sdram_hclk_en;

// AHB Subordinate Interfaces

wire              [31:0] s_sram_nx_hrdata;
wire                     s_sram_nx_hreadyout;
wire                     s_sram_nx_hresp;
wire                     s_sram_nx_hsel;
wire              [31:0] s_sram_nx_haddr;
wire      [HAUSER_W-1:0] s_sram_nx_hauser;
wire               [2:0] s_sram_nx_hburst;
wire               [3:0] s_sram_nx_hmaster;
wire                     s_sram_nx_hmastlock;
wire               [3:0] s_sram_nx_hprot;
wire                     s_sram_nx_hready;
wire               [2:0] s_sram_nx_hsize;
wire               [1:0] s_sram_nx_htrans;
wire              [31:0] s_sram_nx_hwdata;
wire                     s_sram_nx_hwrite;

wire              [31:0] s_periph0_hrdata;
wire                     s_periph0_hreadyout;
wire                     s_periph0_hresp;
wire                     s_periph0_hsel;
wire              [31:0] s_periph0_haddr;
wire      [HAUSER_W-1:0] s_periph0_hauser;
wire               [2:0] s_periph0_hburst;
wire               [3:0] s_periph0_hmaster;
wire                     s_periph0_hmastlock;
wire               [3:0] s_periph0_hprot;
wire                     s_periph0_hready;
wire               [2:0] s_periph0_hsize;
wire               [1:0] s_periph0_htrans;
wire              [31:0] s_periph0_hwdata;
wire                     s_periph0_hwrite;

wire              [31:0] s_periph1_hrdata;
wire                     s_periph1_hreadyout;
wire                     s_periph1_hresp;
wire                     s_periph1_hsel;
wire              [31:0] s_periph1_haddr;
wire      [HAUSER_W-1:0] s_periph1_hauser;
wire               [2:0] s_periph1_hburst;
wire               [3:0] s_periph1_hmaster;
wire                     s_periph1_hmastlock;
wire               [3:0] s_periph1_hprot;
wire                     s_periph1_hready;
wire               [2:0] s_periph1_hsize;
wire               [1:0] s_periph1_htrans;
wire              [31:0] s_periph1_hwdata;
wire                     s_periph1_hwrite;

wire              [31:0] s_periph2_hrdata;
wire                     s_periph2_hreadyout;
wire                     s_periph2_hresp;
wire                     s_periph2_hsel;
wire              [31:0] s_periph2_haddr;
wire      [HAUSER_W-1:0] s_periph2_hauser;
wire               [2:0] s_periph2_hburst;
wire               [3:0] s_periph2_hmaster;
wire                     s_periph2_hmastlock;
wire               [3:0] s_periph2_hprot;
wire                     s_periph2_hready;
wire               [2:0] s_periph2_hsize;
wire               [1:0] s_periph2_htrans;
wire              [31:0] s_periph2_hwdata;
wire                     s_periph2_hwrite;

wire              [31:0] s_aclint_hrdata;
wire                     s_aclint_hreadyout;
wire                     s_aclint_hresp;
wire                     s_aclint_hsel;
wire              [31:0] s_aclint_haddr;
wire      [HAUSER_W-1:0] s_aclint_hauser;
wire               [2:0] s_aclint_hburst;
wire               [3:0] s_aclint_hmaster;
wire                     s_aclint_hmastlock;
wire               [3:0] s_aclint_hprot;
wire                     s_aclint_hready;
wire               [2:0] s_aclint_hsize;
wire               [1:0] s_aclint_htrans;
wire              [31:0] s_aclint_hwdata;
wire                     s_aclint_hwrite;

wire              [31:0] s_blnsr_hrdata;
wire                     s_blnsr_hreadyout;
wire                     s_blnsr_hresp;
wire                     s_blnsr_hsel;
wire              [31:0] s_blnsr_haddr;
wire      [HAUSER_W-1:0] s_blnsr_hauser;
wire               [2:0] s_blnsr_hburst;
wire               [3:0] s_blnsr_hmaster;
wire                     s_blnsr_hmastlock;
wire               [3:0] s_blnsr_hprot;
wire                     s_blnsr_hready;
wire               [2:0] s_blnsr_hsize;
wire               [1:0] s_blnsr_htrans;
wire              [31:0] s_blnsr_hwdata;
wire                     s_blnsr_hwrite;

wire              [31:0] s_blnsv_hrdata;
wire                     s_blnsv_hreadyout;
wire                     s_blnsv_hresp;
wire                     s_blnsv_hsel;
wire              [31:0] s_blnsv_haddr;
wire      [HAUSER_W-1:0] s_blnsv_hauser;
wire               [2:0] s_blnsv_hburst;
wire               [3:0] s_blnsv_hmaster;
wire                     s_blnsv_hmastlock;
wire               [3:0] s_blnsv_hprot;
wire                     s_blnsv_hready;
wire               [2:0] s_blnsv_hsize;
wire               [1:0] s_blnsv_htrans;
wire              [31:0] s_blnsv_hwdata;
wire                     s_blnsv_hwrite;

// ROM Interface
wire              [31:0] rom0_dout;
wire     [ROM_ADDRW-1:0] rom0_addr;
wire                     rom0_cen;
wire                     rom0_clk;
wire              [29:0] rom0_addr_full_w;   // sliced to rom0_addr below

// Executable SRAM Interface
wire              [31:0] sram_x_dout;
wire  [SRAM_X_ADDRW-1:0] sram_x_addr;
wire                     sram_x_cen;
wire                     sram_x_clk;
wire              [31:0] sram_x_din;
wire               [3:0] sram_x_wen;
wire              [29:0] sram_x_addr_full_w;  // sliced to sram_x_addr below

// Non-executable SRAM Interface
wire              [31:0] sram_nx_dout;
wire [SRAM_NX_ADDRW-1:0] sram_nx_addr;
wire                     sram_nx_cen;
wire                     sram_nx_clk;
wire              [31:0] sram_nx_din;
wire               [3:0] sram_nx_wen;

// Architectural clock-gating
wire                     interconnect_hclk_en;
wire                     s_rom_hclk_en;
wire                     s_sram_x_hclk_en;
wire                     s_sram_nx_hclk_en;
wire                     s_periph0_hclk_en;
wire                     s_periph1_hclk_en;
wire                     s_periph2_hclk_en;
wire                     s_aclint_hclk_en;
wire                     s_blns_hclk_en;
wire                     aclint_mtimer_wake_lf;   // ACLINT deep-sleep wake (unused: no power controller)


//=============================================================================
// 2)  AHB INTERCONNECT
//=============================================================================

// Fetches of the SDRAM region (and its uncached alias) are split off in front
// of the fabric, to the I-cache; the fabric sees the rest.
assign i_sdram_sel = (((m_x_haddr_i >= 32'h40000000) & (m_x_haddr_i < (32'h40000000 + SDRAM_SIZE))) |
                      ((m_x_haddr_i >= 32'h50000000) & (m_x_haddr_i < (32'h50000000 + SDRAM_SIZE))));

ahb_x_split #(.HAUSER_W(HAUSER_W), .ASYNC_RST_EN(ASYNC_RST_EN)) ahb_x_split_inst (
    .hclk_i                ( hclk_i                                    ),
    .hresetn_i             ( hresetn_i                                 ),
    .hclk_en_o             ( x_split_hclk_en                           ),
    .sel_i                 ( i_sdram_sel                               ),
    .m_haddr_i             ( m_x_haddr_i                               ),
    .m_hburst_i            ( m_x_hburst_i                              ),
    .m_hmastlock_i         ( m_x_hmastlock_i                           ),
    .m_hprot_i             ( m_x_hprot_i                               ),
    .m_hsize_i             ( m_x_hsize_i                               ),
    .m_hauser_i            ( m_x_hsmode_i                              ),
    .m_htrans_i            ( m_x_htrans_i                              ),
    .m_hwrite_i            ( m_x_hwrite_i                              ),
    .m_hrdata_o            ( m_x_hrdata_o                              ),
    .m_hready_o            ( m_x_hready_o                              ),
    .m_hresp_o             ( m_x_hresp_o                               ),
    .f_haddr_o             ( f_x_haddr                                 ),
    .f_hburst_o            ( f_x_hburst                                ),
    .f_hmastlock_o         ( f_x_hmastlock                             ),
    .f_hprot_o             ( f_x_hprot                                 ),
    .f_hsize_o             ( f_x_hsize                                 ),
    .f_hauser_o            ( f_x_hauser                                ),
    .f_htrans_o            ( f_x_htrans                                ),
    .f_hwrite_o            ( f_x_hwrite                                ),
    .f_hrdata_i            ( f_x_hrdata                                ),
    .f_hready_i            ( f_x_hready                                ),
    .f_hresp_i             ( f_x_hresp                                 ),
    .s_hsel_o              ( i_sdram_hsel                              ),
    .s_hready_o            ( i_sdram_hready                            ),
    .s_hrdata_i            ( i_sdram_hrdata                            ),
    .s_hreadyout_i         ( i_sdram_hreadyout                         ),
    .s_hresp_i             ( i_sdram_hresp                             )
);
wire                     m_x_hwdata_unused = |m_x_hwdata_i;           // fetches only

ahb_interconnect_fused #(.NR_M             (1),           // Number of non-executable AHB Managers
                         .NR_S_X_ROM       (1),           // Number of fused ROM controllers
                         .NR_S_X_SRAM      (1),           // Number of fused SRAM controllers
                         .NR_S_NX          (8),           // Number of non-executable subordinates (SRAM-NX + 3 periph + ACLINT + Belenos regs/VRAM + SDRAM)
                         .M_NX_HMASTER_TAG (4'h8),        // Data port tag (data_hmaster_o) on HMASTER[3]
                         .HAUSER_W         (HAUSER_W),    // Width of the HAUSER bus (min value is 1)
                         .FIXED_B_PRIO     (1'b1) ,       // Arbitration scheme for fused ROM/SRAM controllers (0=round-robin, 1=fixed Port-B priority
                         .ASYNC_RST_EN     (ASYNC_RST_EN) // 1=async active-low reset, 0=synchronous reset
                        )               ahb_interconnect_inst (

// AHB CLOCK & RESET
    .hclk_i                ( hclk_i                                    ),
    .hresetn_i             ( hresetn_i                                 ),

    .hclk_en_o             ( interconnect_hclk_en                      ),

// EXECUTABLE AHB BUS MANAGER INTERFACE
    .m_x_haddr_i           ( f_x_haddr                                 ),
    .m_x_hauser_i          ( f_x_hauser                                ),
    .m_x_hburst_i          ( f_x_hburst                                ),
    .m_x_hmastlock_i       ( f_x_hmastlock                             ),
    .m_x_hprot_i           ( f_x_hprot                                 ),
    .m_x_hsize_i           ( f_x_hsize                                 ),
    .m_x_htrans_i          ( f_x_htrans                                ),
    .m_x_hwdata_i          ( 32'h0                                     ),
    .m_x_hwrite_i          ( f_x_hwrite                                ),
    .m_x_hrdata_o          ( f_x_hrdata                                ),
    .m_x_hready_o          ( f_x_hready                                ),
    .m_x_hresp_o           ( f_x_hresp                                 ),

// NON-EXECUTABLE AHB MANAGER INTERFACES
    .m_nx_haddr_i          ( m_nx_haddr_i                              ),
    .m_nx_hauser_i         ( m_nx_hsmode_i                             ),
    .m_nx_hburst_i         ( m_nx_hburst_i                             ),
    .m_nx_hmaster_i        ({m_nx_hmaster_i, 3'b000}                   ),
    .m_nx_hmastlock_i      ( m_nx_hmastlock_i                          ),
    .m_nx_hprot_i          ( m_nx_hprot_i                              ),
    .m_nx_hsize_i          ( m_nx_hsize_i                              ),
    .m_nx_htrans_i         ( m_nx_htrans_i                             ),
    .m_nx_hwdata_i         ( m_nx_hwdata_i                             ),
    .m_nx_hwrite_i         ( m_nx_hwrite_i                             ),
    .m_nx_hrdata_o         ( m_nx_hrdata_o                             ),
    .m_nx_hready_o         ( m_nx_hready_o                             ),
    .m_nx_hresp_o          ( m_nx_hresp_o                              ),

// ARBITER INTERFACE for NON-EXECUTABLE MANAGERS
    .m_nx_grant_i          ( m_nx_grant                                ),
    .m_nx_request_o        ( m_nx_request                              ),

// ADDRESS DECODER INTERFACES (FOR ALL SUBORDINATES)
    .s_decoder_1hot_i      ( s_decoder_1hot                            ),
    .s_decoder_addr_o      ( s_decoder_addr                            ),

// ADDRESS DECODER INTERFACES (FOR EXECUTABLE SUBORDINATES ONLY)
    .s_x_decoder_1hot_i    ( s_x_decoder_1hot[1:0]                     ),
    .s_x_decoder_addr_o    ( s_x_decoder_addr                          ),

// ROM CONTROLLER MEMORY INTERFACES (in the fused interconnect)
    .rom_dout_i            ( rom0_dout                                 ),
    .rom_addr_o            ( rom0_addr_full_w                          ),
    .rom_cen_o             ( rom0_cen                                  ),
    .rom_clk_o             ( rom0_clk                                  ),

// SRAM CONTROLLER MEMORY INTERFACES (in the fused interconnect)
    .sram_dout_i           ( sram_x_dout                               ),
    .sram_addr_o           ( sram_x_addr_full_w                        ),
    .sram_cen_o            ( sram_x_cen                                ),
    .sram_clk_o            ( sram_x_clk                                ),
    .sram_din_o            ( sram_x_din                                ),
    .sram_wen_o            ( sram_x_wen                                ),

// NON-EXECUTABLE AHB SUBORDINATE INTERFACES
    .s_nx_hrdata_i         ({s_sdram_hrdata, s_blnsv_hrdata,    s_blnsr_hrdata,    s_aclint_hrdata,    s_periph2_hrdata,    s_periph1_hrdata,    s_periph0_hrdata,    s_sram_nx_hrdata    }),
    .s_nx_hreadyout_i      ({s_sdram_hreadyout, s_blnsv_hreadyout, s_blnsr_hreadyout, s_aclint_hreadyout, s_periph2_hreadyout, s_periph1_hreadyout, s_periph0_hreadyout, s_sram_nx_hreadyout }),
    .s_nx_hresp_i          ({s_sdram_hresp, s_blnsv_hresp,     s_blnsr_hresp,     s_aclint_hresp,     s_periph2_hresp,     s_periph1_hresp,     s_periph0_hresp,     s_sram_nx_hresp     }),
    .s_nx_haddr_o          ({s_sdram_haddr, s_blnsv_haddr,     s_blnsr_haddr,     s_aclint_haddr,     s_periph2_haddr,     s_periph1_haddr,     s_periph0_haddr,     s_sram_nx_haddr     }),
    .s_nx_hauser_o         ({s_sdram_hauser, s_blnsv_hauser,    s_blnsr_hauser,    s_aclint_hauser,    s_periph2_hauser,    s_periph1_hauser,    s_periph0_hauser,    s_sram_nx_hauser    }),
    .s_nx_hburst_o         ({s_sdram_hburst, s_blnsv_hburst,    s_blnsr_hburst,    s_aclint_hburst,    s_periph2_hburst,    s_periph1_hburst,    s_periph0_hburst,    s_sram_nx_hburst    }),
    .s_nx_hmaster_o        ({s_sdram_hmaster, s_blnsv_hmaster,   s_blnsr_hmaster,   s_aclint_hmaster,   s_periph2_hmaster,   s_periph1_hmaster,   s_periph0_hmaster,   s_sram_nx_hmaster   }),
    .s_nx_hmastlock_o      ({s_sdram_hmastlock, s_blnsv_hmastlock, s_blnsr_hmastlock, s_aclint_hmastlock, s_periph2_hmastlock, s_periph1_hmastlock, s_periph0_hmastlock, s_sram_nx_hmastlock }),
    .s_nx_hprot_o          ({s_sdram_hprot, s_blnsv_hprot,     s_blnsr_hprot,     s_aclint_hprot,     s_periph2_hprot,     s_periph1_hprot,     s_periph0_hprot,     s_sram_nx_hprot     }),
    .s_nx_hready_o         ({s_sdram_hready, s_blnsv_hready,    s_blnsr_hready,    s_aclint_hready,    s_periph2_hready,    s_periph1_hready,    s_periph0_hready,    s_sram_nx_hready    }),
    .s_nx_hsel_o           ({s_sdram_hsel, s_blnsv_hsel,      s_blnsr_hsel,      s_aclint_hsel,      s_periph2_hsel,      s_periph1_hsel,      s_periph0_hsel,      s_sram_nx_hsel      }),
    .s_nx_hsize_o          ({s_sdram_hsize, s_blnsv_hsize,     s_blnsr_hsize,     s_aclint_hsize,     s_periph2_hsize,     s_periph1_hsize,     s_periph0_hsize,     s_sram_nx_hsize     }),
    .s_nx_htrans_o         ({s_sdram_htrans, s_blnsv_htrans,    s_blnsr_htrans,    s_aclint_htrans,    s_periph2_htrans,    s_periph1_htrans,    s_periph0_htrans,    s_sram_nx_htrans    }),
    .s_nx_hwdata_o         ({s_sdram_hwdata, s_blnsv_hwdata,    s_blnsr_hwdata,    s_aclint_hwdata,    s_periph2_hwdata,    s_periph1_hwdata,    s_periph0_hwdata,    s_sram_nx_hwdata    }),
    .s_nx_hwrite_o         ({s_sdram_hwrite, s_blnsv_hwrite,    s_blnsr_hwrite,    s_aclint_hwrite,    s_periph2_hwrite,    s_periph1_hwrite,    s_periph0_hwrite,    s_sram_nx_hwrite    })
);

// Slice the 30-bit fused-controller address output down to the on-chip memory
// address widths.  rom_cen_o / rom_clk_o / sram_cen_o / sram_clk_o / sram_din_o
// / sram_wen_o are all per-slot 1-bit wires (NR_S_X_ROM = NR_S_X_SRAM = 1) and
// connect directly to the SRAM/ROM macros above.
assign rom0_addr   = rom0_addr_full_w  [ROM_ADDRW-1:0];
assign sram_x_addr = sram_x_addr_full_w[SRAM_X_ADDRW-1:0];

// The fused interconnect folds the ROM/SRAM-X controller clock-enable into its
// own hclk_en_o, so the per-subordinate enables are unused at chip level.
assign s_rom_hclk_en    = 1'b0;
assign s_sram_x_hclk_en = 1'b0;

//=============================================================================
// 3)  ADDRESS DECODER
//=============================================================================

// No arbitration, only one NX master
assign m_nx_grant = m_nx_request;

ahb_decoder #(.ROM_SIZE(ROM_SIZE), .SRAM_X_SIZE(SRAM_X_SIZE), .SRAM_NX_SIZE(SRAM_NX_SIZE), .VRAM_SIZE(VRAM_SIZE), .SDRAM_SIZE(SDRAM_SIZE)) ahb_decoder_x_inst (
    .decoder_addr_i        ( s_x_decoder_addr                          ),
    .decoder_1hot_o        ( s_x_decoder_1hot                          )
);

ahb_decoder #(.ROM_SIZE(ROM_SIZE), .SRAM_X_SIZE(SRAM_X_SIZE), .SRAM_NX_SIZE(SRAM_NX_SIZE), .VRAM_SIZE(VRAM_SIZE), .SDRAM_SIZE(SDRAM_SIZE)) ahb_decoder_inst   (

    .decoder_addr_i        ( s_decoder_addr                            ),
    .decoder_1hot_o        ( s_decoder_1hot                            )
);


//=============================================================================
// 4)  ROM MEMORY
//=============================================================================

// The ROM controller is embedded in ahb_interconnect_fused and drives
// rom0_addr/rom0_cen/rom0_clk directly (section 2).

rom_32kb #(ROM_ADDRW) rom_inst0 (

// OUTPUTs
    .rom_dout_o            ( rom0_dout                                 ),

// INPUTs
    .rom_addr_i            ( rom0_addr                                 ),
    .rom_cen_i             ( rom0_cen                                  ),
    .rom_clk_i             ( rom0_clk                                  ),
    .rom_rst_i             ( hresetn_i                                 )
);


//=============================================================================
// 5) EXECUTABLE SRAM MEMORY
//=============================================================================

// The SRAM-X controller is embedded in ahb_interconnect_fused and drives
// sram_x_addr/cen/clk/din/wen directly (section 2).

sram_32kb #(SRAM_X_ADDRW) sram_x_inst (

// OUTPUTs
    .sram_dout_o           ( sram_x_dout                               ),

// INPUTs
    .sram_addr_i           ( sram_x_addr                               ),
    .sram_cen_i            ( sram_x_cen                                ),
    .sram_clk_i            ( sram_x_clk                                ),
    .sram_rst_i            ( hresetn_i                                 ),
    .sram_din_i            ( sram_x_din                                ),
    .sram_wen_i            ( sram_x_wen                                )
);

//=============================================================================
// 6) NON-EXECUTABLE SRAM MEMORY
//=============================================================================

ahb_sram_controller #(.MEM_SIZE(SRAM_NX_SIZE), .ASYNC_RST_EN(ASYNC_RST_EN)) ahb_sram_nx_ctrl_inst (

// AHB CLOCK & RESET
    .hclk_i                ( hclk_i                                    ),
    .hresetn_i             ( hresetn_i                                 ),
    .hclk_en_o             ( s_sram_nx_hclk_en                         ),

// AHB INTERFACE
    .haddr_i               ( s_sram_nx_haddr[SRAM_NX_HADDRW-1:0]       ),
    .hready_i              ( s_sram_nx_hready                          ),
    .hsize_i               ( s_sram_nx_hsize                           ),
    .htrans_i              ( s_sram_nx_htrans                          ),
    .hwdata_i              ( s_sram_nx_hwdata                          ),
    .hwrite_i              ( s_sram_nx_hwrite                          ),
    .hsel_i                ( s_sram_nx_hsel                            ),
    .hrdata_o              ( s_sram_nx_hrdata                          ),
    .hreadyout_o           ( s_sram_nx_hreadyout                       ),
    .hresp_o               ( s_sram_nx_hresp                           ),

// SRAM INTERFACE
    .sram_dout_i           ( sram_nx_dout                              ),
    .sram_addr_o           ( sram_nx_addr                              ),
    .sram_cen_o            ( sram_nx_cen                               ),
    .sram_clk_o            ( sram_nx_clk                               ),
    .sram_din_o            ( sram_nx_din                               ),
    .sram_wen_o            ( sram_nx_wen                               )
 );

sram_32kb #(SRAM_NX_ADDRW) sram_nx_inst (

// OUTPUTs
    .sram_dout_o           ( sram_nx_dout                              ),

// INPUTs
    .sram_addr_i           ( sram_nx_addr                              ),
    .sram_cen_i            ( sram_nx_cen                               ),
    .sram_clk_i            ( sram_nx_clk                               ),
    .sram_rst_i            ( hresetn_i                                 ),
    .sram_din_i            ( sram_nx_din                               ),
    .sram_wen_i            ( sram_nx_wen                               )
);


//=============================================================================
// 7) AHB PERIPHERAL #0
//=============================================================================

ahb_periph_example #(.ASYNC_RST_EN(ASYNC_RST_EN)) ahb_periph_example_inst0 (

// AHB CLOCK & RESET
    .hclk_i                ( hclk_i                                    ),
    .hresetn_i             ( hresetn_i                                 ),
    .hclk_en_o             ( s_periph0_hclk_en                         ),

// AHB INTERFACE
    .haddr_i               ( s_periph0_haddr[6:0]                      ),
    .hprot_i               ( s_periph0_hprot                           ),
    .hready_i              ( s_periph0_hready                          ),
    .hsize_i               ( s_periph0_hsize                           ),
    .hsmode_i              ( s_periph0_hauser[0]                       ),
    .htrans_i              ( s_periph0_htrans                          ),
    .hwdata_i              ( s_periph0_hwdata                          ),
    .hwrite_i              ( s_periph0_hwrite                          ),
    .hsel_i                ( s_periph0_hsel                            ),
    .hrdata_o              ( s_periph0_hrdata                          ),
    .hreadyout_o           ( s_periph0_hreadyout                       ),
    .hresp_o               ( s_periph0_hresp                           ),

// REGISTERS (FOR PROBING)
    .register_00_o         ( periph0_reg_00_o                          ),
    .register_01_o         ( periph0_reg_01_o                          ),
    .register_02_o         ( periph0_reg_02_o                          ),
    .register_03_o         ( periph0_reg_03_o                          ),
    .register_04_o         ( periph0_reg_04_o                          ),
    .register_05_o         ( periph0_reg_05_o                          ),
    .register_06_o         ( periph0_reg_06_o                          ),
    .register_07_o         ( periph0_reg_07_o                          ),

    .register_08_i         ( periph0_reg_08_i                          ),
    .register_09_i         ( periph0_reg_09_i                          ),
    .register_10_i         ( periph0_reg_10_i                          ),
    .register_11_i         ( periph0_reg_11_i                          ),
    .register_12_i         ( periph0_reg_12_i                          ),
    .register_13_i         ( periph0_reg_13_i                          ),
    .register_14_i         ( periph0_reg_14_i                          ),
    .register_15_i         ( periph0_reg_15_i                          )
 );

//=============================================================================
// 8) AHB PERIPHERAL #1
//=============================================================================

ahb_periph_example #(.ASYNC_RST_EN(ASYNC_RST_EN)) ahb_periph_example_inst1 (

// AHB CLOCK & RESET
    .hclk_i                ( hclk_i                                    ),
    .hresetn_i             ( hresetn_i                                 ),
    .hclk_en_o             ( s_periph1_hclk_en                         ),

// AHB INTERFACE
    .haddr_i               ( s_periph1_haddr[6:0]                      ),
    .hprot_i               ( s_periph1_hprot                           ),
    .hready_i              ( s_periph1_hready                          ),
    .hsize_i               ( s_periph1_hsize                           ),
    .hsmode_i              ( s_periph1_hauser[0]                       ),
    .htrans_i              ( s_periph1_htrans                          ),
    .hwdata_i              ( s_periph1_hwdata                          ),
    .hwrite_i              ( s_periph1_hwrite                          ),
    .hsel_i                ( s_periph1_hsel                            ),
    .hrdata_o              ( s_periph1_hrdata                          ),
    .hreadyout_o           ( s_periph1_hreadyout                       ),
    .hresp_o               ( s_periph1_hresp                           ),

// REGISTERS (FOR PROBING)
    .register_00_o         ( periph1_reg_00_o                          ),
    .register_01_o         ( periph1_reg_01_o                          ),
    .register_02_o         ( periph1_reg_02_o                          ),
    .register_03_o         ( periph1_reg_03_o                          ),
    .register_04_o         ( periph1_reg_04_o                          ),
    .register_05_o         ( periph1_reg_05_o                          ),
    .register_06_o         ( periph1_reg_06_o                          ),
    .register_07_o         ( periph1_reg_07_o                          ),

    .register_08_i         ( periph1_reg_08_i                          ),
    .register_09_i         ( periph1_reg_09_i                          ),
    .register_10_i         ( periph1_reg_10_i                          ),
    .register_11_i         ( periph1_reg_11_i                          ),
    .register_12_i         ( periph1_reg_12_i                          ),
    .register_13_i         ( periph1_reg_13_i                          ),
    .register_14_i         ( periph1_reg_14_i                          ),
    .register_15_i         ( periph1_reg_15_i                          )
 );

//=============================================================================
// 9) AHB PERIPHERAL #2
//=============================================================================

ahb_periph_example #(.ASYNC_RST_EN(ASYNC_RST_EN)) ahb_periph_example_inst2 (

// AHB CLOCK & RESET
    .hclk_i                ( hclk_i                                    ),
    .hresetn_i             ( hresetn_i                                 ),
    .hclk_en_o             ( s_periph2_hclk_en                         ),

// AHB INTERFACE
    .haddr_i               ( s_periph2_haddr[6:0]                      ),
    .hprot_i               ( s_periph2_hprot                           ),
    .hready_i              ( s_periph2_hready                          ),
    .hsize_i               ( s_periph2_hsize                           ),
    .hsmode_i              ( s_periph2_hauser[0]                       ),
    .htrans_i              ( s_periph2_htrans                          ),
    .hwdata_i              ( s_periph2_hwdata                          ),
    .hwrite_i              ( s_periph2_hwrite                          ),
    .hsel_i                ( s_periph2_hsel                            ),
    .hrdata_o              ( s_periph2_hrdata                          ),
    .hreadyout_o           ( s_periph2_hreadyout                       ),
    .hresp_o               ( s_periph2_hresp                           ),

// REGISTERS (FOR PROBING)
    .register_00_o         ( periph2_reg_00_o                          ),
    .register_01_o         ( periph2_reg_01_o                          ),
    .register_02_o         ( periph2_reg_02_o                          ),
    .register_03_o         ( periph2_reg_03_o                          ),
    .register_04_o         ( periph2_reg_04_o                          ),
    .register_05_o         ( periph2_reg_05_o                          ),
    .register_06_o         ( periph2_reg_06_o                          ),
    .register_07_o         ( periph2_reg_07_o                          ),

    .register_08_i         ( periph2_reg_08_i                          ),
    .register_09_i         ( periph2_reg_09_i                          ),
    .register_10_i         ( periph2_reg_10_i                          ),
    .register_11_i         ( periph2_reg_11_i                          ),
    .register_12_i         ( periph2_reg_12_i                          ),
    .register_13_i         ( periph2_reg_13_i                          ),
    .register_14_i         ( periph2_reg_14_i                          ),
    .register_15_i         ( periph2_reg_15_i                          )
 );

//=============================================================================
// 10) ACLINT (RISC-V Advanced Core-Local Interruptor)
//=============================================================================
//
//   64KB AHB-Lite slave (decoder bit 6, base 0x02000000).  Provides the
//   machine/supervisor software interrupts (MSIP/SSIP), the machine timer
//   interrupt (MTIP) and the Zicntr `time` snapshot to the core.  PRIV_CHECK_EN
//   is 0 (fabric-policed); hprot_i/hsmode_i are accepted but ignored.
//
ahb_aclint #(.SU_MODE_EN    (1),                       // S-mode software IRQ (SSWI) present; match core SU_MODE_EN
             .NUM_HARTS     (1),                       // Single hart
             .PRIV_CHECK_EN (0),                       // Fabric-policed; hprot_i/hsmode_i accepted but ignored
             .LF_SYNC_EN    (0),                       // here the MTIME counter lives (0: real clk_lf_i clock domain, 1: hclk_aon_i clock domain)
             .ASYNC_RST_EN  (ASYNC_RST_EN)) ahb_aclint_inst ( // 1=async active-low reset, 0=synchronous reset

// AHB CLOCK, RESET & WAKEUP
    .hclk_i                ( hclk_i                                    ),
    .hclk_aon_i            ( hclk_aon_i                                ),
    .hclk_aon_en_i         ( 1'b1                                      ),  // hclk_aon_i is free-running in this example (no deep-sleep oscillator controller)
    .scan_mode_i           ( scan_mode_i                               ),
    .dbg_stoptime_i        ( 1'b0                                      ),  // MTIME not held in Debug Mode here
    .hresetn_i             ( hresetn_i                                 ),
    .hclk_en_o             ( s_aclint_hclk_en                          ),
    .mtimer_wake_lf_o      ( aclint_mtimer_wake_lf                     ), // No deep-sleep power controller (sunk in LINT CLEANUP)

// LOW-FREQUENCY CLOCK & RESET
    .clk_lf_i              ( clk_lf_i                                  ),
    .resetn_lf_i           ( resetn_lf_i                               ),

// AHB-LITE SLAVE INTERFACE
    .hsel_i                ( s_aclint_hsel                             ),
    .haddr_i               ( s_aclint_haddr[15:0]                      ),
    .hwrite_i              ( s_aclint_hwrite                           ),
    .hsize_i               ( s_aclint_hsize                            ),
    .htrans_i              ( s_aclint_htrans                           ),
    .hprot_i               ( s_aclint_hprot                            ),
    .hsmode_i              ( s_aclint_hauser[0]                        ),
    .hready_i              ( s_aclint_hready                           ),
    .hwdata_i              ( s_aclint_hwdata                           ),
    .hrdata_o              ( s_aclint_hrdata                           ),
    .hreadyout_o           ( s_aclint_hreadyout                        ),
    .hresp_o               ( s_aclint_hresp                            ),

// PER-HART INTERRUPTS (hclk DOMAIN)
    .irq_m_software_o      ( aclint_irq_m_software_o                   ),
    .irq_m_timer_o         ( aclint_irq_m_timer_o                      ),
    .irq_s_software_o      ( aclint_irq_s_software_o                   ),

// ZICNTR TIME INTERFACE
    .time_req_i            ( aclint_time_req_i                         ),
    .time_gnt_o            ( aclint_time_gnt_o                         ),
    .time_val_o            ( aclint_time_val_o                         )
);


//=============================================================================
// 11) BELENOS PORTS
//=============================================================================
//
//   Register port: decoder bit 7, 4KB at 0x10043000.
//   VRAM window:   decoder bit 8, VRAM_WORDS*4 bytes at 0x82000000.
//   Belenos itself, with its VRAM and LUT macros, is in the top level.
//
assign blnsr_hsel_o       = s_blnsr_hsel;
assign blnsr_haddr_o      = s_blnsr_haddr;
assign blnsr_htrans_o     = s_blnsr_htrans;
assign blnsr_hwrite_o     = s_blnsr_hwrite;
assign blnsr_hsize_o      = s_blnsr_hsize;
assign blnsr_hprot_o      = s_blnsr_hprot;
assign blnsr_hsmode_o     = s_blnsr_hauser[0];
assign blnsr_hready_o     = s_blnsr_hready;
assign blnsr_hwdata_o     = s_blnsr_hwdata;
assign s_blnsr_hrdata     = blnsr_hrdata_i;
assign s_blnsr_hreadyout  = blnsr_hreadyout_i;
assign s_blnsr_hresp      = blnsr_hresp_i;

assign blnsv_hsel_o       = s_blnsv_hsel;
assign blnsv_haddr_o      = s_blnsv_haddr;
assign blnsv_htrans_o     = s_blnsv_htrans;
assign blnsv_hwrite_o     = s_blnsv_hwrite;
assign blnsv_hsize_o      = s_blnsv_hsize;
assign blnsv_hprot_o      = s_blnsv_hprot;
assign blnsv_hsmode_o     = s_blnsv_hauser[0];
assign blnsv_hready_o     = s_blnsv_hready;
assign blnsv_hwdata_o     = s_blnsv_hwdata;
assign s_blnsv_hrdata     = blnsv_hrdata_i;
assign s_blnsv_hreadyout  = blnsv_hreadyout_i;
assign s_blnsv_hresp      = blnsv_hresp_i;

assign s_blns_hclk_en     = blns_hclk_en_i;


//=============================================================================
// 12) GLOBAL CLOCK ENABLE
//=============================================================================

assign  hclk_en_o       =   interconnect_hclk_en  |
                            s_rom_hclk_en         |
                            s_sram_x_hclk_en      |
                            s_sram_nx_hclk_en     |
                            s_periph0_hclk_en     |
                            s_periph1_hclk_en     |
                            s_periph2_hclk_en     |
                            s_aclint_hclk_en      |
                            s_blns_hclk_en        |
                            x_split_hclk_en       |
                            s_sdram_hclk_en       ;


//=============================================================================
// 13) SDRAM: I/D CACHES AND CONTROLLER
//=============================================================================
//
//   Data side: decoder bit 9, 0x40000000 (cached) and 0x50000000 (uncached
//   alias, HADDR bit 28), SDRAM_SIZE each. Instruction side: the same region
//   from ahb_x_split. Registers: the cache APB4 port (chip I/O).
sdram_mem_system #(.CACHE_EN     ( 1              ),
                   .NR_CS        ( SDRAM_NR_CS    ),
                   .SU_MODE_EN   ( 1              ),
                   .ASYNC_RST_EN ( ASYNC_RST_EN   )) sdram_mem_inst (
    .hclk_i                  ( hclk_i                       ),
    .hresetn_i               ( hresetn_i                    ),
    .porst_n_i               ( porst_n_i                    ),
    .hclk_en_o               ( s_sdram_hclk_en              ),

    .i_hsel_i                ( i_sdram_hsel                 ),
    .i_haddr_i               ( m_x_haddr_i                  ),
    .i_htrans_i              ( m_x_htrans_i                 ),
    .i_hsize_i               ( m_x_hsize_i                  ),
    .i_hwrite_i              ( m_x_hwrite_i                 ),
    .i_hprot_i               ( m_x_hprot_i                  ),
    .i_hready_i              ( i_sdram_hready               ),
    .i_hreadyout_o           ( i_sdram_hreadyout            ),
    .i_hrdata_o              ( i_sdram_hrdata               ),
    .i_hresp_o               ( i_sdram_hresp                ),

    .d_hsel_i                ( s_sdram_hsel                 ),
    .d_haddr_i               ( s_sdram_haddr                ),
    .d_htrans_i              ( s_sdram_htrans               ),
    .d_hsize_i               ( s_sdram_hsize                ),
    .d_hwrite_i              ( s_sdram_hwrite               ),
    .d_hprot_i               ( s_sdram_hprot                ),
    .d_hmaster_i             ( s_sdram_hmaster              ),
    .d_hwdata_i              ( s_sdram_hwdata               ),
    .d_hready_i              ( s_sdram_hready               ),
    .d_hreadyout_o           ( s_sdram_hreadyout            ),
    .d_hrdata_o              ( s_sdram_hrdata               ),
    .d_hresp_o               ( s_sdram_hresp                ),

    .ic_psel_i               ( ic_psel_i                    ),
    .dc_psel_i               ( dc_psel_i                    ),
    .penable_i               ( cpenable_i                   ),
    .paddr_i                 ( cpaddr_i                     ),
    .pwrite_i                ( cpwrite_i                    ),
    .pwdata_i                ( cpwdata_i                    ),
    .pstrb_i                 ( cpstrb_i                     ),
    .pprot_i                 ( cpprot_i                     ),
    .psmode_i                ( cpsmode_i                    ),
    .ic_prdata_o             ( ic_prdata_o                  ),
    .ic_pready_o             ( ic_pready_o                  ),
    .ic_pslverr_o            ( ic_pslverr_o                 ),
    .dc_prdata_o             ( dc_prdata_o                  ),
    .dc_pready_o             ( dc_pready_o                  ),
    .dc_pslverr_o            ( dc_pslverr_o                 ),

    .cache_inst_discard_i    ( cache_inst_discard_i         ),
    .cache_inst_inval_i      ( cache_inst_inval_i           ),
    .cache_data_wbuf_empty_o ( cache_data_wbuf_empty_o      ),
    .cache_data_clean_req_i  ( cache_data_clean_req_i       ),
    .cache_data_clean_ack_o  ( cache_data_clean_ack_o       ),
    .cache_data_wfi_clean_i  ( cache_data_wfi_clean_i       ),
    .hpm_event_o             ( cache_hpm_event_o            ),

    .sdram_cke_o             ( sdram_cke_o                  ),
    .sdram_cs_n_o            ( sdram_cs_n_o                 ),
    .sdram_ras_n_o           ( sdram_ras_n_o                ),
    .sdram_cas_n_o           ( sdram_cas_n_o                ),
    .sdram_we_n_o            ( sdram_we_n_o                 ),
    .sdram_ba_o              ( sdram_ba_o                   ),
    .sdram_a_o               ( sdram_a_o                    ),
    .sdram_dqm_o             ( sdram_dqm_o                  ),
    .sdram_dq_o              ( sdram_dq_o                   ),
    .sdram_dq_oe_o           ( sdram_dq_oe_o                ),
    .sdram_dq_i              ( sdram_dq_i                   )
);
wire  s_sdram_sideband_unused = |{1'b0, s_sdram_hauser, s_sdram_hburst, s_sdram_hmastlock};


//=============================================================================
// LINT CLEANUP
//=============================================================================
// Per-subordinate AHB sideband that this interconnect drives but the on-chip
// ROM / SRAM / peripheral / ACLINT slaves do not consume: burst / master /
// lock / prot / user, plus the upper address-decode bits above each slave's own
// address span. Reviewed as genuinely unused and sunk into named *_unused nets
// (a name containing "unused" also documents intent and suppresses the meta
// UNUSEDSIGNAL on the sink net itself).
// (The ROM and SRAM-X subordinates are embedded in ahb_interconnect_fused.)
wire  s_sram_nx_sideband_unused = |{1'b0, s_sram_nx_haddr, s_sram_nx_hauser, s_sram_nx_hburst, s_sram_nx_hmaster, s_sram_nx_hmastlock, s_sram_nx_hprot};
wire  s_periph0_sideband_unused = |{1'b0, s_periph0_haddr, s_periph0_hburst, s_periph0_hmaster, s_periph0_hmastlock};
wire  s_periph1_sideband_unused = |{1'b0, s_periph1_haddr, s_periph1_hburst, s_periph1_hmaster, s_periph1_hmastlock};
wire  s_periph2_sideband_unused = |{1'b0, s_periph2_haddr, s_periph2_hburst, s_periph2_hmaster, s_periph2_hmastlock};
wire  s_aclint_sideband_unused  = |{1'b0, s_aclint_haddr,  s_aclint_hburst,  s_aclint_hmaster,  s_aclint_hmastlock};
wire  s_blnsr_sideband_unused   = |{1'b0, s_blnsr_hburst, s_blnsr_hmaster, s_blnsr_hmastlock};
wire  s_blnsv_sideband_unused   = |{1'b0, s_blnsv_hburst, s_blnsv_hmaster, s_blnsv_hmastlock};

// LUT macro: only 24 of the 32 data bits carry an RGB888 entry.

// ACLINT deep-sleep wake output: no power controller in this example.
wire  aclint_mtimer_wake_lf_unused = aclint_mtimer_wake_lf;

// The executable-space decoder one-hot is 10 bits wide but only
// the low 2 (ROM, SRAM-X) are decoded; the upper bits are unused.
wire  s_x_decoder_1hot_unused = |{1'b0, s_x_decoder_1hot[9:2]};

// The fused controllers emit a 30-bit address; only the low bits
// within each memory's own span are used, the upper decode bits are unused.
wire  rom0_addr_full_unused   = |{1'b0, rom0_addr_full_w  [29:ROM_ADDRW]   };
wire  sram_x_addr_full_unused = |{1'b0, sram_x_addr_full_w[29:SRAM_X_ADDRW]};


endmodule
