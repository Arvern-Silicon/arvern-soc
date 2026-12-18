//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    fill_monitor
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : fill_monitor.v
// Module Description : Bench monitor of the caches' read requests at their
//                      memory ports (arv_sdram_controller request ports 0:
//                      I-cache, 1: D-cache), hclk cycles:
//                        + latency: from the request's acceptance
//                          (mreq_valid & mreq_ready) to its first read word
//                        + spacing: between successive words of a request
//                      Line fills (wrapping) and single-word reads (uncached)
//                      apart; each request is classed by its bank's state in
//                      the controller when it is accepted: row open (the
//                      row), bank closed, other row open (a refresh or the
//                      other port may change it before it runs).
//                      Also the caches' read-stall cycles (their CNT_FILL_CYC
//                      event) split by the cache's state, and the D-cache's
//                      store-wait cycles: "STALLSTAT".
//                      summary prints "FILLSTAT" lines at the end.
//                      +fill_trace (off by default) writes fill_trace.log:
//                      "I <accept cycle> <haddr> <D|-> <F|->" per I-cache
//                      transfer (D: discarded, F: it started a line fill),
//                      "REQ <offer cycle> <I|D> <rd|wr> <word addr> <len>
//                      <wrap|incr> <accept cycle> <first word> <last word>"
//                      per request at the controller (words: read data
//                      returned, or write data taken); inside the trace
//                      window (-frames A:B, +trace_from/+trace_to) when the
//                      instruction trace is built in.
//----------------------------------------------------------------------------

module fill_monitor;

