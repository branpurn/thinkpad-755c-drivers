# Tiny Core 32-bit i486 .tcz packaging for wd24adv.
# Does not modify kernel sources. Never packages or overwrites wd90c24fb.
.POSIX:
SHELL = /bin/sh

all: tcz verify

kbuild:
	sh prepare-i486-kbuild.sh prepare

module:
	sh prepare-i486-kbuild.sh compile

tcz:
	sh build-tcz.sh

verify:
	sh verify-tcz.sh

# Packaging self-check (stub module + negative wd90c24fb guard).
# Host unit tests stay `make wd24adv-test` at the repo root.
test: tcz verify
	sh verify-tcz.sh --self-test

clean:
	rm -rf out stage .kbuild

.PHONY: all kbuild module tcz verify test clean
