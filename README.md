<p align="center"><img src="img/MOJO2.png" alt="MOJO2" width="420"></p>

# MOJO2 — Voodoo Graphics (SST-1) diagnostics for DOS

MOJO2 is a DOS repair tool for **3dfx Voodoo Graphics (Voodoo1 / SST-1)** cards
such as the Diamond Monster 3D, Orchid Righteous 3D or Canopus Pure3D.

3dfx's own `mojo` only prints a short info screen. When something is wrong it
usually shows `TMU Revision 0xdead` / `Number TMUs 57005` and leaves you guessing.
MOJO2 brings the card up with **3dfx's own initialisation code** and then tests
each part on its own: PCI interface, RAMDAC, frame buffer memory, FBI, TMU,
texture memory, the buses between the chips and the clocks. At the end it says
which chip, memory lane, bit or PCI line to look at, and why, and gives every
part a **health estimate**:

```
== HEALTH ESTIMATE  (per part, from all findings) ========================
  FBI 16%   TMU 99%   FB DRAM 99%   TEX DRAM 98%   board 91%   RAMDAC 98%

  FBI chip (500-0003)                      [##........]  16%  SUSPECT
      x5.0  error follows the AD line in every pixel format
      x3.0  same bit pair interferes on 2+ DRAM chips: cause upstream
  PCI fingers + traces to the FBI          [##########]  96%  probably OK
      /2.9  AD2-AD27 carry data both ways (3b register test)
```

(Simulated FBI-internal fault, `/SIM:fbiwr:23:19:0`.)

> Status: works on real hardware and in DOSBox-X's emulated Voodoo1. It has
> been developed while repairing one corroded Monster 3D, so expect rough
> edges. The percentages are rule-of-thumb weights, not repair statistics.

---

## Quick start

1. Boot **plain DOS** (MS-DOS 6.22, 7.x or FreeDOS). `HIMEM.SYS` is fine. No
   EMM386, no Windows.
2. Download the current MOJO2 zip from the
   [Releases page](https://github.com/BitsUndBolts/3dfx_mojo2/releases) and
   unpack it into a folder on the DOS PC. `MOJO2.EXE` runs on its own: the DOS
   extender is built in.
3. Run:

| Command | What it does |
|---|---|
| `MOJO2` | Interactive menu |
| `MOJO2 /AUTO` | Runs every test, writes `MOJO2.LOG`, exits (about a minute) |
| `MOJO2 /AUTO /LONG` | Same, with 4 memory passes instead of 2 |
| `MOJO2 /V` | Verbose: every pattern printed |
| `MOJO2 /AUTO /SIM:fblane:1:7` | Simulates a fault, so you can see what MOJO2 reports for it |

4. Read the **RESULT** page at the very end (it fits on one DOS screen: health
   per part, failed tests, the main findings, the most likely cause). The full
   **HEALTH ESTIMATE**, **DIAGNOSIS** and **MOST LIKELY CAUSE** are just above it
   in `MOJO2.LOG`. `M2INIT.LOG` has 3dfx's own init messages.

MOJO2 never hangs on a dead chip. Every wait has a timeout, after which the
pipeline is reset and the run goes on. ESC stops the long memory tests.

The menu header shows what 3dfx's own sizing found at start-up (frame buffer
and texture memory, like mojo), and every menu line shows the log section it
runs (3, 3b, 4 ... 10), so a single test and the full run line up. Since 2.9b a
test started on its own from the menu gives the same result as in "Run all",
also on 4 MB frame buffers (DRAM banking is restored after every 3dfx init).

---

## How a Voodoo1 is built (and why that matters for repair)

```mermaid
flowchart LR
    CPU[PCI bus<br/>AD0-AD31] -->|32-bit writes / reads| FBI
    subgraph Card
      FBI[FBI 500-0003<br/>frame buffer interface] <-->|64-bit DQ bus| FBRAM[4x 256Kx16 EDO DRAM<br/>2 MB frame buffer]
      FBI <-->|D0-D7, RD/WR| DAC[RAMDAC<br/>ICS5342 / ATT / TI]
      DAC -->|graphics + video clock PLL| FBI
      FBI -->|FT bus: commands, texels| TMU[TMU 500-0004<br/>texture unit]
      TMU -->|TF bus: textured pixels| FBI
      TMU <-->|64-bit bus| TXRAM[4x DRAM<br/>1-4 MB texture memory]
      DAC --> VGA[VGA out<br/>+ pass-through relay]
    end
```

- The **FBI** talks to the PCI bus. It holds the frame buffer, draws triangles
  and fills, and drives the RAMDAC.
- The **TMU** has its own memory. It receives commands and texels from the FBI
  (FT bus) and sends textured pixels back (TF bus). It never talks to PCI
  directly.
- The **RAMDAC** turns pixels into VGA. On ICS5342 boards it also generates the
  FBI/TMU graphics clock (16 MHz during init, 50 MHz in games).
