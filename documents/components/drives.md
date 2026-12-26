# The drives : MDV1_ to MDV4_, and WIN1_

`source/components/ql` : `ql_device.c` (the driver), `ql_directory.c` (a directory as a drive), `ql_mdv.c` (an MDV image as a drive). The driver ROM also starts Toolkit II (`documents/roms.md`).

Each drive holds a **directory** on the storage (the SD card, or the `-storage` directory on the PC), an **MDV image** (a name ending `.mdv`), or nothing. QDOS sees them all as microdrives : `LOAD mdv1_prog_bas`, `SAVE`, `DIR`, `EXEC`, `LRUN`, `COPY`, `DELETE`, `FORMAT`, `OPEN_IN` / `OPEN_NEW` and the rest work on them, with either ROM. The QL's own microdrive hardware isn't emulated : the ROM's driver finds no cartridges.

At start up the drives are those in `ql.cfg`. Without it, MDV1_ is the `default` directory, or `boot.mdv`, if there is one, so `mdv1_boot` runs, and WIN1_ is the `win1` directory. On the PC, `-mdv1 <name>` ... `-mdv4 <name>` and `-win1 <name>` choose for that run. `control.py mount`, `umount` and `drives` change them while the QL runs, and so does SuperBASIC's `MOUNT` :

```
MOUNT 2,"games/qstar.mdv"     an MDV image (or a directory) on the storage in MDV2_
MOUNT 2                       MDV2_ empty
MOUNT 5,"work"                a directory as WIN1_
```

`MOUNT` is in the driver ROM. A drive outside 1-5 is "bad parameter", a name not there "not found". It doesn't change `ql.cfg`.

## The driver ROM

`source/components/ql/rom/driver.asm`, assembled by Alfred Arnold's AS (`asl`, `p2bin`) and made into `ql_driverrom.c` by `make -C source/ql driver`. It is put in the cartridge port ($C000) : QDOS prints its name ("Emulator drives MDV1_-MDV4_ WIN1_") at start up and calls its initialisation, which links two directory device drivers, WIN and MDV, ahead of the ROM's own. So `mdv1_` names ours. They differ only in opening and formatting, whose entries say which it is.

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
| IOF.MKDR | An empty file becomes a directory (WIN1_, and directories as MDVs) |

Open keys : old (exclusive or shared), new, overwrite, a directory ; and delete. Up to 32 files can be open.

## A directory

- **Names** : a QDOS name matches a file ignoring case, with each `.` in the storage's name as `_` : `hello_bas` is `hello.bas` (or `hello_bas`). A directory inside is part of the name : `games_pengi` is `games/pengi`. A new file is made with the name QDOS gives it.
- **Executables** : QDOS keeps a file type and data space with an executable (for `EXEC`). On the storage they follow the file's data, as QL cross compilers make them : `XTcc`, then the data space (4 bytes, high byte first). The length QDOS sees doesn't count them.
- **MDV1_ to MDV4_** : `DIR` lists the files, and those in directories inside it (eight deep) with their names joined. `DIR mdv1_games` lists only those in `games`. The sectors shown are as if a microdrive : 32767, less 512 bytes for each block used.
- **WIN1_** : `DIR` lists one directory, as hard drives do. The directories in it are entries of type 255, which Toolkit II shows with "->". The sectors are always 32767. `DELETE` removes an empty directory.
- A name that isn't a directory's lists the last one that it names, as hard drives do.
- `MAKE_DIR` is Toolkit II's, or without it the driver ROM's, which takes a string.
- `FORMAT` doesn't empty a directory.

## An MDV image

The usual 174930 byte format, a cartridge's tape : 255 records of 686 bytes, each a sector (a header with its number and the medium's name ; a block header with its file and block ; 512 bytes of data ; checksums) or unformatted tape. The layout is at the top of `ql_mdv.c`. Sector 0 holds the map (each sector's file and block). File 0 is the directory.

A file's header (its type and data space, for `EXEC`) is read from the file's own first 64 bytes, as QDOS's driver reads it, not from the directory's copy : some cartridges (Psion's) have type 0 in the directory for every file.

Images made by other tools are read too : those with every sector header checksum wrong (a sector is taken if its header or its block header checksum is good), and those with their bytes swapped in pairs (read, and written back, swapped). `Mdv*Dump` images are not read.

The image is read whole into memory when first used, changed there, and written back to the storage when a file written to is closed, or one is deleted or renamed. `FORMAT mdvN_name` makes a new image (255 sectors), the image file too if it isn't there.

## On the PC

`source/scripts/makemdv.py` makes an image from files, lists one, or copies files out :

```
python3 source/scripts/makemdv.py games.mdv boot pengi scr_data    a new image
python3 source/scripts/makemdv.py -l games.mdv                     list it
python3 source/scripts/makemdv.py -x games.mdv [name ...]          copy files out
```

`control.py mdv ls|get|put|rm|new` does the same to an image on the storage, while the QL runs. A drive using the image reads it again.
