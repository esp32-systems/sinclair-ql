# Limits

What isn't emulated, or isn't exactly.

## Not done

- **The network**, and SER2, whose output is lost.
- **Real microdrives.** The four drives are a driver in a ROM of the emulator's own, so a program that works the hardware itself (some copy protection does) finds no cartridge.
- **`Mdv*Dump` images** can't be read.
- **The 8049's own program.** What it does is done by the emulator, and only as far as the ROMs use it.
- **A hard drive's own size.** WIN1_ always says 32767 sectors, and has none of the "level 3" calls of later systems.
- **A mouse**, SMSQ/E's screens, or sampled sound.

## The machine

- **The ZX8301 makes a real QL a little slower** when a program is in the first 128K, perhaps by 10 to 20%. That isn't worked out.
- **The 68008's narrow bus** is an average, 1.77 times a 68000's, for every instruction. At 10, 16 and 20MHz it isn't counted, so those are quicker than their names.
- **`BEEP`** hasn't been compared with a real QL's.
- **The memory test when it starts** is run as fast as it will go.
- **The board has no clock** of its own, so the date is noon on 13th December 2026 each time it is turned on. `SDATE` sets it.

## The display

- Its 256 lines are 720 of the display's, so 13 of each 16 are 3 rows and the others 2.
- **When it is late**, it doesn't draw every frame.
