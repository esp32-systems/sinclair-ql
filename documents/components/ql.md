# QL

`source/components/ql`

The machine : memory, the drives, the keyboard, typing, and running at the right speed.

## Usage

```c
QLInitialise();                     // Its memory. Before the ROMs, as they are loaded with what is left
QLSetROMs(minerva,js);              // Either can be NULL
QLSetToolkit(toolkit,0x4000);
QLMount(0,"games/qstar.mdv");
QLReset();
bool ran = QLUpdate();              // Call it all the time : it runs a frame when one is due
if (QLIsReady()) QLTypeText((const uint8_t *)"PRINT 6*7\n",10);
```

`ql_module.h` has the rest.

## Details

- **Memory** is 16 pages of 64K. The ROM and the first 128K are in the board's internal memory, and the rest in its PSRAM.
- **A frame is 312 lines.** Each is drawn, if it is shown and has changed, and then the 68008 runs for its share of the frame's cycles.
- **At 7.5MHz** the cycles are a 68000's, 1.77 times fewer, as the 68008 takes 4 more for each word. That was measured, running SuperBASIC.
- **Another ROM, or size of memory**, is used from the next reset. `QLIsResetNeeded()` says if one has been chosen.
- **Starting up** is run as fast as it will go, until the ROM first takes a frame's interrupt. That is after its test of the memory.

## Files

| File in `src/` | |
| --- | --- |
| `ql_machine.c` | Memory, the 68008, a frame, the date |
| `ql_run.c` | Frames at the right speed, pausing |
| `ql_io.c` | $10000-$1FFFF |
| `ql_device.c`, `ql_directory.c`, `ql_mdv.c` | The drives (`drives.md`) |
| `ql_driverrom.c` | Made from `rom/driver.asm` |
| `ql_keyboard.c`, `ql_type.c` | Keys and joysticks, and typing |
| `ql_serial.c` | SER1 (`serial.md`) |
| `ql_screen.c` | The text on the screen |
