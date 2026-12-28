# Diamond Monster 3D (corroded) - real MOJO2 logs

Logs from the card MOJO2 was developed on, in the order they were taken
(October 2026, the last ones from December 2026). They show how the tool and the diagnosis evolved, and
are useful for testing changes to the verdict rules.

**Read this first:** these logs count errors per "lane" (pixel column mod 4). MOJO2 took
a lane for a memory chip until 2.16, which was wrong: lanes 1 and 3 are the same chips.
Worked out again from the value map in log 22, all errors sit in one chip, FB-B: the card
had **one** bad data line, FB_DATA_23 (DRAM FB-B pin 10, FBI pin 53). The "deciding bits"
4, 9 and 12 in that map are the pattern of the memory tiles, not a property of the fault.
The notes below keep the words of the time.

**Chip names in these logs are wrong, too.** Where a log says "FB-B (U6?)" or "FB-D (U7?)", the
U-number was a guess. Measured in December 2026: FB-B is **U9** and FB-D is U8, see
[WIRING.md](../../docs/WIRING.md#diamond-monster-3d).

| File | Version | PCI slot | Note |
|---|---|---|---|
| 01_v1.0.LOG | 1.0 | dev 11 | first run |
| 02_v1.1.LOG | 1.1 | dev 11 | frame buffer sizing 0 MB (after a long run) |
| 03_v1.2.LOG | 1.2 | dev 11 | + M2INIT_v1.2.LOG |
| 04_v1.3a.LOG, 05_v1.3b.LOG | 1.3 | dev 10 | other slot |
| 06_v1.5.LOG | 1.5 | dev 10 | video tests (menu V) |
| 07-09_v1.6_run1-3.LOG | 1.6 | dev 10 | three runs, same numbers, different verdicts |
| 10_v1.8.LOG | 1.8 | dev 10 | memory-or-PCI-write-path experiment |
| 11-13_v1.9_run1-3.LOG | 1.9 | dev 11 | back in the first slot, one-write-at-a-time test |
| 14-16_v2.0_run1-3.LOG | 2.0 | dev 11 | FBI ramps: only 3-10 errors; bit 7 follows bit 3 (AD23/AD19) in CPU data; run 2 = card warm: 3dfx sizing 0 MB x5 |
| 17_v2.2_good_card.LOG | 2.2 (first build) | dev 11 | a KNOWN-GOOD Monster 3D (rev E) for reference: passes everything; its clock sweep "fails" at 41/42/44/47/49 MHz = MOJO2 settling artifact, fixed later in 2.2 |
| 18_v2.2_run1.LOG | 2.2 (first build) | dev 11 | section 4b: error stays on memory bit 7 of lanes 1+3 in 565/555/888, FBI-drawn bands and fills fail too = DRAM side, not PCI; menu V read-back + live monitor |
| 19_v2.2b_good_card.LOG | 2.2 (second build) | dev 11 | known-good card: settling fixed the config fails; 41/42/44 MHz still "fail" on texture with 3dfx's delay = no margin at those clocks (2.3 reports it as a warning) |
| 20_v2.3_new_drams.LOG | 2.3 | dev 11 | all 4 frame buffer DRAMs REPLACED: same fault (lanes 1+3 bit 7), now 0s read as 1 next to a 1; 3dfx sizing 0 MB x5 |
| 21_v2.3_good_card.LOG | 2.3 | dev 11 | known-good card, texel-checked windows: 41/42/44/47 MHz have (almost) no working delay, neighbours wide windows (2.4 drops those clocks) |
| 22_v2.5_orig_drams.LOG | 2.5 | dev 10 | ORIGINAL DRAMs resoldered, two runs (2nd with REPLACED=fbdram). 4c: error stays on memory bit 7 in all read swap modes (FBI read path cleared), 93% of wrong cells wrong in every read; value map: only 1s lost (~50%), the same values every time, decided by bits 4/9/12 with the SAME weights on lanes 1 and 3 (48/33/31%) -> FBI |
| 23_v2.5_new_drams.LOG | 2.5 | dev 10 | FBI pins reflowed earlier, now NEW DRAMs (freeze spray afterwards: no change). Same fault; lane 3 partly random now (0s read as 1 10%), 14-16% of wrong cells change between reads. 2.5 still ranks FB bus 28% / FBI 57% (re-scored by 2.6: FBI 31%, by 2.8: FBI 18%) |
| 24_v2.6_fbi_swapped.LOG | 2.6 | dev 10 | **after the FBI swap: every memory/TMU/texture/clock test passes**, menu V read-back clean. Only FAIL: section 3, a 2.6 bug (ICS5342 pixel read mask reads ff; fixed) |
| 25_v2.16_with_voodoo2.LOG | 2.16 | dev 11 | the known-good Monster 3D (not the repaired card) with a Voodoo2 in the next slot (dev 12): every test passes in 13 s, the Voodoo2 is only a line in the device list |
| 26_v2.18_slow_line.LOG | 2.18 (test build) | dev 12 | December 2026, the repaired card with a new fault: texture chip U13, bit 7, wrong at 50 MHz only. This build still ranks the chip first (45%), 2.18 puts the joint or trace first |
| 27_v2.18_repaired.LOG | 2.18 (test build) | dev 12 | the same card after cleaning, a re-tinned trace and a new U13: 10 minutes at 50 MHz without an error |
| 28_v2.18_old_chip_other_card.LOG | 2.18 (test build) | dev 12 | the old U13 in the socket of another Monster 3D: 10 minutes at 50 MHz without an error, so the chip was most likely good |

2.2 corrected the picture: the FBI's own writes fail too (exact checks
in 4b), so the fault is between FBI and DRAM on FB_DATA_23 (DRAM FB-B
pin 10, FBI pin 53), not on the PCI side. At the time FB_DATA_55 (FB-D)
was blamed as well, see above.

Stable through all runs: frame buffer bit 7 of lanes 1 and 3 wrong
(~238,000 errors per full test), 1s read as 0 ~45 %, 0s rarely; PCI,
RAMDAC, FBI core, TMU (config 0x11) fine. See
[the repair story](../../docs/REPAIRS.md).

Owner's observations: the frame buffer is "lost" (3dfx sizing
0 MB) more often when the card is warm; flexing the board gives 1 MB or
0 MB; cooling down brings 2 MB back.

Outcome: the FBI (500-0003) was bad. A donor FBI fixed the card
(log 24). Not the DRAMs (two sets), not the joints (full reflow), not the
PCI side.
