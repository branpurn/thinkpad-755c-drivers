/* SPDX-License-Identifier: GPL-2.0 */
/* Emit three 13h fields from the cited host model. */
#include "wd90c24-model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const unsigned char STD_CR[25] = {
	0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f,
	0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x9c, 0x8e, 0x8f, 0x28, 0x40, 0x96, 0xb9, 0xa3, 0xff
};

int main(int argc, char **argv)
{
	uint8_t cr[256], ar[32], dac[256][3];
	unsigned char *vram, *rgb;
	struct wd90c24_latch lat;
	const char *dir = argc > 1 ? argv[1] : ".";
	int n;
	unsigned i;

	memset(cr, 0, sizeof(cr));
	memset(ar, 0, sizeof(ar));
	memset(dac, 0, sizeof(dac));
	memcpy(cr, STD_CR, 25);
	ar[0x10] = 0x41;
	wd90c24_latch_init(&lat);
	vram = calloc(1, WD90C24_VRAM_BYTES);
	rgb = malloc(WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
	if (!vram || !rgb)
		return 1;
	dac[1][0] = 63;
	dac[2][1] = 63;
	dac[4][2] = 63;
	memset(vram, 1, 64000);
	memset(vram + 65536u, 2, 64000);
	memset(vram + 131072u, 4, 64000);
	for (n = 0; n < 3; n++) {
		char path[512];
		FILE *fp;
		const unsigned char cr0c[3] = { 0x00, 0x40, 0x80 };

		wd90c24_latch_arm(&lat, cr0c[n], 0);
		for (i = 0; i < 900 && lat.owed; i++) {
			unsigned long long dot = (unsigned long long)i * 800ull;

			wd90c24_latch_edge(&lat, wd90c24_in_vsync(cr, 0x63, dot));
		}
		if (wd90c24_render_13h(vram, dac, cr, ar, &lat, 0, rgb))
			return 1;
		snprintf(path, sizeof(path), "%s/f%05d.ppm", dir, n);
		fp = fopen(path, "wb");
		if (!fp)
			return 1;
		fprintf(fp, "P6\n%u %u\n255\n", WD90C24_PANEL_W, WD90C24_PANEL_H);
		fwrite(rgb, 1, WD90C24_PANEL_W * WD90C24_PANEL_H * 3u, fp);
		fclose(fp);
	}
	return 0;
}
