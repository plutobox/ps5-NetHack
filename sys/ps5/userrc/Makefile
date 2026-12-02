# Host build of sys/ps5/userrc and its tests.
#
#   make -C sys/ps5/userrc test   -> PASS/FAIL per case, then verdict=PASS|FAIL cases=<n>
#
# The title builds userrc.c with the PS5 compiler (Makefile.native).
CC      ?= cc
CFLAGS  := -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -g -I.

.PHONY: test clean
test: test/userrc_test
	./test/userrc_test

test/userrc_test: test/userrc_test.c userrc.c userrc.h
	$(CC) $(CFLAGS) -o $@ test/userrc_test.c userrc.c

clean:
	rm -f test/userrc_test
