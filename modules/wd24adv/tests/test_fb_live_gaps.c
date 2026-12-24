/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Host checks for the three live fbtest gaps:
 *   read/write return -ENODEV without a missing-hook warning,
 *   FLIP and PAGE_AGE refuse 640x480 before copy_from_user,
 *   the mmap write/readback bank walk does not latch, and a new
 *   mapping does not inherit a previous latch. Alternation still latches.
 */
#include <stdio.h>
#include <string.h>
#include "../wd24adv_s6d_fault.h"

static int fails, passes;
#define T(c, w) do { \
	if (c) \
		passes++; \
	else { \
		fails++; \
		printf("FAIL %s\n", w); \
	} \
} while (0)

static int fault_at(struct wd24s6d_thrash *t, u32 *mapped, u32 off)
{
	struct wd24s6d_mapreq q;
	struct wd24s6d_mapact a;

	q.off = off;
	q.mapped_base = *mapped;
	q.mmap_len = WD24S6D_FRAME_BYTES;
	q.vma_len = WD24S6D_FRAME_BYTES;
	wd24s6d_plan_fault(t, &q, NULL, NULL, &a);
	if (!a.err)
		*mapped = a.base;
	return a.err;
}

/* wd24_fbtest paint_ok: 64 bytes at 0, last byte, 0xffff, 0x10000,
 * then read back offset 0 and the last byte.
 */
static int paint_ok_faults(struct wd24s6d_thrash *t)
{
	u32 mapped = ~0u;
	static const u32 off[] = {
		0u, 0x4afffu, 0xffffu, 0x10000u, 0u, 0x4afffu
	};
	unsigned i;

	for (i = 0; i < sizeof(off) / sizeof(off[0]); i++) {
		if (fault_at(t, &mapped, off[i]))
			return -1;
	}
	return 0;
}

static int ioctl_mode_before_copy(const char *src, const char *cmd)
{
	const char *p = strstr(src, cmd);
	const char *mode;
	const char *copy;

	if (!p)
		return 0;
	mode = strstr(p, "if (!s6d_13h)");
	copy = strstr(p, "copy_from_user(&");
	return mode && copy && mode < copy;
}

int main(void)
{
	struct wd24s6d_thrash t;
	u32 mapped = ~0u;
	u32 i;
	FILE *f;
	char src[256 * 1024];
	size_t n;
	const char *flip;
	const char *age;

	wd24s6d_thrash_init(&t, 32);
	T(paint_ok_faults(&t) == 0 && !t.latched,
	  "fbtest mmap write/readback does not latch");

	/* desktop_scan walks every bank, then paints forward. A later
	 * fbtest mapping must still accept the 0x10000 write.
	 */
	wd24s6d_thrash_init(&t, 32);
	mapped = ~0u;
	for (i = 0; i < WD24S6D_FRAME_BYTES; i += 65536u) {
		u32 last = i + 65536u;

		if (last > WD24S6D_FRAME_BYTES)
			last = WD24S6D_FRAME_BYTES;
		T(fault_at(&t, &mapped, i) == 0, "desktop bank start");
		T(fault_at(&t, &mapped, last - 1u) == 0, "desktop bank end");
	}
	wd24s6d_thrash_reset(&t);
	T(paint_ok_faults(&t) == 0 && !t.latched,
	  "reopen mapping accepts bank 0 then 0x10000");

	/* A latch left by the previous client must not survive the reset
	 * that a new mmap and a mapped close both do.
	 */
	wd24s6d_thrash_init(&t, 4);
	mapped = ~0u;
	T(fault_at(&t, &mapped, 0) == 0, "latch seed");
	for (i = 0; i < 8 && !t.latched; i++)
		fault_at(&t, &mapped, (i & 1u) ? 0u : 0x10000u);
	T(t.latched, "alternation latches");
	T(fault_at(&t, &mapped, 0x10000u) == -5, "latched fault is -EIO");
	wd24s6d_thrash_reset(&t);
	T(!t.latched && paint_ok_faults(&t) == 0,
	  "reset clears the latch before the next mapping");

	wd24s6d_thrash_init(&t, 32);
	mapped = ~0u;
	T(fault_at(&t, &mapped, 0) == 0, "alt start");
	for (i = 0; i < 40 && !t.latched; i++)
		fault_at(&t, &mapped, (i & 1u) ? 0u : 0x10000u);
	T(t.latched, "bound 32 still latches back-and-forth");

	f = fopen("../wd24adv_main.c", "r");
	T(f != NULL, "open main");
	if (f) {
		n = fread(src, 1, sizeof src - 1, f);
		fclose(f);
		src[n] = 0;
		T(strstr(src, ".fb_read\t= s6d_fb_read") != NULL,
		  "fb_read hook");
		T(strstr(src, ".fb_write\t= s6d_fb_write") != NULL,
		  "fb_write hook");
		T(strstr(src, "static ssize_t s6d_fb_read(") != NULL &&
		  strstr(src, "return -ENODEV;") != NULL,
		  "read stub returns -ENODEV");
		flip = strstr(src, "if (cmd == WD24S6D_IOC_FLIP)");
		age = strstr(src, "if (cmd == WD24S6D_IOC_PAGE_AGE)");
		T(ioctl_mode_before_copy(src, "if (cmd == WD24S6D_IOC_FLIP)"),
		  "FLIP checks 13h before copy_from_user");
		T(ioctl_mode_before_copy(src, "if (cmd == WD24S6D_IOC_PAGE_AGE)"),
		  "PAGE_AGE checks 13h before copy_from_user");
		T(flip && strstr(flip, "return -ENODEV;") < strstr(flip, "copy_from_user(&"),
		  "FLIP 640x480 is -ENODEV");
		T(age && strstr(age, "return -ENODEV;") < strstr(age, "copy_from_user(&"),
		  "PAGE_AGE 640x480 is -ENODEV");
		T(strstr(src, "wd24s6d_thrash_reset(&s6d_st->thrash);") != NULL,
		  "mapping resets thrash");
	}

	printf("test_fb_live_gaps: %d passed, %d failed\n", passes, fails);
	return fails ? 1 : 0;
}
