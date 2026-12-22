MOJO2 2.13 - Voodoo Graphics (SST-1) diagnostics
=================================================

MOJO2 is a DOS repair tool for Voodoo Graphics (Voodoo1) cards such as
the Diamond Monster 3D. It uses 3dfx's own open-source SST-1 init code, so
the card is brought up exactly like mojo and the 3dfx drivers do it.
Then MOJO2 tests every part separately and tells you which chip, lane or
bus to look at.

Run it
------
1. Boot plain DOS (no EMM386, no Windows). HIMEM.SYS is fine.
2. Put MOJO2.EXE in a folder. It needs no other file (since 2.11 the DOS
   extender is built in, DOS4GW.EXE is no longer used).
3. MOJO2          interactive menu
   MOJO2 /AUTO    run everything, write MOJO2.LOG, exit
   MOJO2 /LONG    4 memory passes instead of 2
   MOJO2 /V       verbose, every pattern printed
   MOJO2 /NOBANK  4 MB frame buffer: test with DRAM banking off (games
                  never do this - only to compare)
   The menu header shows FB and TEX memory as 3dfx sizes them (like mojo);
   each menu line shows the log section it runs (2.9b).
4. The last screen is the RESULT page (health per part, failed tests,
   main findings, likely cause). Details are above it in MOJO2.LOG.
5. Already replaced parts? Menu C: tick them (0 = nothing replaced),
   saved in MOJO2.CFG. Or put the line into MOJO2.CFG yourself, e.g.
   REPLACED=fbdram       (also: txdram, fbi, tmu, dac; comma separated)
   MOJO2 then stops blaming them and ranks the remaining suspects.
   Menu C keys 6-9 / F (2.6): joints already redone and what freeze
   spray did:  REWORKED=fbipins,fbdrampins,tmupins,txdrampins
               COLD=nochange   (or: changes)
6. Check section 2 of the log for SST_ variables (2.7). A leftover
   SET SST_TMUMEM_SIZE=2 or SST_FBIMEM_SIZE in AUTOEXEC.BAT replaces the
   memory detection of mojo, MOJO2 and every game. Send back MOJO2.LOG (and M2INIT.LOG = 3dfx init messages).

"Run all tests" takes about a minute. ESC stops the long memory tests.
MOJO2 never freezes on a dead chip: every wait has a timeout, the
pipeline is reset and the test goes on.

