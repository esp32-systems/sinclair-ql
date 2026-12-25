# Sources

No code was copied from another emulator.

## The framework

| Source | Used for |
| --- | --- |
| commander-x16, `2750120` (the owner's) | common, display, usb, hid, keyboard, sound, storage, roms, network, the build and the runtime |
| atariste, `a7d1cc8` (the owner's) | `cpu68k` and its debugger, which was this project's to begin with |
| dai (the owner's) | The menu, settings and much of `control` and `control.py` |

## Others' work

| Source | Used for |
| --- | --- |
| The QL Technical Guide | The hardware, and QDOS's device drivers |
| Minerva's source, github.com/SinclairQL/Minerva | The names of the 8049's commands and their parameters |
| sQLux, github.com/SinclairQL/sQLux | Read, to learn how the 8049 behaves, its sound above all. Not copied |
| MAME's `ql.cpp` and `zx8301.cpp` | Read, for the registers and the joysticks. Not copied |
| SingleStepTests' 680x0, and Musashi (both MIT) | The processor's tests. Downloaded when they are run, and not in the repository |

## The licence, and what may be published

- **MIT** (`LICENSE`), with the parts by others in `NOTICE`.
- **These aren't in the repository**, and may not be ours to publish. The owner's copy has them :

| In | What |
| --- | --- |
| `documents/reference/roms` | The ROMs, and Sinclair's others as the QL/Next has them, changed for its 4MB |
| `disks` | Microdrive images : Psion's four programs, games and adventures |
