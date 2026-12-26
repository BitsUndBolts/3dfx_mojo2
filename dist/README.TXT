MOJO2 2.18 - find the fault on a 3dfx Voodoo1
=============================================

MOJO2 tests every part of a 3dfx Voodoo Graphics card (Voodoo1) and tells
you where to look: which chip is the likely troublemaker, often down to
the pin. A multimeter is usually all you need to follow it up.


Getting started
---------------
1. Boot plain DOS. HIMEM.SYS is fine, EMM386 and Windows are not.
2. Start MOJO2.
3. Choose "Run all tests" (A). A good card takes less than a minute, a
   faulty one can take longer.

At the end you get a one-page result with the most likely cause. All the
details are saved in MOJO2.LOG, in the folder you started MOJO2 from.
MOJO2.RES next to it is the short version for scripts and AI assistants. The
long memory tests can be stopped with ESC; a test you stop counts as not
run ([ -- ]).

If the card hangs, MOJO2 stops after a few seconds and tells you in which
test. Switch the PC off and on before you try again.


Reading the result
------------------
The line with the percentages is the health rating. Every part of the card
gets one. "Board" means the traces and solder joints between the chips.

All parts start out as probably fine. Each test then adds evidence for or
against them:

  75% and more   probably OK   leave it alone for now
  40% to 74%     check         could be involved, worth a look
  below 40%      SUSPECT       start here

One broken part often makes several tests fail. So look at the weakest
part first, not at the number of failed tests. The log lists the reasons
behind each rating. The percentages are rules of thumb, not statistics:
MOJO2 gives you a good place to start, but it can be wrong.

FBI       the 3dfx chip that talks to the PC and draws the picture
TMU       the 3dfx chip that handles the textures
FB DRAM   the four memory chips of the FBI (frame buffer)
TEX DRAM  the four memory chips of the TMU (textures)
RAMDAC    turns the finished picture into the signal for the monitor


Finding the fault
-----------------
- Take the card out and measure the pins MOJO2 names. Are two of them
  connected that shouldn't be? Is a line interrupted? If you are not sure
  what is normal, measure the same pin on a neighbouring memory chip.
- On some cards a good memory line reads about 47 ohm instead of 0, because
  there is a small resistor in it. A beeper may stay silent then.
- Look closely for corrosion, lifted pads and solder bridges.
- Reflow only when a bad solder joint is likely. MOJO2 tells you which pins.
- Run the tests again after every change.

If you are stuck, give MOJO2.LOG and AIGUIDE.TXT to an AI assistant and let
it help you.

NETLIST.TXT lists every connection on the card. The same as a picture you
can click is the board view on the GitHub page:
https://github.com/BitsUndBolts/3dfx_mojo2


This card (C)
-------------
Card wiring: tell MOJO2 which card you have, and it calls the chips by the
names printed on the board. It knows the 3dfx reference card (600-0012-04)
and the Diamond Monster 3D. The names on the Monster 3D are not confirmed
yet and carry a "?". For any other card leave it at "not chosen".

What you have already tried: tick the chips you replaced and the pins you
reflowed, and note what freeze spray did. MOJO2 takes it into account and
stops blaming parts that are new.

Everything is saved in MOJO2.CFG.


Test pictures (V)
-----------------
For cards that pass all tests but show a wrong picture. The monitor
switches to the Voodoo and shows colour bars and other patterns. SPACE goes
to the next one, ESC back to the menu.

The bottom right corner says whether the picture is correct in the memory
of the card (READBACK OK). If it is, but the monitor shows something else,
the fault is on the way to the monitor: RAMDAC, connector or cable.


Scope / meter loops (S)
-----------------------
Helpers for measuring on the running card. Be careful: a probe that slips
can short two pins and kill a chip.

  H  Hold one memory line high or low. When a test found a bad line, MOJO2
     starts with it: it shows the pin to measure, the pins next to it, the
     voltage to expect and what a wrong one means. N goes to the next bad
     line.
  9  Live monitor. Tests the frame buffer, the texture memory and the
     drawing without a pause and beeps on errors. Press gently on a chip,
     warm it up or cool it down: when the count changes, you are close to
     the fault.
  B  Find a texture memory chip with a multimeter. The data pins of one
     chip go high. Measure pin 3, 4, 8 or 9 of each texture chip against
     ground (DC volts), and stay away from pins 1, 6 and 20 (+5 V).
  Most of the others are meant for an oscilloscope. They keep one bit, one
  chip or one bus busy, so that you can follow the signal.


Command line
------------
  MOJO2                 the menu
  MOJO2 /AUTO           run all tests and exit
  MOJO2 /LONG           test the memory more thoroughly (takes longer)
  MOJO2 /V              more details in the log
  MOJO2 /WARM:10        run all tests, then check the card for 10 more
                        minutes at the speed games use. For cards that
                        only fail when they are warm
  MOJO2 /HOLD:B:7:1     hold bit 7 of frame buffer chip FB-B high for the
                        multimeter (T0 to T3 = the texture memory banks)
  MOJO2 /AUTO /SIM:...  pretend the card has a fault, for example
                        /SIM:texshort:0:12:13 (two pins of a texture
                        memory chip shorted) or /SIM:tmudead

What each test does, and all the faults you can simulate, is described in
docs/HOW-IT-WORKS.md on the GitHub page.


If the memory size looks wrong
------------------------------
Check AUTOEXEC.BAT for lines like SET SST_TMUMEM_SIZE=2 or
SET SST_FBIMEM_SIZE=2. They override the detection, for MOJO2 and for
every game. MOJO2 lists them in section 2 of the log. (A VOODOO.INI file is
ignored by MOJO2, but some games read it.)


Licence
-------
MOJO2 is made by Alex (Bits und Bolts), written together with Claude. It is
free under the MIT License. It contains 3dfx's open-source SST-1 init code
(3DFX GLIDE Source Code General Public License). All texts are in
LICENSE.TXT.

This product uses DOS/32 Advanced DOS Extender technology.

MOJO2 is a hobby project and not affiliated with 3dfx, NVIDIA or any card
maker.
