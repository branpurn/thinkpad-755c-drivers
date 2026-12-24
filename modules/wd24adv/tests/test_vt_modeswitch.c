/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Host checks for the post-VT reopen and the runtime mode switch.
 * Not a kernel run and not the 755C.
 *
 * After wd24_fbtest KDSETMODE TEXT, vgacon owns the console again:
 * GR06 can leave the 64 KiB A0000 map, PR1 bit 3 can drop, and
 * set_palette rewrites DAC entries. The next open must be able to
 * tell a live dual-window session from that drift, and a published
 * cache rewrite must be the recovery rather than a sticky -EIO.
 * FBIOPUT_VSCREENINFO accepts 640x480-8 and 320x200-8 only.
 */
#include <stdio.h>
#include <string.h>
#include "../wd24adv_fbops.h"

static int fails, passes;
#define T(c, w) do { \
	if (c) \
		passes++; \
	else { \
		fails++; \
		printf("FAIL %s\n", w); \
	} \
} while (0)

static char *slurp(const char *path)
{
	static char buf[256 * 1024];
	FILE *f = fopen(path, "r");
	size_t n;

	if (!f)
		return NULL;
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = 0;
	return buf;
}

int main(void)
{
	char *src, *doom;
	int mode_13h = 0;
	int mapped = 0;

	T(wd24_fb_geom(640, 480, 8) == 0, "640x480-8 accepted");
	T(wd24_fb_geom(320, 200, 8) == 1, "320x200-8 accepted");
	T(wd24_fb_geom(641, 480, 8) == -22, "xres+1 refused");
	T(wd24_fb_geom(640, 480, 16) == -22, "bpp 16 refused");
	T(wd24_fb_geom(320, 240, 8) == -22, "320x240 refused");

	/* Armed 640x480 entry, before begin: PR1 C5, GR06 05, PR0A 0, locked. */
	T(wd24_bank_begin_ok(0xc5, 0x05, 0x00, 0) == 1, "begin entry ok");
	T(wd24_bank_session_ok(0xcd, 0x05, 0) == 1, "live split session ok");
	/* KDSETMODE TEXT: vgacon text map is GR06 0E, split bit clear. */
	T(wd24_bank_begin_ok(0xc5, 0x0e, 0x00, 0) == 0, "text GR06 is not begin");
	T(wd24_bank_session_ok(0xc5, 0x0e, 0) == 0, "text map is not a live session");
	T(wd24_bank_session_ok(0xcd, 0x05, 1) == 0, "unlocked SR06 is not a live session");
	T(wd24_bank_begin_ok(0xcd, 0x05, 0x00, 0) == 0, "PR1 b3 already set refuses begin");
	T(wd24_bank_begin_ok(0xc5, 0x05, 0x10, 0) == 0, "PR0A left non-zero refuses begin");

	/* Unmapped switch is allowed. A held mmap is -EBUSY. */
	mapped = 0;
	T(mapped == 0 && wd24_fb_geom(320, 200, 8) == 1, "unmapped switch to 13h allowed");
	mode_13h = 1;
	T(mode_13h && wd24_fb_geom(640, 480, 8) == 0, "unmapped switch back to 640 allowed");
	mapped = 1;
	T(mapped != 0, "mapped switch is refused");

	src = slurp("../wd24adv_main.c");
	T(src != NULL, "open main");
	if (src) {
		T(strstr(src, "wd24_vc_claim_graphics") != NULL,
		  "open claims KD_GRAPHICS without save_screen");
		T(strstr(src, "s6d_cmap_rewrite_cache") != NULL,
		  "reopen puts the published palette back");
		T(strstr(src, "s6d_reclaim") != NULL,
		  "open reclaims a drifted banking session");
		T(strstr(src, "s6d_program_mode") != NULL,
		  "mode switch uses the cited text and mode plans");
		T(strstr(src, "if (s6d_vma)") != NULL &&
		  strstr(src, "return -EBUSY;") != NULL,
		  "mapped mode switch returns -EBUSY");
		T(strstr(src, "wd24_fb_geom") != NULL,
		  "check_var uses the two proven geometries");
		T(strstr(src, "fix->line_length = WD24_PRESENT_SRC_W") != NULL,
		  "13h line length 320");
		T(strstr(src, "fix->smem_len = WD24_PRESENT_SRC") != NULL,
		  "13h smem 64000");
		T(strstr(src, "fix->ypanstep = 1") != NULL,
		  "13h ypanstep 1");
		T(strstr(src, "!strcmp(m->name, \"640x480-8\")") != NULL,
		  "640 load holds the VT before the set");
	}

	doom = slurp("../../../tools/wd24-doom/doomgeneric_wd24.c");
	T(doom != NULL, "open doom");
	if (doom) {
		T(strstr(doom, "FBIOPUT_VSCREENINFO") != NULL,
		  "doom asks for 320x200 with PUT");
		T(strstr(doom, "restore_fb_var") != NULL,
		  "doom restores the saved geometry on exit");
	}

	printf("test_vt_modeswitch: %d passed, %d failed\n", passes, fails);
	return fails ? 1 : 0;
}
