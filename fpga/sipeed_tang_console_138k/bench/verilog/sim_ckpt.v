//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    sim_ckpt
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : sim_ckpt.v
// Module Description : the firmware's simulation control block and memory
//                      checkpoints (software/apps/freedoom/arv/sim_ckpt.h)
//----------------------------------------------------------------------------
// Plusargs (run/run sets them):
//   +sim_cfg=<hex>      the control block's address (arv_sim, scratch SRAM);
//                       without it the module does nothing
//   +ff_tic=<n>         game tics run without drawing (default 0)
//   +ckpt_tic=<n>       the game tic the firmware saves a checkpoint at
//   +dfeat=<hex> +ifeat=<hex> +dctrl=<hex>
//                       the caches' run-time registers (default: as the
//                       firmware sets them)
//   +ckpt_save=<dir>    where a checkpoint is written (default ckpt)
//   +ckpt_load=<dir>    a checkpoint restored before the reset ends
//
// The memories of a checkpoint: the two SDRAM chips (whole arrays), the
// scratch SRAM, the VRAM and the Belenos LUT, one $writememh file each. The
// caches' RAMs are not in it: the SoC restarts from its reset with the caches
// empty. The program memory is the build's own (the same ELF).
//
// At time 1 (after the bench's own images are loaded): the checkpoint's
// memories, then the control block's settings (a fresh run also clears the
// saved state's magic, so that random SRAM contents never resume). On the
// firmware's save command (its store of SIM_CMD_SAVE to cfg.cmd): 2000 core
// cycles for the last writes to reach the SDRAM, the memories written, then
// the end of the simulation.
//----------------------------------------------------------------------------

module sim_ckpt;

  localparam SRAM_BANKS = 4;                     // 32 KB scratch SRAM in 8 KB banks
  localparam VRAM_BANKS = 34;                    // 69632 VRAM words in 2048-word banks
  localparam CFG_MAGIC  = 32'h53494D43;
  localparam CMD_SAVE   = 32'h5341CE01;
  localparam KEEP       = 32'hFFFFFFFF;

