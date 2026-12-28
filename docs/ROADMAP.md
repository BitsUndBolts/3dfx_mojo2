# Roadmap

There is no schedule. MOJO2 is a hobby project and grows with the cards that end up on the bench.

## Ideas

- **More cards by name.** MOJO2 knows the chip names of the 3dfx reference card and the Diamond Monster 3D.
  Other cards can follow the same way, see [WIRING.md](WIRING.md).
- **Better ratings.** The percentages are rules of thumb. Every repaired card helps to tune them.
- **Faults that come and go.** MOJO2 should look at several passes before it blames a chip.
- **Which TF line is bad.** The bus from the TMU to the FBI is tested bit by bit, but MOJO2 cannot name
  the pin yet: which line carries which colour bit is not known.
- **A chip that is busy from power-on.** 3dfx's own start-up code gives up then, and MOJO2 can only say
  "3dfx init failed". It should name the chip.
- **Shorter log lines.** A few rare messages are still wider than the screen.
- **A fingerprint for each run,** to recognise a fault that another card had before.

## What MOJO2 can't do yet

- Cards with two TMUs: only the first one is tested. SLI is not tested either.
- A chip that blocks the PCI bus itself still freezes the PC. No program can catch that.
- Graphics clocks between 38 and 49 MHz are left out. Even good cards fail some of them, nobody knows why
  yet, and no game uses them.

## Version history

| Version | Date | What changed |
|---|---|---|
| 2.18 | Dec 2026 | New: hold one memory line for the multimeter (S, then H), with the pin, the voltage to expect and what it means. The live monitor checks texture memory and drawing, too, and `/WARM` runs it for minutes. Tells an open line from a leak, and names the select line when a whole chip is dead. `MOJO2.RES`, a short result for scripts and AI assistants. Test pictures and loops stop when the card hangs. Fixed: the memory chips of the Diamond Monster 3D have their right names (measured, no `?` any more), rating and most likely cause could name different parts, the clock keys in menu S could hang the TMU. New: a texture line that is too slow for games is named with its pins. MOJO2 takes replaced memory chips into account when it rates them. Clock readback for cards with a TI or AT&T RAMDAC. Fixed: Q in the test pictures did not turn the memory FIFO off |
| 2.17 | not released | Fixed: errors in the frame buffer were often blamed on the wrong memory chip, or on two chips instead of one. MOJO2 now knows which chip holds which pixel, and calls them FB-A to FB-D. New: find a frame buffer chip with a multimeter. The value map tells whether the data or the place in memory decides. Fixed: a bad PCI line was also reported as a short in the texture memory |
| 2.16 | Dec 2026 | A Voodoo2, Banshee, Voodoo3 or Voodoo4/5 is named as such, no longer taken for a Voodoo1 with broken PCI lines. Test pictures and scope loops are not started on a card that stopped answering. Warns when `MOJO2.LOG` cannot be written. Ignores `SST_BOARDS` |
| 2.15 | Dec 2026 | Stops within seconds when the card hangs and says where. A test stopped with ESC no longer counts as passed or failed. Finds frame buffer address faults. Ignores `voodoo.ini`. Fixed: wrong results in a second run, crashes in the report |
| 2.14 | Dec 2026 | Tells you which pins to reflow when the TMU or the texture memory is the suspect, and leaves out what you have already done |
| 2.13 | Dec 2026 | Calls the chips by their names on the board, new board view of the 3dfx reference card, finds a texture chip with a multimeter |
| 2.12 | Dec 2026 | Fixed: good cards were sometimes reported with 0 MB frame buffer |
| 2.11 | Dec 2026 | One EXE: DOS/32A built in, `DOS4GW.EXE` no longer needed |
| 2.10 | Dec 2026 | Finds shorted pins on the texture memory chips |
| 2.9 | Oct 2026 | Test pictures run at the same clock as games, clearer messages when no card is found |
| 2.8 | Oct 2026 | Every cell of the frame buffer tested (1, 2 or 4 MB) |
| 2.7 | Oct 2026 | Support for cards with 4 MB frame buffer and 4 MB texture memory |
| 2.6 | Oct 2026 | Takes earlier repair attempts into account, tests texture memory even if the frame buffer is faulty |
| 2.5 | Oct 2026 | New test: is the data stored wrong or read back wrong? |
| 2.2 - 2.4 | Oct 2026 | Health rating, one-page result, new test for the path data takes into the memory |
| 1.0 - 2.1 | Oct 2026 | First versions, written while repairing a corroded Monster 3D |
