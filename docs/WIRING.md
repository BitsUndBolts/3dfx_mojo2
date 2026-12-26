# Memory wiring of the 3Dfx reference board (600-0012-04)

Traced on a real card on 22 December 2026 with a multimeter, card out of the PC.
**All 128 memory data lines are wired straight:** bit n of each 16-bit group goes
to I/O n of its memory chip. No bits are swapped.

Card: "3Dfx Interactive, Inc." 600-0012-04, date code 9818. FBI 500-0003-03 (U8),
TMU 500-0004-02 (U6), RAMDAC ICS5342-3 (U7), EliteMT 256K x 16 DRAMs in SOJ-40.
Other cards number their chips differently and may be wired differently.

Every single line, with its reading: [`wiring/refboard-600-0012-04.csv`](wiring/refboard-600-0012-04.csv).
MOJO2, `NETLIST.TXT` and the board view are generated from that file: after a change run
`python3 docs/boardview/build.py`. It refuses data that cannot be right (a pin used twice, a
pin the pinout does not allow, a texture byte spread over both halves of a chip).

## Which chip is which

| Chip | Holds | 3dfx chip pins | Name in the board view |
|---|---|---|---|
| U1 | TEX_DATA_0_0-15 | TMU 52-70 | TEX 0 |
| U2 | TEX_DATA_1_0-15 | TMU 90-108 | TEX 1 |
| U3 | TEX_DATA_2_0-15 | TMU 71-89 | TEX 2 |
| U4 | TEX_DATA_3_0-15 | TMU 110-127 | TEX 3 |
| U9 | FB_DATA_0-15 | FBI 27-45 | FB A |
| U10 | FB_DATA_16-31 | FBI 46-63 | FB B |
| U11 | FB_DATA_32-47 | FBI 64-82 | FB C |
| U12 | FB_DATA_48-63 | FBI 83-102 | FB D |

The pin ranges contain supply pins; the CSV has the exact pin of each bit.

Memory chip pins, the same on all eight chips:

| Bit | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Pin | 2 | 3 | 4 | 5 | 7 | 8 | 9 | 10 | 31 | 32 | 33 | 34 | 36 | 37 | 38 | 39 |

## Resistors in the data lines

Small arrays sit between the 3dfx chips and the memory, so a good line reads about
**47 ohm** from chip to memory pin, not 0 (measured: 47-49 ohm). A beeper may stay
silent. Two arrays were identified: RA35 (its pin 2 is U1 pin 2) and RA83 (its
pin 1 is U9 pin 2). By count and position, RA32-RA47 serve the texture memory and
RA80-RA95 the frame buffer; the other arrays were not assigned to lines.

The RAMDAC's register port hangs on FB_DATA_3-13 on the memory side of the arrays:
0 ohm to U9 (measured), so about 47 ohm to the FBI is expected (not measured).

## Texture CAS lines

| Pins | Reading |
|---|---|
| U1-U2, pin 29 (LCAS) and pin 28 (UCAS) | 0.4 ohm: connected |
| U3-U4, pin 29 and pin 28 | 0.4 ohm: connected |
| U1-U3, pin 29 / pin 28 | 350k / 400k: separate |

## Texture bank (texel parity) of each chip

MOJO2 reports texture faults by bank: bank = (s odd) + 2 x (t odd).

| Chip | Bank | How sure |
|---|---|---|
| U1 | 0 | Confirmed: the shorted pins 36/37 repaired on 21 December were on U1, and MOJO2 reported bank 0 |
| U2 | 1 | The only bank left. It shares its CAS lines with U1, that fits |
| U3 | 2 | Confirmed with a multimeter on the running card, 26 December 2026 (see below) |
| U4 | 3 | Confirmed with a multimeter on the running card, 22 December 2026 (see below) |

The bank is decided inside the TMU, so this holds for every card: TMU data group n = bank n.

How U3 and U4 were measured: MOJO2 menu `S`, key `B` (TEX bank level) holds one bank at all 1s and
the others at 0 while the TMU reads them. DC volts at pin 3 (I/O1), against GND:

| Bank held high | 0 | 1 | 2 | 3 |
|---|---|---|---|---|
| U3 pin 3 | - | 0 V | **4.2 V** | - |
| U4 pin 3 | 0 V | 0 V | 0 V | **4.3 V** |

Safe pins are 3, 4, 8 and 9: their neighbours are data pins of the same level. Pins 1, 6
and 20 are +5 V.

With an oscilloscope, `S -> 5` does the same with a toggling signal.

## Frame buffer control lines

Measured with the card out of the PC, 26 December 2026. MOJO2 uses this to name the line when
a whole chip, or two of them, stop answering.

| Line | Pins | Reading |
|---|---|---|
| RAS | U9 pin 14 - U10 pin 14 | 0 ohm: shared |
| RAS | U9 pin 14 - U11 pin 14 | 12 Mohm: separate |
| CAS | U9 pin 28 (UCAS) - U9 pin 29 (LCAS) | 0 ohm: joined |
| CAS | U9 pin 28 - U10 pin 28 | 340 kohm: separate |
| Address A0 | U9 pin 16 - U10 pin 16 | 0 ohm: shared |
| Address A0 | U9 pin 16 - U11 pin 16 | 3 Mohm: separate |
| WE | U9 pin 13 - U12 pin 13 | 0 ohm: shared |
| OE | U9 pin 27 - U12 pin 27 | 0 ohm: shared |

So FB-A + FB-B have one set of RAS and address lines, FB-C + FB-D the other, every chip has its
own CAS for both bytes, and WE and OE go to all four. That U11 and U12 share theirs is taken from
the reference design. What a multimeter shows on these pins while the card runs is in
[HOW-IT-WORKS.md](HOW-IT-WORKS.md#measuring-one-line-menu-s-key-h).

## What was not measured

- Address lines A1 to A8, the texture side's RAS, WE and address lines, and the way from the
  FBI and TMU pins to all control lines.
- The FBI pins of FB_DATA_3-13 themselves. These 11 lines were measured from the
  RAMDAC pins to U9; which FBI pin drives them comes from the FBI pinout.
- The Diamond Monster 3D. [`wiring/monster3d-assumed.csv`](wiring/monster3d-assumed.csv)
  holds what is assumed for it; MOJO2 and the board view mark those names with `?`.

Readings marked `confirmed` in the CSV were confirmed at the bench as correct without
an exact number; the expected value is entered.