- Both memories are **64 bits wide = 4 chips x 16 bits**. In the frame buffer
  MOJO2 calls each 16-bit slice a **lane**: lane = pixel column `x mod 4`, one
  DRAM chip each.
- Texture memory is split differently (2.10): the TMU reads the four texels of a
  bilinear 2x2 footprint in one cycle, so it is **interleaved by texel parity**.
  MOJO2 calls each chip a **bank**: bank = `(s odd) + 2 x (t odd)`, so bank 0
  holds every texel with s even and t even. (Up to 2.9c MOJO2 assumed
  `s mod 4` for texture too; a single shorted chip then looked like two "lanes"
  and was blamed on the FT bus.)
- The CPU writes **32 bits = two 16-bit pixels** per PCI write. Lanes 0+2 travel
  in the low half (AD0-15), lanes 1+3 in the high half (AD16-31). So **bit n of
  lanes 1+3 = PCI AD(n+16)**. The same bit failing on lanes 1 and 3 can be one PCI
  line, or two DRAM chips with the same problem, and MOJO2 has tests to tell
  these apart.

### Why mojo says `0xdead`

`0xdead` (= 57005) is **not read from the card**. It is the placeholder that
3dfx's `sst1InitGetTmuInfo()` puts into the info structure before asking. It
stays there when either:

1. the **FBI dither table** that 3dfx builds first is not unique. That is an
   FBI-side problem, often a frame buffer bit. No TMU fault is needed for this.
2. the pixels the **TMU sends for its config word** do not decode.

mojo never gets as far as testing texture memory. MOJO2 sections 5, 6 and 8
tell case 1 from case 2.

---

## What MOJO2 tests

| # | Test | What it proves |
|---|---|---|
| 1 | PCI | Card found, config space, BAR, PCI parity/abort flags before and after. Every device on the bus is listed (2.9c): if nothing answers, MOJO2 cannot reach PCI config space; a device answering 1-2 bits off `121A:0001` is the Voodoo with a broken AD line (finger and FBI pin named). If the card is not found, every other test shows `[ -- ]` and the parts behind it "not tested" |
| 2 | Init | 3dfx `sst1InitRegisters`, FBI revision, DAC type, **graphics clock read back from the DAC PLL**, 3dfx memory sizing (5 tries like mojo, every check pixel shown) |
| 3 | DAC bus | Walking 1/0 through two RAMDAC registers (address + pixel read mask) and, on ICS5342, its PLL defaults: D0-D7 between FBI and DAC. Only bits wrong in both registers count as a line fault; one odd register (seen once on the Monster 3D) gives a [WARN], not a FAIL |
| 3b | PCI lines | AD2-AD27 written to and read back from an FBI register (no memory, no TMU) |
| 4 | Frame buffer | Data lines per lane, a unique value in every pixel of front and back buffer (aliasing → address line), an error map, lane interaction, **gate analysis**, and **"memory or PCI write path?"** |
| 4b | Write path map | The same random data written as 565, 555 and 888 pixels, colour registers sent through the PCI FIFO, and FBI-drawn colour bands checked against exact values: **where** CPU data gets corrupted |
| 4c | Read path | One random frame written once, read 4 times and read again through the FBI's own word swap / byte swizzle, then every 16-bit value once in a failing lane: **stored wrong or read back wrong**, and is it random or decided by the data? |
| 4d | Whole frame buffer | Every cell of **all** the frame buffer memory (1, 2 or 4 MB): front, back and Z/aux buffer each take a third of the memory and are all written before anything is read back, so a missing or unselected bank shows as aliasing. Errors per 512 KB of address and per lane (2.8) |
| 5 | FBI render | Fast fill, flat triangles, Gouraud ramp, the dither table mojo builds |
| 6 | TMU link | Does the TMU answer? All-0 / all-1 constants (TF bus, no texture RAM), config readback exactly like mojo |
| 7 | Texture RAM | 3dfx sizing, data lines per DRAM bank, unique value in every texel, texture drawn shifted by one pixel (texel side or frame buffer side?). With a faulty frame buffer (2.6): every block is drawn at x=0 **and** x=1 and judged only on frame buffer bits that work, so texture memory is still verified completely. **Shorted data pins (2.10):** every wrong bit is compared with the other bits of its own texel (same chip) and of the other three texels of its 2x2 footprint (the other chips); a pair that explains 98 % of the errors is rewritten once to see how it reads (1 wins, 0 wins, one copies the other) and is reported with the DRAM pin numbers |
| 8 | TF bus | Full 8 bits per channel from TMU to FBI, recovered with 3dfx's dither-sum trick |
| 9 | Delay sweep | FT and TF clock delays 0-F |
| 10 | Clock sweep | 16-36 MHz (reference), 50 MHz (games) and 52/55 MHz (headroom) with 3dfx's delays **for this chip revision**; at each clock the FT and TF delay windows and a retry with the best delays: speed limit, delay table or memory timing? |

### The tricks behind the tests

