# 3Dfx reference board 600-0012-04 - real MOJO2 logs

2 MB frame buffer + 2 MB texture memory (FBI rev 2, TMU rev 1, ICS5342), the card whose
memory wiring was traced ([docs/WIRING.md](../../docs/WIRING.md)). It had PCB damage and two
shorted pins under U1, see [the repair stories](../../docs/REPAIRS.md); these logs are from
after the repair. PC: 440BX board, Celeron 1.2 GHz, `CARD=refboard`.

| File | Version | Note |
|---|---|---|
| 01_v2.13.LOG | 2.13 | every test passes |
| 02_v2.13_sim_texshort.LOG | 2.13 | the same card with a simulated fault, `/SIM:texshort:3:12:13`: MOJO2 names U4 and pins 36/37 |
