# Native test build

MOJO2 is a DOS program, and DOSBox-X only emulates a Voodoo that works. The cards MOJO2 is made for
do not work, and the ones that fail worst (no clock, registers that read FFFFFFFF, a chip that hangs
halfway) are the ones no emulator offers. This folder builds the same sources as a Linux program
against a fake Voodoo, with gcc's AddressSanitizer and UBSan switched on, so that a wrong buffer
size or an endless wait shows up on a PC without a card.

It does not replace DOSBox-X or a real card: the fake card stores what is written to it and draws
nothing (its frame buffer tests pass, everything that needs the FBI to draw or the TMU to answer
fails), so it says nothing about whether a test measures the right thing.

## What is here

| File | What it does |
|---|---|
| `build.sh` | Compiles `src/` and `sst1/` with `gcc -m32`, ASan and UBSan into `build/native/`. Prints gcc's warnings about buffer sizes. |
| `fake.c` | The fake card: PCI configuration space, registers, an ICS5342 DAC, a keyboard that plays a script, and a clock that counts register accesses instead of seconds. `M2_FAKE` picks the behaviour (see the top of the file). |
| `shim/` | Stand-ins for the few DOS headers (`conio.h`, `i86.h`, `io.h`). |
| `run-fake.sh` | Runs `/AUTO` and the whole menu against every fake card, and a session in which a fault is there in the first run and gone in the second. One line per run. |
| `replay.c`, `replay-sims.sh`, `dump-r.patch` | Runs every `/SIM` fault in DOSBox-X, keeps the results, and replays the verdict (health estimate, diagnosis, result page) natively for all 9216 combinations of the menu C settings. Needs Open Watcom and DOSBox-X. |

`test/run-dosbox.sh` and `test/run-sims.sh` (one folder up) run the real `MOJO2.EXE` in DOSBox-X
without a window; `test/sims.list` is the list of simulated faults.

## How to use it

```
sudo apt install gcc-multilib dosbox-x xvfb
test/native/build.sh
test/native/run-fake.sh
WATCOM=/path/to/openwatcom test/native/replay-sims.sh
```

A run is clean when its line says `asan=none` and `hang=0`. `virt` is the time spent polling
registers, counted as one microsecond per access: MOJO2's own estimate is 1,000,000 status reads
per second on a real PCI bus. It is the number to look at for "would this card keep the user
waiting".

## What it found (December 2026, MOJO2 2.14)

- two buffers that were too small for the text written into them (the value-map sentence in the
  diagnosis, the list of failed tests on the RESULT page)
- 3dfx's init waiting 4009 times for a chip that never answers: 4 billion status reads before the
  first result
- an array index taken straight from `SST_FBIMEM_SIZE`
- findings of a first run that were printed again after a second, clean run in the same session

It cannot show everything: the first version of the hang handling in 2.15 passed all of this and froze
a real PC, because it went on writing to a chip that did not answer. Try changes to the waiting code on a
real card, with `/SIM:hang:4` to `/SIM:hang:10`.