- **Bridge detection.** For every wrong word MOJO2 checks which *other* bit of
  the written word the wrong bit copied. "Bit 23 copies bit 19" every time means
  two lines leak into each other.
- **Lane interaction.** For a failing bit, MOJO2 builds a 2×2 table: written
  0/1 against another bit being 0/1, across all 64 bits of the memory word. "A 1
  only fails next to a 0" means the two lines are shorted and 0 wins. Data stored
  in one chip cannot depend on another chip, so a dependence on another lane is
  always a wiring problem.
- **Error map.** Errors in one buffer and one pixel parity only point to one DRAM
  chip or pin, not the shared bus.
- **Memory or write path?** (section 4, end) The same rows are written:
  - by the CPU with 0 and with 1 PCI write wait state (what
    `SET SST_SLOWPCIWR=1` does)
  - by the CPU with constant `FFFF`
  - by the CPU one write at a time (a read after every write, so nothing goes
    back to back)
  - by the **FBI itself**: stripes where all lanes are equal, and Gouraud ramps
    where the four lanes of a memory word differ

  Reading the result:
  - Errors vanish with a wait state → a slow PCI line.
  - CPU data fails, FBI data is clean → the CPU write path.
  - FBI ramps fail but stripes don't → the FBI→DRAM data lines are disturbed
    while a word is written.
  Since 2.2 the stripes are drawn twice (the second time inverted), so every lane
  holds 1s once; before, a stuck-0 bit on lanes 2 and 3 stayed hidden here.
- **Gate analysis** (section 4). For each failing bit, only the writes where it
  *can* fail are kept, and MOJO2 looks for the condition that changes its error
  rate most: another data bit of the memory word, a bit of the *previous* CPU
  write, or an address bit (x, y, buffer). A third data line points at where the
  lines meet; the previous write points at charge left on a bus line; an address
  bit points at a DRAM address line or region.
- **Write path map** (section 4b). In 565 each PCI AD line lands on the same bit
  in memory; in 555 red and green land one bit higher; in 888 one pixel uses the
  whole 32-bit word. So:
  - error follows the **AD line** in every format → lost on the way in. If colour
    registers sent through the PCI FIFO fail too, it is the FBI's FIFO / input
    path; otherwise its LFB/texture path. When the 3b register test passes on the
    same line, the copper between slot and FBI carries it fine.
  - error only in **565/555**, not in 888 → the FBI's 16-bit pixel-pair path.
  - error stays on the **same memory bit** → memory side; FBI-drawn bands failing
    on the same lanes → DRAM data bus (pins, traces, chip).
- **Read path** (section 4c, new in 2.5). Every other test reads back the same
  way (32-bit LFB reads, 565), so bit 7 of lanes 1 and 3 *always* returns on
  AD23. 4b varies the way in; 4c varies the way out. The FBI can swap words or
  bytes on LFB reads (`lfbMode` bits 15 and 16), which brings the same memory bit
  back on another AD line:
  - error **follows the AD line** → the data in memory is right, it goes wrong
    on the read: the FBI's LFB read path (3b passes on that line) or the PCI
    line itself (3b fails too). Every "memory side" finding of sections 4/4b/5/7
    read its data through that path.
  - error **stays on the memory bit** → memory side, confirmed.
  The same frame is also read 4 times (forward and backward): a wrong value
  that changes between reads is made on the read; one that is the same every
  time is stored wrong or misread the same way every time.
- **Value map** (section 4c). Every 16-bit value goes once into a failing lane,
  the frame is read twice, written again with the other lanes random, and once
  more as before. The answer to "stuck high, stuck low or random?": stuck (every
  1 reads 0), random per read, random per write, or **deterministic** (the same
  values fail every time). For each other bit of the pixel MOJO2 measures how
  often flipping it changes the result: a partner bit with a 100 % say and
  nothing else = a hard short; a partner plus many bits with a small say each
  ("worse when many are 1") = a marginal level, for example a weak driver or a
  leak plus supply/ground bounce.
- **Texture shift test** (section 7). The texture is drawn at x = 0 and x = 1.
  Errors that move with the texture were stored wrong (texture write path,
  texture DRAM); errors that stay on the same screen lanes come from the frame
  buffer.
