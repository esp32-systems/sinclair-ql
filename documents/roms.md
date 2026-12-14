# The ROMs

The two QL system ROMs built into the emulator (plan, section 4). Both are 48K, loaded at $00000.

| File | ROM | MD5 | Where from | Terms |
| --- | --- | --- | --- | --- |
| `minerva.rom` | Minerva 1.98a1 (Marcel Kilgus's release) | `42b8fbd18b0efe5b6c6072929887b053` | Identical to `roms/Minerva_1.98a1.bin` in sQLux (github.com/SinclairQL/sQLux) | GPL v2 : the Minerva source (github.com/SinclairQL/Minerva) is released under it. |
| `js.rom` | Sinclair QDOS JS, the ROM most QLs had | `4730d75ce0d6e2f327ea7f80df5565d1` | `romdir/js_rom` in uqlx-linux and macUQLX (github.com/SinclairQL). CRC32 of the two halves, $0000-$7FFF `1bbad3b8` and $8000-$BFFF `c970800e`, as MAME's `ql` set has them. | (c) 1983 Sinclair Research, now Amstrad's. Free distribution for use with emulators is widely held to be allowed, as for the Spectrum ROMs, and QL emulators ship it. **Not yet confirmed** in writing. |

Minerva is GPL v2, so a build that includes it is GPL v2 too. That settles plan decision 6 as far as the ROM goes.

## Toolkit II

`software/toolkit2-2.36.rom`, Toolkit II v2.36 (QJUMP / M. Kilgus), is built in too (`toolkit_rom.c`). Toolkit II is Tony Tebby's extension : `EX`, `EW`, `LRESPR`, `WDIR`, `WCOPY`, `JOBS`, `ED` and many more SuperBASIC keywords, which much QL software expects. The driver ROM can't share the cartridge port with it, and JS doesn't look for a ROM at $10000, so the driver ROM puts it in the resident procedure area at start up, as `LRESPR` would, and starts it as QDOS starts a ROM. It works with either ROM. Terms : released by its authors for free distribution with SMSQ/E's sources ; to be confirmed.

## software/

`software/` holds other ROMs and MDV images, for testing. Only Toolkit II is built in.

| File | |
| --- | --- |
| `minerva-1.98a1.rom` | Minerva 1.98a1 : the same as `documents/minerva.rom` |
| `sinclair-uk-ah-qlnext.rom`, `-jm-`, `-js-`, `-pm-`, `-tb-`, `-mguk-` | Sinclair's UK ROMs AH, JM, JS, PM, TB and MGUK, as the QL/Next has them : changed for its 4MB of RAM, so not stock (its JS differs from `js.rom` in 5 bytes, all in the first 32K) |
| `toolkit2-2.36.rom` | Toolkit II v2.36 (QJUMP / M. Kilgus), 16K : built in (above) |

The QL/Next's other ROMs (the country versions, the US JSU, its MF versions, QDOS Classic, the QL-SD driver) and its FPGA core aren't kept.

`software/mdvs/` : MDV images in the usual 174930 byte format : Psion's Quill 2.30 (its `boot` changed to load from MDV1_, as the others do), Abacus, Archive, Easel, and games and adventures. `pi`, `urql` and `ql_pawn_*` are in the `Mdv*Dump` format and `asimov` is not an MDV image : none of these is read yet.

Their distribution terms are not all known : the Sinclair ROMs as `js.rom` above ; Psion's programs and Toolkit II are widely held to be freely distributable now ; the games each have their own authors.
