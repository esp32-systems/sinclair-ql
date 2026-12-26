# AI status

**Version 1.1 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Read this first. It is for whoever picks the project up.

## What it is

An emulator of the Sinclair QL, for the Olimex ESP32-P4-PC and for the PC with SDL3. Steps 1 to 11 of the plan are done (`plans.md`). Next is the hard drive.

It follows the reference design, `/aux/systems/common/reference.md`.

## Where things are

| | |
| --- | --- |
| `source/ql` | The application : options, ROMs, keys, menu, settings |
| `source/components/ql` | The machine : `components/ql.md` has its files |
| `source/components/cpu68k`, `zx8301`, `zx8302`, `ipc` | The 68000, the picture, the clock and interrupts, the 8049 |
| The other components | The X16's |
| `documents/reference`, `disks` | The ROMs, and the cartridges it was tried with. Not committed |

## Working rules

- **The board is shared.** Use it only when the owner says so for that time. `make compile` is always all right.
- Build for the PC and the board, and run `tests.md`, before each commit.
- **Commit at the end of each stage, and push it.** It is https://github.com/esp32-systems/sinclair-ql. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- Change a document in the same commit as what it describes. Take things out of `todo.md` when they are done.
- **The 68000 is shared with the Atari ST.** A change to one should be made to the other.
- No code is copied from other emulators.

## Known traps

- JS throws away a key pressed before its F1 or F2 question is up. So the start key is timed from the driver ROM's start, in the processor's cycles.
- JS only looks for a ROM at $C000, not $10000, so Toolkit II can't be beside the driver ROM. The driver ROM copies it to memory.
- The vectors from $100 on hold an address less $4000, but those below, and $110 and $116, the address itself.
- With no cartridge the gap interrupt has to come back at once, or the ROM waits for ever.
- Calling a procedure from a `FOR` that is all on one line ends the loop. That is SuperBASIC, with either ROM.

## History

What follows was written as it was done, from 14th December 2026. Names of files and keys in it are those of the time.

### Done

| Step | | Where |
| --- | --- | --- |
| 1-4 | Skeleton, CPU, the machine booting, the IPC (keyboard) | merged |
| 5 | The debugger (F10), always in the `ql` app | PR #9, merged |
| - | The display at 1024 x 768 60Hz, the QL at its 4:3 shape | PR #10, merged |
| 6 | `control.py` : type, screen (font matching), ready, regs, peek, poke, reset | PR #11 |
| 7 | The driver ROM and the drives : directories and MDV images | PR #12, merged |
| 8 | The drive menu (F12), the MDV1_ / MDV2_ popups (F7 / F8), `ql.cfg` ; MDV images from other tools | PR #12, merged |
| - | `software/` in the repository ; Toolkit II built in | PR #13, #14, merged |
| 8 | `MOUNT` (SuperBASIC, in the driver ROM) | PR #15, merged |
| 9 | Sound (BEEP), joysticks ; KEYROW (done before) | PR #16, merged |
| 10 | Timing : the speeds, the 68008's bus at 7.5MHz | PR #17, merged |

### Step 8, as it stands

