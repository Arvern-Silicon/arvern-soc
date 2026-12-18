//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    perf_marks
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : perf_marks.v
// Module Description : performance reporter on the firmware's markers
//----------------------------------------------------------------------------
// The firmware's marker words, as run/run finds them in the ELF:
//   +trace_mark=<hex address>   volatile uint32_t trace_mark
//   +trace_wait=<hex address>   volatile uint32_t trace_wait   (optional)
//   +perf_test=<name>           the test, for the CSV
//   +perf_rows                  print every row too ("PERF: ...")
//
// The stores are seen at the CPU's load/store port (its data phase), so a
// data cache behind the core does not hide them. Cycles are core clock
// cycles (the CPU's hclk) since the reset.
//
//   trace_mark <- n             a frame boundary (0 < n < 0x80000000): one
//                               row, the cycles since the previous frame
//                               boundary (0 is no marker: the start-up's
//                               clearing of the .bss)
//   trace_mark <- 0x80000000|id an event begins
//   trace_mark <- 0xC0000000|id the event ends: one row, the cycles since its
//                               begin (e.g. boot_menu's program load)
//   trace_wait <- 1 / 0         the CPU enters / leaves a wait (a frame wait,
//                               a delay, a key wait); a frame boundary also
//                               ends a wait
//
// busy = cycles - the cycles spent in a wait (trace_wait = 1), the demo_kit
// load meter's measure (busy: between frame waits). Firmware without
// trace_wait: busy = cycles.
//
// Each row is written to perf.csv in the run directory (and printed,
// "PERF: ...", with +perf_rows); the end of the run (summary: from the bench's ends, and at any
// $finish in a Verilator build) prints min / avg / max per kind. Without
// +trace_mark the module does nothing.
//
// perf.csv: "# perf: <test>" then the header and a row per frame or event:
//   kind,mark,cycles,busy,end_cycle
// kind: "first" (reset to the first frame boundary: not in the statistics),
// "frame", or "event" (mark = the event's id).
//----------------------------------------------------------------------------

