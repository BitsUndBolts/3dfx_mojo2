# Repair stories

Two broken Voodoo cards, and how they came back to life. Neither repair went in a straight line,
and that is why they are here: the wrong turns taught MOJO2 more than the right ones.

## Two pins that touched each other (December 2026)

This card, built on 3dfx's reference design, had a rough life. Its circuit board was damaged and I had
already repaired the broken traces. It was recognised again, but its texture memory was not.

MOJO2 found the frame buffer, the FBI and the connection to the TMU in good order. Only two texture bits
were wrong, numbers 12 and 13. At that time (version 2.9) MOJO2 blamed the data lines between the two
3dfx chips. That was wrong.

The log held the real answer. Only every fourth texel was affected, and always when bit 12 and bit 13 were
supposed to be different. In that case both came back as 1. The Voodoo spreads its texture memory over four
chips in just this pattern, so it had to be a single chip with two data pins shorted together: pins 36 and
37, right next to each other.

There was nothing to see from the outside. I lifted the chip and found a loose solder pad underneath that
touched its neighbour. After cleaning up and putting the chip back, every test passed.

**What MOJO2 learned:** it now recognises shorted memory pins by itself and tells you the chip and the
pins. The picture in the [README](../README.md) shows how that looks. You can try it without a broken card:
`MOJO2 /AUTO /SIM:texshort:0:12:13`.

## The corroded Monster 3D (October 2026)

This is the card MOJO2 was written for. One data bit of the frame buffer was unreliable: bit 7, on two of
the four memory chips. About half of the time a 1 came back as a 0. The fault got worse when the card was
warm, and bending the board a little changed it, too. All of that sounds like a bad solder joint.

So I went through the usual steps:

| What I tried | Result |
|---|---|
| Another PCI slot | no change |
| Resoldered the four frame buffer chips | no change |
| Measured the traces from the FBI to the memory | all fine, 0 ohm |
| Reflowed all 240 pins of the FBI | no change |
| Freeze spray | no change |
| Replaced all four memory chips with new ones | no change |

What finally helped was a closer look at *when* the bit failed. MOJO2 got a new test for this. It writes
every possible value to the memory and checks which ones come back wrong. The failures were not random at
all: it was always the same values, and they were the same on both memory chips.

Two separate memory chips with separate traces don't fail in exactly the same way by chance. The only part
they share is the FBI. I replaced it with one from a donor card, and the Monster 3D has passed every test
since then.

**What MOJO2 learned:** when two memory chips show the same failure pattern, it now suspects the FBI. It
also asks what you have already tried, because a fault that survives new memory chips and a reflow is
probably inside a chip.

All the logs of this repair, from the first run to the last, are in
[`samples/monster3d`](../samples/monster3d).
