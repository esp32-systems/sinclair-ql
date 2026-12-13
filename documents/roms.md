# The ROMs

The two QL system ROMs built into the emulator (plan, section 4). Both are 48K, loaded at $00000.

| File | ROM | MD5 | Where from | Terms |
| --- | --- | --- | --- | --- |
| `minerva.rom` | Minerva 1.98a1 (Marcel Kilgus's release) | `42b8fbd18b0efe5b6c6072929887b053` | Identical to `roms/Minerva_1.98a1.bin` in sQLux (github.com/SinclairQL/sQLux) | GPL v2 : the Minerva source (github.com/SinclairQL/Minerva) is released under it. |
| `js.rom` | Sinclair QDOS JS, the ROM most QLs had | `4730d75ce0d6e2f327ea7f80df5565d1` | `romdir/js_rom` in uqlx-linux and macUQLX (github.com/SinclairQL). CRC32 of the two halves, $0000-$7FFF `1bbad3b8` and $8000-$BFFF `c970800e`, as MAME's `ql` set has them. | (c) 1983 Sinclair Research, now Amstrad's. Free distribution for use with emulators is widely held to be allowed, as for the Spectrum ROMs, and QL emulators ship it. **Not yet confirmed** in writing. |

Minerva is GPL v2, so a build that includes it is GPL v2 too. That settles plan decision 6 as far as the ROM goes.

## Not used

The QL/Next distribution in `software/` (kept locally, not in git) also has :

- `JS4M.ROM` and the `MG*4M.ROM`, `JSU4M.ROM` ... country versions : changed for the QL/Next's 4MB of RAM. `JS4M.ROM` differs from `js.rom` in 5 bytes, all in the first 32K. Not stock, so not used.
- `TK2.rom`, `TK236.rom` : Toolkit II 2.34 and 2.36. Not built in. Minerva and the driver ROM don't need it.
- `qlsd*.rom`, `classa*.rom` : the QL/Next's SD card driver and QDOS Classic. Not used : the emulator has its own driver ROM.
- `*.bit`, `core.nxi`, `*.CFG`, `ROMS.INF` : the QL/Next's FPGA core and its settings.

## Test material

`software/mdvs/` : MDV images in the usual 174930 byte format (Quill 2.30, Abacus, Archive, Easel, and games). For testing the MDV image drives (plan, section 3.5). Kept locally, not in git, until their distribution terms are known.