What it tests
-------------
 1  PCI          every device on the bus (2.9c), config space, BAR, PCI
                 parity / abort flags before and after all tests. No
                 Voodoo: is PCI access working at all, and does a device
                 answer with an ID 1-2 bits off 121A:0001 (= the Voodoo
                 with a broken AD line, named with finger and FBI pin)?
 2  Init         3dfx sst1InitRegisters (TMU auto-detect skipped), FBI
                 revision, straps, DAC type, 3dfx FB memory sizing.
 3  DAC bus      walking 1/0 through the RAMDAC's address register and
                 pixel read mask (2.6), plus the ICS5342 PLL defaults:
                 D0-D7 between FBI and DAC, both directions. Only bits
                 wrong in both registers count. The ICS5342 always reads
                 its pixel read mask as ff (INFO, normal).
 3b PCI lines  AD2-AD27 written to and read back from an FBI register
                 (fbiInit4 with the memory FIFO off): no DRAM, no TMU.
                 Tells write direction from read direction and names the
                 edge finger of each failing line.
 4  Frame buffer data lines per lane (walking 1/0, each lane gets other
                 bits so shorts between chips show), then a unique value
                 in every pixel of front+back buffer at 800x600 (1.83 MB)
                 normal and inverted. Aliasing is traced back to the x / y
                 bit that has no effect -> address line. Gate analysis:
                 under which condition a failing bit fails (another data
                 bit, the PREVIOUS write, an x/y address bit).
 4b Write path   new in 2.2: the same random data written as 565, 555 and
                 888 pixels (each format puts an AD line on a different
                 memory bit), colour registers sent through the PCI FIFO
                 (1-pixel fills), FBI-drawn colour bands checked against
                 exact values. Error follows the AD line = lost on the way
                 IN (FIFO / LFB path); only in 565/555 = FBI pixel-pair
                 path; stays on one memory bit = memory side.
 4c Read path    new in 2.5 (menu O): every other test reads back with
                 plain 32-bit LFB reads, so a memory bit always returns
                 on the same AD line. 4c writes one frame ONCE, reads it
                 4 times (forward/backward), then through the FBI's read
                 word swap / byte swizzle (lfbMode bits 15/16). Error
                 follows the AD line = read path (data in memory right);
                 stays on the memory bit = memory side. Value changes
                 between reads = made on the read. Value map: every
                 16-bit value once in a failing lane -> stuck, random per
                 read, random per write, or the same values every time,
                 and which other bits decide it.
 4d Whole FB     new in 2.8 (menu F): every cell of the whole frame
                 buffer (1, 2 or 4 MB, 99%): front, back and Z/aux buffer
                 each take a third of the memory and are all written
                 before anything is read back. Errors per 512 KB and per
                 lane; a cell holding another buffer's value = a bank or
                 address line that does not reach those chips. 4 MB
                 boards are tested with DRAM banking on (2.7), like games.
 5  FBI render   fast fill, flat triangles, pixel counters, Gouraud ramp,
                 and the dither table mojo builds before it asks the TMU.
 6  TMU link     Does the TMU answer at all (timeouts, TMU_BUSY, area
                 left untouched)? All-0 / all-1 from the TMU (no texture
                 RAM involved). Then the config readback exactly like
                 mojo, with the raw pixels mojo throws away.
 7  Texture RAM  3dfx sizing, data lines per lane, unique value in every
                 texel of the full 1/2/4 MB, normal and inverted, aliasing
                 -> address bit. Texture drawn at x=0 and x=1: errors
                 moving with the texels = stored wrong; staying on the
                 screen lanes = frame buffer side. With a faulty frame
                 buffer (2.6) texels are judged only through good frame
                 buffer bits. 3dfx says 2 MB: MOJO2 probes above 2 MB
                 anyway (2.7) and tests 4 MB if the upper half answers.
 8  TF bus       full 8 bits per channel from TMU to FBI (colour and
                 alpha), recovered with 3dfx's dither-sum trick. The 16-bit
                 readback of the other tests cannot see the low bits.
 9  Delay sweep  FT (FBI->TMU) and TF (TMU->FBI) clock delays 0-F.
10  Clock sweep  15 steps, 16 to 55 MHz (41/42/44/47 MHz left out: they
                 fail on known-good boards too), with the delays 3dfx uses for THIS
                 chip revision; at every clock the FT and TF delay windows
                 and a retry with the best delays. Tells a speed limit from
                 a delay-table problem and from memory timing (the frame
                 buffer does not use FT/TF delays). After every clock
                 change MOJO2 lets it settle; a failing clock is measured
                 again ('*' = passed on the repeat). Windows need the TMU
                 config AND 512 random texels right; 'margin' = working
                 delay steps around 3dfx's value, 'edge' = none. Only
                 50 MHz (games) and memory errors make it FAIL; other
                 clocks only warn.

HEALTH ESTIMATE (new in 2.2): every part (FBI, TMU, frame buffer DRAMs,
texture DRAMs, the buses on the board, RAMDAC, clocks, the PC) gets a
health percentage with the findings behind it (xN = N times more likely
to be faulty, /N = less). Rule of thumb, not statistics.
A part no test could reach (for example everything behind the PCI bus
when the card is not found) shows "--" / "not tested", not a percentage;
tests that could not run show [ -- ] in the SUMMARY, not FAIL (2.9c).

Bridge detection (new in 1.1)
-----------------------------
For every wrong word MOJO2 checks which OTHER bit of the written word the
wrong bit copied. If one bit always copies the same other bit, the two
lines are bridged (corrosion residue, flux, a cracked via) and MOJO2
says so. If the same pair shows up in frame buffer AND texture memory,
the memories are fine and the CPU->Voodoo data path is the culprit.

