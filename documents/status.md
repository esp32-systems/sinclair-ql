# Status : where the work is, for resuming

Written 14th December 2026, step 8 and what follows it on the 16th. The plan is `documents/plan.md` ; its order of work is section 5.

## Done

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

## Step 8, as it stands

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
- The Gold Card : studied, `documents/goldcard.md` (memory map, registers, what has to change).
- **Gold Card step 2** (16th December, branch `goldcard`) : it starts on the PC with both ROMs, "Gold Card V2.49" shown, 2MB (RAM top $200000), its clock giving the date, `DIR mdv1_` on our driver. `-goldcard` / `-ql`, `machine` in `ql.cfg` ; not yet in the drive menu (step 4). Builds for the board, not run there. Done for it :
    - The memory as 1024 pages of 16K, 24 bit addresses (the QL's 1MB repeated), 2MB in PSRAM ; `ql_goldcard.c` (the clock, $1C060 / $1C064, two floppy bits). The driver ROM's trap moved to $1BF00 (both machines). No Toolkit II of ours on the card.
    - The start key pressed at the card's first start too (no driver ROM then).
    - The boot section kept at $C000 to the end of the scanline after $1C060 : the real 68000 has the JMP after it in its prefetch.
    - **Open : the CPU.** The card's patcher reads a word at an odd address when patching Minerva ; Minerva's handler returns. With the PC SingleStepTests stack, that repeats for ever. Pushing 2 more for data address errors (as Motorola's manual says : 2 to 10 past the instruction) gets past it, but those tests now fail. To decide (`cpu_execute.h`, `_CPUAddressError`).
    - **Open : the card's Toolkit II isn't there** : `FREE_MEM`, `HEX$`, `CDEC$` are unknown names (FREE_MEM's code is never reached). Next to find : whether the card's first section's initialisation runs, and what stops it.
- Decided : the driver ROM stays at $C000. JS doesn't look for a ROM at $10000 (only $C000, then $C0000 up), Minerva does.

## To do next

1. The Gold Card : the two open points above, then step 3 (MDV1_-MDV4_ checked under it) and step 4 (the menu, the board).
2. Check the sound by ear, on the PC and the board (the beeper was rewritten on 16th December). The gamepad (081f:e401) is checked on the board, with `KEYROW(1)` ; the keypad, a second gamepad, and gamepads on the PC are not.
3. Step 11's serial on the board : join UEXT pins 3 and 4 (or a 3.3V adapter) and send. Done and checked on the PC, both ROMs (documents/library/serial.md). Then **step 12**, the hard drive (`WIN1_`, a directory).
4. Not done in step 7 : DIR of a subdirectory alone (`dir mdv1_games_` lists the whole drive). (RENAME, from Toolkit II, works on both kinds of drive.)

## Notes

- 16th December : `source/library` is now `source/components` ; `hello` and the test apps are gone. The BCD arithmetic (`cpu_operations.h`) rewritten, as it was uQLx's.
- `source/runtime/storage/` (the PC's storage) holds test files (`default/`, `images/`) that are not committed.
- The test harness and tools used are in the session scratchpad, not the repository.
