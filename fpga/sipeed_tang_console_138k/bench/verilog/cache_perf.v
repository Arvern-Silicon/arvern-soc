//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    cache_perf
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : cache_perf.v
// Module Description : per-frame cache statistics (cache_perf.csv)
//----------------------------------------------------------------------------
// On the frame boundaries of perf_marks.v (the firmware's trace_mark store,
// +trace_mark=<hex>), one row per frame in cache_perf.csv: the frame's core
// cycles, retired instructions and the events of the I- and D-cache cores
// (arv_cache_core ev_o, pf_ev_o, wb_ev_o), counted in the bench so that every
// cache build has them, whichever counters its APB block has:
//   rd     reads completed (hits and filled misses)
//   miss   line fills started (demand)
//   stall  core cycles a read waited
//   disc   I: fetches discarded; D (stw): cycles a store waited
//   unc    uncached accesses
//   pf     prefetch fills started; pfuse: first uses of a prefetched line
//   wb     D: lines written back (write-back builds)
// The first row ("first") runs from the reset to the first frame boundary.
// +perf_led (a firmware without trace_mark): a row at every change of the
// LED register instead, its mark the value the LEDs held (the phase that
// ended).
// CACHE_TRACE (define): also a per-cycle trace window, cache_trace.csv (below).
//----------------------------------------------------------------------------

module cache_perf;

`define CP_SYS tb_arvern_fpga.dut.ahb_bus_system_inst.sdram_mem_inst.g_cache

  wire        clk    = `ARV_CPU_INST.arv_load_store_inst.hclk_i;
  wire        resetn = `ARV_CPU_INST.arv_load_store_inst.hresetn_i;

  wire  [4:0] iev  = `CP_SYS.u_icache.u_core.ev_o;
  wire  [4:0] dev  = `CP_SYS.u_dcache.u_core.ev_o;
  wire  [1:0] ipf  = `CP_SYS.u_icache.u_core.pf_ev_o;
  wire  [1:0] dpf  = `CP_SYS.u_dcache.u_core.pf_ev_o;
  wire        dwb  = `CP_SYS.u_dcache.u_core.wb_ev_o;
  wire        ret  = `ARV_CPU_INST.id_inst_retired;

  localparam N = 16;
  // counters: 0 cycles, 1 instret, 2-6 I rd/miss/stall/disc/unc, 7-11 D
  // rd/miss/stall/stw/unc, 12 I pf, 13 I pfuse, 14 D pf, 15 D pfuse; wb apart
  reg  [63:0] c [0:N-1];
  reg  [63:0] wb;
  reg         en, st_pend, have, led_en;
  reg   [7:0] led_q;
  reg  [31:0] mark_addr, val;
  integer     fd, k, nrow;

  initial begin
    en = $value$plusargs("trace_mark=%h", mark_addr);
    led_en = $test$plusargs("perf_led");
    if (led_en) begin en = 1'b1; mark_addr = 32'h0; end
    led_q = 8'h0;
    st_pend = 1'b0; have = 1'b0; nrow = 0; wb = 0;
    for (k = 0; k < N; k = k + 1) c[k] = 0;
    fd = 0;
    if (en) begin
      fd = $fopen("cache_perf.csv", "w");
      $fdisplay(fd, "kind,mark,cycles,instret,i_rd,i_miss,i_stall,i_disc,i_unc,d_rd,d_miss,d_stall,d_stw,d_unc,i_pf,i_pfuse,d_pf,d_pfuse,d_wb,end_cycle");
      $fflush(fd);
    end
  end

  reg [63:0] tcyc;
  task row;
    input [31:0] m;
    begin
      $fdisplay(fd, "%0s,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d,%0d",
                have ? "frame" : "first", m, c[0], c[1], c[2], c[3], c[4], c[5], c[6],
                c[7], c[8], c[9], c[10], c[11], c[12], c[13], c[14], c[15], wb, tcyc);
      $fflush(fd);
      for (k = 0; k < N; k = k + 1) c[k] = 0;
      wb = 0;
      have = 1'b1;
    end
  endtask

  always @(posedge clk or negedge resetn)
    if (!resetn) begin
      st_pend <= 1'b0;
      tcyc    <= 0;
    end else if (en) begin
      tcyc <= tcyc + 1;
      c[0] = c[0] + 1;
      if (ret === 1'b1)    c[1]  = c[1]  + 1;
      if (iev[0] === 1'b1) c[2]  = c[2]  + 1;
      if (iev[1] === 1'b1) c[3]  = c[3]  + 1;
      if (iev[2] === 1'b1) c[4]  = c[4]  + 1;
      if (iev[3] === 1'b1) c[5]  = c[5]  + 1;
      if (iev[4] === 1'b1) c[6]  = c[6]  + 1;
      if (dev[0] === 1'b1) c[7]  = c[7]  + 1;
      if (dev[1] === 1'b1) c[8]  = c[8]  + 1;
      if (dev[2] === 1'b1) c[9]  = c[9]  + 1;
      if (dev[3] === 1'b1) c[10] = c[10] + 1;
      if (dev[4] === 1'b1) c[11] = c[11] + 1;
      if (ipf[0] === 1'b1) c[12] = c[12] + 1;
      if (ipf[1] === 1'b1) c[13] = c[13] + 1;
      if (dpf[0] === 1'b1) c[14] = c[14] + 1;
      if (dpf[1] === 1'b1) c[15] = c[15] + 1;
      if (dwb === 1'b1)    wb    = wb + 1;
      if (led_en && (tb_arvern_fpga.LED !== led_q)) begin
        row({24'h0, led_q});
        nrow = nrow + 1;
        led_q = tb_arvern_fpga.LED;
      end
      // a frame boundary: the data phase of a trace_mark store of 1..0x7FFFFFFF
      if (`ARV_CPU_INST.arv_load_store_inst.dph_last && st_pend) begin
        st_pend <= 1'b0;
        val = `ARV_CPU_INST.arv_load_store_inst.data_hwdata_o;
        if ((val != 0) && !val[31]) begin
          row(val);
          nrow = nrow + 1;
        end
      end
      if (`ARV_CPU_INST.arv_load_store_inst.aph_valid &&
          `ARV_CPU_INST.arv_load_store_inst.data_hwrite_o &&
          (`ARV_CPU_INST.arv_load_store_inst.data_haddr_o == mark_addr))
        st_pend <= 1'b1;
    end

