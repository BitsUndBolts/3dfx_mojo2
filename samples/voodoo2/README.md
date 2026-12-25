# Voodoo2 (Diamond Monster 3D II) - real MOJO2 logs

MOJO2 is made for the first Voodoo (Voodoo Graphics, PCI ID 121A:0001) only. These logs
show what it says when the 3dfx card in the PC is a Voodoo2 (121A:0002), alone, without
a Voodoo1. PC: 440BX board, Celeron 1.2 GHz.

| File | Version | Note |
|---|---|---|
| 01_v2.15_wrong_diagnosis.LOG | 2.15 | 2.15 took the card for a Voodoo1 with two broken PCI lines (AD16, AD17): its ID is two bits off the Voodoo1's. Wrong: the card is fine |
| 02_v2.16.LOG | 2.16 | 2.16 names the card, says that it cannot test it, and rates no part |

With a Voodoo1 in the PC as well, MOJO2 tests the Voodoo1 and only lists the Voodoo2:
[`../monster3d/25_v2.16_with_voodoo2.LOG`](../monster3d/25_v2.16_with_voodoo2.LOG).
