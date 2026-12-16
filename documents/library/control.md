# control : the QL from the PC

`source/components/control` on the QL's side, `source/scripts/control.py` on the PC's. They talk over the board's USB-C port (the log's port, which goes quiet while they do), or the runtime's TCP port 6565 with `-control`.

```
python3 source/scripts/control.py <command>          the board
python3 source/scripts/control.py -r <command>       the runtime
```

## Commands

| Command | |
| --- | --- |
| `ready` | Exit status 0 if SuperBASIC is waiting for a line, 1 if not. `-w` waits for it (`-t` seconds, 30 by default) |
| `type <text>` | Types text. `\n` or `{enter}` is ENTER. `{f1}`-`{f5}`, `{up}` `{down}` `{left}` `{right}`, `{esc}`, `{tab}`, `{del}` (CTRL + left) and `{break}` (CTRL + SPACE) are keys. `` ` `` or £ types £. `-w` waits until it is ready again |
| `key <key> ...` | Presses keys of the PC keyboard, one after another: `f1`-`f12`, `up` `down` `left` `right`, `pageup` `pagedown`, `enter`, `esc`, `tab`, `space`, `delete`, `a`-`z`, `0`-`9`. Unlike `type`, these reach the emulator's own keys: the drive menu (`f12`), the popups (`f7`, `f8`) and the debugger (`f10`). `shot` then shows what is open |
| `screen` | The screen as text |
| `shot [local]` | The display as a PPM file |
| `regs [reg=value ...]` | The CPU's registers, or changes them : D0-D7, A0-A7, PC, SR, USP, SSP |
| `peek <address> [count]` | Memory, as the CPU sees it (reading I/O addresses reads the I/O) |
| `poke <address> <byte> ...` | Changes memory |
| `reset` | Resets the QL, as at power on |
| `pause`, `resume` | Stops and starts the QL |
| `ls`, `get`, `put`, `rm`, `mv`, `mkdir` | Files on the storage (the SD card) |

Numbers are hex. `$` or `0x` may go before them, and `#` means decimal.

## Ready

SuperBASIC is waiting for a line once both of these are true:
- the QL has read a key since the reset, the F1 or F2 that answers its question at start up;
- a second has passed since then, and nothing is waiting to be typed.

So with the start mode Ask (the default), nothing is ready until F1 or F2 is pressed. Press it on the keyboard, type `{f1}`, or start the runtime with `-monitor` or `-tv`.

`type -w` and `ready -w` also wait until the screen stops changing between two looks, 0.2s apart.

## Typing

Each character is typed as the QL's key for it, with SHIFT if needed, one a frame once the QL has read the last one (`ql_type.c`). The QL's keyboard is laid out as a UK one, so every printable ASCII character can be typed. Up to 1024 characters can be waiting.

## The screen as text

The QL draws characters as bitmaps, anywhere and in any colours, so `ql_screen.c` searches the screen for the ROM's font.
- **The font** is found in the ROM at run time: $B5AE in Minerva, $AD9A in JS. It is characters $1F-$7F, 9 bytes each, 6 pixels in bits 7-2.
- **A cell** is 6 pixels across and 9 down, with exactly two colours, where one colour's pixels make a character. Mode 4 with CSIZE 0,0 (SuperBASIC's default in monitor mode) and mode 8 with CSIZE 2,0 (its default in TV mode) are both read. Mode 8 pixels are twice as wide, so the cell is the same.
- **The 10th row** of a character is not looked at, because the cursor can start there.
- **False matches:** every place is tried, so some match falsely, for example half of one character and half of the next. Matches are taken best first, and any that overlap one already taken are dropped. Lines with the most matches come first; within a line, matches in step (x mod 6) with most of the others come first.
- **The text** is one line for each line found, top first, with each character at column x / 6. In monitor mode, windows #1 and #2 are side by side, so their lines are joined.
- **Not read:** other sizes, and characters $80-$BF.
- **Speed:** about 5ms on the PC and 0.3s on the board.

## The protocol

Each command is a line of text: a word, then hex arguments, with names and data as two hex digits a byte. The reply is a line: `OK` and the answer, or `ERR` and a message. The commands are listed at the top of `control.c`.
