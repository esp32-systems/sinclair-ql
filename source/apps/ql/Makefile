include ../../environment/system.make
APPNAME = ql
CPU_DEBUGGER = 1
#
#       Both ROMs are built in, as C arrays made from documents/minerva.rom and js.rom.
#
#       The Gold Card's ROM (software/ql_gold/sgcandgc249.bin, 2.49) is built in.
#
#       Toolkit II (software/toolkit2-2.36.rom) is built in too : the driver ROM puts it in
#       the resident procedure area at start up.
#
#       The driver ROM (the drives) is assembled from source/rom/driver.asm by Alfred
#       Arnold's AS (asl, p2bin), then made a C array too.
#
ROMSOURCES = $(CURDIR)/gold_rom.c $(CURDIR)/minerva_rom.c $(CURDIR)/js_rom.c $(CURDIR)/driver_rom.c $(CURDIR)/toolkit_rom.c
RUNDEPS = $(ROMSOURCES)
include $(BUILDENVDIR)board.make

$(CURDIR)/%_rom.c: $(ROOTDIR)../documents/%.rom $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ $*Rom

$(CURDIR)/toolkit_rom.c: $(ROOTDIR)../software/toolkit2-2.36.rom $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ toolkitRom

$(CURDIR)/gold_rom.c: $(ROOTDIR)../software/ql_gold/sgcandgc249.bin $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ goldRom

$(CURDIR)/driver_rom.c: $(ROOTDIR)rom/driver.asm $(ROOTDIR)scripts/bin2c.py
	cd $(ROOTDIR)rom && asl -q -L -olist driver.lst -o driver.p driver.asm && p2bin driver.p driver.bin > /dev/null
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $(ROOTDIR)rom/driver.bin $@ driverRom

prepare: $(ROMSOURCES)
emulator: $(ROMSOURCES)