- **Clock sweep with delay windows** (section 10). After every clock change
  MOJO2 waits, resets the pipeline and does a throw-away TMU read; a clock that
  fails is measured once more (marked `*` when the repeat passed). Since 2.3 the
  window at each clock counts a delay as working only if the TMU config reads
  back **and** 512 random texels come back right (texture data needs more margin
  than the near-constant config pixels), and the `margin` column says how many
  working steps lie around 3dfx's value (`edge` = it is the last one that
  works). Only **50 MHz** (what games use) and memory errors decide PASS/FAIL;
  52 and 55 MHz show overclocking headroom and only warn.
  The sweep tests 16, 25, 30, 33, 36, 50, 52 and 55 MHz. Clocks between 38 and
  49 MHz are left out: on every card logged so far (two Monster 3D, one of
  them known good, a miro HiScore 3D and a third good card) some of them failed
  with every texel wrong at every FT/TF delay while the TMU config still read
  back - in narrow bands (45 MHz fine, 46 failing), with a different set of
  clocks per card and run, and one run of the same card passed them all.
  Making the same clock with another PLL M/N pair (same frequency, other
  divider) failed the same way, so it is the frequency, not 3dfx's PLL values.
  No game uses these clocks and the rows only gave false alarms (logs in
  `samples/clocksweep/`).
  The texels for the FT window are uploaded at 3dfx's own FT delay and only
  rendered at the delay under test: a texture download over an FT delay that
  does not work hung the PCI bus and froze the PC.
  Timeouts at the edges of the delay windows are expected and counted separately.
  FT/TF delays only matter for
  the FBI↔TMU link; the frame buffer does not use them. A clock that fails with
  3dfx's delay but works with another one, or a failing clock below a passing one,
  is a delay problem, not a speed limit. Frame buffer errors at a clock = memory
  timing.
- **Health estimate.** Each part starts with a prior chance of being the faulty
  one; every finding multiplies its odds by a factor (×N more likely, /N less).
  The rules are one line each in `src/health.c`
  (`ev(part, factor, "reason")`), so new tests and experience from repaired cards
  can be added easily. They are judgement, not statistics.
- **Dither-sum decoding.** The 16-bit readback cannot show the low bits of a
  colour. Like 3dfx's own detection, MOJO2 renders a dithered 4×4 block and
  decodes its sum back to 8 bits per channel.
- **Timeouts everywhere.** 3dfx's idle loops got a guard counter, so a dead chip
  produces a message instead of a frozen PC.

---

## How to debug a Voodoo1, step by step

1. **Run `MOJO2 /AUTO` three times** and compare the logs. Stable numbers mean a
   solid fault. If the numbers or the verdict keep changing, it's a marginal joint
   or a leak, and heat or pressure will move it.
2. **Read the summary.** Start with the first section that fails. Later
   sections often fail *because of* an earlier one: texture errors read back
   through a bad frame buffer, or `0xdead` caused by the dither table.
3. **Check the health estimate, then sections 4b and 4c.** If the parts with
   the lowest health include the FBI and 4b says the bit is lost inside the FBI
   (or 4c says it goes wrong on the read) while the 3b register test passes,
   measuring traces will not find it. Try another PC once, then plan an FBI
   swap.
4. **Use the diagnosis to pick a part, a lane and a bit.** Then map lanes to
   physical chips: scope menu `S → 4` (lane identify) toggles only one lane's
   data pins. Store the result with `S → L`, so later reports say "chip 2 I/O7"
   instead of "lane 1".
5. **Measure with the card out:**
   - resistance and diode readings of the failing net
   - the same reading on a healthy twin (the same bit on another lane), for
     comparison
   - resistance between nets that MOJO2 says interact
6. **Scope it with the card running.** `S → 0` toggles a single data bit. `S → 9`
   is a live error monitor that beeps on errors: use it with freeze spray, hot
   air or a wooden stick. The moment the count changes, you have found the spot.
   Probe the DRAM pins rather than the FBI. The SOJ legs are much easier to reach.
7. **Fix, then rerun.** Clean (IPA, brush), reflow and repeat. The live monitor
   shows the exact moment a repair works.

### Board view: which pin to probe

[`docs/voodoo1-boardview.html`](docs/voodoo1-boardview.html) is an interactive
board view of a Voodoo1. Open it in a browser. It comes up in the layout of the 3Dfx
reference board (600-0012-04); a button switches to the Diamond Monster 3D. It shows
every pin of the FBI, TMU, RAMDAC, all eight DRAMs, the video switch and both sides of
the PCI edge, with pin names when you zoom in. Hover a pin to light up its net, draw
lines to every connected pin and list them; click it to keep it selected and read the
notes from the schematics and the easiest probe point; click the net name to see the
whole net. You can search for `FBI 53`, `U9 2`, `AD23`, `B27`, `GRX_CLK` or a
MOJO2 result like `lane 1 bit 7`. A cross-check section lists where the source
documents agree and disagree.

`dist/NETLIST.TXT` is the same netlist as plain text, for the DOS machine, with the
chip numbers of the reference board and a table of the Monster 3D's.

On the reference board all 128 memory data lines were traced on a real card: every line
is wired straight, U9-U12 are frame buffer lanes 0-3 and U1-U4 the four texture chips.
See [`docs/WIRING.md`](docs/WIRING.md). On the Monster 3D it is still a guess which
memory chip carries which lane or bank; those names carry a `?`.

**Tell MOJO2 which card you have:** menu `C`, key `W` (stored in `MOJO2.CFG` as
`CARD=refboard` or `CARD=monster3d`). The reports then name the chip, for example
"U1, I/O12 and I/O13 shorted". Without it they say "lane-1 chip" or "bank-0 chip",
because the same number can be a different chip on another card.

