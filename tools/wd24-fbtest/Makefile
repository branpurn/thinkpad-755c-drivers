# Host unit tests and live /dev/fb0 tool for Tiny Core Xfbdev / fbdev ABI.
#   make test          host-mock suite (CI, no hardware)
#   make wd24_fbtest   CLI: --mock (default) or --device /dev/fb0
# Does not build or modify wd24adv.ko.
CC ?= cc
CFLAGS ?= -O2 -g -Wall -Wextra -Werror -std=gnu11
CPPFLAGS += -I. -I../../modules/wd24adv

.PHONY: test clean

test: test_fbtest
	./test_fbtest

test_fbtest: test_fbtest.o wd24_fb_mock.o wd24_fb_cases.o
	$(CC) $(CFLAGS) -o $@ test_fbtest.o wd24_fb_mock.o wd24_fb_cases.o

wd24_fbtest: wd24_fbtest.o wd24_fb_mock.o wd24_fb_cases.o wd24_fb_live.o
	$(CC) $(CFLAGS) -o $@ wd24_fbtest.o wd24_fb_mock.o wd24_fb_cases.o wd24_fb_live.o

test_fbtest.o: test_fbtest.c wd24_fbtest.h wd24_fb_abi.h wd24_fb_cases.h
wd24_fb_mock.o: wd24_fb_mock.c wd24_fbtest.h wd24_fb_abi.h
wd24_fb_cases.o: wd24_fb_cases.c wd24_fbtest.h wd24_fb_cases.h wd24_fb_abi.h
wd24_fbtest.o: wd24_fbtest.c wd24_fbtest.h wd24_fb_cases.h
wd24_fb_live.o: wd24_fb_live.c wd24_fbtest.h

clean:
	rm -f test_fbtest wd24_fbtest *.o
