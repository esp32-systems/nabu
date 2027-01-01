#
#       The Z80's tests, on the PC : the LD H,H break, ZEXDOC and ZEXALL (Frank Cringle's exercisers, which
#       are downloaded once, into build/zex). It takes about a minute.
#
ROOT = ../../../
ZEXURL = https://raw.githubusercontent.com/anotherlin/z80emu/master/testfiles
SOURCES = z80test.c $(ROOT)source/shared/parts/z80/src/z80.c
FLAGS = -O2 -Wall -Werror -Wno-unused-function -Wno-unused-variable -I $(ROOT)source/shared/parts/z80/include -I $(ROOT)source/shared/parts/z80/src

test: build
	$(ROOT)build/z80test-debugger -ldhh
	$(MAKE) -j2 zexdoc zexall

zexdoc zexall:
	$(ROOT)build/z80test -q $(ROOT)build/zex/$@.com

build:
	mkdir -p $(ROOT)build/zex
	for f in zexdoc.com zexall.com; do [ -f $(ROOT)build/zex/$$f ] || curl -sfL -o $(ROOT)build/zex/$$f $(ZEXURL)/$$f || exit 1; done
	gcc $(FLAGS) $(SOURCES) -o $(ROOT)build/z80test
	gcc $(FLAGS) -DCPU_DEBUGGER $(SOURCES) -o $(ROOT)build/z80test-debugger

.PHONY: test build zexdoc zexall
