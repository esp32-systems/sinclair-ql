# Plans

## Following the reference design (25th December 2026)

The owner asked for each system to be brought up to `common/reference.md`.

- [x] The layout, the build, and the shared parts
- [x] The ROMs as files on the SD card
- [x] The 1280 x 720 display
- [x] Print Screen, Scroll Lock, Ctrl-F12 and Ctrl-Escape
- [x] The menu, settings and options
- [x] `control.py`, and screen tests on it
- [x] The documents, `NOTICE`, and GitHub's build
- [x] 70 programs compared, before and after, on the PC
- [x] Built for the board
- [x] Tried on the board, and its speed measured

### Put off till later

- **The ROMs and the games** came out of the whole history on 25th December 2026. Nothing else is put off.

---

What follows is the first plan, from 13th December 2026. Its steps 1 to 11 are done. Names of files and keys in it are those of the time, and section 4 (the ROMs built in) and the 1024 x 768 display have been changed since.

## Sinclair QL Emulator : the plan

Written 13th December 2026. A plan for a Sinclair QL emulator on the Olimex ESP32-P4-PC board, with the same code on a PC (SDL3), built the way `/aux/claude/c65-emulator` is built.

### 1. What it is

The QL : a Motorola 68008 at 7.5MHz, the ZX8301 (video and DRAM), the ZX8302 (real time clock, interrupts, serial transmit, microdrives, the link to the IPC), and the IPC, an 8049 microcontroller (keyboard, sound, serial receive). 128K of RAM, a 48K ROM (QDOS and SuperBASIC), two microdrives.

The goals, as for the C65 :

- One library of parts. Only the hardware layer differs between the board and the PC.
- Boots a real QL ROM to SuperBASIC, on the board's HDMI, with a USB keyboard.
- Files from the SD card, without real microdrive hardware.
- The debugger, the disk menu (here, a drive menu), flat out, `control.py`, `-headless`.
- Its documents, in the same places and the same style.

### 2. What is taken from the C65 emulator

The C65 emulator is split into the hardware layer, the machine's parts and the tools. Most of the hardware layer and the tools come over as they are.

| C65 emulator | Sinclair QL | |
| --- | --- | --- |
| `source/environment/` | Copied | Makefiles, PlatformIO project, sdkconfig, `commit.cmake`, `download.cmake`. Names changed (`c65pc` → `qlpc`). |
| `components/common display usb keyboard hid sound storage` | Copied | The hardware layer, board and PC (RUNTIME) versions. Unchanged but for names. |
| `source/runtime/` | Copied | SDL3 runtime. |
| `components/control` | Adapted | The protocol is kept. Registers, memory and screen commands are changed for the 68008 and the QL. |
| `cpu4510/debugger` | Adapted | Same screen, keys and fonts. New register display (D0-D7, A0-A7, USP/SSP, SR, PC) and a 68000 disassembler. |
| `c65_diskmenu.c` | Adapted | The drive menu : what is in MDV1_ to MDV4_, flat out, reset. |
| `c65_drive.c`, `c65_image.c` | Rewritten | Same idea, the trapped SD2IEC drive : here a QDOS device driver that traps to C. |
| `scripts/control.py`, `bin2c.py` | Copied, adapted | |
| `scripts/makedisk.py` | Replaced | `makemdv.py` (files to an MDV image). |
| `scripts/basic.py` | Not needed | SuperBASIC programs are plain text. `LOAD` reads them as they are. |
| `apps/hello test*` | Copied, then removed | Tests of the hardware layer, used while it was made. |
| `cpu4510`, `vic3`, `sid`, `cia`, `dma`, `c65` | Replaced | By `cpu68k`, `zx8301`, `zx8302`, `ipc`, `ql` (below). |

The working rules come over too : every change through a pull request on Codeberg, the file header style, the commit message style, documents updated when what the user sees changes.

### 3. The parts

