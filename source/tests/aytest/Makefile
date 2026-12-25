#
#       The AY-3-8910's test, on the PC : its tones' pitch, and its envelopes.
#
ROOT = ../../../

test:
	mkdir -p $(ROOT)build
	gcc -O2 -Wall -Werror -I $(ROOT)source/components/ay8910/include aytest.c $(ROOT)source/components/ay8910/src/ay8910.c -o $(ROOT)build/aytest
	$(ROOT)build/aytest

.PHONY: test
