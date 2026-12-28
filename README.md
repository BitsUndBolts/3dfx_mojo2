<p align="center"><img src="img/MOJO2.png" alt="MOJO2" width="420"></p>

# MOJO2

MOJO2 helps you repair a broken 3dfx Voodoo Graphics card (the first one, also called
Voodoo1). It runs on plain DOS, tests every part of the card and tells you where to look:
which chip is the likely troublemaker, often down to the pin.

The project started with a corroded Diamond Monster 3D on my bench. The card was clearly
broken, but no tool could tell me *what* was broken. MOJO2 is the tool I was missing.

![The end of a MOJO2 run: pins 36 and 37 of chip U1 are shorted](img/screen-result.png)

This is a simulated example, but I had exactly this fault on a real card: two pins of a memory
chip were touching each other, hidden underneath the chip.

## What you need

- A PC with a PCI slot, your Voodoo card, and a second graphics card for the normal picture
- Plain DOS (MS-DOS or FreeDOS), without Windows or EMM386
- A multimeter

That really is all. Both cards I have repaired with MOJO2 so far were diagnosed with a
multimeter, no oscilloscope or logic analyzer needed.

## Getting started

Download the latest version from the
[Releases page](https://github.com/BitsUndBolts/3dfx_mojo2/releases), unpack it on your DOS PC and
start `MOJO2`. You will see this menu:

![The MOJO2 menu](img/screen-menu.png)

Choose **Run all tests**. A good card takes less than a minute. At the end you get a one-page result with the
most likely cause. Everything MOJO2 found along the way is saved in `MOJO2.LOG`.

If you have a card based on 3dfx's reference design or a Diamond Monster 3D, select it under
**This card** in the menu. MOJO2 can then call the chips by the names printed on your board,
like "U1" in the picture above.

## How to read the result

The line with the percentages is the **health rating**. Every part of the card gets one: the two
3dfx chips (FBI and TMU), the memory chips, the RAMDAC, and the "board", which means the
traces and solder joints between them.

Think of it as a list of suspects. All parts start out as probably fine. Each test then adds
evidence for or against them, and the rating goes up or down:

| Rating | MOJO2 says | What it means |
|---|---|---|
| 75% and more | probably OK | Leave it alone for now |
| 40% to 74% | check | Could be involved, worth a look |
| below 40% | SUSPECT | Start here |

One broken part often makes several tests fail. A bad memory line, for example, also ruins
tests that have nothing to do with memory. The health rating takes this into account, so look
at the *weakest part* first and not at the number of failed tests.

The log lists the reasons behind each rating. Do read them: the percentages come from rules of
thumb, not from statistics over hundreds of repaired cards. MOJO2 gives you a good place to start,
but it can be wrong.

## Finding the fault

**Start with what MOJO2 names.** Take the card out of the PC and measure the pins from the result
with your multimeter. Are two of them connected that shouldn't be? Is a line interrupted between
the two chips? If you are not sure whether a reading is normal, measure the same pin on a
neighbouring memory chip and compare.

**Look closely.** Corrosion, a lifted pad, a bit of solder between two legs: many faults are visible
once you know where to look.

**Only reflow when there is a reason to.** If a bad solder joint is likely, MOJO2 tells you which pins
to reflow. And if the evidence points to the inside of a chip, it says so, because then a reflow
won't help.

**Run the tests again after every change.** You will see right away if it made a difference.

If you are stuck, or the log looks like gibberish to you, let an AI assistant help. Give it your
`MOJO2.LOG` together with `AIGUIDE.TXT` from the download, which explains to an AI how to read the
results. It can also look through the source code here to understand what a test does.

### Which pin is where?

Open the [board view](docs/voodoo1-boardview.html) in your browser (download the file first). Click a
pin to see where it leads.

[![The board view](img/boardview.png)](docs/voodoo1-boardview.html)

### Tools for the harder cases

Most of the time you won't need these. They are in the menu if you do:

| Tool | When it helps |
|---|---|
| **Test pictures** (V) | All tests pass, but the picture on the monitor is wrong. Shows colour bars and other patterns directly from the Voodoo. |
| **Hold one line** (S, then H) | MOJO2 found a bad memory line and you want to measure it. It holds the line high or low and shows the pin, the voltage to expect and what a wrong one means. |
| **Live monitor** (S, then 9) | You suspect a bad contact. It keeps testing the memory and beeps on errors while you gently press on a chip, warm it up or cool it down. |
| **Find a texture memory chip** (S, then B) | MOJO2 doesn't know your card and you want to know which chip it is talking about. The data pins of one chip go high, and your multimeter shows you which one. |

Be careful when you measure on a running card. A probe that slips can short two pins and kill a chip.

### Tell MOJO2 what you have already tried

A repair rarely works out on the first attempt. Under **This card** in the menu you can note what
you did, and MOJO2 takes it into account:

| What you did | What MOJO2 makes of it |
|---|---|
| Replaced a chip, but the fault is still there | That chip is hardly a suspect any more. The others move up the list. |
| Reflowed or resoldered the pins of a chip | A bad solder joint there becomes less likely. |
| Used freeze spray on the running card | If the fault changed, a bad contact is more likely. If nothing happened, it points to a damaged chip. |

## Good to know

- MOJO2 is made for the Voodoo1 only. It does not work with a Voodoo2 or Voodoo Rush.
- Many Voodoo1 cards use the board layout of 3dfx's reference card, others have their own. I have
  used MOJO2 on both kinds.
- It will keep growing with the cards and faults that end up on my bench.

## Want to know more?

- [Repair stories](docs/REPAIRS.md): how the two cards were fixed, including the wrong turns
- [How it works](docs/HOW-IT-WORKS.md): how a Voodoo1 is built and what each test does
- [Roadmap](docs/ROADMAP.md): what is planned and what has changed

## Building it yourself

You need [Open Watcom 2](https://github.com/open-watcom/open-watcom-v2). Set the `WATCOM` environment
variable to its folder, then run `build.bat` on Windows or `./build.sh` on Linux. The finished program
ends up in `dist/`. No Voodoo at hand? DOSBox-X can emulate one: `dosbox-x -conf test/dosbox-x.conf`.

## Credits and license

MOJO2 is made by Alex from [Bits und Bolts](https://www.youtube.com/@bitsundbolts), written together with
Claude (Anthropic). It uses the SST-1 initialisation code that 3dfx released as open source, and the name
is a nod to 3dfx's own little `mojo` tool.

The pin information was collected by the retro community. Special thanks to the
[Voodoo1 pinout thread on Vogons](https://www.vogons.org/viewtopic.php?t=97332) and to ZX-C64 for the
Obsidian 50SB Pro replica.

MOJO2's own code is under the [MIT License](LICENSE). The 3dfx code has its own licence, and `MOJO2.EXE`
contains the DOS/32A extender. The details are in [THIRD_PARTY.md](THIRD_PARTY.md). This product uses
DOS/32 Advanced DOS Extender technology.

This is a hobby project and not affiliated with 3dfx, NVIDIA, Diamond Multimedia or any other
manufacturer.
