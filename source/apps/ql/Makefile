include ../../environment/system.make
APPNAME = ql
CPU_DEBUGGER = 1
#
#       Both ROMs are built in, as C arrays made from documents/minerva.rom and js.rom.
#
ROMSOURCES = $(CURDIR)/minerva_rom.c $(CURDIR)/js_rom.c
RUNDEPS = $(ROMSOURCES)
include $(BUILDENVDIR)board.make

$(CURDIR)/%_rom.c: $(ROOTDIR)../documents/%.rom $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ $*Rom

prepare: $(ROMSOURCES)
emulator: $(ROMSOURCES)