`define FM_SYS  tb_arvern_fpga.dut.ahb_bus_system_inst.sdram_mem_inst
localparam NL = 64;                              // latency bins (the last: >= 63)
localparam NS = 16;                              // spacing bins

// [port][kind 0 fill, 1 single][class 0 row open, 1 closed, 2 other row]
integer lat_n   [0:1][0:1][0:2];
integer lat_sum [0:1][0:1][0:2];
integer lat_min [0:1][0:1][0:2];
integer lat_max [0:1][0:1][0:2];
integer lat_h   [0:1][0:1][0:NL-1];
integer sp_h    [0:1][0:NS-1];
integer sp_n    [0:1];
integer sp_sum  [0:1];

reg     busy   [0:1];
reg     kind   [0:1];
integer cls    [0:1];
integer t0     [0:1];
integer tl     [0:1];
reg     first  [0:1];
integer cyc;

integer stall_st [0:1][0:15];                   // read-stall cycles by cache state
integer dstore_wait;                             // D: store wait cycles (CNT_WBUF_STALL)
// I: transfers ending in a discard (wrong path), those that had started a
// fill, and the read-stall cycles they took; FENCE.I (I-cache invalidate
// pulses), INV_ALL writes, D clean handshakes
integer t_stall  [0:1];                          // read-stall cycles of the transfer in progress
reg     t_fill   [0:1];                          // the transfer in progress started a fill
integer i_disc_n, i_disc_fill_n, i_disc_stall, i_disc_fill_stall;
integer i_done_n, i_fill_done_n, i_fill_done_stall;
integer n_inval, n_clean, clean_cyc;
reg     clean_q;
integer st_store [0:15];                         // D: store-stall cycles by state (any reason)
integer d_store_fill;                            // D: fills started by a store (write-allocate)
integer d_ldmiss_n, d_ldmiss_drain;              // D: load misses, write-buffer words drained while they wait (S_WAIT)
reg     d_ldwait_q;
integer ftf;                                     // +fill_trace file (0: off)
reg     win_only;                                // +stall_window: STALLSTAT / FILLSTAT counted inside the trace window only
reg     [31:0] ia_addr;                          // I-cache transfer in its data phase
integer ia_cyc;
reg     ia_v;
integer rq_c [0:1];                              // first cycle of the request on offer
reg     rq_v [0:1];
// requests accepted, in order per port, until their last word
integer q_off [0:1][0:7], q_acc [0:1][0:7], q_fw [0:1][0:7], q_len [0:1][0:7], q_left [0:1][0:7];
reg     [22:0] q_addr [0:1][0:7];
reg     q_wr [0:1][0:7], q_wrap [0:1][0:7], q_win [0:1][0:7];
integer q_rd [0:1], q_wp [0:1];                  // read (oldest) and write pointers, mod 8
integer rd_head [0:1];                           // the oldest read in the queue (index), -1 none
integer qi;
integer p, k, c, b;
initial begin
   cyc = 0;
   ftf = 0; ia_v = 0; rq_v[0] = 0; rq_v[1] = 0;
   win_only = $test$plusargs("stall_window");
   q_rd[0] = 0; q_rd[1] = 0; q_wp[0] = 0; q_wp[1] = 0;
   for (b = 0; b < 16; b = b + 1) st_store[b] = 0;
   d_store_fill = 0; d_ldmiss_n = 0; d_ldmiss_drain = 0; d_ldwait_q = 0;
   if ($test$plusargs("fill_trace")) ftf = $fopen("fill_trace.log", "w");
   dstore_wait = 0;
   t_stall[0] = 0; t_stall[1] = 0; t_fill[0] = 0; t_fill[1] = 0;
   i_disc_n = 0; i_disc_fill_n = 0; i_disc_stall = 0; i_disc_fill_stall = 0;
   i_done_n = 0; i_fill_done_n = 0; i_fill_done_stall = 0;
   n_inval = 0; n_clean = 0; clean_cyc = 0; clean_q = 0;
   for (p = 0; p < 2; p = p + 1) for (b = 0; b < 16; b = b + 1) stall_st[p][b] = 0;
   for (p = 0; p < 2; p = p + 1) begin
      busy[p] = 0; first[p] = 0; sp_n[p] = 0; sp_sum[p] = 0;
      for (b = 0; b < NS; b = b + 1) sp_h[p][b] = 0;
      for (k = 0; k < 2; k = k + 1) begin
         for (b = 0; b < NL; b = b + 1) lat_h[p][k][b] = 0;
         for (c = 0; c < 3; c = c + 1) begin
            lat_n[p][k][c] = 0; lat_sum[p][k][c] = 0; lat_min[p][k][c] = 1000000; lat_max[p][k][c] = 0;
         end
      end
   end
end

wire        [1:0] rv    = `FM_SYS.req_valid;
wire        [1:0] rr    = `FM_SYS.req_ready;
wire        [1:0] rw    = `FM_SYS.req_write;
wire        [1:0] rwr   = `FM_SYS.req_wrap;
wire        [1:0] dv    = `FM_SYS.rvalid;
wire        [1:0] dl    = `FM_SYS.rlast;
wire       [45:0] ra    = `FM_SYS.req_addr;                // 2 x 23 bits (one chip)
wire        [3:0] open_q = `FM_SYS.u_ctrl.u_engine.open_q;
wire       [51:0] row_q  = `FM_SYS.u_ctrl.u_engine.row_q;

function integer bank_class;
   input [22:0] a;
   reg   [1:0]  bk;
   reg  [12:0]  row;
   begin
      bk  = a[22:21];
      row = a[20:8];
      if (!open_q[bk])                     bank_class = 1;
      else if (row_q[bk*13 +: 13] == row)  bank_class = 0;
      else                                 bank_class = 2;
   end
endfunction

