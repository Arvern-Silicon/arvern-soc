//----------------------------------------------------------------------------
// Freedoom port: stimulus for the Tang simulation
//
//   The microSD slot holds the Phase 1 IWAD trimmed to the lumps this run
//   reads (sd_card_img.v, the FAT16 image of `make sim-card`). The simulation
//   build plays the first demo as a timedemo (every tic drawn) and reports
//   each presented frame on the TTY ("freedoom: frame"). The firmware's TTY
//   characters are echoed; the first panel frame after each presented frame
//   is saved (frame_log/fb_<n>.hex, 480 x 272 RGB565 -> PNG). Stops at the
//   panel frame after FD_FRAMES presented frames (30, +fd_frames=<n> for
//   another count).
// vscreen: no_input
// defines: -D TIMEOUT_MS=30000
// fb2png: -W 480 -H 272
//----------------------------------------------------------------------------

integer    frame_nr;
reg [255:0] fname;
integer    FD_FRAMES;
initial if (!$value$plusargs("fd_frames=%d", FD_FRAMES)) FD_FRAMES = 30;

// The frame drawn, in VRAM frame B (word 0x4000), when the firmware's wait
// for its copy ends (perf_marks trace_wait 1 -> 0: the GPU idle): "FRAMESUM
// <n> <sum>", a signature of frame n that does not depend on when the panel
// shows it
function [31:0] frame_b_sum;
   input dummy;
   integer    i;
   reg [31:0] s, w;
   begin
      s = 32'h0;
      for (i = 0; i < 16000; i = i + 1) begin
         case (i >> 11)
            0: w = dut.vram_inst.g_bank[8].u_ram.mem[i & 2047];
            1: w = dut.vram_inst.g_bank[9].u_ram.mem[i & 2047];
            2: w = dut.vram_inst.g_bank[10].u_ram.mem[i & 2047];
            3: w = dut.vram_inst.g_bank[11].u_ram.mem[i & 2047];
            4: w = dut.vram_inst.g_bank[12].u_ram.mem[i & 2047];
            5: w = dut.vram_inst.g_bank[13].u_ram.mem[i & 2047];
            6: w = dut.vram_inst.g_bank[14].u_ram.mem[i & 2047];
            default: w = dut.vram_inst.g_bank[15].u_ram.mem[i & 2047];
         endcase
         s = {s[30:0], s[31]} ^ w;
      end
      frame_b_sum = s;
   end
endfunction

// The presented frames the firmware reports
reg [8*80-1:0] tty_line;
integer        tty_n, presented;
reg            fresh;                          // a frame presented since the last save
initial begin tty_line = 0; tty_n = 0; presented = 0; fresh = 1'b0; end
always @(negedge perf.waiting)
   if (presented > 0)
      $display("  FRAMESUM %0d %h", presented, frame_b_sum(0));

always @(posedge dut.clk_sys)
  if (dut.ahb_bus_system_inst.apb_board_io_inst.tty_data_wr[0]) begin
     if (dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0] == 8'h0A) begin
        if (tty_line[8*80-1 -: 8*15] == "freedoom: frame") begin
           presented = presented + 1;
           fresh     = 1'b1;
        end
        tty_line = 0;
        tty_n    = 0;
     end else if (tty_n < 80) begin
        tty_line[8*(79 - tty_n) +: 8] = dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0];
        tty_n = tty_n + 1;
     end
  end

// Bench interface of the card model
wire [3:0] spi_pad = {2'b11, SD_DAT0, SD_CMD};
reg        t_none;
reg  [2:0] t_sel;
reg        sd_dat0_oe;
reg        sd_dat0_v;

assign SD_DAT0 = sd_dat0_oe ? sd_dat0_v : 1'bz;

task dev_drive;
   input [3:0] oe;
   input [3:0] v;
   begin
      sd_dat0_oe = oe[1];
      sd_dat0_v  = v[1];
   end
endtask

`include "../../../software/apps/freedoom/sim/sd_card_img.v"

always @(negedge SD_DAT3) sd_cs_assert;
always @(posedge SD_DAT3) sd_cs_release;
always @(posedge SD_CLK)  sd_sample;
always @(negedge SD_CLK)  sd_launch;

// TTY echo
always @(posedge dut.clk_sys)
  if (dut.ahb_bus_system_inst.apb_board_io_inst.tty_data_wr[0])
    $write("%c", dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0]);

// Panel frames: the first one after each presented frame is saved
always @(panel.frame_done) if ($time > 0)
  begin
     if (fresh)
       begin
          $sformat(fname, "frame_log/fb_%0d.hex", frame_nr);
          $writememh(fname, panel.fb);
          fresh = 1'b0;
       end
     $display("  panel frame %0d at %0t, presented %0d, SD commands %0d", frame_nr, $time, presented, sd_ncmd);
     frame_nr = frame_nr + 1;
     if (presented >= FD_FRAMES) begin
        $display("  PASS: %0d frames of the demo presented", presented);
        stimulus_done = 1;
     end
  end

initial
   begin
      frame_nr = 0; t_none = 1'b0; t_sel = 3'd0; sd_dat0_oe = 1'b0; sd_dat0_v = 1'b1;
      @(posedge SYS_CLK);
      @(posedge dut.hresetn);
      $display("");
      $display(" Freedoom port: the trimmed Phase 1 IWAD on the microSD card model");
      $display("");
   end
