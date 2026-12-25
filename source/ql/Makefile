# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   The Sinclair QL emulator : the board (make compile / upload) or the PC
#                   (make emulator / run)
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

include ../environment/system.make

APPNAME = ql
CPU_DEBUGGER = 1
#
#       make run : disks/ is the storage.
#
RUNARGS = -storage $(abspath $(ROOTDIR)../disks)

include $(BUILDENVDIR)board.make

#
#       Assemble the driver ROM (components/ql/rom) : it needs asl. What it makes is in the repository.
#
driver:
	$(PYTHON) $(ROOTDIR)scripts/makedriver.py
