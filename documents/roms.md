# ROMs

The QL needs its own ROM : either Minerva or Sinclair's JS. Toolkit II is wanted by a lot of its software. None is in the repository, or built in.

## Where they go

**`/systems/roms/sinclair-ql/` on the SD card**, each as a file of its own, with the name it has below. Make the two directories, and put them there.

- **It starts with whichever of Minerva and JS is there.** If neither is, the display says so, and it starts by itself when one comes.
- Or send them from the PC to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/sinclair-ql/` in that. If they aren't there, `build/roms/sinclair-ql/`, beside the program, is looked in. That is where `getroms.py` puts them.

## What they are

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `minerva.rom` | 49152 | Minerva 1.98a1, a later replacement, which mends many of its faults. The one it starts with | `bc954b7b5fb12b1ed98cc54d8cf13f425d97b79997e9bc967a8715f1ccbf5555` |
| `js.rom` | 49152 | Sinclair's JS, which most QLs had. MAME's `ql` has it in two halves, whose CRC32s are `1bbad3b8` and `c970800e` | `fc6a683e44570d7e4a144580729e25ff4b3bd293a9eff5313cfdae11520d5efc` |
| `toolkit2.rom` | 16384 | Toolkit II 2.36 : `EXTRAS`, `WDIR`, `LRESPR`, `EW` and many more commands. Without it they are missing | `fb22941922147d0d0d2adb686a9afb74adbce9b63a21cb98f3eddc5e971940f4` |

`-rom <file>`, on the PC, uses any other 48K ROM.

The ROM for the drives (`components/drives.md`) is the emulator's own, and is built in.

## Getting them

```
python3 source/scripts/getroms.py                       downloads Minerva
python3 source/scripts/getroms.py <directory or .zip>   and finds the others in there, by their SHA-256
```

It puts them in `build/roms/sinclair-ql` with the right names.

## May they be published?

- **Minerva** : yes, it is under the GPL, version 2 (github.com/SinclairQL/Minerva). It still isn't in this repository, which is under the MIT licence.
- **JS** : it is Amstrad's. Giving it away for emulators is widely thought to be allowed, but nothing in writing was found.
- **Toolkit II** : its authors are said to have released it with SMSQ/E's source. That wasn't confirmed.

**Older commits of this repository have all of them, and games.** They were taken out on 25th December 2026.