```
source/components/
    common display usb keyboard hid sound storage     (from the C65 emulator)
    control         control.py's server                (adapted)
    cpu68k          The 68008, its disassembler, debugger/
    zx8301          Video : display control register, mode 4 and mode 8, a line at a time
    zx8302          Real time clock, interrupt register, IPC link (the serial bit protocol),
                    serial transmit, microdrive control (stubbed)
    ipc             The 8049, emulated at a high level : its commands, the keyboard,
                    the beeper (sound), serial receive
    ql              The machine :
                      ql_machine.c    memory map, the scanline loop, interrupts, expansion RAM
                      ql_io.c         $18000-$1BFFF to the parts
                      ql_keyboard.c   PC keys to the QL's matrix, gamepads to the joysticks
                      ql_device.c     the trap from the driver ROM : the filing system
                      ql_directory.c  a directory on the SD card as a drive
                      ql_mdv.c        an MDV image as a drive
                      ql_screen.c     the screen as text (for control.py screen, and "ready")
                      ql_drivemenu.c  the F12 menu, and the F7 / F8 MDV1_ / MDV2_ popups
                      ql_serial.c     SER1 on the UEXT connector / a TCP port
source/rom/         The driver ROM, 68000 assembler (asl), into C by bin2c.py
source/apps/ql/     The emulator
source/demos/       Demos : SuperBASIC wherever possible, 68000 assembler where it's needed
source/scripts/     control.py, bin2c.py, makemdv.py, qlheader.py
documents/          system.info, specification.md, limits.md, gettingstarted.md, install.md,
                    hardware.md, library/*.md, scripts/*.md, the ROM(s), the board manual
```

#### 3.1 The CPU (cpu68k)

Our own 68000 core, in the house style, as the 4510 is.

- **Generated** : a Python script (`cpu68k/scripts/generate.py`) reads a table of the instructions (pattern, size, addressing modes allowed, cycles) and writes the C : one function for each instruction and size, and a 64K entry table from opcode to function (illegal opcodes to the illegal instruction exception). The generated C is committed, so a build needs no Python beyond what it has now.
- **The interface** as the 4510's : `CPUReset`, `CPUExecute(cycles)`, `CPUSetIRQ(level)`, `CPUStopExecution`, and a state struct (`cpu68k` : D0-D7, A0-A7, USP, SSP, SR, PC, the interrupt level, cycles run, the debugger's break addresses) that the debugger and `control.py` read.
- **The whole 68000** : every instruction, the addressing modes, exceptions (address error, illegal, privilege, trace, TRAP, the line A and line F traps QDOS extensions use), supervisor and user mode, autovectored interrupts, STOP. A 68008 is a 68000 with an 8 bit bus, so it is the same code.
- **Fast** : memory reads and writes are byte, word and long, inlined for RAM and ROM, a call only for I/O ; flags worked out when needed where that is faster ; the main loop as the 4510's (the interrupt lines and stop tested once each instruction).
- **The disassembler** from the same table, for the debugger and `control.py`.
- **Breakpoints** : the PC tested against the break addresses each instruction, in a build with the debugger. The `ql` app always has it (F10, section 3.8), so the test is always made there : its cost measured on the board in step 5.