`define CK_SRAM(b) tb_arvern_fpga.dut.ahb_bus_system_inst.sram_nx_inst.sram_gen[b].g_bank.u_sram.u_sram.mem
`define CK_VRAM(b) tb_arvern_fpga.dut.vram_inst.g_bank[b].u_ram.mem
`define CK_LUT     tb_arvern_fpga.dut.lut_inst.u_ram.mem

  wire        clk    = `ARV_CPU_INST.arv_load_store_inst.hclk_i;
  wire        resetn = `ARV_CPU_INST.arv_load_store_inst.hresetn_i;

  reg              en, load_en;
  reg       [31:0] cfg_addr, ff_tic, ckpt_tic, dfeat, ifeat, dctrl;
  reg [8*256-1:0]  load_dir, save_dir;
  reg              st_pend, saving;
  integer          wait_cyc;
  event            ev_load, ev_save;

  // A word of the scratch SRAM (0x80000000)
  task sram_wr;
    input [31:0] addr;
    input [31:0] val;
    reg   [12:0] w;
    begin
      w = addr[14:2];
      case (w[12:11])
        2'd0: `CK_SRAM(0)[w[10:0]] = val;
        2'd1: `CK_SRAM(1)[w[10:0]] = val;
        2'd2: `CK_SRAM(2)[w[10:0]] = val;
        2'd3: `CK_SRAM(3)[w[10:0]] = val;
      endcase
    end
  endtask

  // One file per memory: <dir>/<name>.mem
  genvar gb;
  generate
    for (gb = 0; gb < SRAM_BANKS; gb = gb + 1) begin : g_sram
      reg [8*320-1:0] fn;
      always @(ev_load) begin $sformat(fn, "%0s/sram%0d.mem", load_dir, gb); $readmemh(fn, `CK_SRAM(gb)); end
      always @(ev_save) begin $sformat(fn, "%0s/sram%0d.mem", save_dir, gb); $writememh(fn, `CK_SRAM(gb)); end
    end
    for (gb = 0; gb < VRAM_BANKS; gb = gb + 1) begin : g_vram
      reg [8*320-1:0] fn;
      always @(ev_load) begin $sformat(fn, "%0s/vram%0d.mem", load_dir, gb); $readmemh(fn, `CK_VRAM(gb)); end
      always @(ev_save) begin $sformat(fn, "%0s/vram%0d.mem", save_dir, gb); $writememh(fn, `CK_VRAM(gb)); end
    end
  endgenerate
  reg [8*320-1:0] fn;
  always @(ev_load) begin
    $sformat(fn, "%0s/lut.mem", load_dir);    $readmemh(fn, `CK_LUT);
    $sformat(fn, "%0s/sdram0.mem", load_dir); $readmemh(fn, tb_arvern_fpga.sdram0.mem);
    $sformat(fn, "%0s/sdram1.mem", load_dir); $readmemh(fn, tb_arvern_fpga.sdram1.mem);
  end
  always @(ev_save) begin
    $sformat(fn, "%0s/lut.mem", save_dir);    $writememh(fn, `CK_LUT);
    $sformat(fn, "%0s/sdram0.mem", save_dir); $writememh(fn, tb_arvern_fpga.sdram0.mem);
    $sformat(fn, "%0s/sdram1.mem", save_dir); $writememh(fn, tb_arvern_fpga.sdram1.mem);
  end

  initial begin
    en       = $value$plusargs("sim_cfg=%h", cfg_addr);
    load_en  = $value$plusargs("ckpt_load=%s", load_dir);
    if (!$value$plusargs("ckpt_save=%s", save_dir)) save_dir = "ckpt";
    if (!$value$plusargs("ff_tic=%d", ff_tic))     ff_tic   = 0;
    if (!$value$plusargs("ckpt_tic=%d", ckpt_tic)) ckpt_tic = 0;
    if (!$value$plusargs("dfeat=%h", dfeat))       dfeat    = KEEP;
    if (!$value$plusargs("ifeat=%h", ifeat))       ifeat    = KEEP;
    if (!$value$plusargs("dctrl=%h", dctrl))       dctrl    = KEEP;
    st_pend = 1'b0; saving = 1'b0; wait_cyc = 0;
    if (en) begin
      #1;
      if (load_en) begin
        -> ev_load;
        #1;
        $display("CKPT: restored from %0s", load_dir);
      end else begin
        sram_wr(cfg_addr + 64, 32'h0);           // the saved state's magic
        sram_wr(cfg_addr + 68, 32'h0);
      end
      sram_wr(cfg_addr +  0, CFG_MAGIC);
      sram_wr(cfg_addr +  4, ff_tic);
      sram_wr(cfg_addr +  8, ckpt_tic);
      sram_wr(cfg_addr + 12, dfeat);
      sram_wr(cfg_addr + 16, ifeat);
      sram_wr(cfg_addr + 20, dctrl);
      sram_wr(cfg_addr + 60, 32'h0);             // cmd
      $display("CKPT: ff_tic %0d, ckpt_tic %0d, dfeat %h, ifeat %h, dctrl %h", ff_tic, ckpt_tic, dfeat, ifeat, dctrl);
    end
  end

  // The firmware's save command, seen at the CPU's load/store port
  always @(posedge clk or negedge resetn)
    if (!resetn)
      st_pend <= 1'b0;
    else if (en) begin
      if (`ARV_CPU_INST.arv_load_store_inst.dph_last && st_pend) begin
        st_pend <= 1'b0;
        if (`ARV_CPU_INST.arv_load_store_inst.data_hwdata_o == CMD_SAVE) begin
          saving   <= 1'b1;
          wait_cyc <= 2000;
        end
      end
      if (`ARV_CPU_INST.arv_load_store_inst.aph_valid &&
          `ARV_CPU_INST.arv_load_store_inst.data_hwrite_o &&
          (`ARV_CPU_INST.arv_load_store_inst.data_haddr_o == cfg_addr + 60))
        st_pend <= 1'b1;
      if (saving) begin
        if (wait_cyc == 0) begin
          saving <= 1'b0;
          $display("CKPT: saving to %0s at %0t", save_dir, $time);
          -> ev_save;
          #1;
          $display("CKPT: saved");
          $finish;
        end else
          wait_cyc <= wait_cyc - 1;
      end
    end

endmodule
