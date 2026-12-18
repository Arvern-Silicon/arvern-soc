//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          Module:    boot_loader
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// File Name          : boot_loader.v
// Module Description : arvern FPGA test stimulus for the boot loader
//                      (software/apps/boot_loader).
//
//   The microSD slot holds the boot menu's test card with the menu's image
//   at the root as /MENU.NEW, no /MENU.BIN (the app's Makefile). The SDRAM
//   starts empty. The loader shows 0x10 at the start, 0x11 when it starts
//   the menu found in the SDRAM, 0x12 while it reads /MENU.BIN, 0x30 | an
//   error code; the menu shows 0x80 | its selection. The stimulus plays the
//   debugger's part of the SD link (its mailbox written and read in the
//   SDRAM model, as tools/sdlink.py does over the J-Link) and checks:
//     0) with the slot empty at reset the loader reports no card (error 1)
//        and serves the SD link;
//     1) the card inserted, it reports no MENU.BIN (error 2);
//     2) over the SD link, /MENU.NEW renamed /MENU.BIN; at the session's
//        end the loader reads it and starts the menu, which lists the
//        card's programs;
//     3) a reset: the menu, still in the SDRAM, starts again without a
//        card access by the loader;
//     4) a word of the menu image in the SDRAM changed, a reset: the
//        loader reads /MENU.BIN again and the menu starts, its image
//        restored.
// vscreen: no_input   (the stimulus drives KEY)
// defines: -D TIMEOUT_MS=1500
//----------------------------------------------------------------------------

`define SD_IMAGE "../../../software/apps/boot_loader/sim/sd_image.mem"

integer    ierrors, cnt, k;

wire [7:0] led = LED;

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

`include "../src/sd_card_img.v"

always @(negedge SD_DAT3) sd_cs_assert;
always @(posedge SD_DAT3) sd_cs_release;
always @(posedge SD_CLK)  sd_sample;
always @(negedge SD_CLK)  sd_launch;

