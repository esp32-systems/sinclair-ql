include ../../environment/system.make
APPNAME = ql
CPU_DEBUGGER = 1
#
#       Both ROMs are built in, as C arrays made from documents/minerva.rom and js.rom.
#
#       The driver ROM (the drives) is assembled from source/rom/driver.asm by Alfred
#       Arnold's AS (asl, p2bin), then made a C array too.
#
ROMSOURCES = $(CURDIR)/minerva_rom.c $(CURDIR)/js_rom.c $(CURDIR)/driver_rom.c
RUNDEPS = $(ROMSOURCES)
include $(BUILDENVDIR)board.make

$(CURDIR)/%_rom.c: $(ROOTDIR)../documents/%.rom $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ $*Rom

$(CURDIR)/driver_rom.c: $(ROOTDIR)rom/driver.asm $(ROOTDIR)scripts/bin2c.py
	cd $(ROOTDIR)rom && asl -q -L -olist driver.lst -o driver.p driver.asm && p2bin driver.p driver.bin > /dev/null
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $(ROOTDIR)rom/driver.bin $@ driverRom

prepare: $(ROMSOURCES)
emulator: $(ROMSOURCES)
