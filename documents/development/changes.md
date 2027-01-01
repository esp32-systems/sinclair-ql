# Changes

Newest first.

## 1st January 2027 : version 1.5

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.4

- **On the SD card, everything but the ROMs is in `/software/sinclair-ql`**, which was `/sinclair-ql`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/sinclair-ql`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.3

- **On the SD card, the ROMs go in `/systems/roms/sinclair-ql`**, which were in `/roms`. **Everything else is in `/sinclair-ql`**, which was `/ql`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/sinclair-ql`**, if it is there and nothing has been chosen yet, and not at the top of the card. `default`, `boot.mdv` and `win1` are looked for there too.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.2

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **The debugger shows memory as separate bytes**, not run together.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `mount 1` is `disk mdv1`, and `sound` is `beep`, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.

## 26th December 2026 : since version 1.1

- **The board's green LED flashes while something loads.**
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.
- **The debugger's disassembly is in lower case**, but for its hex numbers.

## 26th December 2026 : version 1.1

- **Version 1.1.**
- **WIN1_**, a hard drive : a directory on the storage, with directories inside it, and `MAKE_DIR`.
- `DIR` of a directory inside a drive's.
- **Demonstrations**, on `demos.mdv`.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026 : the reference design

It now follows `common/reference.md`. No program's memory or picture changed (`../validation.md`).

- **The ROMs are files**, in `/roms/ql` on the SD card, and no longer built in or in the repository (`../roms.md`). It starts with whichever there is.
- **The games and Psion's programs are out of the repository**, as they aren't ours to publish. They are still in the owner's copy, in `disks`, and in older commits.
- **The display is 1280 x 720.**
- **Layout** : `source/ql` is the application, and `disks/` the PC's storage. The driver ROM is in `source/components/ql/rom`, and what is made from it is in the repository, so `asl` isn't needed to build it.
- **The shared parts** (common, display, USB, HID, keyboard, sound, storage, ROMs, network, the build and the runtime) are the X16's, with `ROMLoadOptional()` added.
- **The 68000 and its debugger are the Atari ST's**, which came from here and has more : bus errors, and a machine's own lines in the debugger.
- **The menu** is on Print Screen as well as F12, and looks like the others'. F7 and F8 are as they were.
- **The debugger** is on Scroll Lock, which was F10. Ctrl-F12 is turbo, and Ctrl-Escape resets.
- **Options** : `-speed` is now how many times. The processor's clock, which it was, is `-cpu`, and "unlimited" (and `-fast`) is `-speed 0`. `-serial` is `-uart`. `-load`, `-type`, `-frames`, `-screenshot` and `-dump` are new.
- **The settings file** has a new form, and on the board is in `/ql`, so they need choosing again.
- **`control.py`** : `ready` waits, so there is no `-w`. `key` presses the keys joined with + together, and `shot` makes a PNG file. New ones are `roms`, `menu`, `run`, `status`, `speed`, `sound`, `bench` and `cores`.
- **A frame that is late** is run but not drawn.

## 25th December 2026 : no Gold Card

What had been started of it was taken out, as the owner asked.
