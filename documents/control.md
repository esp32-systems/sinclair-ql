# control.py

`source/scripts/control.py` controls the emulator from a PC, while it runs. It is the same for all of these emulators. What is only for this one is in `machine.py`, beside it.

- **The board** is controlled through its USB-C port, the one that it is programmed by. It needs pyserial (`pip install pyserial`). `--port` is for a port that isn't /dev/ttyACM0. The board's log is off while it talks.
- **The PC version** has to have been started with `-control`. Then use `-r`, or `--port tcp:localhost:<port>` for another port.

```
python3 source/scripts/control.py <command> ...         the board
python3 source/scripts/control.py -r <command> ...      the PC version
```

`-h` lists the commands. `-t <seconds>` is how long `run` waits, and `-v` shows what is sent.

Numbers are in hex (`$` or `0x` may go before them, `#` for decimal), but counts of frames and seconds are in decimal.

## Files

| Command | What it does |
| --- | --- |
| `ls [dir]` | list the storage (SD card) |
| `get <file> [local]` | copy a file from the storage |
| `put <local> ... [file\|dir/]` | copy a file to the storage, or several into a directory |
| `rm <file> ...` | delete files, or empty directories |
| `mv <old> <new>` | rename a file |
| `mkdir <dir>` | make a directory |
| `mdv ls <image>` | list a microdrive image on the storage |
| `mdv get <image> <name> [local]` | copy a file from one (an executable gets its XTcc trailer) |
| `mdv put <image> <local> [name]` | copy a file to one (hello.bas is hello_bas) |
| `mdv rm <image> <name>` | delete a file in one |
| `mdv new <image> [medium]` | a new, empty, one |
| `roms [local dir]` | put the ROMs in /systems/roms/sinclair-ql (from build/roms/sinclair-ql) |

## Disks, tapes and cartridges

| Command | What it does |
| --- | --- |
| `disk [drive] [name \| -]` | what is in the drives (mdv1 mdv2 mdv3 mdv4 win1), or change it |
| `eject [drive]` | take a disk out |

## The machine

| Command | What it does |
| --- | --- |
| `reset` | turn it off and on |
| `pause` | stop it |
| `resume` | and let it go on |
| `run <frames>` | run that many frames (in decimal), then pause |
| `status` | paused or not, and the frame count |
| `speed [n]` | show or set the speed : 1-16 times, 0 flat out |
| `bench [seconds]` | run flat out for a time (default 10) : its speed |
| `cores [seconds] [speed]` | what each core is doing (default : 10 seconds, real speed) |
| `beep` | what BEEP was last given |
| `ready` | wait until all is typed, and SuperBASIC waits for a line (F1 or F2 answered) |
| `sound` | what was played in the last 10ms |

## Memory and registers

| Command | What it does |
| --- | --- |
| `peek <address> [count]` | show memory, as the CPU sees it |
| `poke <address> <byte> ...` | change memory |
| `regs [reg=value ...]` | show the registers, or change them (D0 D1 D2 D3 D4 D5 D6 D7 A0 A1 A2 A3 A4 A5 A6 A7 PC SR USP SSP) |

## Keys and joysticks

| Command | What it does |
| --- | --- |
| `key <keys> ...` | press keys, one after another. Those joined with + go together (ctrl+shift+a) ; scroll is the debugger's |
| `type <text>` | type it ; \n is RETURN |

## The picture

| Command | What it does |
| --- | --- |
| `shot [local]` | save the display, as a PNG file (default shot.png), or a .ppm |
| `menu` | the emulator's menu, as text |
| `screen` | the text on the screen |

Old words that still work : `drives` (disk), `mount` (disk), `text` (screen), `umount` (eject).

A script can use it too : `import control`, `link = control.Link("tcp:localhost:6565")`, then `control.Run(link,[ "type","hello\n" ])`.
