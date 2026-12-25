# Control

`source/components/control`

Control of the QL from the PC, by `source/scripts/control.py`.

## Usage

```c
CTLUpdate();                        // Do any commands that have come : call it all the time
CTLSetWaiting(true);                // Waiting for the ROMs : only files, and pictures
CTLSetMenu(&menu);                  // The application's menu, for MENU
```

## The link

- **On the board** : the USB-C port that the log uses. The log is turned off while control.py is talking (from HELLO to BYE, or 10 seconds without a command).
- **On the PC** : TCP port 6565, or another, when the emulator is started with `-control`.

A command is a line of text : a word, then its arguments, separated by spaces. Every number, name and block of data is in hex. The reply is a line : `OK`, perhaps followed by the answer, or `ERR` and a message. The commands are listed at the top of `src/control.c`.

## Ready, and the screen

- **Ready** is when F1 or F2 has been read by the QL, a second has passed, and nothing is waiting to be typed. `control.py ready` waits for the screen to stop changing too.
- **The screen is dots**, not characters, so `ql_screen.c` looks for the ROM's font in it, at every place. It finds letters of the size SuperBASIC starts with, in any two colours, and characters $20 to $7E. It takes 5ms on the PC and 0.3s on the board.
- In monitor mode windows 1 and 2 are side by side, so their lines are joined.