wire  [4:0] iev = `FM_SYS.g_cache.u_icache.u_core.ev_o;
wire        i_hsel   = `FM_SYS.i_hsel_i;
wire  [1:0] i_htrans = `FM_SYS.i_htrans_i;
wire        i_hready = `FM_SYS.i_hready_i;
wire [31:0] i_haddr  = `FM_SYS.i_haddr_i;
`ifdef NOTRACE
wire        ft_win = 1'b1;
`else
wire        ft_win = tb_arvern_fpga.probes_instructions.trace_started & ~tb_arvern_fpga.probes_instructions.trace_stopped &
                     (cyc >= tb_arvern_fpga.probes_instructions.trace_from_c) & (cyc < tb_arvern_fpga.probes_instructions.trace_to_c);
`endif
wire  [4:0] dev = `FM_SYS.g_cache.u_dcache.u_core.ev_o;
wire  [3:0] ist = `FM_SYS.g_cache.u_icache.u_core.st;
wire  [3:0] dst = `FM_SYS.g_cache.u_dcache.u_core.st;

always @(posedge tb_arvern_fpga.dut.clk_sys) begin
   cyc = cyc + 1;
   if (!win_only || ft_win) begin
   if (iev[2] === 1'b1) stall_st[0][ist] = stall_st[0][ist] + 1;
   if (dev[2] === 1'b1) stall_st[1][dst] = stall_st[1][dst] + 1;
   if (dev[3] === 1'b1) dstore_wait = dstore_wait + 1;
   if ((`FM_SYS.g_cache.u_dcache.u_core.dph_v === 1'b1) && (`FM_SYS.g_cache.u_dcache.u_core.q_write === 1'b1) &&
       (`FM_SYS.g_cache.u_dcache.u_core.hreadyout === 1'b0))
      st_store[dst] = st_store[dst] + 1;
   if ((dev[1] === 1'b1) && (`FM_SYS.g_cache.u_dcache.u_core.q_write === 1'b1)) d_store_fill = d_store_fill + 1;
   // a load in S_WAIT: one load miss (or uncached read) waiting; count the
   // D write words the controller takes meanwhile (the buffer draining)
   if ((dst == 4'd1) && (`FM_SYS.g_cache.u_dcache.u_core.q_write === 1'b0)) begin
      if (!d_ldwait_q) d_ldmiss_n = d_ldmiss_n + 1;
      if (rv[1] && rr[1] && rw[1]) d_ldmiss_drain = d_ldmiss_drain + 1;
      d_ldwait_q = 1;
   end else
      d_ldwait_q = 0;
   end
   if (ftf != 0) begin
      // I transfers: completed (ev[0]) with or without a discard (ev[3])
      if (ia_v && (iev[0] === 1'b1)) begin
         if (ft_win) $fwrite(ftf, "I %0d %08h %s %s\n", ia_cyc, ia_addr, (iev[3] === 1'b1) ? "D" : "-", t_fill[0] ? "F" : "-");
         ia_v = 0;
      end
      if (i_hsel && i_htrans[1] && i_hready) begin ia_v = 1; ia_addr = i_haddr; ia_cyc = cyc; end
      for (k = 0; k < 2; k = k + 1) begin
         // write words taken: the oldest write in the queue (writes are
         // taken in order, before any later request is accepted)
         if (`FM_SYS.wvalid[k] && `FM_SYS.wready[k] && (q_rd[k] != q_wp[k])) begin
            for (qi = q_rd[k]; qi != q_wp[k]; qi = (qi + 1) % 8)
               if (q_wr[k][qi] && (q_left[k][qi] > 0)) begin
                  if (q_fw[k][qi] < 0) q_fw[k][qi] = cyc;
                  q_left[k][qi] = q_left[k][qi] - 1;
                  qi = (q_wp[k] + 7) % 8;          // done: leave the loop at the next step
               end
         end
         // read words: the oldest read with words to come
         if (dv[k] && (q_rd[k] != q_wp[k])) begin
            for (qi = q_rd[k]; qi != q_wp[k]; qi = (qi + 1) % 8)
               if (!q_wr[k][qi] && (q_left[k][qi] > 0)) begin
                  if (q_fw[k][qi] < 0) q_fw[k][qi] = cyc;
                  q_left[k][qi] = q_left[k][qi] - 1;
                  qi = (q_wp[k] + 7) % 8;
               end
         end
         if (rv[k] && !rq_v[k]) begin rq_v[k] = 1; rq_c[k] = cyc; end
         if (rv[k] && rr[k]) begin
            qi = q_wp[k];
            q_off[k][qi] = rq_c[k]; q_acc[k][qi] = cyc; q_fw[k][qi] = -1;
            q_len[k][qi] = (`FM_SYS.req_len[k*5 +: 5] == 0) ? 16 : `FM_SYS.req_len[k*5 +: 5];
            q_left[k][qi] = q_len[k][qi]; q_addr[k][qi] = ra[k*23 +: 23];
            q_wr[k][qi] = rw[k]; q_wrap[k][qi] = rwr[k]; q_win[k][qi] = ft_win;
            // a write's first word is taken with the request
            if (rw[k] && `FM_SYS.wvalid[k] && `FM_SYS.wready[k]) begin q_fw[k][qi] = cyc; q_left[k][qi] = q_left[k][qi] - 1; end
            q_wp[k] = (q_wp[k] + 1) % 8;
            rq_v[k] = 0;
         end
         // retire finished requests in order, printing them
         while ((q_rd[k] != q_wp[k]) && (q_left[k][q_rd[k]] == 0)) begin
            qi = q_rd[k];
            if (q_win[k][qi])
               $fwrite(ftf, "REQ %0d %s %s %06h %0d %s %0d %0d %0d\n", q_off[k][qi], k ? "D" : "I", q_wr[k][qi] ? "wr" : "rd",
                       q_addr[k][qi], q_len[k][qi], q_wrap[k][qi] ? "wrap" : "incr", q_acc[k][qi], q_fw[k][qi], cyc);
            q_rd[k] = (q_rd[k] + 1) % 8;
         end
      end
   end
   // I transfers: ev[0] read done (a discarded fetch too), ev[3] discarded
   if (!win_only || ft_win) begin
   if (iev[2] === 1'b1) t_stall[0] = t_stall[0] + 1;
   if (iev[1] === 1'b1) t_fill[0] = 1'b1;
   if (iev[0] === 1'b1) begin
      if (iev[3] === 1'b1) begin
         i_disc_n = i_disc_n + 1; i_disc_stall = i_disc_stall + t_stall[0];
         if (t_fill[0]) begin i_disc_fill_n = i_disc_fill_n + 1; i_disc_fill_stall = i_disc_fill_stall + t_stall[0]; end
      end else begin
         i_done_n = i_done_n + 1;
         if (t_fill[0]) begin i_fill_done_n = i_fill_done_n + 1; i_fill_done_stall = i_fill_done_stall + t_stall[0]; end
      end
      t_stall[0] = 0; t_fill[0] = 1'b0;
   end
   if (tb_arvern_fpga.dut.cache_inst_inval === 1'b1) n_inval = n_inval + 1;
   if (tb_arvern_fpga.dut.cache_data_clean_req === 1'b1) clean_cyc = clean_cyc + 1;
   if ((tb_arvern_fpga.dut.cache_data_clean_req === 1'b1) && !clean_q) n_clean = n_clean + 1;
   clean_q = (tb_arvern_fpga.dut.cache_data_clean_req === 1'b1);
   end
   for (p = 0; p < 2; p = p + 1) begin
      if (busy[p] && dv[p]) begin
         if (first[p]) begin
            k = kind[p]; c = cls[p];
            lat_n[p][k][c]   = lat_n[p][k][c] + 1;
            lat_sum[p][k][c] = lat_sum[p][k][c] + (cyc - t0[p]);
            if (cyc - t0[p] < lat_min[p][k][c]) lat_min[p][k][c] = cyc - t0[p];
            if (cyc - t0[p] > lat_max[p][k][c]) lat_max[p][k][c] = cyc - t0[p];
            b = (cyc - t0[p] < NL - 1) ? cyc - t0[p] : NL - 1;
            lat_h[p][k][b] = lat_h[p][k][b] + 1;
            first[p] = 0;
         end else begin
            b = (cyc - tl[p] < NS - 1) ? cyc - tl[p] : NS - 1;
            sp_h[p][b] = sp_h[p][b] + 1;
            sp_n[p] = sp_n[p] + 1;
            sp_sum[p] = sp_sum[p] + (cyc - tl[p]);
         end
         tl[p] = cyc;
         if (dl[p]) busy[p] = 0;
      end
      if (rv[p] && rr[p] && !rw[p]) begin
         busy[p]  = 1;
         first[p] = 1;
         kind[p]  = !rwr[p];
         cls[p]   = bank_class(ra[p*23 +: 23]);
         t0[p]    = cyc;
      end
   end
end

task summary;
   integer pp, kk, cc, bb;
   reg [8*6-1:0] sn;
   reg [8*8-1:0] pn, kn;
   reg [8*12-1:0] cn;
   begin
      for (pp = 0; pp < 2; pp = pp + 1) begin
         pn = pp ? "D" : "I";
         for (kk = 0; kk < 2; kk = kk + 1) begin
            kn = kk ? "single" : "fill";
            for (cc = 0; cc < 3; cc = cc + 1) begin
               cn = (cc == 0) ? "row_open" : (cc == 1) ? "bank_closed" : "other_row";
               if (lat_n[pp][kk][cc] != 0)
                  $display("FILLSTAT: %0s %0s %0s n=%0d first_word avg=%0.2f min=%0d max=%0d", pn, kn, cn,
                           lat_n[pp][kk][cc], 1.0 * lat_sum[pp][kk][cc] / lat_n[pp][kk][cc],
                           lat_min[pp][kk][cc], lat_max[pp][kk][cc]);
            end
            $write("FILLSTAT: %0s %0s first_word histogram:", pn, kn);
            for (bb = 0; bb < NL; bb = bb + 1)
               if (lat_h[pp][kk][bb] != 0) $write(" %0d%0s:%0d", bb, (bb == NL - 1) ? "+" : "", lat_h[pp][kk][bb]);
            $write("\n");
         end
         $write("STALLSTAT: %0s read-stall cycles by state:", pn);
         for (bb = 0; bb < 16; bb = bb + 1)
            if (stall_st[pp][bb] != 0) begin
               sn = (bb == 0) ? "IDLE" : (bb == 1) ? "WAIT" : (bb == 2) ? "FREQ" : (bb == 3) ? "FILL" : (bb == 4) ? "RPL" :
                    (bb == 5) ? "DONE" : (bb == 6) ? "UREQ" : (bb == 7) ? "UWAIT" : (bb == 10) ? "DREG" : (bb == 11) ? "EVICT" :
                    (bb == 12) ? "MHOLD" : (bb == 13) ? "RRD" : "OTHER";
               $write(" %0s:%0d", sn, stall_st[pp][bb]);
            end
         if (pp) $write("; store-wait cycles %0d", dstore_wait);
         $write("\n");
         if (pp) begin
            $write("STALLSTAT: D store-stall cycles by state:");
            for (bb = 0; bb < 16; bb = bb + 1)
               if (st_store[bb] != 0) $write(" %0d:%0d", bb, st_store[bb]);
            $write(" (0 IDLE 1 WAIT 2 FREQ 3 FILL 4 RPL 5 DONE 11 EVICT 12 MHOLD 13 RRD); store-allocate fills %0d; loads waiting in S_WAIT %0d, write words drained meanwhile %0d\n",
                   d_store_fill, d_ldmiss_n, d_ldmiss_drain);
         end
         if (!pp) $display("STALLSTAT: I fetches completed %0d (with a fill %0d, %0d stall cycles); discarded %0d (stall %0d), of which started a fill %0d (stall %0d); FENCE.I %0d; D clean handshakes %0d (%0d cycles)",
                           i_done_n, i_fill_done_n, i_fill_done_stall, i_disc_n, i_disc_stall, i_disc_fill_n, i_disc_fill_stall, n_inval, n_clean, clean_cyc);
         $write("FILLSTAT: %0s beat spacing (n=%0d avg=%0.2f):", pn, sp_n[pp], sp_n[pp] ? 1.0 * sp_sum[pp] / sp_n[pp] : 0.0);
         for (bb = 0; bb < NS; bb = bb + 1)
            if (sp_h[pp][bb] != 0) $write(" %0d%0s:%0d", bb, (bb == NS - 1) ? "+" : "", sp_h[pp][bb]);
         $write("\n");
      end
   end
endtask

endmodule // fill_monitor