module perf_marks;

  wire        clk    = `ARV_CPU_INST.arv_load_store_inst.hclk_i;
  wire        resetn = `ARV_CPU_INST.arv_load_store_inst.hresetn_i;

  reg         en, wait_en, rows_en;
  reg  [31:0] mark_addr, wait_addr;
  reg  [8*64-1:0] test_name;
  integer     fd;

  reg  [63:0] cyc;                  // core cycles since the reset
  reg         st_pend;              // a store to a marker word in its data phase
  reg         st_is_wait;
  reg         waiting;
  reg  [63:0] wait_t0;              // cycle the current wait began
  reg  [63:0] wait_acc;             // waited cycles since the previous frame boundary
  reg  [63:0] last_mark;            // cycle of the previous frame boundary
  reg         have_mark;
  reg  [31:0] ev_id    [0:15];      // open events
  reg  [63:0] ev_t0    [0:15];
  reg  [63:0] ev_wait0 [0:15];      // waited cycles (all time) at its begin
  reg  [15:0] ev_open;
  reg  [63:0] wait_all;             // waited cycles since the reset (closed waits)

  // statistics: [0] frames, [1] events
  reg  [63:0] n_k   [0:1];
  reg  [63:0] sum_k [0:1];
  reg  [63:0] bsy_k [0:1];
  reg  [63:0] min_k [0:1];
  reg  [63:0] max_k [0:1];

  integer     i, k;
  reg  [31:0] val;
  reg  [63:0] span, busy, w;
  reg         found;

  initial begin
    en      = $value$plusargs("trace_mark=%h", mark_addr);
    wait_en = $value$plusargs("trace_wait=%h", wait_addr);
    if (!$value$plusargs("perf_test=%s", test_name)) test_name = "?";
    rows_en = $test$plusargs("perf_rows");
    cyc = 0; st_pend = 0; st_is_wait = 0; waiting = 0; wait_t0 = 0; wait_acc = 0;
    last_mark = 0; have_mark = 0; ev_open = 0; wait_all = 0;
    for (k = 0; k < 2; k = k + 1) begin
      n_k[k] = 0; sum_k[k] = 0; bsy_k[k] = 0; min_k[k] = {64{1'b1}}; max_k[k] = 0;
    end
    fd = 0;
    if (en) begin
      fd = $fopen("perf.csv", "w");
      $fdisplay(fd, "# perf: %0s", test_name);
      $fdisplay(fd, "# trace_wait: %0s", wait_en ? "yes" : "no (busy = cycles)");
      $fdisplay(fd, "kind,mark,cycles,busy,end_cycle");
      $fflush(fd);
    end
  end

  task stat;
    input integer kk;
    input [63:0]  c;
    input [63:0]  b;
    begin
      n_k[kk]   = n_k[kk] + 1;
      sum_k[kk] = sum_k[kk] + c;
      bsy_k[kk] = bsy_k[kk] + b;
      if (c < min_k[kk]) min_k[kk] = c;
      if (c > max_k[kk]) max_k[kk] = c;
    end
  endtask

  task row;
    input [8*8-1:0] kind;
    input [31:0]    m;
    input [63:0]    c;
    input [63:0]    b;
    begin
      if (rows_en)
        $display("PERF: %0s %0d: %0d cycles, busy %0d (%0d%%) at cycle %0d",
                 kind, m, c, b, (c != 0) ? (b * 100 / c) : 0, cyc);
      $fdisplay(fd, "%0s,%0d,%0d,%0d,%0d", kind, m, c, b, cyc);
      $fflush(fd);
    end
  endtask

  // The waited cycles up to now, the open wait included
  function [63:0] waited_now;
    input dummy;
    waited_now = wait_all + (waiting ? (cyc - wait_t0) : 64'd0);
  endfunction

  always @(posedge clk or negedge resetn)
    if (!resetn) begin
      cyc     <= 0;
      st_pend <= 1'b0;
    end else if (en) begin
      cyc <= cyc + 1;
      // data phase of a marker store: its data is on the bus now
      if (`ARV_CPU_INST.arv_load_store_inst.dph_last && st_pend) begin
        val = `ARV_CPU_INST.arv_load_store_inst.data_hwdata_o;
        if (st_is_wait) begin
          if ((val != 0) && !waiting) begin
            waiting = 1'b1;
            wait_t0 = cyc;
          end else if ((val == 0) && waiting) begin
            waiting  = 1'b0;
            wait_acc = wait_acc + (cyc - wait_t0);
            wait_all = wait_all + (cyc - wait_t0);
          end
        end else if (val[31]) begin                        // an event
          if (!val[30]) begin                              // begin
            found = 1'b0;
            for (i = 0; i < 16; i = i + 1)
              if (!found && !ev_open[i]) begin
                found       = 1'b1;
                ev_open[i]  = 1'b1;
                ev_id[i]    = val[29:0];
                ev_t0[i]    = cyc;
                ev_wait0[i] = waited_now(1'b0);
              end
          end else begin                                   // end
            found = 1'b0;
            for (i = 0; i < 16; i = i + 1)
              if (!found && ev_open[i] && (ev_id[i] == val[29:0])) begin
                found      = 1'b1;
                ev_open[i] = 1'b0;
                span = cyc - ev_t0[i];
                w    = waited_now(1'b0) - ev_wait0[i];
                busy = (w < span) ? span - w : 64'd0;
                row("event", val[29:0], span, busy);
                stat(1, span, busy);
              end
          end
        end else if (val != 0) begin                       // a frame boundary
          if (waiting) begin
            waiting  = 1'b0;
            wait_acc = wait_acc + (cyc - wait_t0);
            wait_all = wait_all + (cyc - wait_t0);
          end
          span = cyc - last_mark;
          busy = (wait_acc < span) ? span - wait_acc : 64'd0;
          if (have_mark) begin
            row("frame", val, span, busy);
            stat(0, span, busy);
          end else
            row("first", val, span, busy);
          have_mark = 1'b1;
          last_mark = cyc;
          wait_acc  = 0;
        end
        st_pend <= 1'b0;
      end
      // address phase of a store to a marker word (after the data phase
      // above: both can share an edge)
      if (`ARV_CPU_INST.arv_load_store_inst.aph_valid &&
          `ARV_CPU_INST.arv_load_store_inst.data_hwrite_o &&
          ((`ARV_CPU_INST.arv_load_store_inst.data_haddr_o == mark_addr) ||
           (wait_en && (`ARV_CPU_INST.arv_load_store_inst.data_haddr_o == wait_addr)))) begin
        st_pend    <= 1'b1;
        st_is_wait <= wait_en && (`ARV_CPU_INST.arv_load_store_inst.data_haddr_o == wait_addr);
      end
    end

  task summary;
    begin
      if (en) begin
        for (k = 0; k < 2; k = k + 1)
          if (n_k[k] != 0)
            $display("PERF: %0s %0s: %0d, cycles min %0d avg %0d max %0d, busy avg %0d (%0d%%)",
                     test_name, (k == 0) ? "frames" : "events", n_k[k], min_k[k],
                     sum_k[k] / n_k[k], max_k[k], bsy_k[k] / n_k[k],
                     (sum_k[k] != 0) ? (bsy_k[k] * 100 / sum_k[k]) : 0);
        if ((n_k[0] == 0) && (n_k[1] == 0))
          $display("PERF: %0s: no complete frame or event", test_name);
        $fclose(fd);
        en = 1'b0;
      end
    end
  endtask

  // at any $finish (Verilator build); the bench also calls it at its own ends
`ifdef VERILATOR
  final summary;
`endif

endmodule