### Picture problems: menu V

Menu V switches the monitor to the Voodoo (640×480 60 Hz) and shows test
patterns: colour bars, one bit per stripe, ramps, a checkerboard, a grid, TMU
output next to a CPU-drawn copy, and a Gouraud triangle. Video output is always
16 bpp (2.2 dropped the FBI's "24 bpp" output mode: the frame buffer is 16-bit
anyway, and that mode looked wrong even on good cards). These keys restart the
video with 3dfx init:

| Key | Setting |
|---|---|
| `I` / `O` | Video clock input / output delay 0-3 |
| `F` | Video filter on / off |
| `Q` | Memory FIFO on / off. After `sst1InitVideo` the FBI parks queued writes inside frame buffer DRAM, so artefacts that vanish with Q = OFF come from the frame buffer. |

If one setting gives a clean picture, the FBI→DAC timing is marginal. If none
does, look at a pixel data line, the video clock or the DAC.

Since 2.2 every pattern is **read back** and compared with what was drawn
(colour bars, stripes, ramps, checkerboard, grid, and the TMU half of pattern 6;
the dithered triangle cannot be checked exactly). The result shows in the bottom
right corner and in `MOJO2.LOG`, together with which tests ran before and the
FBI registers when menu V started:

- read-back clean but the picture is wrong → the **video output path** (FBI video
  unit, RAMDAC, VIN/VOUT delays, cable)
- read-back wrong → memory or the write path (see sections 4 and 4b)

**Narrow stripes at the same screen columns in every pattern, filled with
pixels from somewhere else, while every pattern reads back right** were a MOJO2
bug up to 2.8. 3dfx's video init chooses the graphics (= memory) clock and the
FT/TF delays from the TMU config and revision. MOJO2 skips 3dfx's TMU
detection, so when menu V was opened before section 6 had read the TMU config,
video init worked with `0xdead`: 62 MHz and the delays of another chip
revision. And it set the clock only on the first video start of a session;
later starts ran at the 16 MHz MOJO2 uses for bring-up, too slow for the video
reads. Opened after a full run, menu V was fine - which is why it "worked
before". Since 2.9 menu V reads the TMU config itself, asks for 50 MHz like
games (`SST_GRXCLK`) and makes video init set it every time; the log shows the
clock and delays it used (the bottom line shows the clock, 50 MHz).

### Useful 3dfx environment variables

| Variable | Effect |
|---|---|
| `SST_SLOWPCIWR=1` | One PCI write wait state (workaround for marginal PCI writes) |
| `SST_VIDEO_24BPP=0` | 16-bit video output |
| `SST_FBIMEM_SIZE=2` | Skip 3dfx frame buffer sizing (MOJO2 warns when it is set) |
| `SST_INITDEBUG=1` | 3dfx init messages (MOJO2 writes them to `M2INIT.LOG`) |
| `SST_FT_CLK_DEL=x`, `SST_TF0_CLK_DEL=y` | Override 3dfx's FBI→TMU / TMU→FBI clock delays (hex). Section 10 shows which values work at each clock. |

---

### 4 MB frame buffers, 4 MB texture memory, SST_ variables

- A 4 MB frame buffer is two DRAM banks. 3dfx's video init turns DRAM banking
  on for it, and so does MOJO2 since 2.7 (`/NOBANK` tests with banking off, as
  2.6 did - a mode games never use). Section 4 still uses the 800x600 layout;
  section 4d tests every cell of all 4 MB.
- When 3dfx's texture sizing says 2 MB, section 7 probes above 2 MB anyway: an
  upper half that answers is tested too, one that mirrors the lower 2 MB or
  returns garbage is reported (normal on a 2 MB card).
- Section 2 lists every `SST_...` variable set in DOS (2.7). `SST_TMUMEM_SIZE` and
  `SST_FBIMEM_SIZE` replace 3dfx's memory detection completely - for mojo,
  MOJO2 and every Glide game. A forgotten `SET SST_TMUMEM_SIZE=2` in
  AUTOEXEC.BAT made an 8 MB card report 2 MB of texture memory.

### Telling MOJO2 what you already did

In the menu, press **C**. Keys **1-5** tick parts you replaced (FBI memory,
TMU memory, FBI, TMU, RAMDAC), **6-9** parts whose joints you redid (FBI pins
reflowed, FB DRAM pins resoldered, TMU pins reflowed, TEX DRAM pins
resoldered), and **F** cycles what freeze spray did on the running card (not
tried / no change / changes). **0** resets everything. The choice is saved in
`MOJO2.CFG` right away, and **R** shows the summary of the tests already run
with the new setting. Or edit `MOJO2.CFG` (next to `MOJO2.EXE`) yourself:

```
REPLACED=fbdram
REWORKED=fbipins
COLD=nochange
```

