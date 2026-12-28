# Tests

| Test | |
| --- | --- |
| `source/tests/screen/runtests.py` | SuperBASIC, the drives, Toolkit II, machine code, `BEEP` and the modes, with both ROMs : types each `.txt` file's lines, and checks the screen. 15 seconds |
| `make -C source/components/cpu68k/test` | The 68000 against SingleStepTests, which it downloads (200MB). `make disassembly` and `make random` are there too |

The first needs the ROMs in `build/roms/sinclair-ql` (`getroms.py`).

To see that a change has altered nothing, run every cartridge before and after, and compare the files. With `-frames` the date is always the same, so it is the same every time :

```
build/ql -headless -storage disks -load <image> -speed 0 -frames 2500 -screenshot 1.ppm -dump 1.mem
```

A copy of the image should be used, as programs write to it.