// The card out or in, between two selections of the card
task card;
   input in;
   begin
      wait (SD_DAT3 === 1'b1);
      if (!in) sd_reset_card;
      t_none = !in;
   end
endtask

// The card selections and the loader's LED values since the last reset
integer    cs_n;
reg        seen_11, seen_12;
always @(negedge SD_DAT3) cs_n = cs_n + 1;
always @(led) begin
   if (led === 8'h11) seen_11 = 1'b1;
   if (led === 8'h12) seen_12 = 1'b1;
end

// TTY echo
always @(posedge dut.clk_sys)
  if (dut.ahb_bus_system_inst.apb_board_io_inst.tty_data_wr[0])
    $write("%c", dut.ahb_bus_system_inst.apb_board_io_inst.pwdata_i[7:0]);

task wait_us;
   input integer n;
   begin
      repeat (n * 33) @(posedge dut.clk_sys);
   end
endtask

// Wait for an LED value, at most ms milliseconds
task wait_led;
   input   [7:0] v;
   input integer ms;
   input [8*48:1] what;
   begin
      for (k = 0; (k < ms * 10) && (led !== v); k = k + 1)
         wait_us(100);
      if (led !== v) begin
         $display("  FAIL: %0s: LED 0x%02x (0x%02x expected)", what, led, v);
         ierrors = ierrors + 1;
      end else
         $display("  ok:   %0s (LED 0x%02x)", what, v);
   end
endtask

// KEY[0]: the board reset (the SDRAM keeps its contents)
task board_reset;
   begin
      cs_n = 0; seen_11 = 1'b0; seen_12 = 1'b0;
      KEY[0] = 1'b0;
      wait_us(5);
      KEY[0] = 1'b1;
      @(posedge dut.hresetn);
   end
endtask

// The SDRAM model (sdram0, one chip, 16 bits): a 32-bit word at a byte
// address of the SDRAM or its uncached alias, as bin/sdram_image.py lays
// out the array ({bank, row, column}, the low half first)
function [23:0] sd_idx;
   input [31:0] a;
   reg   [31:0] w;
   begin
      w      = (a & 32'h01FFFFFF) >> 2;
      sd_idx = (((w >> 21) & 32'h3) << 22) | (((w >> 8) & 32'h1FFF) << 9) | ((w & 32'hFF) << 1);
   end
endfunction

task sdram_wr32;
   input [31:0] a;
   input [31:0] d;
   begin
      sdram0.mem[sd_idx(a)]      = d[15:0];
      sdram0.mem[sd_idx(a) + 1]  = d[31:16];
   end
endtask

function [31:0] sdram_rd32;
   input [31:0] a;
   begin
      sdram_rd32 = {sdram0.mem[sd_idx(a) + 1], sdram0.mem[sd_idx(a)]};
   end
endfunction

// The SD link's mailbox (software/lib/sdlink/sdlink_srv.h)
localparam BOX = 32'h51FFFE00;
localparam W_MAGIC = 0, W_SEQ = 16, W_DONE = 20, W_CMD = 24, W_STATUS = 28, P_PATH = 64, P_PATH2 = 184;
localparam L_HELLO = 1, L_RENAME = 7, L_BYE = 10;

// A path of 9 characters ("/MENU.NEW") at a byte offset of the mailbox:
// three little-endian words, the first character at the lowest address,
// then the terminating zeros
task path_wr;
   input [31:0]   off;
   input [8*9:1]  s;
   reg   [8*12:1] p;
   begin
      p = {s, 24'h000000};
      sdram_wr32(BOX + off,      {p[72:65], p[80:73], p[88:81], p[96:89]});
      sdram_wr32(BOX + off + 4,  {p[40:33], p[48:41], p[56:49], p[64:57]});
      sdram_wr32(BOX + off + 8,  {p[8:1],   p[16:9],  p[24:17], p[32:25]});
   end
endtask

reg [31:0] lk_seq, lk_status;

// One command: posted (arguments, then seq), its answer awaited (done)
task link;
   input [31:0] cmd;
   input [8*8:1] what;
   begin
      lk_seq = sdram_rd32(BOX + W_DONE) + 1;
      sdram_wr32(BOX + W_CMD, cmd);
      sdram_wr32(BOX + W_SEQ, lk_seq);
      for (k = 0; (k < 2000) && (sdram_rd32(BOX + W_DONE) !== lk_seq); k = k + 1)
         wait_us(10);
      lk_status = sdram_rd32(BOX + W_STATUS);
      if (sdram_rd32(BOX + W_DONE) !== lk_seq || lk_status !== 0) begin
         $display("  FAIL: SD link %0s: done 0x%08x (0x%08x expected), status %0d", what,
                  sdram_rd32(BOX + W_DONE), lk_seq, lk_status);
         ierrors = ierrors + 1;
      end else
         $display("  ok:   SD link %0s", what);
   end
endtask

reg [31:0] img_size, img_addr, img_word;

initial
   begin
      ierrors = 0; cs_n = 0; seen_11 = 1'b0; seen_12 = 1'b0;
      t_none = 1'b1; t_sel = 3'd0; sd_dat0_oe = 1'b0; sd_dat0_v = 1'b1;
      @(posedge SYS_CLK);
      @(posedge dut.hresetn);
      sdram_wr32(BOX + W_SEQ, 0);         // the mailbox defined before the loader serves it
      sdram_wr32(BOX + W_DONE, 0);

      $display("");
      $display(" ====================================================================");
      $display("|        arvern FPGA BOOT LOADER TEST (the menu from the SD card)    |");
      $display(" ====================================================================");
      $display("");

      // 0) No card, no menu in the SDRAM
      cnt = ierrors;
      wait_led(8'h31, 100, "no card at reset (error 1)");
      if (sdram_rd32(BOX + W_MAGIC) !== 32'h4B4C4453) begin
         $display("  FAIL: the SD link is not served (magic 0x%08x)", sdram_rd32(BOX + W_MAGIC));
         ierrors = ierrors + 1;
      end
      if (ierrors == cnt) $display("  PASS: an empty slot is reported, the SD link served");

      // 1) The card inserted: no /MENU.BIN on it
      cnt = ierrors;
      card(1'b1);
      wait_led(8'h32, 100, "card inserted: no MENU.BIN (error 2)");
      if (ierrors == cnt) $display("  PASS: a card without a menu is reported");

      // 2) /MENU.NEW renamed /MENU.BIN over the SD link: the menu starts
      cnt = ierrors;
      link(L_HELLO, "HELLO");
      path_wr(P_PATH, "/MENU.NEW");
      path_wr(P_PATH2, "/MENU.BIN");
      link(L_RENAME, "RENAME");
      seen_12 = 1'b0;
      link(L_BYE, "BYE");
      wait_led(8'h80, 300, "the menu loaded, APPA selected");
      if (!seen_12) begin $display("  FAIL: MENU.BIN was not read (no LED 0x12)"); ierrors = ierrors + 1; end
      if (ierrors == cnt) $display("  PASS: a menu put on the card over the SD link starts");

      // 3) A reset: the menu from the SDRAM, the card untouched
      cnt = ierrors;
      board_reset;
      wait_led(8'h80, 300, "after a reset: the menu, APPA selected");
      if (!seen_11 || seen_12) begin
         $display("  FAIL: the menu in the SDRAM not started as it was (LED 0x11 %0d, 0x12 %0d)", seen_11, seen_12);
         ierrors = ierrors + 1;
      end
      if (ierrors == cnt) $display("  PASS: the menu in the SDRAM starts again");

      // 4) The image changed in the SDRAM (its last word, the .data load
      //    image: only read by the menu's startup), a reset: read again
      cnt = ierrors;
      img_size = sdram_rd32(32'h41F00004);
      img_addr = 32'h41F00000 + img_size - 4;
      img_word = sdram_rd32(img_addr);
      sdram_wr32(img_addr, ~img_word);
      board_reset;
      wait_led(8'h80, 300, "a changed image: the menu again, APPA selected");
      if (seen_11 || !seen_12) begin
         $display("  FAIL: the changed image not read again (LED 0x11 %0d, 0x12 %0d)", seen_11, seen_12);
         ierrors = ierrors + 1;
      end
      if (sdram_rd32(img_addr) !== img_word) begin
         $display("  FAIL: the image word at 0x%08x is 0x%08x (0x%08x expected)", img_addr,
                  sdram_rd32(img_addr), img_word);
         ierrors = ierrors + 1;
      end
      if (ierrors == cnt) $display("  PASS: a damaged menu in the SDRAM is read again from the card");

      $display("");
      if (ierrors == 0)
         $display("|                 BOOT LOADER TEST PASSED                |");
      else
         $display("|            BOOT LOADER TEST FAILED (%0d error(s))      |", ierrors);
      $display("");

      error = error + ierrors;
      stimulus_done = 1;
   end