`REPLACED`: `fbdram`, `txdram`, `fbi`, `tmu`, `dac`. `REWORKED`: `fbipins`,
`fbdrampins`, `tmupins`, `txdrampins`. `COLD`: `nochange` or `changes`.
The health estimate then stops blaming replaced parts, ranks joints lower once
they were redone, and uses the freeze-spray result (cracked joints, vias and
leaks through residue usually react to cold; a damaged chip cell does not).
The MOST LIKELY CAUSE list is re-weighed the same way and says what it used.
Example: on the Monster 3D all four frame buffer DRAMs were replaced, every
FBI pin reflowed, and freeze spray changed nothing - the fault stayed exactly
the same, which leaves the FBI itself.

### The RESULT page

The DOS console cannot scroll back, so every run ends with one screen:

```
== RESULT  (one screen; every detail is above in MOJO2.LOG) ====
  FBI 75%   TMU 99%   FB DRAM 64%   TEX DRAM 99%   board 43%   RAMDAC 98%
  Weakest: FB bus: FBI<->DRAM traces/vias/joints     43%  check
           Frame buffer DRAM chips                   64%  check
  Failed: FB data lines, FB cells, write path, FBI render, texture data, ...
  1) DRAM side, FBI-drawn data fails too: lane 1 bit 7 = FBI pin 53 / FB-B
     pin 10, lane 3 bit 7 = FBI pin 90 / FB-D pin 10
  Most likely cause:
    35%  Solder joints on the DRAM pins of those lines (corrosion often ...
  Time 79 s.  Pins: NETLIST.TXT.  Scope helpers: menu S.  Log: MOJO2.LOG
```

(Simulated, `/SIM:dqleak:10:7:3`.)

---

## Fault simulation

`MOJO2 /AUTO /SIM:name[:a[:b[:c]]]` injects a fault in software, so you can
learn what each fault looks like in the log. The results are then **not real**.

`tmudead`, `tfbit:<bit>`, `ftbit:<bit>`, `texlane:<bank>:<bit>`,
`texshort:<bank>:<bit>:<bit>` (two data pins of one texture DRAM shorted, 1 wins),
`texaddr:<17-20>`,
`fblane:<lane>:<bit>`, `fbaddr:<ybit>`, `cfgnoise`, `bridge:<a>:<b>`,
`fbstuck:<bit>`, `lanebridge:<a>:<c>:<bit>`, `pciwr:<ad>`,
`fbiwr:<ad>:<ad>:<mode>` (a fault **inside** the FBI: the 3b register test stays
clean; mode 0 = LFB and texture data, 1 = 16-bit pixel pairs and texture only,
2 = everything through the PCI FIFO), `dqleak:<lanemask>:<bit>:<bit>` (DRAM
side: on the lanes in the mask, one bit follows another for all data, also
FBI-drawn), `dqdet:<lanemask>:<bit>:<bit>` (the same, but decided by the data:
the bit follows its partner when at least 7 other bits are 1), `rdpath:<ad>:<ad>`
(inside the FBI on the way **out**: on every LFB read one AD line follows
another; memory and register reads stay correct).

Example logs are in `samples/`. Real logs from the Monster 3D repair are in
`samples/monster3d/`.

---

## Case study: corroded Diamond Monster 3D (October 2026)

mojo showed `TMU Revision 0xdead`. MOJO2 found:

- PCI, RAMDAC, FBI core, TMU (config `0x11`) and texture memory are fine.
- Frame buffer bit 7 of lanes 1 and 3 is wrong: 1s read back as 0 about 45 % of
  the time. That alone breaks the dither table, so mojo reports `0xdead`.
- The 3dfx memory sizing passes or fails depending on the run, so mojo's
  "FBI Memory: 0 MB" comes and goes.
- The fault is the same in another PCI slot.
- An extra PCI wait state does not help, and CPU writes of constant data plus
  FBI fills (all lanes equal) are clean.
- In CPU-written data, bit 7 of the odd pixel copies bit 3 of the same pixel
  about half the time when they differ: PCI AD23 following AD19. FBI-drawn
  ramps are about 60× cleaner.
- It gets worse when the card is warm (3dfx sizing 0 MB), and flexing the board
  gives 1 MB or 0 MB. That points to a cracked joint or via.

2.2's section 4b settled the question, and not the way the earlier versions
suggested. In all three pixel formats the error stays on **memory bit 7 of lanes
1 and 3**, whatever AD line carries it (565: AD23, 555: AD22, 888: AD12). And the
FBI's **own** writes fail on the same bits: exact Gouraud bands 1074 of 8192
wrong, single-pixel fills 1024 of 8192. So the PCI side and the FBI's input are
fine (3b passes too); the data goes wrong between the FBI and the DRAM cells, on
FB_DATA_23 (FBI pin 53, DRAM FB-B pin 10) and FB_DATA_55 (FBI pin 90, DRAM FB-D
pin 10). The earlier "FBI-drawn data is clean" came from checks that could not
see it: the stripes keep bit 7 and bit 3 equal, and the ramps were only compared
with themselves. A known-good Monster 3D passes every test, including 4b.

