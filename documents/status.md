# Status : where the work is, for resuming

Written 14th December 2026. The plan is `documents/plan.md` ; its order of work is section 5.

## Done

| Step | | Where |
| --- | --- | --- |
| 1-4 | Skeleton, CPU, the machine booting, the IPC (keyboard) | merged |
| 5 | The debugger (F10), always in the `ql` app | PR #9, merged |
| - | The display at 1024 x 768 60Hz, the QL at its 4:3 shape | PR #10, merged |
| 6 | `control.py` : type, screen (font matching), ready, regs, peek, poke, reset | PR #11 |
| 7 | The driver ROM and the drives : directories and MDV images | PR #12 (this) |

## Step 7, as it stands

- `source/rom/driver.asm`, assembled by Alfred Arnold's AS (`asl`, `p2bin`, installed in /usr/local/bin) in `source/apps/ql/Makefile`, made C by `bin2c.py` (`driver_rom.c`, not committed). vasm is not available. `main.c` puts it at $C000 with `QLSetCartridge()`.
- `ql_device.c` (the traps : open, I/O, close, format ; `QLMount`), `ql_directory.c`, `ql_mdv.c`. See `documents/library/drives.md`.
- `-mdv1 <name>` ... `-mdv8` on the PC. MDV1_ is `default` if there is one, else `boot.mdv`.
- `control.py` : `mount`, `umount`, `drives`, `mdv ls|get|put|rm|new`. `source/scripts/makemdv.py` makes, lists and extracts images.
- Checked on the PC (Minerva and JS) : boot from `mdv1_boot`, LOAD, SAVE, LRUN, DIR, COPY, DELETE, EXEC, SEXEC (XTcc trailer), OPEN_NEW / INPUT, FORMAT of a new image ; images written checked by `makemdv.py` (checksums, map). The board builds and runs it.

## To do next

1. **MDV1_'s fallback** : `main.c` mounts `boot.mdv` even when it isn't on the storage (QLMount doesn't need an image to exist, so FORMAT can make one). Only mount it if it is there (FSOpen it first). This edit was about to be made.
2. **Step 7 on the board** : make a directory (`control.py mkdir`, `put`), `mount 1` it, `{f1}`, LOAD / SAVE / EXEC / DIR an image. Not yet done : the board's SD card has no `default` directory.
3. **Step 8** : the drive menu (F12, from the C65's `c65_diskmenu.c`), the MDV1_ / MDV2_ popups (F7 / F8), `ql.cfg` (ROM, speed, start mode 1/2/Ask, drives), `MOUNT`.
4. Not done in step 7 : DIR of a subdirectory alone (`dir mdv1_games_` lists the whole drive) ; FS.RENAM is only reachable from programs (neither ROM has RENAME).

## Notes

- `source/runtime/storage/` (the PC's storage) holds test files (`default/`, `images/`) that are not committed.
- The test harness and tools used are in the session scratchpad, not the repository.
