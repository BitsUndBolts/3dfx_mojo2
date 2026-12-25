# 8 MB Voodoo1 with clip-on memory boards - real MOJO2 logs

A 4 MB Voodoo1 (FBI rev 2, TMU rev 1, ICS5342) with home-made clip-on boards
that add a second DRAM bank to the frame buffer and to the texture memory:
4 MB frame buffer + 4 MB texture memory. The clip-on boards have no 100 nF
decoupling capacitors per DRAM. Games run.

| File | Version | Note |
|---|---|---|
| 01_v2.6_nobank_tmumem2.LOG | 2.6 | Mod on. Frame buffer: ~45% of the cells wrong, only 0s read as 1, FFFF clean, same cells every read - because 2.6 tested the 4 MB frame buffer with DRAM banking OFF. 4b blamed the FBI's PCI FIFO (FBI 9%): with every bit failing, every AD line "follows" its errors (2.7: "whole memory bus"). Texture memory 2 MB: `SET SST_TMUMEM_SIZE=2` was left in AUTOEXEC.BAT (mojo also said 2 MB) |
| 02_v2.6_mod_removed.LOG | 2.6 | Clip-on boards removed (2 MB + 2 MB): everything passes |
| 03_v2.7_banked.LOG | 2.7 | Mod on, SST_ variables removed, DRAM banking on: everything passes, 3dfx sizing 4 MB + 4 MB, all 4 MB of texture memory tested |
| 04_v2.8_whole_fb.LOG | 2.8 | Mod on: section 4d tests every cell of the 4 MB frame buffer (99%): clean |
| 05_v2.16.LOG | 2.16 | Mod on: everything passes in 16 s (2.8: 33 s), all 4 MB of frame buffer and of texture memory tested. Menu V opened before any test: clean picture, every pattern reads back correctly |

Menu V (2.8, mod on): narrow stripes at the same few screen columns in every
pattern, filled with pixels from elsewhere, although every pattern reads back
correctly. Memory FIFO off (Q) and `SST_FASTMEM=0` did not help; without the
clip-on boards the picture was clean. `SST_FBIMEM_SIZE=2` (one 2 MB bank,
second bank still fitted) made it worse and read-back failed.

First blamed on the clip-on boards (no 100 nF per DRAM). Then the repaired
2 MB Monster 3D showed the same stripes in 2.8: a MOJO2 bug - menu V opened
before the tests let 3dfx video init run without the TMU config (wrong clock
and FT/TF delays), and later starts ran at 16 MHz. 2.9 fixes it, and
with 2.9 the 8 MB card shows a clean picture too: the clip-on boards were
never the cause.
