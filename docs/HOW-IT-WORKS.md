# How MOJO2 and a Voodoo1 work

This page is for the curious: how the card is built, what each test proves, and how MOJO2
gets from a few wrong pixels to a chip and a pin. You don't need any of it to repair a card,
the [README](../README.md) is enough for that.

- [How a Voodoo1 is built](#how-a-voodoo1-is-built-and-why-that-matters-for-repair)
- [What MOJO2 tests](#what-mojo2-tests)
- [The tricks behind the tests](#the-tricks-behind-the-tests)
- [Picture problems: menu V](#picture-problems-menu-v)
- [Measuring one line: menu S, key H](#measuring-one-line-menu-s-key-h)
- [Faults that need time: live monitor and warm-up test](#faults-that-need-time-live-monitor-and-warm-up-test)
- [4 MB frame buffers, 4 MB texture memory, SST_ variables](#4-mb-frame-buffers-4-mb-texture-memory-sst_-variables)
- [When the card hangs](#when-the-card-hangs)
- [Useful 3dfx environment variables](#useful-3dfx-environment-variables)
- [Fault simulation](#fault-simulation)
- [If you know 3dfx's mojo](#if-you-know-3dfxs-mojo)
- [Where to find what in the source](#where-to-find-what-in-the-source)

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
      DAC --> VGA[VGA out<br/>+ pass-through switch]
    end
```

- The **FBI** talks to the PCI bus. It holds the frame buffer, draws triangles
  and fills, and drives the RAMDAC.
- The **TMU** has its own memory. It receives commands and texels from the FBI
  (FT bus) and sends textured pixels back (TF bus). It never talks to PCI
  directly.
- The **RAMDAC** turns pixels into VGA. On ICS5342 boards it also generates the
  FBI/TMU graphics clock (16 MHz during init, 50 MHz in games).
- Both memories are **4 chips x 16 bits**. The frame buffer is made of **tiles of
  64 x 16 pixels**. One tile lives in two chips: the even pixels in one, the odd
  pixels in the other. The next tile lives in the other two chips. MOJO2 calls the
  chips **FB-A to FB-D**, the names used in `NETLIST.TXT` and the board view:

  | Chip | Data lines | Pixels it holds |
  |---|---|---|
  | FB-A | FB_DATA_0-15 | even, in every other tile |
  | FB-B | FB_DATA_16-31 | odd, same tiles as FB-A |
  | FB-C | FB_DATA_32-47 | even, in the tiles between |
  | FB-D | FB_DATA_48-63 | odd, same tiles as FB-C |

  In the Z buffer the two pairs are swapped. This was measured on the 3dfx reference
  card (`S` → `C` in the scope menu shows it with a multimeter), not yet with the
  DRAM banking of a 4 MB card. Up to 2.16 MOJO2 took the pixel column `x mod 4` for
  the chip and called it a **lane**. That was wrong: lanes 0 and 2 are the same chips,
  and so are lanes 1 and 3. Older logs still use the word.
- Texture memory is split differently: the TMU reads the four texels of a
  bilinear 2x2 footprint in one cycle, so it is **interleaved by texel parity**.
  MOJO2 calls each chip a **bank**: bank = `(s odd) + 2 x (t odd)`, so bank 0
  holds every texel with s even and t even.
- The CPU writes **32 bits = two 16-bit pixels** per PCI write. Even pixels (FB-A,
  FB-C) travel in the low half (AD0-15), odd pixels (FB-B, FB-D) in the high half
  (AD16-31). So **bit n of FB-B and FB-D = PCI AD(n+16)**. The same bit failing in
  FB-B and FB-D can be one PCI line, or two DRAM chips with the same problem, and
  MOJO2 has tests to tell these apart.

## What MOJO2 tests

| # | Test | What it proves |
|---|---|---|
| 1 | PCI | Card found, config space, BAR, PCI parity/abort flags before and after. Every device on the bus is listed: if nothing answers, MOJO2 cannot reach PCI config space; a device answering 1-2 bits off `121A:0001` is the Voodoo with a broken AD line (finger and FBI pin named); another 3dfx card (Voodoo2, Banshee, Voodoo3, Voodoo4/5) is named and not tested. If the card is not found, every other test shows `[ -- ]` and the parts behind it "not tested" |
| 2 | Init | 3dfx `sst1InitRegisters`, FBI revision, DAC type, **graphics clock read back from the DAC PLL**, 3dfx memory sizing (5 tries, every check pixel shown) |
| 3 | DAC bus | Walking 1/0 through two RAMDAC registers (address + pixel read mask) and, on ICS5342, its PLL defaults: D0-D7 between FBI and DAC. Only bits wrong in both registers count as a line fault; one odd register (seen once on the Monster 3D) gives a [WARN], not a FAIL |
| 3b | PCI lines | AD2-AD27 written to and read back from an FBI register (no memory, no TMU) |
| 4 | Frame buffer | Data lines per DRAM chip, a unique value in every pixel of front and back buffer (aliasing → address line), an error map, line interaction, **gate analysis**, and **"memory or PCI write path?"** |
| 4b | Write path map | The same random data written as 565, 555 and 888 pixels, colour registers sent through the PCI FIFO, and FBI-drawn colour bands checked against exact values: **where** CPU data gets corrupted |
| 4c | Read path | One random frame written once, read 4 times and read again through the FBI's own word swap / byte swizzle, then every 16-bit value once in a failing chip: **stored wrong or read back wrong**, and is it random or decided by the data? |
| 4d | Whole frame buffer | Every cell of **all** the frame buffer memory (1, 2 or 4 MB): front, back and Z/aux buffer each take a third of the memory and are all written before anything is read back, so a missing or unselected bank shows as aliasing. Errors per 512 KB of address and per chip |
| 5 | FBI render | Fast fill, flat triangles, Gouraud ramp, the dither table 3dfx's code needs to read the TMU |
| 6 | TMU link | Does the TMU answer? All-0 / all-1 constants (TF bus, no texture RAM), config readback with 3dfx's own method |
| 7 | Texture RAM | 3dfx sizing, data lines per DRAM bank, unique value in every texel, texture drawn shifted by one pixel (texel side or frame buffer side?). With a faulty frame buffer: every block is drawn at x=0 **and** x=1, and also at x=64 when both chips of a tile have the same bad bit, and judged only on frame buffer bits that work, so texture memory is still verified completely. **Shorted data pins:** every wrong bit is compared with the other bits of its own texel (same chip) and of the other three texels of its 2x2 footprint (the other chips); a pair that explains 98 % of the errors is rewritten once to see how it reads (1 wins, 0 wins, one copies the other) and is reported with the DRAM pin numbers |
| 8 | TF bus | Full 8 bits per channel from TMU to FBI, recovered with 3dfx's dither-sum trick |
| 9 | Delay sweep | FT and TF clock delays 0-F |
| 10 | Clock sweep | 16-36 MHz (reference), 50 MHz (games) and 52/55 MHz (headroom) with 3dfx's delays **for this chip revision**; at each clock the FT and TF delay windows and a retry with the best delays: speed limit, delay table or memory timing? |

## The tricks behind the tests

- **Bridge detection.** For every wrong word MOJO2 checks which *other* bit of
  the written word the wrong bit copied. "Bit 23 copies bit 19" every time means
  two lines leak into each other.
- **Line interaction.** For a failing bit, MOJO2 builds a 2×2 table: written
  0/1 against another bit being 0/1, across the 32 bits that are on the memory
  lines together (one word = two chips). "A 1 only fails next to a 0" means the two
  lines are shorted and 0 wins. Data stored in one chip cannot depend on another
  chip, so a bit that follows the other chip's data is always a wiring problem.
- **Does the line carry data at all?** When a failing bit reads 1 as often after a
  written 0 as after a written 1, what is written does not matter: the line is open
  somewhere, or a pin at one of its ends is dead. A floating line picks up its
  neighbours, so it can look like a leak to one of them. The real fault of the
  Monster 3D was this one: 10.4 % and 11.0 % in log 22, 69.6 % and 70.0 % with other
  memory chips in log 20 of [`samples/monster3d/`](../samples/monster3d).
- **Which select line?** When whole chips never answer, the pattern names the line:
  one chip = its CAS or a joint, one byte of a chip = its LCAS or UCAS pin, FB-A + FB-B
  or FB-C + FB-D = the RAS line of that pair, all four = WE, OE or the supply. Address
  faults are counted per chip in the same way. Which lines the chips share was measured
  on the reference board, see [WIRING.md](WIRING.md).
- **Error map.** Errors in one chip but only in one of the two buffers: both use the
  same data lines at other addresses, so a part of that DRAM is bad, not its line.
- **Memory or write path?** (section 4, end) The same rows are written:
  - by the CPU with 0 and with 1 PCI write wait state (what
    `SET SST_SLOWPCIWR=1` does)
  - by the CPU with constant `FFFF`
  - by the CPU one write at a time (a read after every write, so nothing goes
    back to back)
  - by the **FBI itself**: stripes where both pixels of a word are equal, and Gouraud
    ramps where they differ

  Reading the result:
  - Errors vanish with a wait state → a slow PCI line.
  - CPU data fails, FBI data is clean → the CPU write path.
  - FBI ramps fail but stripes don't → the FBI→DRAM data lines are disturbed
    while a word is written.
  The stripes are drawn twice (the second time inverted), so every pixel
  holds 1s once.
- **Gate analysis** (section 4). For each failing bit, only the writes where it
  *can* fail are kept, and MOJO2 looks for the condition that changes its error
  rate most: another data bit of the memory word, a bit of the word next to it, a
  bit of the *previous* CPU write, or an address bit (x, y, buffer). A third data line points at where the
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
    in the same chip → DRAM data bus (pins, traces, chip).
- **Read path** (section 4c). Every other test reads back the same
  way (32-bit LFB reads, 565), so bit 7 of an odd pixel *always* returns on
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
- **Value map** (section 4c). Every 16-bit value goes once into the failing chip,
  the frame is read twice, written again with the other chip random, once more as
  before, and once with every value in another place. The answer to "stuck high, stuck
  low or random?": stuck (every 1 reads 0), random per read, random per write,
  **decided by the place** (the same cells fail, whatever they hold) or
  **deterministic** (the same values fail every time, wherever they are). For each
  other bit of the pixel MOJO2 measures how often flipping it changes the result: a
  partner bit with a 100 % say and nothing else = a hard short; a partner plus many
  bits with a small say each ("worse when many are 1") = a marginal level, for example
  a weak driver or a leak plus supply/ground bounce. Do not use the "deciding bits" of
  logs from 2.5 to 2.16: there the value was tied to its place on the screen, and what
  looked like deciding bits was the pattern of the tiles.
- **Texture shift test** (section 7). The texture is drawn at x = 0 and x = 1.
  Errors that move with the texture were stored wrong (texture write path,
  texture DRAM); errors that stay in the same frame buffer chip come from the
  frame buffer.
- **Clock sweep with delay windows** (section 10). After every clock change
  MOJO2 waits, resets the pipeline and does a throw-away TMU read; a clock that
  fails is measured once more (marked `*` when the repeat passed). The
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
  For a bad data line between FBI and frame buffer memory, the health of the FBI, the
  board and the memory chips is their share in the "most likely cause" list, so the two
  cannot contradict each other. The board has several lines in that list (trace, joint,
  leak): its health counts all of them.
- **Dither-sum decoding.** The 16-bit readback cannot show the low bits of a
  colour. Like 3dfx's own detection, MOJO2 renders a dithered 4×4 block and
  decodes its sum back to 8 bits per channel.
- **Timeouts everywhere.** 3dfx's idle loops got a guard counter, so a dead chip
  produces a message instead of a frozen PC.

## Picture problems: menu V

Menu V switches the monitor to the Voodoo (640×480 60 Hz) and shows test
patterns: colour bars, one bit per stripe, ramps, a checkerboard, a grid, TMU
output next to a CPU-drawn copy, and a Gouraud triangle. Video output is always
16 bpp. These keys restart the
video with 3dfx init:

| Key | Setting |
|---|---|
| `I` / `O` | Video clock input / output delay 0-3 |
| `F` | Video filter on / off |
| `Q` | Memory FIFO on / off. After `sst1InitVideo` the FBI parks queued writes inside frame buffer DRAM, so artefacts that vanish with Q = OFF come from the frame buffer. |

If one setting gives a clean picture, the FBI→DAC timing is marginal. If none
does, look at a pixel data line, the video clock or the DAC.

Every pattern is **read back** and compared with what was drawn
(colour bars, stripes, ramps, checkerboard, grid, and the TMU half of pattern 6;
the dithered triangle cannot be checked exactly). The result shows in the bottom
right corner and in `MOJO2.LOG`, together with which tests ran before and the
FBI registers when menu V started:

- read-back clean but the picture is wrong → the **video output path** (FBI video
  unit, RAMDAC, VIN/VOUT delays, cable)
- read-back wrong → memory or the write path (see sections 4 and 4b)

Menu V runs at 50 MHz, the clock games use. The bottom line of the screen shows it.

**Faint lines on a converter are not a fault of the card.** Cards with an ICS5342 RAMDAC can show
a slow wave and fine lines behind a VGA to HDMI converter. 3dfx's code makes each line 802 pixels
long at 640×480 60 Hz, and most converters expect 800. Set the converter to 802, then change its
sampling phase until picture 3 (ramps) is clean. This worked on both cards it was tried on.

## Measuring one line: menu S, key H

The tests end at "bit 7 of FB-B". `S` → `H` holds exactly that line high or low and says
which pin to measure. The same from the command line: `MOJO2 /HOLD:B:7:1` (chip A-D or
texture bank T0-T3, bit or ALL, level, then optionally W or R and a number of seconds).

A frame buffer line can be driven in two ways, and the difference tells on which side it
is broken:

| Key | Who drives the line | Good level at the memory pin means |
|---|---|---|
| `W` | only the FBI (it fills one tile again and again) | FBI, trace and resistor are fine |
| `R` | FBI and memory chip (the FBI reads the tile and writes it back) | the memory chip stores and drives the line, too |

Texture lines are driven by the memory chip while the TMU reads. A good line shows 4.6 V and
0 V on the frame buffer side, with `W` and with `R`, and 4.2 V and 0 V on the texture side.

The control pins of the frame buffer chips can be checked, too. They pulse so fast that a
multimeter shows an average:

| Pin | `R` | `W` | Nothing is drawn (`S` → `6`) |
|---|---|---|---|
| 14 (RAS) | 3.15 V | not measured | 4.6 V |
| 28 (UCAS) | 3.9 V | not measured | 4.6 V |
| 13 (WE) | 3.9 to 4 V | 0.2 to 0.4 V | 4.6 V |

A pin that stays at 4.6 V while the loop runs gets no pulses. All values were measured on the
reference board at 16 MHz; other cards can differ a little.

## Faults that need time: live monitor and warm-up test

`S` → `9` checks the frame buffer, the texture memory and the drawing without a pause. The
drawing test draws the same picture again and again and compares it with the first one.
`MOJO2 /WARM:10` runs all tests and then the same checks for 10 minutes at 50 MHz. The log
gets one line per minute, so you can see when the errors started.

## Lines that are only too slow

Some faults only show at game speed. The line works at 16 MHz, but the signal arrives too late at
50 MHz. MOJO2 tests the texture memory at both clocks and names a line that fails only at the
higher one. The cause can be a weak solder joint, a damaged trace or a wrong resistor.

On one card, eight bits in two memory chips failed. These bits share a single control line, and
MOJO2 named it with its pins. A resistor in that line had 1,300 ohms instead of 47.

A card like this can pass a test by luck. So run `MOJO2 /WARM:1` after the repair, too.

## 4 MB frame buffers, 4 MB texture memory, SST_ variables

- A 4 MB frame buffer is two DRAM banks. 3dfx's video init turns DRAM banking
  on for it, and so does MOJO2 (`/NOBANK` tests with banking off, a mode games
  never use). Section 4 still uses the 800x600 layout;
  section 4d tests every cell of all 4 MB.
- When 3dfx's texture sizing says 2 MB, section 7 probes above 2 MB anyway: an
  upper half that answers is tested too, one that mirrors the lower 2 MB or
  returns garbage is reported (normal on a 2 MB card).
- Section 2 lists every `SST_...` variable set in DOS. `SST_TMUMEM_SIZE` and
  `SST_FBIMEM_SIZE` replace 3dfx's memory detection completely, for
  MOJO2 and for every Glide game. A forgotten `SET SST_TMUMEM_SIZE=2` in
  AUTOEXEC.BAT made an 8 MB card report 2 MB of texture memory.
- 3dfx's code can also read these settings, and its own RAMDAC rules, from a
  file called `voodoo.ini`. MOJO2 ignores that file: a forgotten one can make a
  good card look broken. Use `SET` instead. DOS Glide games may still read it, so
  look for one when MOJO2 finds nothing and games don't work.

## When the card hangs

A good card is through all tests in less than a minute. If the FBI or the TMU stops
answering, MOJO2 resets it. If it is still busy after three resets, or hangs so often
that the waiting adds up to 15 seconds, MOJO2 ends the run and names the test:
`STOPPED in section 7 (texture memory): the card hung`. It does not go on writing to
such a chip, because that can freeze the whole PC. The tests before the hang keep their
results, the others show `[ -- ]`. In the two delay sweeps (sections 9 and 10) short
hangs are normal and only counted.

The test pictures (menu `V`) and the loops of menu `S` stop in the same way. One thing no
program can catch: a chip that blocks the PCI bus itself freezes the PC.

## Useful 3dfx environment variables

| Variable | Effect |
|---|---|
| `SST_SLOWPCIWR=1` | One PCI write wait state (workaround for marginal PCI writes) |
| `SST_VIDEO_24BPP=0` | 16-bit video output |
| `SST_FBIMEM_SIZE=2` | Skip 3dfx frame buffer sizing (MOJO2 warns when it is set) |
| `SST_INITDEBUG=1` | 3dfx init messages (MOJO2 writes them to `M2INIT.LOG`) |
| `SST_FT_CLK_DEL=x`, `SST_TF0_CLK_DEL=y` | Override 3dfx's FBI→TMU / TMU→FBI clock delays (hex). Section 10 shows which values work at each clock. |

## Fault simulation

`MOJO2 /AUTO /SIM:name[:a[:b[:c]]]` injects a fault in software, so you can
learn what each fault looks like in the log. The results are then **not real**.

`tmudead`, `tfbit:<bit>`, `ftbit:<bit>`, `texlane:<bank>:<bit>`,
`texshort:<bank>:<bit>:<bit>` (two data pins of one texture DRAM shorted, 1 wins),
`texweak:<bank>:<bit>:<mode>` (a line that is only just good enough: mode 0 = at 16 MHz it fails in
the first 64 KB only, at higher clocks everywhere; mode 1 = only above 36 MHz),
`texcas:<0-3>` (one CAS line of the texture memory is too slow above 25 MHz: one byte of banks 0 + 1 or 2 + 3),
`texaddr:<17-20>`,
`fbchip:<0-3 = FB-A..D>:<bit>`, `fbaddr:<ybit>`, `cfgnoise`, `bridge:<a>:<b>`,
`fbstuck:<bit>` (one chip, front buffer only), `chipbridge:<0 = FB-A+B, 1 = FB-C+D>:<0 = leak, 1 = short>:<bit>`, `pciwr:<ad>`,
`fbiwr:<ad>:<ad>:<mode>` (a fault **inside** the FBI: the 3b register test stays
clean; mode 0 = LFB and texture data, 1 = 16-bit pixel pairs and texture only,
2 = everything through the PCI FIFO), `dqleak:<chipmask>:<bit>:<bit>` (DRAM
side: in the chips of the mask, 1 = FB-A, 2 = FB-B, 4 = FB-C, 8 = FB-D, one bit follows another for all data, also
FBI-drawn), `dqdet:<chipmask>:<bit>:<bit>` (the same, but decided by the data:
the bit follows its partner when at least 7 other bits are 1), `fbopen:<0-3>:<bit>` (the
line carries no data and picks up its neighbours, the Monster 3D's real fault),
`fbsel:<chipmask>:<what>` (0 = the chips never answer, 1 / 2 = only their low / high byte
does not, 3 = an address line has no effect), `rdpath:<ad>:<ad>`
(inside the FBI on the way **out**: on every LFB read one AD line follows
another; memory and register reads stay correct), `hang:<section>` (4 to 10, also 4b,
4c, 4d, and V or S for the two menus: the FBI stays busy from the middle of it on). A name or number MOJO2
does not know ends with a message, nothing is tested.

Example logs are in [`samples/`](../samples). Real logs from the Monster 3D repair are in
[`samples/monster3d/`](../samples/monster3d).

## If you know 3dfx's mojo

3dfx had its own small tool called `mojo`. On many broken cards it says `TMU Revision 0xdead`, and people
conclude that the TMU is dead. Often it isn't.

`0xdead` is not a value from the card. 3dfx's code writes it down as a placeholder before it asks the TMU,
and it stays there when something goes wrong on the way. That can be the TMU, but a single bad bit in the
frame buffer is enough, because the answer of the TMU is read back through the frame buffer. `mojo` stops
at this point. MOJO2 goes on and tests both sides separately, to find the real cause.

## Where to find what in the source

| Path | Contents |
|---|---|
| `src/tests.c` | The tests |
| `src/mojo2.c` | Menu, diagnosis and the "most likely cause" list |
| `src/measure.c` | Holding one line for the multimeter |
| `src/health.c` | The rules behind the health rating, one line each |
| `src/wiring.c` | Chip names and pins |
| `src/hw.c`, `src/console.c` | Hardware helpers, screen and keyboard |
| `sst1/`, `inc/` | 3dfx's SST-1 initialisation code |
| `docs/wiring/` | The memory wiring of each card, one line per connection |
| `docs/boardview/` | Source of the board view. `python3 build.py` checks the wiring and generates the board view, `NETLIST.TXT` and `src/wiretab.h` |
| `samples/` | Logs: a good card, simulated faults, real cards |
