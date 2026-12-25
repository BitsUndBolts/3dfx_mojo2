# Third-party parts

MOJO2's own files (`src/`, `docs/`, `dist/*.TXT`, `samples/`, `test/`, `website/`,
the pictures in `img/`, the build and publishing scripts, `inc/init.h` and
`sst1/fxdpmi.h`) are under the [MIT License](LICENSE). These parts are not:

## 3dfx SST-1 init code: `sst1/` and `inc/`

Copyright 3dfx Interactive, Inc. 1999. Licence:
[3DFX GLIDE Source Code General Public License](licenses/3DFX-GLIDE.txt).
Anyone who copies, distributes or modifies this part can only do so under that
licence. It comes without any warranty. The code is compiled into `MOJO2.EXE`;
its source is in this repository, next to the program.

It comes from 3dfx's open-source release of 1999
([github.com/sezero/glide](https://github.com/sezero/glide) is a maintained copy).
Files MOJO2 changed; each one carries the same note in its header:

| File | Date | Change |
|---|---|---|
| `sst1/util.c` | 22 Oct 2026, 23 Dec 2026 | Every idle loop gives up after a bounded number of status reads, sooner when several in a row gave up, and tells MOJO2 about it |
| `sst1/dac.c` | 26 Oct 2026 | `mojo_trace()` calls in the ICS5342 clock setup, for the `/TRACE` step log |
| `sst1/dac.c` | 22 Dec 2026 | The FBI leaves its reset after a graphics clock change with pushes onto the PCI FIFO disabled (`sst1InitReleaseGrx()`); before, some cards ignored every drawing command afterwards |
| `sst1/sst1init.c` | 22 Dec 2026, 23 Dec 2026 | `sst1InitShutdown()` closes the PCI library last, so the shutdown runs to its end; `voodoo.ini` is no longer looked for |
| `sst1/video.c` | 26 Oct 2026 | `mojo_trace()` calls after the clock change, for the `/TRACE` step log |
| `inc/init.h` | 22 Oct 2026 | Replaced by MOJO2's own file: only `myGetenv()` is needed |
| `sst1/fxdpmi.h` | 22 Dec 2026 | Replaced by MOJO2's own, empty file: Open Watcom needs nothing from it |

"Glide" is a trademark of 3dfx Interactive. This project uses the word only to
name the licence and the software that games use.

## DOS/32A: inside `MOJO2.EXE`

This product uses DOS/32 Advanced DOS Extender technology.
Copyright (C) 1996-2006 by Narech K. Licence: [licenses/DOS32A.txt](licenses/DOS32A.txt).
The extender comes with Open Watcom, which links it into the EXE.

## Archivo font: `website/assets/archivo.woff2`

Copyright 2020 The Archivo Project Authors
([github.com/Omnibus-Type/Archivo](https://github.com/Omnibus-Type/Archivo)).
Licence: SIL Open Font License 1.1, its text is next to the file
(`website/assets/archivo-LICENSE.txt`). Only the website uses the font.
