# Clock sweep 38-49 MHz - why these clocks are not tested

Real MOJO2 logs from one good Voodoo1 (FBI rev 2, TMU rev 1, ICS5342,
2 MB / 2 MB), 26 Oct 2026. Test 8 now only uses 16-36, 50, 52 and 55 MHz.

| File | Version | Note |
|---|---|---|
| 01_all_clocks_pass.LOG | 2.5 | all tests (A), every clock 16-55 MHz passes |
| 02_fail_40_43_46_49.LOG | 2.5 | same card, all tests (A) after a power cycle: 40, 43, 46, 49 MHz fail with every texel wrong at every FT/TF delay, TMU config still reads back |
| 03_other_pll_pairs.LOG | 2.5 + experiment | test 8 alone, with a temporary section 10b: every clock also made with a second PLL M/N pair (43 and 49 MHz: same frequency, other divider). The failing clocks fail the same way with both pairs, the others pass with both |

The same pattern was seen on a known-good Monster 3D (41 42 44 47 49 MHz,
`../monster3d/17_v2.2_good_card.LOG`) and on the miro HiScore 3D (38-49 and
55 MHz, `../miro/01_v2.3.LOG`): narrow bands (45 fine, 46 failing), a different
set per card and run. It follows the frequency, not 3dfx's PLL values, and no
game uses these clocks (3dfx's drivers run at 50 MHz).
