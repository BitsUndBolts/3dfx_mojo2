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

This is the card MOJO2 was written for. One data line of the frame buffer was unreliable: bit 7 of one of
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

So the memory chips were not it, the traces were good and the joints had all been redone. MOJO2 pointed at
the only thing left on that line: the FBI. I replaced it with one from a donor card, and the Monster 3D has
passed every test since then.

But MOJO2 was right for the wrong reason. It said that two separate memory chips failed in exactly the same
way, and that only the FBI could do that. In December I measured with a multimeter which chip really holds
which pixel. The "two chips" were one and the same, counted twice. The Monster 3D had one bad data line,
FB_DATA_23, and at its end one bad connection inside the FBI.

**What MOJO2 learned:** it asks what you have already tried, because a fault that survives new memory chips
and a reflow is probably inside the FBI. Since version 2.17 it knows which chip holds which pixel. And if two
chips really do fail alike, it takes that as a hint, not as a proof.

Later the old logs gave away one more thing. The line did not lose some of the 1s, it carried no data at all:
bit 7 read 1 equally often, whatever was written. The new memory chips only changed how often. Up to version
2.17 MOJO2 took such a line for a leak. Since 2.18 it says "no data gets through", and this repair is a fixed
test (`test/repair-steps.sh`): with every step the FBI has to move up the list.

All the logs of this repair, from the first run to the last, are in
[`samples/monster3d`](../samples/monster3d).