Lane interaction + most likely cause (new in 1.3)
-------------------------------------------------
The Voodoo1 frame buffer bus is 64 bit: each DRAM holds one pixel of every
group of four (lane = pixel x mod 4 = one chip). When a bit fails, MOJO2
now checks whether it depends on the data of another lane in the same
64-bit word. "Lane 1 bit 7 wrong 50% when lane 3 bit 7 differs, 0% when
equal" means the two data lines leak into each other - one chip alone
can never do that. Since 1.4 a 2x2 table (wrote 0/1 x other lane 0/1)
shows HOW they interact: "a 1 only fails next to a 0" = the two lines
are shorted together and 0 wins (pulled low); the reverse = 1 wins.
The live monitor (S -> 9) shows this line in real time, so you can see
the moment a reflow or cleaning fixes it.

At the end of every run a MOST LIKELY CAUSE section lists the top
candidates with a rough percentage and a "most likely OK" list (PCI,
RAMDAC, FBI core, TMU, texture memory, healthy chips). The percentages
are rule-of-thumb weights for each error pattern, not repair statistics.

Name the chips: menu C, key W tells MOJO2 which card this is (2.13; line
CARD= in MOJO2.CFG: refboard = 3Dfx reference board 600-0012-04, wiring
traced; monster3d = Diamond Monster 3D, names assumed and marked '?').
Reports then say "U10 I/O7" instead of "lane-1 chip I/O7". For any other
card: scope menu S -> 4 (lane identify) shows which physical chip is lane
0..3; store it with S -> L, or write names into MOJO2.CFG yourself:
FBCHIP=U9,U10,U11,U12 or positions, FBCHIP=1,2,3,4.

Init / memory sizing detail (new in 1.7)
----------------------------------------
Section 2 now also shows:
 - the FBI init registers BEFORE MOJO2 touches the card (what the last
   program or power-on left: "3dfx shutdown state" after mojo/MOJO2/Glide)
 - the graphics clock read back from the ICS5342 PLL (should be 16 MHz
   after 3dfx init; anything else = the DAC PLL write did not take)
 - 3dfx sizing run 5 times like mojo does, with the count of each result
   (a mix of 2 MB and 0 MB = intermittent fault)
 - every pixel the 3dfx sizing writes (4 MB, 2 MB and 1 MB checks), what
   was read back (twice), and the other three pixels of the same 64-bit
   memory word (this pixel = ****). This explains a "0 MB" result: which
   lane and bit made the 3dfx check fail. On a 2 MB card the 4 MB check
   shows "no" - that is normal.
mojo itself ends with the same 3dfx shutdown call as MOJO2, and every 3dfx
init resets all FBI/TMU init registers, so neither program can leave the
card in a state the other cannot recover from. What survives between runs
is only the DAC PLL setting and the DRAM contents.

Memory or PCI write path? (new in 1.8)
--------------------------------------
Runs at the end of test 4 when the frame buffer has errors. The same rows
are written by the CPU with 0 PCI write wait states (3dfx default) and with
1 wait state (what SET SST_SLOWPCIWR=1 does), with constant FFFF, one write
at a time (1.9: a read after every write, so nothing goes back-to-back),
and drawn by the FBI itself (no CPU data on the bus at all): stripes where
all lanes are equal, and (2.0) Gouraud ramps where the four lanes of one
memory word hold different values:
  errors vanish with 1 wait state  -> a PCI AD line is too slow / leaky
                                      (corrosion at the edge finger, trace,
                                      via, FBI pin). DRAMs are fine.
  FBI-drawn data clean, CPU data   -> suspect the CPU write path first
  not
  FBI ramps wrong, stripes clean   -> FBI -> DRAM data lines disturbed
                                      while a word is written
  FBI-drawn data wrong too          -> DRAM or the read path
When a failing bit follows another bit of the same pixel, 1.9 names the two
PCI AD lines and their edge fingers (lanes 1+3 = high half: bit n = AD n+16).
Same bit on lanes 1+3 (or 0+2) = same bit of the odd (even) pixel = one PCI
AD line: two DRAM chips failing the same bit at the same rate is unlikely.
Simulation: MOJO2 /AUTO /SIM:pciwr:23  (AD23 loses 1s at 0 wait states).

