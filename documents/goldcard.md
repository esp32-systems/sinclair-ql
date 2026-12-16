# The Gold Card

What is known about Miracle Systems' Gold Card (1990 : a 16MHz 68000, 2MB, a floppy disk controller and a clock), for running the QL as one : a choice in the drive menu beside the present 896K QL. Written 16th December 2026, before any of it was built ; what was found starting it is at the end.

Each fact is marked where it isn't from source code : **(disassembled)** was read out of the ROM, **(to check)** is inferred, and nothing here has been run yet.

## Sources

- Marcel Kilgus's commented source of the card's boot, patch and extra ROM sections : https://www.kilgus.net/soft/gold_src.zip. The zip has no licence, so it is for reading only, nothing is copied from it. It is for 2.49. It doesn't have the first 32K (floppy, RAM disk, Toolkit II).
- SMSQ/E's source : https://github.com/olifink/smsqe, `smsq/gold`, `sys/gold`, `dv3/gold`, `keys/multiIO`. Its licence is the two clause BSD one (`licence.txt`). Its floppy driver is a later one than the ROM's, but the registers are the same.
- The ROMs, `software/ql_gold` (from MAME's set, 64K each) : `sgcandgc249.bin` (2.49, for the Gold and Super Gold Cards) and `goldcard228.bin` (2.28H, Gold Card only, with different boot code). **Use 2.49** : the start of its boot code was compared with the source and is the same.
- MAME has only the ROMs' names for this card, no emulation to learn from.

The ROMs are Miracle Systems' copyright. Whether they may be distributed has not been looked into.

## The memory map

The 68000 has 24 address lines, so the 1MB map no longer repeats. The card has two states. It is reset into the first ; the ROM changes to the second once it has patched QDOS.

| Address | Starting (after a reset) | Running |
| --- | --- | --- |
| $00000-$0BFFF | Reads the QL's ROM. **Writes go to the RAM under it** | That RAM : QDOS, patched. Can't be written |
| $0C000-$0FFFF | The card's ROM, its last 16K (boot) | The QL's cartridge port |
| $10000-$17FFF | RAM | RAM : the card's floppy, RAM disk, Toolkit II |
| $18000-$1BFFF | The QL's hardware (ZX8302, ZX8301) | The same |
| $1C000-$1C0FF | The card's registers | The same |
| $1C100-$1C1FF | RAM | RAM : the firmware's variables |
| $1C200-$1FFFF | RAM | RAM : the card's patches, BASIC commands, DEV, network |
| $20000-$3FFFF | RAM, 128K, the screens in it as usual | The same |
| $40000-$4FFFF | The card's ROM, all 64K | RAM |
| $50000-$1FFFFF | RAM, 2MB in all less what is below $20000 (1920K from $20000) | The same |

A write to `$1C060` goes to the running state, one to `$1C064` back to the starting one. Any value does.

The ROM's three sections : $0000-$7FFF floppy, RAM disk, Toolkit II ; $8000-$BFFF patches and commands ; $C000-$FFFF boot.

## Starting up

1. QDOS starts from the QL's ROM, finds 128K (the card's ROM is at $40000) and the boot section at $C000, an ordinary ROM with a header.
2. Its initialisation goes to supervisor mode, sets SR to $3700 and reads it back. $2700 (bit 12 doesn't exist) means a 68000, a Gold Card ; otherwise it is taken for a Super Gold Card. **Our CPU drops bit 12, so it is a Gold Card.**
3. It copies the 48K ROM to the RAM under it, the first section to $10000 (with a ROM header of its own, $4AFB0001), and the second to $1C200.
4. It finds the QDOS version, the last `1.nn` in the ROM (the middle character `.` or a letter), and patches the copy.
5. It writes `$1C060` and jumps to the copy's reset address. So the QL starts twice, the second time with all the RAM.
6. QDOS finds the section at $10000 as an expansion ROM. It prints "Gold Card V2.49", reads the clock, and adds the commands.

A ROM it doesn't know, or one a patch doesn't fit, stops at "QL ROM version is not recognised!".

### Our two ROMs

- **JS** : version `1.10`, at $BFF6. Its own list of patches : the first word checked ($4AC4, $000C) is right in ours. One of them makes JS look for a ROM at $10000 instead of $C0000, which it doesn't otherwise do.
- **Minerva** : version `1.98`, at $664. It has no list of its own, only the general patches, each found by searching for code. The source names Minerva 1.98 for two of them.
- In both, the code searched for by the microdrive select and deselect patches and the serial one (which stops the start up if it isn't found) is there, once each. The other patches were not checked by hand : the start up is the test.

## The registers

Offsets from $1C000.

| Offset | Read | Write |
| --- | --- | --- |
| $00-$3C | The clock chip, its 16 registers 4 bytes apart | The same |
| $40 | | Floppy : drive select, motor, reset (bit 2, 0 resets) |
| $60 | | Running : RAM in, ROM out |
| $64 | | Starting : ROM in, RAM out |
| $68 | Super Gold Card only : second screen on | Off |
| $70, $78 | Super Gold Card only : printer ($78 : strobe off) | Data, strobe on |
| $80 | Floppy : status | |
| $A0 | Floppy : data | The same |
| $E0 | Bit 7 : see below. (Super Gold Card : printer ready) | Floppy : data rate |

### The clock

| Offset | | Offset | |
| --- | --- | --- | --- |
| $00 | Control | $20, $24 | Day, units and tens |
| $04 | Tenths of a second | $28, $2C | Month, units and tens |
| $08, $0C | Seconds, units and tens | $30, $34 | Year, units and tens |
| $10, $14 | Minutes, units and tens | $38 | Day of the week |
| $18, $1C | Hours, units and tens | $3C | Clock setting, or the settings below |

- A digit is in **bits 7-4**. They are read as words (the low byte used) and as bytes at the even address, so it must be in both bytes of the word.
- The year is counted from **1961** : 2026 is 65. The day and month start at 1.
- $3C : bit 4 is the 24 hour clock, bit 5 pm, bits 7-6 the leap year counter.
- Control : $50 stops the clock, $10 starts it. $30 makes $3C the chip's interrupt register, which the card uses to keep four settings : bit 7 `AUTO_TK2F1`, 6 `AUTO_TK2F2`, 5 the second screen off (Super Gold Card), 4 `FLP_JIGGLE`.
- QDOS's clock calls (TRAP #1, $13-$15) are patched to use it. The ROM reads the date and sets it again at each start, which sets the ZX8302's clock too.

### The floppy disk controller

A PC type controller (8473, as a uPD765). With no drive, it can't just read 0. These loops **(disassembled)** have no time limit :

- Each command waits for **bit 7 of $1C080**. With $80 always there, the ROM sends the command byte, then sees $80 where it wants $90 (a command under way) and gives up with an error ; its wait for a result wants $D0 and gives up too. So **$80 always** should be a card with no controller answering, and no hang.
- A delay loop (at $1272 in the ROM) waits for **bit 7 of $1C0E0** to go 0, then 1, with interrupts off. It has to keep changing.

If it is wanted later, `FLP1_` from disk images means the controller's commands : recalibrate, seek, read ID, read, write and format.

## What the firmware changes

- The microdrive routines (read, write, verify, header, format, select) by its own, timed for 16MHz. **Our drives don't use those** : our driver is ahead of the ROM's, so `mdv1_` names ours **(to check)**.
- TRAP #1, for the clock and `SLUG` (which slows KEYROW down).
- The serial port's transmit, with a delay.
- Minerva's I2C routines.
- JS and the other Sinclair ROMs : bugs with more RAM than they expected ; F1 or F2 pressed by `AUTO_TK2F1` / `F2`.
- Commands : `AUTO_TK2F1`, `AUTO_TK2F2`, `AUTO_DIS`, `FLP_JIGGLE`, the floppy and RAM disk ones, `DEV_USE`, Toolkit II, `PROT_DATE`, and a reset with a chosen amount of RAM (`RES_128`, `RES_SIZE`). With 128K the firmware counts it as "QL mode", and leaves the clock and `SLUG` alone.

## The firmware's variables ($1C100)

| Offset | |
| --- | --- |
| $00 | `SLUG` : two words, the first the second inverted ($FFFF0000 : off) |
| $04 | Not 0 : the clock is protected |
| $06 | The clock's state : $FF00 works, $00FF failed |
| $08 | The four settings, a byte each : F1, F2, second screen off, jiggle |
| $0C | Super Gold Card : cache on |

## What has to change here

1. **Addresses** : `ql_machine.c` has 16 pages of 64K, the address kept to 20 bits. The card needs 24 bits (as does `control.c`'s PEEK / POKE), RAM up to $1FFFFF and nothing above it, 1MB more PSRAM than now, and two maps.
2. **Pages smaller than 64K** : $10000-$1FFFF has RAM, the QL's hardware and the registers in it, and the RAM holds code that is run (Toolkit II, the clock patch). Through the I/O routines it would be slow. 16K pages leave only $1C000-$1FFFF mixed.
3. **The driver ROM's trap address** : $1C000 is the clock's control register, and the rest to $1FFFF is RAM. It has to move, for both machines, into $18000-$1BFFF, where nothing else is decoded.
4. **The driver ROM** at $C000 only in the running state, the card's boot ROM there before it.
5. **Toolkit II** : the card has its own, so ours is not put in.
6. **The clock** and the two floppy bits above.
7. **The start** : the RAM test is run flat out until the first frame interrupt is acknowledged, and the F1 / F2 key is timed from the driver ROM's start. With two starts, both need looking at.
8. **The speed** : 16MHz is there already.

## How big it is

Modest, as the card's own ROM does the work : a second memory map, a clock chip, two bits of a floppy controller, and moving one address. The CPU, screen, keyboard, sound and serial port stay as they are. No change to the 68000 is known to be needed.

What could make it larger : a patch that doesn't fit one of our ROMs ; the 32K of the card's ROM with no source doing something at start up that isn't seen here ; our driver and the card's getting in each other's way. All three show as soon as it is started on the PC, so that is the next step.

SMSQ/E (the plan's step 14) is loaded over a running Gold Card, so this is the first part of that too. It brings its own drivers, so our drives would need a driver for it.

## Starting it (step 2)

- It starts with JS and with Minerva, and shows "Gold Card V2.49". The clock works (`DATE$`).
- **The 68000's prefetch** : the card's last instructions are `sf $1C060` (map the ROMs out) and `jmp (a1)`. The 68000 has the JMP already ; this CPU reads it after the write, from the new map. So the boot section stays at $C000 until the end of that scanline.
- **The address error** : patching Minerva's RESET (its code `RESET / MOVEM.L 0,A0/A1 / JMP (A1)` is at $190), the patcher works out an address from the patch value, $4E71, before knowing the patch doesn't need one, and reads a word at $21071. Minerva's handler for the address error returns to the PC stacked. SingleStepTests stack the instruction's own address for `ADDA.W (A0),A0`, which runs it again, for ever. Motorola's manual says the PC stacked is 2 to 10 bytes past the instruction : with 2 more it carries on. Real Gold Cards ran this Minerva, so the tests are taken to be wrong there, but that is not yet decided.
- **The card's Toolkit II is missing** : its functions are unknown names. Not yet looked into.
- Under JS, the ROMs' names were shown twice at start up, but our driver's initialisation runs once.
