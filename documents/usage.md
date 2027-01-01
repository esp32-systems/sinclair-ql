# Using the Sinclair QL emulator

This emulates a Sinclair QL. It runs on the Olimex ESP32-P4-PC board, and on a PC with Linux or Windows.

`install.md` has how to install a ready made version. `roms.md` has the ROMs it needs.

## Building it

For the PC it needs CMake, a C compiler, SDL3 and libcurl. For the board it needs PlatformIO.

```
make -C source/ql run          build it for the PC, and run it with disks/ as its storage
make -C source/ql emulator     only build it : build/ql
make -C source/ql upload       build it for the board, and send it over USB-C
make -C source/ql compile      only build that
```

Options go after `ARGS=`, in quotes : `make -C source/ql run ARGS="-speed 2"`.

## Starting

The QL asks for a key : **F1** for a monitor (512 dots across, 4 colours) or **F2** for a television (larger letters, 8 colours). Then it runs `boot`, if there is one in MDV1_, and SuperBASIC starts. The menu's "Start" can answer for you.

## Options

| Option | Does |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-load <name>` | Put it in MDV1_, and start it (F1, if `-tv` isn't there) |
| `-mdv1 <name>` to `-mdv4` | What is in each drive : a directory on the storage, or a microdrive image (`.mdv`) |
| `-win1 <name>` | The directory that is WIN1_ |
| `-type <text>` | Type this, when SuperBASIC is ready. `\n` is ENTER |
| `-minerva`, `-js` | Which ROM |
| `-rom <file>` | Another ROM, 48K, a file on the PC |
| `-memory <size>` | 128, 384, 640 or 896K |
| `-cpu <MHz>` | 7.5, which is the QL's, or 10, 16 or 20 |
| `-monitor`, `-tv`, `-ask` | Answer with F1, or F2, or leave it to you |
| `-speed <n>` | Run at n times the speed, 1 to 16. 0 or `max` is as fast as it will go |
| `-frames <n>` | Close after n frames (a 50th of a second each). The date is then always the same |
| `-screenshot <file>` | Save the display, as a PPM file, when it closes |
| `-dump <file>` | Save the memory and the registers, when it closes |
| `-uart` | SER1 is TCP port 6511 |
| `-control [port]` | Listen for `control.py` on TCP port 6565, or another |
| `-debug` | Start in the debugger, stopped |
| `-headless` | No window or sound |
| `-storage <dir>` | The storage directory, instead of the current one |

`build/ql --help` lists them all.

```
build/ql -storage disks -load games/qstar.mdv
build/ql -headless -type 'PRINT 6*7\n' -speed 0 -frames 900 -screenshot out.ppm
```

## Keys

| Key | Does |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger : stop, and run again |
| Ctrl-F12 | Turbo : as fast as it will go, and back to normal |
| Ctrl-Escape | Reset the QL, clearing the memory |
| Backspace, Delete | CTRL and left, or right, which delete on a QL |
| ` | £ |
| Ctrl-Space | Break |

The other keys are where they are on a QL.

## Joysticks

The QL's joysticks press keys. The first gamepad, or the numeric keypad with 0 as fire, is the cursor keys and SPACE. The second is F1 to F5.

## The menu

Ctrl-F11 opens it over the display, and the QL stops until it is closed. Up and Down choose, Left and Right change, Enter does it, and Ctrl-F11 or Escape closes it. In a list Page Up and Page Down move faster, and Escape goes back.

| Item | |
| --- | --- |
| Reset | It clears the memory, and runs `boot` from MDV1_ again |
| MDV1_ to MDV4_ | What is in each : Enter chooses, and Delete takes it out |
| WIN1_ | The directory that is the hard drive |
| ROM | Minerva or JS |
| Memory | 128K, which is the QL's, 384K, 640K or 896K |
| Start | What answers the F1 or F2 question |
| Processor | 7.5MHz, which is the QL's, 10, 16 or 20MHz |
| Speed | Normal, 2, 4 or 8 times, or Turbo |

If the ROM or the memory was changed, the QL is reset when the menu closes. The settings, and what is in the drives, are kept in `ql.cfg` (on the SD card, in `/software/sinclair-ql`). Without that file, MDV1_ is the directory `default`, or `boot.mdv`, if there is one, and WIN1_ the directory `win1`. On the board those are in `/software/sinclair-ql`.

## Drives

- **A `.mdv` file** is a whole microdrive cartridge. `FORMAT` makes one.
- **A directory** can be a drive too : choose "(this directory)" in it. `hello.bas` there is `hello_bas` on the QL, and `games/pengi` is `games_pengi`.
- **WIN1_** is a hard drive : a directory on the storage. `DIR win1_` lists only what is in it, and `DIR win1_games` what is in `games`. `MAKE_DIR win1_games` makes a directory (without Toolkit II its name needs quotes), and `DELETE` removes an empty one.
- `MOUNT 2,"games/qstar.mdv"` puts something in a drive from SuperBASIC, and `MOUNT 2` takes it out.
- `source/scripts/makemdv.py` makes a `.mdv` on the PC.

`components/drives.md` has more.

## Demonstrations

`demos.mdv` is in each release. `source/demos/make.py` makes it. Put it in MDV1_ and reset, or :

```
ql -load demos.mdv
```

A menu starts one of six small programs, five in SuperBASIC and one in machine code. They are in `source/demos`, to be read.

## The serial port

SER1 is the board's UEXT connector : pin 3 sends, 4 receives, and 2 is ground, all at 3.3V. On the PC, with `-uart`, it is TCP port 6511.

## The debugger

Scroll Lock stops the 68008 and shows the debugger : the code around PC, the registers, the ROM and size of memory, and memory.

| Key | |
| --- | --- |
| F5, Escape, Scroll Lock | Run (until Scroll Lock or a breakpoint) |
| F7 | Step one instruction |
| F8 | Step over a BSR, JSR or TRAP |
| F9 | Set a breakpoint at the code address |
| F2 | Code address back to PC |
| F1 | Reset |
| 0-9, A-F | Type a code address ; with SHIFT or CTRL, the memory address |
| Up, Down | The memory, a screenful back or on |
| TAB (held) | Show the QL's display |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py put game.mdv games/         copy a microdrive to the SD card
control.py disk mdv1 /games/game.mdv   and put it in MDV1_
control.py shot                        save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
