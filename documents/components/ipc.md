# ipc : the QL's 8049

`source/components/ipc`. The QL's second processor is an Intel 8049, the IPC. It runs:
- the keyboard;
- the sound (BEEP);
- serial receive.

It is emulated at a high level: the emulator works out its commands directly instead of running its ROM.

## The link

The 68008 talks to the IPC a bit at a time, through the ZX8302 (`zx8302.md`). Each transfer is one write to $18003 of %000011x0, where x is the bit sent. The 68008 then reads $18020, and bit 7 is the IPC's bit back. Every transfer carries one bit each way.

The 68008 sends a command (4 bits), then the command's parameters, then reads the reply. Everything goes high bit first.
- **While the IPC replies,** it ignores the bit it is sent. JS sends 1s then, but Minerva, which sends and receives in one loop, sends whatever is left in its register.
- **While the IPC is being sent to,** what it sends back is ignored.

So the two sides only keep step if both know how long each command's parameters and reply are:

| Command | | Parameters | Reply |
| --- | --- | --- | --- |
| 0 | ? | - | - |
| 1 | Status | - | 8 bits |
| 2-5 | Open or close SER1 and SER2 | - | - |
| 6, 7 | Read SER1, SER2 | - | 8 bits: a count, then that many bytes |
| 8 | Read the keyboard | - | 4 bits: keys waiting (0-7), with bit 3 set if a key is held. Then for each key, 4 bits of modifiers and 8 bits of key code |
| 9 | KEYROW | 4 bits: the row | 8 bits |
| 10 | Start a sound | 64 bits | - |
| 11 | Stop the sound | - | - |
| 12 | ? | 4 bits | - |
| 13 | Baud rate | 4 bits | - |
| 14 | A random number | - | 16 bits |
| 15 | Test | 8 bits | 8 bits: the byte, inverted |

The lengths were checked against the ROMs' own routines. JS sends a command at $2F7C and reads at $2F96 (4 bits) and $2F9A (8 bits). Minerva uses one routine for both, at $0FBA. The table was also checked against sQLux's decoding of the link. Nothing was copied.

**Status bits:**
- Bit 0: a key is waiting, or held.
- Bit 1: sound is playing.
- Bits 4 and 5: SER1 and SER2 have data.

**When the ROMs ask.** Both ROMs poll the IPC every frame from a polled task: JS's is at $2D08. So the IPC never has to raise an interrupt itself.

## Keys

A key code is (7 - row) * 8 + column of the QL's 8 x 8 matrix, the same as `KEYROW`'s rows and bits. SHIFT, CTRL and ALT are codes 0, 1 and 2. The modifiers sent with a key are SHIFT 4, CTRL 2 and ALT 1. These are the index the ROMs use into their key tables (JS at $B352).

`ql_keyboard.c` makes the matrix from the PC's keys by position each frame. It sends each key that has gone down, with the modifiers as they are then:

| PC key | QL key |
| --- | --- |
| \` | £ |
| Backspace | CTRL + left (delete left) |
| Delete | CTRL + right (delete right) |
| Either Enter | ENTER |

While a key is held, bit 3 of the keyboard reply makes the QL repeat it.

The IPC keeps up to 16 keys, and sends at most 7 in one reply.

## Joysticks

The QL's joysticks are keys. One is the cursor keys and SPACE (fire), the other F4 up, F2 down, F1 left, F3 right, F5 fire. That is MAME's `ql.cpp`. Which of them is CTL1 and which CTL2 isn't confirmed.

| | QL keys |
| --- | --- |
| The first gamepad, and the numeric keypad (8 2 4 6 ; 7 9 1 3 diagonally ; 0 or 5 fire) | Cursor keys, SPACE |
| The second gamepad | F1-F5 |

They are in the matrix (`KEYROW`) and are sent as keys, as the keyboard's are.

## Sound

`ipc_sound.c` : the beeper, what SuperBASIC's `BEEP` drives. Command 10 starts a sound, with 8 bytes (Minerva's `inc/ipcmd` names them) :

| Byte | |
| --- | --- |
| 0, 1 | Pitch 1, pitch 2. They arrive one more than BEEP's : the ROMs add 1 |
| 2, 3 | Interval between steps (grad_x), low byte first |
| 4, 5 | Duration, low byte first. 0 is for ever |
| 6 | Step in pitch (grad_y, signed) in bits 7-4, wrap in bits 3-0 |
| 7 | Randomness in bits 7-4, fuzziness in bits 3-0 (each only if bit 3 of its nibble is set) |

Command 11 stops it. The status's bit 1 is set while it sounds (SuperBASIC's `BEEPING`). Checked with both ROMs : each BEEP parameter arrives where the table says.

Times are the 8049's : 22917 ticks a second. The sound is a square wave, half a cycle ((pitch - 1) mod 256 + 10.6) ticks long : pitch 1 (BEEP's 0) is about 1081Hz, pitch 128 about 83Hz, and a higher pitch is a lower note. Every interval the pitch steps by grad_y from pitch 1 towards pitch 2 (from pitch 2 towards pitch 1 if it is negative) ; at the end, the same run is done again (wrap times, 15 for ever), then it turns round. A grad_y of -8 goes down 8 each time, through all 256 pitches. Randomness adds a random amount to the pitch at each interval, fuzziness to each half cycle.

How the 8049 behaves here (the timing and the sweep) was learnt from sQLux (`QL_sound.c`) ; the code is our own. It isn't checked against a real QL. The QL User Guide gives BEEP's unit as 72 microseconds, sQLux 43.6 (1 / 22917 s) : sQLux's is used.

The sound task makes the samples, from the sound the IPC hands it. Whether a sound is playing (the status) is kept on the QL's side, counted down each frame of the QL's time (`IPCSoundFrame()`), so it is right with no sound output, muted (the menu, the debugger), or flat out.

## Starting up

Nothing is pressed for the QL: the F1/F2 question waits for a key. The menu's "Start", `-monitor` or `-tv` can press F1 or F2 for it. That is timed from when the driver ROM has started : 7.5 million cycles later, at any speed. JS throws away a key it reads before its F1/F2 question is up, which is about half a second after its first status command.

## What is done

| Part | State |
| --- | --- |
| Status, keyboard, KEYROW, random, test | Done |
| Sound (BEEP) | Done (`ipc_sound.c`) |
| Joysticks | Done (`ql_keyboard.c`) |
| Serial receive | Done (`serial.md`) |

## Interface (`ipc_module.h`)

| Function | |
| --- | --- |
| `IPCReset()` | Waits for a command. No keys waiting |
| `IPCLink(bit)` | One transfer: the 68008's bit in, the IPC's bit back |
| `IPCSetKeyboard(rows,held)` | The matrix, and whether a key is held |
| `IPCPressKey(code,modifiers)` | A key pressed |
| `IPCSerialRoom(port)`, `IPCSerialReceive(port,byte)` | Bytes received on SER1 or SER2 (0 or 1) |
| `IPCSetStartKey(code)` | F1 or F2, pressed when starting |
