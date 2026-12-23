/* SPDX-License-Identifier: GPL-2.0 */
/* Host checks for the 13h / Paradise subset. No QEMU, no hardware. */
#include "wd90c24-model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail;

static void T(int cond, const char *msg)
{
	if (cond)
		return;
	fprintf(stderr, "FAIL %s\n", msg);
	fail++;
}

/* wd24adv_modes.c std_13h */
static const uint8_t STD_CR[25] = {
	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f,
	0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x9c, 0x8e, 0x8f, 0x28, 0x40, 0x96, 0xb9, 0xa3, 0xff
};

int main(void)
{
	uint8_t cr[256], ar[32], dac[256][3];
	uint8_t *vram;
	unsigned char rgb[WD90C24_PANEL_W * WD90C24_PANEL_H * 3];
	struct wd90c24_latch lat;
	struct wd90c24_timing t;
	unsigned i, addr;

	memset(cr, 0, sizeof(cr));
	memset(ar, 0, sizeof(ar));
	memset(dac, 0, sizeof(dac));
	memcpy(cr, STD_CR, 25);
	ar[0x10] = 0x41;
	wd90c24_latch_init(&lat);

	T(wd90c24_timing_ok(cr, 0x63, &t), "timing");
	T(t.hd == 800, "h dots");
	T(t.vl == 449, "v total");
	T(t.vd == 400, "v disp");
	T(wd90c24_field_millihz(cr, 0x63) == 70086u, "70.086 Hz");

	T(wd90c24_cpu_addr(0x10, 0) == 65536u, "PR0A page 1");
	T(wd90c24_cpu_addr(0x20, 4) == 131076u, "PR0A page 2");
	T(wd90c24_cpu_addr_split(0x08, 0x00, 0) == 0, "split low PR0B");
	T(wd90c24_cpu_addr_split(0x08, 0x00, 0x8000) == 65536u, "split high PR0A");
	T(wd90c24_start_byte(0x40, 0x00, 0x40) == 65536u, "CR0C page 1 dword");
	T(wd90c24_dac6_to8(0x3f) == 255, "dac full");
	T(wd90c24_dac6_to8(0xff) == 255, "dac keeps 6 bits");
	T(wd90c24_sr_index_mask(0x0f) == 0x07, "SR06 locked index");
	T(wd90c24_sr_index_mask(0x4f) == 0xff, "SR06 unlocked index");
	T(!wd90c24_sr06_unlocked(0x0f), "0F is locked");

	vram = calloc(1, WD90C24_VRAM_BYTES);
	T(vram != NULL, "vram");
	if (!vram)
		return 1;
	dac[1][0] = 63;
	memset(vram, 1, 64000);
	T(wd90c24_render_13h(vram, dac, cr, ar, &lat, 0, rgb) == 0, "render");
	T(rgb[(40 * 640 + 0) * 3] == 255 && rgb[(40 * 640 + 0) * 3 + 1] == 0,
	  "page 0 red at y=40");
	T(rgb[0] == 0 && rgb[1] == 0 && rgb[2] == 0, "top letterbox black");

	wd90c24_latch_arm(&lat, 0x40, 0x00);
	T(lat.owed == 1, "owed after arm");
	T(lat.cr0c == 0, "scanout still 0");
	/* simulate a 3DA poll through one rising edge */
	for (i = 0; i < 449u * 2u && lat.owed; i++) {
		unsigned long long dot = (unsigned long long)i * 800ull;
		int b3 = wd90c24_in_vsync(cr, 0x63, dot);

		wd90c24_latch_edge(&lat, b3);
	}
	T(lat.owed == 0 && lat.cr0c == 0x40, "latched 0x40");
	T(lat.latches == 1, "one latch");

	addr = wd90c24_start_byte(lat.cr0c, lat.cr0d, cr[0x14]);
	T(addr == 65536u, "page 1 start");
	memset(vram + 65536u, 2, 64000);
	dac[2][1] = 63;
	T(wd90c24_render_13h(vram, dac, cr, ar, &lat, 0, rgb) == 0, "page 1 render");
	T(rgb[(40 * 640 + 10) * 3 + 1] == 255, "page 1 green");

	T(wd90c24_render_13h(vram, dac, cr, ar, &lat, 1, rgb) == 0, "screen off");
	T(rgb[(40 * 640 + 10) * 3] == 0 && rgb[(40 * 640 + 10) * 3 + 1] == 0,
	  "SR01 bit 5 blanks");

	/* std_640x480x8 CRTC (wd24adv_modes.c). */
	{
		static const uint8_t CR480[25] = {
			0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0x0b, 0x3e,
			0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
			0xea, 0x8c, 0xdf, 0x50, 0x40, 0xe7, 0x04, 0xe3, 0xff
		};
		uint8_t cr480[256];

		memset(cr480, 0, sizeof(cr480));
		memcpy(cr480, CR480, 25);
		T(wd90c24_is_packed8(cr480), "packed8 detect");
		T(!wd90c24_is_packed8(cr), "13h is not packed8");
		wd90c24_latch_init(&lat);
		memset(vram, 0, WD90C24_VRAM_BYTES);
		vram[0] = 1;
		vram[640 * 479 + 639] = 2;
		T(wd90c24_render_packed8(vram, dac, cr480, &lat, 0, rgb) == 0,
		  "packed8 render");
		T(rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0, "packed8 (0,0)");
		T(rgb[(479 * 640 + 639) * 3 + 1] == 255, "packed8 last green");
		T(wd90c24_render_packed8(vram, dac, cr480, &lat, 1, rgb) == 0,
		  "packed8 blank");
		T(rgb[0] == 0 && rgb[1] == 0, "packed8 SR01 blanks");
	}

	free(vram);
	if (fail) {
		fprintf(stderr, "test_model: %d failed\n", fail);
		return 1;
	}
	printf("test_model: ok field_millihz=70086 latches=1\n");
	return 0;
}