The 68008's 8 bit bus : each word access takes two bus cycles. The cycle counts are the 68000's plus 4 for each extra byte. The ZX8301 also takes RAM cycles from the CPU while it shows the screen (the QL's 128K runs at about half speed). A first version uses a fixed factor, tuned so that a SuperBASIC `FOR` loop runs at the QL's speed. Only 7.5MHz (the QL's own speed) works out the bus's extra cycles and the contention. The other speeds (10, 16, 20MHz, unlimited) don't : they run the 68000's own cycle counts, and no time is spent on them.

Testing, as `test/` was for the 4510 against xemu :

- The SingleStepTests 680x0 suite (JSON : thousands of tests for each opcode, the registers and memory before and after, and the cycles, from a reference 68000). `make -C source/components/cpu68k/test` downloads it at a fixed commit and runs it all.
- Random instructions against Musashi (MIT licence, so no licence question : used only in the test, not built into the emulator), as the 4510 was checked against xemu's CPU, for what the suite doesn't cover : sequences, exceptions, interrupts.
- Then QDOS itself : JS and Minerva both booting is a broad test.

#### 3.2 The memory map (ql_machine.c)

| Address | |
| --- | --- |
| $00000-$0BFFF | ROM, 48K (QDOS and SuperBASIC : JS or Minerva) |
| $0C000-$0FFFF | ROM cartridge port, 16K : **the driver ROM goes here** |
| $10000-$17FFF | Unused (a Trump Card's ROM would be here) |
| $18000-$1BFFF | ZX8301 / ZX8302 |
| $1C000-$1FFFF | Expansion I/O : the driver ROM's trap addresses |
| $20000-$3FFFF | 128K RAM. Screen 0 at $20000, screen 1 at $28000 |
| $40000-$FFFFF | Expansion RAM, 768K : **896K in all**, as a QL with a Trump Card (or less : 128K, 384K, 640K, in the drive menu or `-memory`) |

All the expansion space is RAM, as on a Trump Card, so there is no expansion ROM space at $C0000 : the driver ROM is in the cartridge port. Both ROMs find and use the 896K at start up.

The base 128K (the screen and the system variables) in internal memory, the 768K expansion in PSRAM (the P4's internal memory is not big enough for it all). The C65's lesson : PSRAM is slower, keep hot paths internal. If the QL is slow on the board because QDOS puts its busy data high in memory, a cache or moving part of the expansion inside is the fix to try.

#### 3.3 Video (zx8301)

- Display control register ($18063) : mode 4 (512 x 256, 4 colours) or mode 8 (256 x 256, 8 colours, flashing), screen 0 or 1, blank.
- Mode 4 : a word is 8 pixels, green bits in the high byte, red in the low. Mode 8 : a word is 4 pixels, green and flash in the high byte, red and blue in the low.
- Output : 512 x 256, doubled across and tripled down to 1024 x 768 (the display, at 1024 x 768 60Hz) : the 4:3 shape of a real QL. Mode 8's 256 pixels are 4 wide.
- Drawn a line at a time from RAM, as vic3 is, with the C65's row-to-PSRAM DMA path on the board. The QL has no raster interrupts, so a line at a time is exact enough. Only redraw lines whose RAM has been written (the C65's last optimisation) : most frames nothing changes.

#### 3.4 ZX8302 and the IPC

- **Real time clock** ($18000-$18003) : seconds since 1st January 1961, from the host's clock on the PC. On the board, from the time `control.py` sets, or a fixed date.
- **Interrupts** : the 50Hz frame (gap) interrupt, the interface (IPC) interrupt and transmit. Read status, mask and clear at $18021. All go to the 68008 at level 2 (autovector).
- **The IPC link** : QDOS talks to the 8049 a bit at a time through $18003 (write) and $18020 (read). The ZX8302 side is emulated exactly. The 8049 itself is emulated at a high level (as sQLux and uQLx do), not by running its ROM. Its commands :
  - status, keyboard read (characters and the modifier keys), key row (`KEYROW`, used by games), 
  - initiate and kill sound : the BEEP generator (two pitches, interval, duration, step, wrap, randomness, fuzziness), emulated and fed to the sound part,
  - serial receive and baud rate.
- **Serial transmit** ($18022) and the microdrive control bits : transmit to `ql_serial.c`. The microdrive motor and data are stubbed (the ROM's MDV driver finds no cartridge), as the C65's F011 is given no disk.

The exact register bits are to be checked against the QL Technical Guide and sQLux's source before writing them, and noted in `documents/library/zx8302.md`.

#### 3.5 Files : the driver ROM (ql_device.c)

The C65 emulator traps the kernal's serial routines. The QL way is better : QDOS loads device drivers from a ROM in the cartridge port at start up. So :

- A small ROM at $0C000. At start up it links a directory device driver (open, close, I/O, format) and prints a line on the start screen. It is `source/rom/driver.asm`, assembled with Alfred Arnold's AS (`asl`), made into C by `bin2c.py`. See `documents/library/drives.md`.
- Each driver entry writes to a trap address in $1C000 (unused expansion I/O). `ql_device.c` does the work in C, with the 68000's registers, and returns QDOS's error code in D0. As with the C65 : the trap must leave the registers and flags as QDOS expects.
- The driver is named `MDV`, linked ahead of the ROM's, so software that names `mdv1_` works. Drives MDV1_ to MDV4_.
- Each drive is a directory on the SD card (`ql_directory.c`) or an MDV image (`ql_mdv.c`, the usual 174930 byte format, read and written at the sector level, not through emulated microdrive hardware), as the C65's units take a directory or a D64/D71/D81.
- QDOS file headers : file type and data space (for `EXEC`) kept with an executable file. The convention to use is the "XTcc" trailer that QL cross compilers use, so files can go between the PC and the QL. Names : QDOS's `_` as the PC's `/` in directories, at most 36 characters.
- `default` directory (or `boot.mdv`) is MDV1_ at the start : QDOS runs `mdv1_boot` if it is there.
- A hard drive : `WIN1_`, a second driver in the same ROM, whose drive is a directory on the storage device (the SD card, or the PC's `storage`), as QL hard drive interfaces (Miracle's, QPC's) name theirs. Unlike an MDV it has no 174930 byte limit, and its sub-directories are real : `MAKE_DIR` (Toolkit II), file names with `_` mapped to directories, `DIR` of a sub-directory. Chosen in the drive menu and `ql.cfg` (`win1 path`), and with `-win1`.

#### 3.6 The keyboard and joysticks (ql_keyboard.c)

- PC keys to the QL's 8 x 8 matrix by position. The QL's own keys : F1-F5, the cursor keys, ESC, TAB, CAPS LOCK, ALT, CTRL, SHIFT.
- The IPC's keyboard read gets characters from the matrix as the 8049 does (repeat, CTRL-ALT-7 ...) ; `KEYROW` reads the matrix directly.
- The QL's joysticks are keys : CTL1 is the cursor keys and space, CTL2 is F1-F5. Gamepads (and the numeric keypad) press those.
- Typing (`-type`, `control.py type`) goes into the IPC's key buffer.

#### 3.7 Start up, "ready", the screen as text

- The QL asks F1 (monitor) or F2 (TV) at start up. The drive menu's **start mode** answers it : 1 (F1, monitor), 2 (F2, TV) or Ask (the default : the QL waits for a key). It is kept in `ql.cfg`. `-monitor` and `-tv` choose 1 or 2 for this run. `-load`, `-type` and `-run` press F1 if neither is given.
- "Ready" (the C65 looked for READY) : SuperBASIC waiting for a line in #0 : F1 or F2 read by the QL a second ago, nothing being typed (`ql_type.c`). `control.py ready -w` also waits for the screen to stop changing. `-load`, `-type`, `-run` wait for it, flat out until then.
- The screen as text : the QL draws characters as bitmaps, so `ql_screen.c` reads them back by matching the screen against the ROM's font (mode 4, CSIZE 0,0, the default). That is what `control.py screen` returns.

#### 3.8 The rest

- **Sound** : only the IPC's beeper. Made in blocks into the sound part, as the SIDs are.
- **Serial** : SER1 is the UEXT connector on the board, a TCP port (`-serial`) on the PC. SER2 later.
- **The drive menu** (F12, a popup) : the drives, an image or a directory in each, the ROM (JS or Minerva : changing it resets the QL), the speed, the start mode (1, 2 or Ask), reset, reset and run `mdv1_boot`. Over the QL's screen ; the QL stops while it is open ; the commit bottom right.
- **MDV1_ and MDV2_** (F7 and F8, popups) : choose what is in that drive, an MDV image or a directory on the SD card, without opening the whole drive menu. The QL stops while one is open.
- **The debugger** (F10, always enabled : the `ql` app is always built with it, board and PC) : registers, disassembly, memory, step, step over, breakpoint, reset, Tab for the QL's screen.
- **The keys** : the QL has F1-F5 only, so the PC's F6-F12 are free for these. F7, F8, F10 and F12 are the emulator's ; the QL never sees them.
- **Speed** : the 68008 at **7.5MHz (the default, the QL's own)**, 10MHz, 16MHz, 20MHz or **unlimited** (flat out : frames as fast as they can be run, drawn every 50th of a second). Chosen with `-speed 7.5|10|16|20|unlimited` (`-fast` is `-speed unlimited`), in the drive menu, and by a write to a control address the driver ROM documents. The choice is kept in `ql.cfg` with the ROM's. The frame stays 50Hz : a faster speed runs more cycles in each frame. If the host can't keep up, the QL runs as fast as it can (flat out, the board's is about 23.5MHz in 68000 cycles, before step 10's bus timing). The RAM test at start up is always run flat out. Only 7.5MHz has the 8 bit bus and the ZX8301's contention ; 10, 16, 20MHz and unlimited ignore them, and no time is spent working them out.
- **Not done** (to go in limits.md) : network (QLAN), real microdrive hardware, the 8049 itself, Thor / Aurora / SMSQ/E graphics, mouse. The SSS (SMSQ/E's Sampled Sound System, Q40 / Q60, QPC2) : decided against. No real QL had it ; the software that uses it is SMSQ/E's, and mostly needs SMSQ/E's other features too (GD2 colour, the pointer environment), so it wouldn't run here anyway ; a 7.5MHz 68008 could only play samples made beforehand.

### 4. The ROM

Both ROMs are built in (from `documents/`, by `bin2c.py`, as the C65's is), and the drive menu chooses between them :

- **JS** : the Sinclair ROM most QLs had. `documents/js.rom`. Its distribution for emulators is widely held to be allowed, not yet confirmed (`documents/roms.md`).
- **Minerva** 1.98a1 : the later replacement ROM, GPL v2. `documents/minerva.rom`. It fixes many QDOS bugs and is faster. **The default.**

The choice is kept on the SD card (`ql.cfg`) and used at the next start. `-js` and `-minerva` choose on the PC. `ql.rom` on the SD card, or `-rom`, replaces both, as `c65.rom` does.

Anything that depends on the ROM (finding "ready", the font for the screen as text, where the system variables are) is found from QDOS's own pointers, not fixed addresses, so it works with both. Both are tested before every pull request.

### 5. The order of work

Each step ends with something that can be seen and checked, and goes in as its own pull request.

1. **The skeleton** : the environment, hardware layer, runtime, control and test apps copied, renamed, building for the board and the PC. `hello` and the test apps run on both.
2. **The CPU** : `cpu68k`, our own, in stages, each passing its part of the SingleStepTests suite : moves and arithmetic ; logic, shifts and bits ; branches, BCD, multiply and divide ; exceptions, interrupts, supervisor mode. Then the disassembler, the random test against Musashi, `testcpu` on the board (and its speed there). This is the largest step.
3. **The machine, booting** : the memory map, the ROM, RAM, the ZX8301 drawing the screen, the frame interrupt, the RTC. The ROM's RAM test and the F1/F2 screen appear.
4. **The IPC** : the link protocol, status, keyboard. F1 is pressed (`-monitor`, or on the keyboard) and SuperBASIC's prompt appears ; `PRINT 1+1` works, typed on the PC's keyboard.
5. **The debugger** for the 68008, on both, on F10 in every build. `-headless`, `-debug`.
6. **control.py** : type, screen (the font matching), peek, poke, registers, reset, pause. The headless test of section 6 works.
7. **The driver ROM and the drives** : directories first, then MDV images. `LOAD`, `SAVE`, `DIR`, `EXEC`, `LRUN`, `mdv1_boot`. `control.py` copies files on and off.
8. **The drive menu** (F12), the MDV1_ / MDV2_ popups (F7 / F8), `-mdv1` ... `-mdv4`, `MOUNT`.
9. **Sound** : the BEEP generator. **Joysticks**, `KEYROW`.
10. **Timing** : the 68008 bus and ZX8301 contention, so the QL runs at its own speed (at 7.5MHz only : not worked out at the other speeds) ; the speeds (7.5, 10, 16, 20MHz, unlimited) ; flat out measured on the board and the PC.
11. **Serial** : SER1 on UEXT / TCP.
12. **The hard drive** : `WIN1_`, a directory on the storage device (section 3.5) : the driver, sub-directories and `MAKE_DIR`, the drive menu, `ql.cfg`, `-win1`. `LOAD`, `SAVE`, `DIR`, `EXEC` and `LRUN` on it, with both ROMs.
15. **The demos** : in SuperBASIC wherever possible, 68000 assembler only for what SuperBASIC can't do : `helloworld`, keyboard, sound, graphics in mode 4 and mode 8, on `boot.mdv` with a menu. One assembler example (`helloworld`, QDOS traps) shows how it is done.
16. **The documents** : README table, system.info, gettingstarted, limits, install, library/*.md, scripts/*.md.

### 6. Testing

As the C65's :

```
(timeout 60 build/ql -headless -control -monitor > log 2>&1 &)
C="python3 source/scripts/control.py -r"
$C ready -w
$C type 'print 1+1\n' -w ; $C screen
pkill -x ql
```

- The CPU against SingleStepTests, after any change to it.
- Boot to SuperBASIC with each ROM, headless, before each pull request.
- A set of SuperBASIC programs in `source/demos/tests` (arithmetic, strings, files on MDV1_, EXEC of a machine code program), run by a script, checking the screen.
- Anything touching start up or memory : flashed to the board, checked it boots.

### 7. Decisions

Made :

1. **The ROM** : both built in, Minerva the default, JS chosen from the drive menu (section 4).
2. **The CPU** : our own 68000 core, generated from a table. Musashi is used only in the tests (section 3.1).
3. **The drive name** : `MDV`, linked ahead of the ROM's driver, so software that names `mdv1_` works (section 3.5).
4. **RAM** : 896K, as a QL with a Trump Card (section 3.2).
5. **The ROM images** : stock JS and Minerva 1.98a1 in `documents/`, where they came from and their terms in `documents/roms.md`. The QL/Next's patched ROMs are not used. JS's terms are still to be confirmed. The MDV images in `software/mdvs/` are test material, kept locally.

Still open :

6. **Code from other emulators** : sQLux / uQLx are the references for the IPC protocol and the ZX8302. If their code is adapted, the project's licence must match theirs (as the C65's is GPL for xemu). Is GPL acceptable here too ? Minerva is GPL v2, so a build with it built in is GPL v2 anyway.
7. **References** : the QL Technical Guide and a QL hardware description (schematics) in `documents/`, as `c65.txt` is for the C65, would help the hardware work.

## Version 1.1

- [x] Step 12, the hard drive.
- [x] Step 15, the demonstrations.
- [x] 17. Version 1.1 : WIN1_, and the demonstrations