How to read the lanes
---------------------
Both memories are 64 bit wide = 4 chips x 16 bit. In the frame buffer
MOJO2 calls each 16-bit slice a lane: pixel column x mod 4. The
classification printed under each table:
  one lane only     -> that DRAM chip or one of its data traces
  lanes 0+2 or 1+3  -> one line of the 32-bit path (PCI AD)
  all four lanes    -> common path (FBI itself)
Texture memory (2.10) is interleaved by texel parity, because the TMU
reads a 2x2 bilinear footprint at once: bank = (s odd) + 2 x (t odd),
one DRAM chip each. Under the texture table:
  one bank only     -> that DRAM chip or one of its data traces
  banks 0+2 / 1+3   -> every texel with s even / odd = the low / high
                       half of the 32-bit CPU write (PCI AD, FBI)
  all four banks    -> common path (FT bus, TF bus, TMU)
Section 7 also looks for SHORTED data pins: a wrong bit that takes the
value of another bit of the same texel (same chip) or of a texel next to
it (other chip). It is checked once more and printed with the DRAM pin
numbers, e.g. "SHORT: U1, I/O12 and I/O13 shorted ... pins 36 and 37".
Which physical chip is lane / bank 0..3: menu C, W for a known card. Else
menu S, "lane identify" (FB) or "TEX bank identify" (texture) - only that
lane's / bank's data pins toggle, find it with the scope - or "TEX bank
level" with a multimeter. MOJO2.CFG: FBCHIP=a,b,c,d (FB lanes 0-3),
TEXCHIP=U1,U2,U3,U4 (texture banks 0-3).

Menu V - test patterns on the monitor
-------------------------------------
Switches the monitor to the Voodoo (640x480 60 Hz):
 1 colour bars   2 one bit per stripe (R4..B0, top only that bit, bottom
 all but that bit: a dead video data line is obvious)   3 ramps
 4 checkerboard / 5555-AAAA   5 grid   6 TMU output next to the same
 picture drawn by the CPU   7 Gouraud triangle.
SPACE/arrows next, 1-7 select, ESC back to the VGA text screen.
New in 1.5 - video interface keys (each restarts the video with 3dfx init).
2.2: video output is always 16 bpp, the M (24 bpp) key was removed.
  I  video clock input delay 0-3   (3dfx default 0)
  O  video clock output delay 0-3  (3dfx default 2 on FBI rev 2)
  F  video filter on/off
  Q  memory FIFO on/off (1.6). Once video runs, the FBI parks queued
     writes in a FIFO inside the frame buffer DRAM. A frame buffer data
     fault then corrupts queued writes too (pixels land in the wrong
     place). If artefacts vanish with Q = OFF, they come from the frame
     buffer fault, not from the video path.
The current setting is shown in the bottom line and logged to MOJO2.LOG.
New in 2.2: every pattern is read back and compared with what was drawn
(bottom right: READBACK OK / n BAD, also in MOJO2.LOG). Clean read-back
but a wrong picture = video output path (FBI video unit, RAMDAC, VIN/VOUT
delays, cable). Wrong read-back = memory or write path.
If some setting gives a clean picture the FBI->DAC timing is marginal;
if none does, a pixel data line, the video clock line or the DAC is bad.
  Graphics clock: always 50 MHz like games (2.9, shown in the bottom
     line). Up to 2.8 menu V opened BEFORE
     the tests ran at a wrong clock and wrong FT/TF delays (3dfx video
     init needs the TMU config, which only section 6 read), or at 16 MHz
     on a second start: narrow stripes of stale pixels at fixed columns,
     READBACK OK, slow texture writes. A MOJO2 bug, not the card. 2.9
     reads the TMU config first and runs at 50 MHz like games.

Menu S - scope / logic analyser
-------------------------------
TMU render loop, texture write loop, frame buffer loop, FB / TEX lane
identify, clock idle (measure TMU pin 186), set clock 16 or 50 MHz.
New in 2.13:
 B  TEX bank level: which texture DRAM is bank 0-3, with a multimeter (DC
    volts) on the running card. All texels of one bank are 1, the others 0,
    and the TMU reads them without a pause: the data pins of that chip read
    clearly higher. Probe pin 3, 4, 8 or 9 (their neighbours are data pins
    of the same level), never pin 1, 6 or 20 (+5 V). Keys 0-3 change the
    bank while the probe stays where it is.
