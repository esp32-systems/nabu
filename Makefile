# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Top level makefile : builds or cleans every application
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#		make / make build 	compile every app for the board
#		make clean 			remove every app's build directory
#		make list 			show the apps that will be processed
#		make emulators		build every app for the PC (SDL3), into build/<app>
#		make z80test		test the Z80 : the LD H,H break, ZEXDOC and ZEXALL (about 2 minutes)
#		make aytest		test the AY-3-8910 : tone pitch and envelope
#
# *******************************************************************************************

APPS := $(patsubst %/Makefile,%,$(wildcard source/apps/*/Makefile))

.PHONY: build compile clean list emulators z80test aytest

build compile clean:
	@for app in $(APPS); do \
		echo "==== $$app : $@ ====" ; \
		$(MAKE) -C $$app $(if $(filter build,$@),compile,$@) || exit 1; \
	done

emulators:
	@for app in $(APPS); do \
		echo "==== $$app : emulator ====" ; \
		$(MAKE) -C $$app emulator || exit 1; \
	done

list:
	@for app in $(APPS); do echo $$app; done

#
#       The Z80 tests (source/tests/z80test) : built for the PC, with and without the
#       debugger. ZEXDOC and ZEXALL (Frank Cringle's exercisers) are downloaded once, into
#       build/zex.
#
ZEXURL = https://raw.githubusercontent.com/anotherlin/z80emu/master/testfiles
Z80TEST = source/tests/z80test/z80test.c source/library/z80/src/z80.c
Z80INC = -I source/library/z80/include

z80test:
	@mkdir -p build/zex
	@for f in zexdoc.com zexall.com; do [ -f build/zex/$$f ] || curl -sfL -o build/zex/$$f $(ZEXURL)/$$f || exit 1; done
	@gcc -O2 -Wall -Werror -Wno-unused-function $(Z80INC) $(Z80TEST) -o build/z80test
	@gcc -O2 -Wall -Werror -Wno-unused-function -DCPU_DEBUGGER $(Z80INC) $(Z80TEST) -o build/z80test-debugger
	@build/z80test-debugger -ldhh
	@build/z80test -q build/zex/zexdoc.com
	@build/z80test -q build/zex/zexall.com

#
#       The AY-3-8910 test (source/tests/aytest).
#
aytest:
	@mkdir -p build
	@gcc -O2 -Wall -Werror -I source/library/ay8910/include source/tests/aytest/aytest.c source/library/ay8910/src/ay8910.c -o build/aytest
	@build/aytest
