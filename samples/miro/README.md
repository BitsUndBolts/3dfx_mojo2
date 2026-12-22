# miroHiScore 3D (6 MB) - real MOJO2 logs

Second card, Voodoo1 with 2 MB frame buffer + 4 MB texture memory
(FBI rev 2, TMU rev 1, ICS5342). The owner remembers a black picture in
the past.

| File | Version | Note |
|---|---|---|
| 01_v2.3.LOG | 2.3 | every test passes, menu V read-back clean (picture visible). Clock sweep: textures fail at EVERY FT/TF delay from 38 to 49 MHz and at 55 MHz (TMU config still reads back), wide windows at 16-36 and 50/52 MHz. 50 MHz (games) has margin 2. |

Open: does the black picture come back in games (Tomb Raider DOS / Windows)?
If it does while MOJO2's menu V shows a picture: check the pass-through
cable and video switch, and the clock the game's driver sets (SST_GRXCLK).