New in 1.2:
 9  LIVE frame buffer error monitor. Writes and reads both buffers with
    random data, forever, and counts errors per buffer, pixel parity and
    bit. Beeps when a sweep has errors. Use it with freeze spray, hot air
    or a wooden stick: the moment the count changes you found the spot.
 0  Single-bit toggle. Only one data bit (of one buffer, even or odd
    pixels) toggles, everything else stays 0. Scope that DQ pin on the
    FBI and on every frame buffer DRAM: the pin that does not follow is
    the broken joint.
The frame buffer test now also prints an error map (front/back buffer,
even/odd pixels, 40-row bands): errors in ONE buffer and ONE parity mean
one DRAM chip or one of its pins, not the shared bus.

Fault simulation (to see what a fault looks like)
-------------------------------------------------
MOJO2 /AUTO /SIM:name[:a[:b]]   - results are then NOT real:
  tmudead            TMU never delivers pixels
  tfbit:<bit>        TMU output bit stuck 0 (565 bit number)
  ftbit:<bit>        32-bit FT data line stuck 0 on texture writes
  texlane:<b>:<bit>  texture DRAM bank b, bit stuck 1
  texshort:<b>:<i>:<j>  texture DRAM bank b, I/O i and I/O j shorted (1 wins)
  texaddr:<17-20>    texture address bit stuck 0
  fblane:<l>:<bit>   frame buffer lane l, bit stuck 0
  fbaddr:<ybit>      frame buffer row address bit stuck 0
  cfgnoise           noisy TMU->FBI readback (mojo shows 0xdead)
  bridge:<a>:<b>     written bit a copies bit b half the time (leaky bridge)
  fbstuck:<bit>      front buffer, odd pixels, that bit reads 1
  lanebridge:<a>:<c>:<bit>  FB lanes a and c leak into each other on that bit
  pciwr:<ad>         PCI AD line loses 1s on writes at 0 wait states
  fbiwr:<a>:<b>:<m>  inside the FBI: AD a copies AD b (register test clean);
                     m 0 = LFB + texture, 1 = 16-bit pixels + texture only,
                     2 = everything through the PCI FIFO
  dqleak:<mask>:<a>:<b>  DRAM side: on lanes in mask, bit a copies bit b

About mojo's "TMU Revision 0xdead / Number TMUs 57005"
------------------------------------------------------
0xdead (= 57005) is not read from the chip. It is the value 3dfx's code
puts into the info structure before asking. It stays there when either
  a) the FBI dither table is not unique (FBI side, no TMU involved), or
  b) the pixels the TMU sends for its config word do not decode.
Texture memory is only tested after that step, so mojo never gets to it.
MOJO2 sections 5, 6 and 8 tell a) and b) apart.

Build
-----
Open Watcom 2, wcc386 -bt=dos, wlink system dos32a. Source code:
https://github.com/BitsUndBolts/3dfx_mojo2
src/ is MOJO2 itself, sst1/ + inc/ are 3dfx's SST-1 init code + fxpci.
THIRD_PARTY.md there lists what was changed in 3dfx's code.

Developed on real cards (a corroded Monster 3D, a miroHiScore 3D, an 8 MB
card and others) and in DOSBox-X's emulated Voodoo1.

Licence
-------
MOJO2: MIT License. The 3dfx part: 3DFX GLIDE Source Code General Public
License. All texts are in LICENSE.TXT.
This product uses DOS/32 Advanced DOS Extender technology.
Not affiliated with or endorsed by 3dfx Interactive, NVIDIA or any card
maker.

NETLIST.TXT lists every connection on a Voodoo1 (FBI, TMU, RAMDAC, DRAMs,
video switch, PCI edge) as plain text; the interactive board view is
docs/voodoo1-boardview.html in the git repo.

For AI assistants: AIGUIDE.TXT is a compact guide for an AI agent (e.g.
Claude on the DOS machine) that runs MOJO2, reads the logs and walks a
human through the measurements. README.MD is the GitHub page.
