# Validation

Programs from outside that were tried, and what was seen.

On 16th December 2026, Quill was used from a cartridge on the board. On the PC, Pitman and QStar were started with both ROMs.

On 25th December 2026, when the shared parts were replaced, 70 runs of 2,500 frames (50 seconds) were made before and after, with both ROMs : 22 cartridges, SuperBASIC, the drives, `FORMAT`, `MOUNT`, Toolkit II, `BEEP`, mode 8, the serial port, each size of memory and each processor. **All the memory, the registers, the number of cycles run, the files written, and the picture were the same in every one.** The picture is now 720 lines and not 768, so each of the QL's 256 lines was compared.

| Seen running, with both ROMs | |
| --- | --- |
| Abacus, Archive, Easel, Quill | Their first screens |
| Bugziacs, Cavern, Crazy Cards (both), Pitman, QStar | Their titles, or first screens |
| Spacepods | "bad name" at line 10 of its `boot`. Not looked into |
| Picole, part 1 | "not found" at line 20. Not looked into |
| Pengi | Prints "bad parameter" over and over. Not looked into |
| Pi, Urql, The Pawn, Asimov, Picole's other parts | Nothing starts. The first three are `Mdv*Dump` images, which can't be read |

The games weren't played.

The Windows version, run under Wine, was the same as the Linux one.

On 26th December 2026, for version 1.1, WIN1_ was tried on the PC with both ROMs, with Toolkit II and without, and on the board : `DIR`, `MAKE_DIR`, `SAVE`, `LRUN`, `COPY`, `DELETE`, `EXEC` and `EXEC_W`. A file in a directory is there on the storage, and one put there is seen. The six demonstrations ran with both ROMs. The 14 screen tests pass.

## The processor

It passes SingleStepTests' 680x0 suite : 821,967 tests, and 178,090 of address errors, with the right cycles. Three tests that are wrong themselves are left out. 356,843 random instructions did the same as Musashi's.

## QStar, again

The owner saw it run at about three times real speed, with coloured dots along the bottom, on 26th December 2026. It was then played on the PC and on the board, at real speed and flat out, for up to 22 moves. It kept to 50 frames a second, and there were no dots. Only turbo (Ctrl-F12), or the memory test just after a reset, makes the QL run faster than that.