Replacing all four frame buffer DRAMs did not change the fault (same bit, same
lanes), and the traces measure 0 Ω from FBI pin to DRAM pin. That leaves the
FBI's memory pins for those bits (inside the chip or their joints) or a leak
between the bit 7 and bit 3 lines next to the FBI. Interestingly the new DRAMs
flipped the direction: before, 1s were lost next to a 0; afterwards 0s read as 1
next to a 1, which fits two lines fighting through a leak or a weak FBI pin.

In menu V the read-back check confirms it: every CPU-drawn pattern reads back
with bit 7 wrong on lanes 1 and 3 (for example 24 853 of 307 200 pixels in the
colour bars), in good-looking and bad-looking sessions alike.

2.5 found a gap in that reasoning: 4b varied only the way **in**. Every check
in sections 4, 4b, 5 and 7 reads back with plain 32-bit LFB reads, so lanes 1
and 3 bit 7 always come back on AD23 and bit 3 on AD19. "Stays on the same
memory bit" was therefore also "stays on the same read line", and only on the
read side do lanes 1 and 3 share a line. Simulating a read-path fault
(`/SIM:rdpath:23:19`) reproduces the card's 4b table almost number for number.
Section 4c reads through the FBI's word swap / byte swizzle to settle it.

On the real card (original DRAMs resoldered, `samples/monster3d/22_v2.5_orig_drams.LOG`)
4c cleared the read path: in every swap mode the error stays on memory bit 7,
and 93 % of the wrong cells are wrong in every read. The value map answered
"stuck or random?": neither. Only 1s are lost, about half of them, always the
same values, decided mostly by pixel bits 4, 9 and 12, with the same weights
on lane 1 and lane 3 (48/33/31 % and 48/34/32 %). Two DRAMs, two FBI pins on
different sides of the chip and two different routes cannot share such a
fingerprint by accident; the common part is the FBI. A full reflow of all 240
FBI pins changed nothing, and neither did freeze spray, so the FBI was
swapped. MOJO2 2.5 still ranked the FB bus first (FB bus 28 %, FBI 57 %); 2.6
has the twin-lane rule (same failing bit, same deciding bit, two chips: FBI)
and knows about the reflow and the freeze spray. On the same results it gives
FBI 31 % SUSPECT (18 % since 2.8 raised the rule's weight after the repair),
FB bus 75 %, and puts the FBI chip first at about 80 %.

**Outcome (26 Oct 2026): the FBI swap fixed the card.** With a donor FBI every
memory, TMU, texture, TF and clock test passes, the menu V patterns read back
clean and look right, and mojo shows the TMU instead of `0xdead`
(`samples/monster3d/24_v2.6_fbi_swapped.LOG`). The only FAIL left in that run
was a MOJO2 bug in the new DAC test (fixed in 2.6: the ICS5342 always reads
its pixel read mask as `ff`, on good cards too).

What it took, in order: original DRAMs resoldered, all 240 FBI pins
reflowed, all four frame buffer DRAMs replaced, freeze spray - none of it
changed the fault - then the FBI. Lessons for the rules: an identical
data fingerprint on two separate chips points at the part they share, and a
fault that survives new DRAMs, a reflow and cold is inside a chip. The log
history also shows how a drifting fault can mislead a single run, which is
why step 1 says to run three times.

---

## Building

```sh
WATCOM=/path/to/openwatcom2 ./build.sh     # Linux: -> build/MOJO2.EXE, copied to dist/
build.bat                                  # Windows, with WATCOM set (e.g. C:\WATCOM)
dosbox-x -conf test/dosbox-x.conf          # runs dist/MOJO2.EXE on an emulated Voodoo1
```

- **[Open Watcom 2](https://github.com/open-watcom/open-watcom-v2)**
  (`wcc386 -bt=dos`, `wlink system dos32a`). The DOS extender, DOS/32A, comes
  with Open Watcom and is linked into the EXE. Up to 2.10 MOJO2 used DOS/4GW.
- `src/` holds MOJO2 itself.
- `sst1/` and `inc/` hold 3dfx's open-source SST-1 init code (`sst1init`,
  `fxpci`), under 3dfx's own licence. [THIRD_PARTY.md](THIRD_PARTY.md) lists
  what MOJO2 changed in it.
- Testing: DOSBox-X with `voodoo_card=software` (healthy card plus every
  simulated fault).

### Repository layout

| Path | Contents |
|---|---|
| `dist/` | Files for the DOS PC: `README.TXT`, `AIGUIDE.TXT`, `NETLIST.TXT`, `LICENSE.TXT`; the build puts `MOJO2.EXE` here |
| `src/` | MOJO2 source (`tests.c` tests, `mojo2.c` menu + verdict, `health.c` health estimate rules, `hw.c` hardware helpers, `wiring.c` chip names and pins, `console.c`) |
| `sst1/`, `inc/` | 3dfx SST-1 init / fxpci source and headers |
| `licenses/` | Licence texts of the third-party parts |
| `docs/` | Board view and `BACKLOG.TXT` (development notes and planned work) |
| `docs/WIRING.md`, `docs/wiring/` | Memory wiring per card: `cards.json` and one CSV per card (one line per connection). The only place where it is written down |
| `docs/boardview/` | Netlist (`netlist.py`), card layouts (`board_*.py`), page template. `python3 build.py` checks the wiring and generates the board view, `NETLIST.TXT` and `src/wiretab.h` |
| `samples/` | Example logs: healthy, simulated faults, real cards (`monster3d/` corroded Monster 3D up to the FBI swap, `miro/` miroHiScore 3D 6 MB, `8mb_mod/` 8 MB card with clip-on memory) |
| `test/` | DOSBox-X configuration for testing |

## Case study: shorted pins under a texture DRAM (December 2026)

A Voodoo1 with earlier PCB damage, repaired, still showed mojo's "TMU memory
0 MB". MOJO2 2.9c passed PCI, frame buffer, FBI and TMU link, and found texture
bits 12 and 13 wrong on "lanes 0+2" - and blamed the FT bus. A hand analysis of
the log showed that exactly the texels with **s even and t even** failed, every
one of them where bits 12 and 13 differed (then both read 1), and no other
texel: one texture DRAM with I/O12 and I/O13 (pins 36 and 37) shorted. The
cause was a lifted pad touching the neighbouring pin, hidden under the chip;
lifting the chip and cleaning the area fixed the card. Since 2.10 MOJO2 finds this
by itself, and 2.13 names the chip (here with `CARD=refboard`):

```
-- shorted texture data lines (per DRAM bank, partner within the 2x2 footprint)
    bank 0 (s even, t even) = U1: I/O12 takes the value of
      its own I/O13 in 131290 of 131290 errors
      check (block 0 rewritten): the two differ in 8278 texels, 8278 read wrong:
      both read 1: 8278   both read 0: 0   I/O12 took the other's value: 4169,
      I/O13 took the other's value: 4109
  [FAIL] SHORT: U1, I/O12 and I/O13 shorted (texture DRAM, bank 0)
         1 wins (wired-OR), wrong in 100% of the texels where the two differ
         (a hard short)
    -> DRAM pins 36 and 37 of that chip - NEIGHBOURS: solder bridge, a lifted
       pad or debris UNDER the chip, flux residue
       TMU end of the two lines: pins 66/67
       Card OUT: ohms between pins 36 and 37 of U1. Low = confirmed (the
       same two pins on the other texture DRAMs: open or kOhm-MOhm).
```

(Reproduce it with `/SIM:texshort:0:12:13`.) On a card MOJO2 does not know, the scope
menu finds the chip of a texture bank: `S -> B` with a multimeter, `S -> 5` with a
scope. Store the names in `MOJO2.CFG` as `TEXCHIP=U1,U2,U3,U4` (bank 0-3) and the
reports use them.

## Limitations / roadmap

- Voodoo1 (SST-1) only. Voodoo2 and Voodoo Rush are not supported.
- Section 4 covers 1.83 MB (800×600 front + back); section 4d (2.8) tests
  every cell of 1, 2 or 4 MB (99 %). Only TMU 0 is tested: the second TMU of
  2-TMU cards and SLI setups are not.
- MOJO2 cannot see what the video unit sends to the DAC: a clean log with a
  broken menu V picture (at 50 MHz, see menu V) is the video output path.
- The percentages and health estimates are heuristics. The idea is to collect real repair
  results (log fingerprints) and turn them into statistics later.
- See `docs/BACKLOG.TXT` for planned work.

## For AI assistants

`dist/AIGUIDE.TXT` is a compact, plain-text guide for an AI agent (for example
Claude running on a DOS machine) that should run MOJO2, read the logs and walk
a human through measurements. It covers the decision tree, pinouts and what not
to conclude from a single run.

## Credits

MOJO2 by Alex / *Bits und Bolts*, written with Claude (Anthropic). It is built
on 3dfx Interactive's open-source SST-1 init code and inspired by 3dfx's original
`mojo` utility.

The netlist was put together from pinouts and schematics shared by the retro
community, above all the [Voodoo1 pinout thread on Vogons](https://www.vogons.org/viewtopic.php?t=97332)
and ZX-C64's Obsidian 50SB Pro replica.

## License

MOJO2's own files are under the [MIT License](LICENSE). The 3dfx code in `sst1/`
and `inc/` is under the 3DFX GLIDE Source Code General Public License, and
`MOJO2.EXE` contains the DOS/32A extender:
[THIRD_PARTY.md](THIRD_PARTY.md) has the details and the licence texts.

This product uses DOS/32 Advanced DOS Extender technology.

MOJO2 is a hobby project. It is not affiliated with or endorsed by 3dfx
Interactive, NVIDIA, Diamond Multimedia or any other card maker. Product names
belong to their owners.
