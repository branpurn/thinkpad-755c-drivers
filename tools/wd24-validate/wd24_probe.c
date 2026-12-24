/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Read-only 755C calibration probe. Index selects on 3D4 are the only
 * writes. Data registers are not written. --dry prints the plan and
 * does not touch a port. tc755x has no /dev/port, so reads use ioperm
 * and inb. Do not run this on the 755C from this tree; the owner runs
 * it later.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <sys/io.h>

static int ports_ok;

static int pout(unsigned addr, unsigned val)
{
	if (!ports_ok)
		return -1;
	outb((unsigned char)val, (unsigned short)addr);
	return 0;
}

static int pin(unsigned addr)
{
	if (!ports_ok)
		return -1;
	return inb((unsigned short)addr);
}

static int cr(unsigned idx)
{
	if (pout(0x3d4, idx))
		return -1;
	return pin(0x3d5);
}

int main(int argc, char **argv)
{
	int i, v, high = 0, low = 0, edges = 0, prev = -1;
	int dry = argc > 1 && !strcmp(argv[1], "--dry");

	if (dry) {
		printf("PROBE dry cr00-18 3cc 3da-loops\n");
		printf("PROBE writes index 3d4 only\n");
		return 0;
	}
	if (ioperm(0x3c0, 0x20, 1) != 0) {
		printf("PROBE FAIL no-port\n");
		return 1;
	}
	ports_ok = 1;
	v = pin(0x3cc);
	printf("PROBE misc %02x\n", v & 0xff);
	for (i = 0; i <= 0x18; i++) {
		v = cr((unsigned)i);
		if (v < 0) {
			printf("PROBE FAIL cr%02x\n", i);
			ioperm(0x3c0, 0x20, 0);
			return 1;
		}
		printf("PROBE cr%02x %02x\n", i, v);
	}
	for (i = 0; i < 200000; i++) {
		v = pin(0x3da);
		if (v < 0) {
			printf("PROBE FAIL 3da\n");
			ioperm(0x3c0, 0x20, 0);
			return 1;
		}
		if (v & 0x08)
			high++;
		else
			low++;
		if (prev >= 0 && ((prev ^ v) & 0x08))
			edges++;
		prev = v;
	}
	printf("PROBE 3da high %d low %d edges %d\n", high, low, edges);
	ioperm(0x3c0, 0x20, 0);
	return 0;
}
