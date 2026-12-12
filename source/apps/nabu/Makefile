include ../../environment/system.make
APPNAME = nabu
CPU_DEBUGGER = 1
#
#       The ROM is built in, as a C array made from documents/roms : the 4K RevA ROM.
#
ROMDIR = $(ROOTDIR)../documents/roms
ROMSOURCES = $(CURDIR)/nabu_rom.c
RUNDEPS = $(ROMSOURCES)
include $(BUILDENVDIR)board.make

$(CURDIR)/nabu_rom.c: $(ROMDIR)/nabupc-u53-90020060-reva-2732.bin $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ nabuRom

prepare: $(ROMSOURCES)
emulator: $(ROMSOURCES)
