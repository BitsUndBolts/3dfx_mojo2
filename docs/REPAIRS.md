# Repair stories

Two broken Voodoo cards, and how they came back to life. Neither repair went in a straight line,
and that is why they are here: the wrong turns taught MOJO2 more than the right ones.

## Two pins that touched each other (December 2026)

This card, built on 3dfx's reference design, had a rough life. Its circuit board was damaged and I had
already repaired the broken traces. It was recognised again, but its texture memory was not.

MOJO2 found that only the texture memory was faulty. But at that time (version 2.9) it blamed the
connection between the two 3dfx chips. That was wrong.

The log held the real answer. All errors came from one of the four texture memory chips, and from two of its
data pins. Whenever these two should have been different, they came back the same, as if somebody had
connected them: pins 36 and 37, right next to each other.

There was nothing to see from the outside. I lifted the chip and found a loose solder pad underneath that
touched its neighbour. After cleaning up and putting the chip back, every test passed.

**What MOJO2 learned:** it now recognises shorted memory pins by itself and tells you the chip and the
pins. The picture in the [README](../README.md) shows how that looks. You can try it without a broken card:
`MOJO2 /AUTO /SIM:texshort:0:12:13`.

## The corroded Monster 3D (October to December 2026)

This is the card MOJO2 was written for. One data line of its memory was unreliable, and it got worse when
the card was warm. That sounds like a bad solder joint.

So I resoldered the memory chips, reflowed all 240 pins of the FBI and finally put in four new memory chips.
Nothing changed. MOJO2 pointed at the only thing left on that line: the FBI. I replaced it with one from a
donor card, and the fault was gone.

Two months later the card had a new fault, this time in the texture memory. MOJO2 named the memory chip U13.
The solder joints looked good and measured as they should, but one of the traces next to the chip was
discolored. I cleaned everything, re-tinned that trace and put in a new memory chip. Now the card passes
every test again.

The old chip works fine in another card. So the chip was most likely good, and the corrosion was the real
problem. A corroded card can pass every test and still fail again a few weeks later.

**What MOJO2 learned:** it asks what you have already tried, so that it does not send you back to the same
part. And it now finds a fault that only shows at full speed.

The logs of both repairs are in [`samples/monster3d`](../samples/monster3d).
