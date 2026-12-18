//----------------------------------------------------------------------------
// Timing constraints: Sipeed Tang Console 138K
//----------------------------------------------------------------------------

// clk_sys: the system PLL's 33.854 MHz output, hclk of the whole design (the
// panel clock LCD_CLK is clk_sys forwarded through an ODDR; the HDMI build's
// pixel and serialiser clocks are added by synthesis.tcl). This is the
// requirement: synthesis.tcl hands the placer a tighter period
// (GOWIN_SYS_PERIOD), and timing_summary.py judges the result against this one.
create_clock -name sys_clk -period 29.538 -waveform {0 14.769} [get_nets {clk_sys}]

// JTAG TCK (DTM_TYPE=0) enters on SDRAM1[4] (J10 pin 4): constrained at
// 25 MHz, asynchronous to sys_clk (the DTM crosses through 2-FF synchronisers
// and a req/ack handshake). For a cJTAG build (DTM_TYPE=3) the same pin
// carries TCKC: use a 266.667 ns period (the escape detector needs
// clk_i >= 8 x f_TCKC).
create_clock -name jtag_tck -period 40.000 -waveform {0 20.000} [get_ports {SDRAM1[4]}]
set_clock_groups -asynchronous -group [get_clocks {jtag_tck}] -group [get_clocks {sys_clk}]

// Buttons, LEDs and the panel: registers at the pads, no cycle requirement
set_false_path -from [get_ports {KEY[*]}]
set_false_path -to   [get_ports {LED[*]}]
set_false_path -to   [get_ports {LCD_*}]

// PMOD0 / PMOD1 (GPIO 0-15): inputs pass the GPIO synchronisers (the Pmod
// I2S2 SDOUT the I2S master's), outputs and output enables are register bits,
// or the I2S master's flops through the GPIO mux (BCLK a few MHz: its edges
// and the data change many cycles apart)
set_false_path -from [get_ports {PMOD0[*]}]
set_false_path -to   [get_ports {PMOD0[*]}]
set_false_path -from [get_ports {PMOD1[*]}]
set_false_path -to   [get_ports {PMOD1[*]}]

// Onboard amplifier: I2S master flops (through the Pmod-select gate) and the
// PA_EN register bit
set_false_path -to   [get_ports {I2S_*}]
set_false_path -to   [get_ports {PA_EN}]

// microSD slot: the SPI controller's SCK, chip select and CMD are flops a few
// pclk cycles apart (SCK at most pclk / 2); CMD and DAT0 in pass its
// synchronisers, sampled RX_DLY cycles after the SCK edge (a board budget, not
// an STA one); the card detect passes the board I/O debouncer
set_false_path -to   [get_ports {SD_*}]
set_false_path -from [get_ports {SD_*}]

// USB-A J15 / J16 D+/D-: inputs pass the hosts' synchronisers, outputs and
// output enables are register bits (1.5 Mb/s, edges on the clk_sys grid)
set_false_path -from [get_ports {USB1_D*}]
set_false_path -to   [get_ports {USB1_D*}]
set_false_path -from [get_ports {USB2_D*}]
set_false_path -to   [get_ports {USB2_D*}]

// SDRAM0 header (the SDRAM module, W9825G6KH-6, CL 2): every output and the DQ capture are
// flops of clk_sys (synthesis.tcl asks for them in the I/O cells).
// SDRAM clock: the system PLL's clk_sdram, clk_sys delayed by SDRAM_CLK_PE + SDRAM_CLK_PE_FINE / 8
// (arvern_fpga.v) VCO periods of 1.231 ns, forwarded through an ODDR to the pin.
// Modelled as clk_sys inverted, a generated clock on its pin, ideal there, so its way out (clock
// tree 3.4-3.5 ns, ODDR, output buffer 2.5 ns; the command pins' I/O registers switch 6.33 ns
// after clk_sys) is a source latency; the real edge comes D = 14.769 - 1.231 x PE ns before the
// modelled one (PE 20: D = -9.846), and the delays below include that shift.
//   Read data: valid tAC (6 ns) after the device's clock edge, held tOH (3 ns) after the next one.
//   Board: 1.5 ns per way at most, 0.8 ns at least, so that this model puts the read edge of
//   RD_LAT = 2 where the board showed it (PE 13 reads right, 14 does not):
//   max 1.5 + 6.0 + 1.5 - D, min 0.8 + 3.0 + 0.8 - D.
//   Command, address, DQM, write data: setup tIS 1.5 ns, hold tIH 0.8 ns at the device's clock edge
//   after their register edge, board 0.3 to 1.0 ns: max 1.5 + 1.0 - 0.3 + D, min -0.8 + 0.3 - 1.0
//   + D. (On the board a write's second beat is lost below PE 9.5 when all 16 DQ lines fall
//   between its beats, which this model does not predict.)
create_generated_clock -name sdram_clk -source [get_nets {clk_sys}] -master_clock sys_clk -divide_by 1 -invert [get_ports {SDRAM_CLK}]
set_clock_latency -source -early 5.900 [get_clocks {sdram_clk}]
set_clock_latency -source -late 6.700 [get_clocks {sdram_clk}]
set_input_delay  -clock sdram_clk -max 18.846 [get_ports {SDRAM_DQ[*]}]
set_input_delay  -clock sdram_clk -min 14.446 [get_ports {SDRAM_DQ[*]}]
set_output_delay -clock sdram_clk -max -7.646 [get_ports {SDRAM_A[*] SDRAM_BA[*] SDRAM_DQM[*] SDRAM_DQ[*] SDRAM_RAS_N SDRAM_CAS_N SDRAM_WE_N}]
set_output_delay -clock sdram_clk -min -11.346 [get_ports {SDRAM_A[*] SDRAM_BA[*] SDRAM_DQM[*] SDRAM_DQ[*] SDRAM_RAS_N SDRAM_CAS_N SDRAM_WE_N}]
// Read capture, RD_LAT = 3: each beat is captured one clk_sys period after the edge that follows
// its launch (the default check). The capture registers sample the pins on every edge; the
// controller uses a sample only on the edge its read tag marks for it (arv_sdram_engine: the
// beat-0 tag in stage 0, beat 1 one cycle later), so a sample taken a period early is never
// used. Setup is checked at the capture edge; hold stays at the edge before it, which is where
// the previous beat is captured in a burst of reads (every edge can hold a beat), so no -hold.
set_multicycle_path -setup 2 -from [get_ports {SDRAM_DQ[*]}]
// SDRAM_CS_N is a constant 0 (arvern_fpga.v: one chip addressed, SDRAM_NR_CS = 1)
set_false_path -to [get_ports {SDRAM_CS_N}]

// Timing report: the 200 worst setup paths to distinct endpoints (timing_wires.py
// ranks the routing on them) and the nets of the largest fanout
report_timing -setup -max_paths 200 -max_common_paths 1
report_high_fanout_nets -max_nets 20
// The SDRAM interface: read data into the capture registers, and the outputs, setup and hold
report_timing -setup -from [get_ports {SDRAM_DQ[*]}] -max_paths 16 -max_common_paths 1
report_timing -hold  -from [get_ports {SDRAM_DQ[*]}] -max_paths 16 -max_common_paths 1
report_timing -setup -to   [get_ports {SDRAM_*}] -max_paths 16 -max_common_paths 1
report_timing -hold  -to   [get_ports {SDRAM_*}] -max_paths 16 -max_common_paths 1