`ifdef CACHE_TRACE
  // CACHE_TRACE: a cycle trace for the timeline figures, cache_trace.csv, one line per
  // core cycle: from the +ctrace_frame-th row (default 3) on, +ctrace_skip cycles later
  // (default 0), for +ctrace_len cycles (default 3000). Columns: cache states (st),
  // events (ev_o, pf_ev_o, wb_ev_o), retire, the CPU fetch and data transfers (htrans,
  // haddr, hready), the memory ports (request valid/ready, read and write beats; bit 0 I,
  // bit 1 D).
`define CT_MEM tb_arvern_fpga.dut.ahb_bus_system_inst.sdram_mem_inst
  wire  [3:0] ist  = `CP_SYS.u_icache.u_core.st;
  wire  [3:0] dst  = `CP_SYS.u_dcache.u_core.st;
  wire  [1:0] itr  = `ARV_CPU_INST.inst_htrans_o;
  wire [31:0] ia   = `ARV_CPU_INST.inst_haddr_o;
  wire        irdy = `ARV_CPU_INST.inst_hready_i;
  wire  [1:0] dtr  = `ARV_CPU_INST.data_htrans_o;
  wire        dwr  = `ARV_CPU_INST.data_hwrite_o;
  wire [31:0] da   = `ARV_CPU_INST.arv_load_store_inst.data_haddr_o;
  wire        drdy = `ARV_CPU_INST.data_hready_i;
  wire  [1:0] mrq  = `CT_MEM.req_valid;
  wire  [1:0] mrdy = `CT_MEM.req_ready;
  wire  [1:0] mrv  = `CT_MEM.rvalid;
  wire  [1:0] mwv  = `CT_MEM.wvalid & `CT_MEM.wready;
  integer     ct_fd, ct_frame, ct_skip, ct_len, ct_n;

  initial begin
    if (!$value$plusargs("ctrace_frame=%d", ct_frame)) ct_frame = 3;
    if (!$value$plusargs("ctrace_skip=%d", ct_skip))   ct_skip  = 0;
    if (!$value$plusargs("ctrace_len=%d", ct_len))     ct_len   = 3000;
    ct_n  = 0;
    ct_fd = $fopen("cache_trace.csv", "w");
    $fdisplay(ct_fd, "t,ist,dst,iev,dev,ipf,dpf,wb,ret,itr,ia,irdy,dtr,dwr,da,drdy,mrq,mrdy,mrv,mwv");
  end

  always @(posedge clk)
    if (en && (nrow >= ct_frame) && (ct_n < ct_skip + ct_len)) begin
      if (ct_n >= ct_skip)
        $fdisplay(ct_fd, "%0d,%0d,%0d,%h,%h,%h,%h,%b,%b,%0d,%h,%b,%0d,%b,%h,%b,%b,%b,%b,%b",
                  ct_n - ct_skip, ist, dst, iev, dev, ipf, dpf, dwb, ret, itr, ia, irdy,
                  dtr, dwr, da, drdy, mrq, mrdy, mrv, mwv);
      ct_n = ct_n + 1;
      if (ct_n == ct_skip + ct_len) $fflush(ct_fd);
    end
`endif

  task summary;
    if (en) begin
      $fclose(fd);
      en = 1'b0;
    end
`ifdef CACHE_TRACE
    $fclose(ct_fd);
`endif
  endtask

`ifdef VERILATOR
  final summary;
`endif

endmodule