- `ql_drivemenu.c` : F12, the drives, ROM (resets), speed (7.5, 10, 16, 20MHz / unlimited), start mode (Ask / 1 / 2), reset. F7 / F8 : the file list for MDV1_ / MDV2_. Drawn with the ROM's font (`QLFontAddress()`), redrawn only after a key. Not opened while the debugger is showing.
- `ql_config.c` : `ql.cfg` read at start (then the command line overrides it), written at each change in the menu. `QLSetRom()` changes the ROM. `-minerva` added.
- Checked on the PC, headless : `ql.cfg` chooses the ROM, the start key and the drives ; `-minerva`, `-mdv2` override it.
- The menu checked (16th December 2026) on the PC (headless) and the board, by `control.py key` (new : presses the PC keyboard's keys, F7-F12 too) and `shot` : every item, the file list, F7 / F8, closing, both ROMs, and `ql.cfg` read back at the next start.
- Changed then : four drives, MDV1_ to MDV4_ (`QL_DRIVES`) ; left / right change the ROM, speed and start, a new ROM being used when the menu closes ; only the rows that change are drawn (the whole menu flashed at each key) ; the text a line lower in its row.
- MDV images : a file's header from its own block 0 (Psion's directories have type 0) ; sectors with a bad header checksum but a good block header checksum ; byte swapped images. Of `software/mdvs`, all but `Mdv*Dump` ones (pi, urql, ql_pawn_*) and asimov now read. pitman, qstar, crazy, crazy2 and picole need Toolkit II (`TK2_EXT`, `LRESPR`, `EW`) : now built in, put in the resident procedure area by the driver ROM (`documents/roms.md`). Pitman and QStar checked with both ROMs. The start key (F1 / F2) is timed from the driver ROM's start (TRAP_STARTED) : under JS, Toolkit II's start up lost the one pressed before.
- On the board : Quill (`quill.mdv`, its boot changed to `MDV=1` ; `software/mdvs/psion/quill.mdv` replaced) boots from MDV1_ with JS, from `ql.cfg` at power on.
- Step 7 on the board : a directory drive (DIR, LRUN, SAVE, DELETE) checked.
- `MOUNT drive [,name$]` : CA.GTSTR, then TRAP_MOUNT. The vectors $110 and $116 hold the routines' addresses (`jsr (a2)`), not less $4000.
- Demos (step 15) : SuperBASIC wherever possible.
- Step 9 : `ipc_sound.c`, the beeper (it behaves as sQLux's model of the 8049, documents/library/ipc.md ; the code rewritten, 16th December) ; BEEPING checked with both ROMs headless, the frequencies in a test harness. Joysticks : gamepads and the keypad press the cursor keys / SPACE and F1-F5.
- Step 10 : the speeds, `QLSetSpeed()` : 68000 cycles in each frame, shared out over the lines. 7.5MHz is 7.5MHz / 1.77 (`QL_BUS_FACTOR`) : the 68008's extra 4 cycles for each word, measured running SuperBASIC (the same with both ROMs). The ZX8301's contention isn't worked out (about a third of the bus traffic is to the base 128K : perhaps 10-20% more), and nothing is at the other speeds. `-speed`, the drive menu, `ql.cfg`. The start key is pressed only after the driver ROM's start, and after 7.5 million cycles at any speed (JS lost an earlier press at 7.5MHz). Measured, 900 passes of a BM7-like loop : 7.5MHz 36s on the PC, 38s on the board ; unlimited under 1s on the PC, 7s on the board (about 5.4 x a QL).
- Step 11 : `ql_serial.c`, SER1 on UEXT / TCP 6511 ; the ZX8302's transmitter and baud clock ($18021 bit 7 : Minerva's BAUD waits for it), the IPC's receive.
- Memory size (16th December) : 128K, 384K, 640K or 896K (the default), in the drive menu (used when it closes, with a reset), `ql.cfg` (`memory`) and `-memory`. `-ask` added, so every menu setting has an option. Checked on the PC with both ROMs ; it builds for the board, not run there.
- Decided : the driver ROM stays at $C000. JS doesn't look for a ROM at $10000 (only $C000, then $C0000 up), Minerva does.

### To do next

1. Check the sound by ear, on the PC and the board (the beeper was rewritten on 16th December). The gamepad (081f:e401) is checked on the board, with `KEYROW(1)` ; the keypad, a second gamepad, and gamepads on the PC are not.
2. Step 11's serial on the board : join UEXT pins 3 and 4 (or a 3.3V adapter) and send. Done and checked on the PC, both ROMs (documents/library/serial.md). Then **step 12**, the hard drive (`WIN1_`, a directory).
3. Not done in step 7 : DIR of a subdirectory alone (`dir mdv1_games_` lists the whole drive). (RENAME, from Toolkit II, works on both kinds of drive.)

### Notes

- 16th December : `source/library` is now `source/components` ; `hello` and the test apps are gone. The BCD arithmetic (`cpu_operations.h`) rewritten, as it was uQLx's.
- `source/runtime/storage/` (the PC's storage) holds test files (`default/`, `images/`) that are not committed.
- The test harness and tools used are in the session scratchpad, not the repository.
