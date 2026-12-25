# sinclair-ql

### Sinclair QL emulation on the ESP32-P4-PC board

This is an emulator for the Sinclair QL, of 1984, with a 68008, two microdrives and SuperBASIC. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard and gamepads, SD card) and, with the same code, on a PC. Its ROMs aren't here : `documents/roms.md` says which they are, and where they go. `documents/limits.md` says how close it is to a real QL.

| | |
| :-: | --- |
| **Drives** | Four, each a microdrive image, or a directory on the SD card. |
| **ROMs** | Minerva or Sinclair's JS, with Toolkit II. |
| **Memory** | 128K, or up to 896K. |
| **The menu (Print Screen)** | The drives, the ROM, memory, processor and speed. |
| **The debugger (Scroll Lock)** | The registers, code disassembled, and memory. Step, step over, run to a breakpoint, reset. |

```
make -C source/ql run         on the PC
make -C source/ql upload      on the board
```

## Documents

| In `documents/` | |
| --- | --- |
| `install.md` | Putting a ready made version on the board, or on Windows |
| `roms.md` | The ROMs it needs, and where they go |
| `usage.md` | How to build it and use it, the options, drives, the keys, and `control.py` |
| `limits.md` | What isn't emulated, or isn't exactly |
| `enhancements.md` | What it has that a real one doesn't |
| `validation.md` | Programs that were tried |
| `todo.md` | What is left to do |
| `components/` | A page for each part |
| `development/` | For working on it. Start with `aistatus.md` |

It is under the MIT licence (`LICENSE`), with some parts by others (`NOTICE`).
