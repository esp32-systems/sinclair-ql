# The drives : MDV1_ to MDV8_

`source/library/ql` : `ql_device.c` (the driver), `ql_directory.c` (a directory as a drive), `ql_mdv.c` (an MDV image as a drive).

Each drive holds a **directory** on the storage (the SD card, or `source/runtime/storage` on the PC), an **MDV image** (a name ending `.mdv`), or nothing. QDOS sees them all as microdrives : `LOAD mdv1_prog_bas`, `SAVE`, `DIR`, `EXEC`, `LRUN`, `COPY`, `DELETE`, `FORMAT`, `OPEN_IN` / `OPEN_NEW` and the rest work on them, with either ROM. The QL's own microdrive hardware isn't emulated : the ROM's driver finds no cartridges.

At start up MDV1_ is the `default` directory, or `boot.mdv`, if there is one, so `mdv1_boot` runs. On the PC, `-mdv1 <name>` ... `-mdv8 <name>` choose. `control.py mount`, `umount` and `drives` change them while the QL runs. The drive menu (F12) and the MDV1_ / MDV2_ popups (F7 / F8) come next.

## The driver ROM

`source/rom/driver.asm`, assembled by Alfred Arnold's AS (`asl`, `p2bin`) and made into a C array by `bin2c.py` when the `ql` app is built. It is put in the cartridge port ($C000) : QDOS prints its name ("Emulator drives MDV1_-MDV8_") at start up and calls its initialisation, which links a directory device driver called MDV ahead of the ROM's own. So `mdv1_` names ours.

Each of the driver's entries (open, I/O, close, format) writes a byte to $1C000. That calls `QLDeviceTrap()`, which does the work in C with the 68008's registers and puts QDOS's error code in D0. The ROM sets the flags from D0 and returns. Close then unlinks the channel from the file system's list (UT.UNLNK) and gives its memory back (MM.RECHP), as the QL Technical Guide says a directory driver must.

The vectors QDOS keeps at $C0-$D4 (MM.RECHP, UT.UNLNK ...) hold the routines' addresses ; those from $100 on hold the address less $4000.

| I/O | |
| --- | --- |
| IO.PEND, IO.FBYTE, IO.FLINE, IO.FSTRG, IO.SBYTE, IO.SSTRG | Bytes, lines, strings |
| FS.CHECK, FS.FLUSH | Nothing to do |
| FS.POSAB, FS.POSRE | Position |
| FS.MDINF | The medium's name, empty and good sectors |
| FS.HEADS, FS.HEADR | The file header : type, data space (EXEC) |
| FS.LOAD, FS.SAVE | Whole files (LBYTES, SBYTES, EXEC) |
| FS.RENAM, FS.TRUNC | Rename, truncate |

Open keys : old (exclusive or shared), new, overwrite, a directory ; and delete. Up to 32 files can be open.

## A directory

- **Names** : a QDOS name matches a file ignoring case, with each `.` in the storage's name as `_` : `hello_bas` is `hello.bas` (or `hello_bas`). A directory inside is part of the name : `games_pengi` is `games/pengi`. A new file is made with the name QDOS gives it.
- **Executables** : QDOS keeps a file type and data space with an executable (for `EXEC`). On the storage they follow the file's data, as QL cross compilers make them : `XTcc`, then the data space (4 bytes, high byte first). The length QDOS sees doesn't count them.
- `DIR` lists the files, and those in directories inside it (four deep) with their names joined. The sectors shown are as if a microdrive : 32767, less 512 bytes for each block used.
- `FORMAT` doesn't empty a directory.

## An MDV image

The usual 174930 byte format, a cartridge's tape : 255 records of 686 bytes, each a sector (a header with its number and the medium's name ; a block header with its file and block ; 512 bytes of data ; checksums) or unformatted tape. The layout is at the top of `ql_mdv.c`. Sector 0 holds the map (each sector's file and block). File 0 is the directory.

The image is read whole into memory when first used, changed there, and written back to the storage when a file written to is closed, or one is deleted or renamed. `FORMAT mdvN_name` makes a new image (255 sectors), the image file too if it isn't there.

## On the PC

`source/scripts/makemdv.py` makes an image from files, lists one, or copies files out :

```
python3 source/scripts/makemdv.py games.mdv boot pengi scr_data    a new image
python3 source/scripts/makemdv.py -l games.mdv                     list it
python3 source/scripts/makemdv.py -x games.mdv [name ...]          copy files out
```

`control.py mdv ls|get|put|rm|new` does the same to an image on the storage, while the QL runs. A drive using the image reads it again.
