/* SPDX-License-Identifier: GPL-2.0 */
#include "wd90c24-model.h"

#include <string.h>

int wd90c24_timing_ok(const uint8_t cr[256], uint8_t misc,
		      struct wd90c24_timing *t)
{
	unsigned cr7, hchars, vtotal, vde, vre, vend;

	if (!cr || !t)
		return 0;
	/* IBM VGA misc bits 3:2: 00 = 25.175 MHz, 01 = 28.322 MHz.
	 * Text BIOS uses 0x67 (28.322). Mode 13h uses 0x63 (25.175).
	 * Line-based vsync does not need the Hertz value. */
	if (((misc >> 2) & 0x03) > 1)
		return 0;
	hchars = (unsigned)cr[0x00] + 5u;
	if (hchars < 2 || hchars > 256)
		return 0;
	cr7 = cr[0x07];
	vtotal = (unsigned)cr[0x06] + ((cr7 & 0x01) << 8) +
		 ((cr7 & 0x20) << 4) + 2u;
	vde = (unsigned)cr[0x12] + ((cr7 & 0x02) << 7) +
	      ((cr7 & 0x40) << 3);
	vre = (unsigned)cr[0x10] + ((cr7 & 0x04) << 6) +
	      ((cr7 & 0x80) << 2);
	vend = cr[0x11] & 0x0f;
	if (vtotal < 2 || vtotal > 2048 || vde >= vtotal || vre >= vtotal)
		return 0;
	t->hd = hchars * 8u;
	t->vl = vtotal;
	t->vd = vde + 1u;
	t->vs = vre;
	if (vend > (vre & 0x0f))
		t->vw = vend - (vre & 0x0f);
	else
		t->vw = 16u - (vre & 0x0f) + vend;
	if (t->vs + t->vw > t->vl || t->vw == 0)
		return 0;
	return 1;
}

unsigned wd90c24_field_millihz(const uint8_t cr[256], uint8_t misc)
{
	struct wd90c24_timing t;
	unsigned long long den;

	if (!wd90c24_timing_ok(cr, misc, &t))
		return 0;
	den = (unsigned long long)t.hd * t.vl;
	if (!den)
		return 0;
	{
		unsigned long long clk = WD90C24_CLOCK_25;

		if (((misc >> 2) & 0x03) == 1)
			clk = 28322000ull;
		return (unsigned)((clk * 1000ull) / den);
	}
}

int wd90c24_in_vsync(const uint8_t cr[256], uint8_t misc, unsigned long long dot)
{
	struct wd90c24_timing t;
	unsigned line, span;

	if (!wd90c24_timing_ok(cr, misc, &t))
		return 0;
	span = t.hd * t.vl;
	if (!span)
		return 0;
	line = (unsigned)(dot % span) / t.hd;
	return line >= t.vs && line < t.vs + t.vw;
}

int wd90c24_in_active(const uint8_t cr[256], uint8_t misc, unsigned long long dot)
{
	struct wd90c24_timing t;
	unsigned line, col, span;

	if (!wd90c24_timing_ok(cr, misc, &t))
		return 0;
	span = t.hd * t.vl;
	if (!span)
		return 0;
	line = (unsigned)(dot % span) / t.hd;
	col = (unsigned)(dot % span) % t.hd;
	return line < t.vd && col < ((unsigned)cr[0x01] + 1u) * 8u;
}

void wd90c24_latch_init(struct wd90c24_latch *l)
{
	if (!l)
		return;
	memset(l, 0, sizeof(*l));
	l->last_b3 = -1;
}

void wd90c24_latch_arm(struct wd90c24_latch *l, uint8_t cr0c, uint8_t cr0d)
{
	if (!l)
		return;
	l->pending_c = cr0c;
	l->pending_d = cr0d;
	l->owed = 1;
}

int wd90c24_latch_edge(struct wd90c24_latch *l, int b3)
{
	int did = 0;

	if (!l)
		return 0;
	if (l->last_b3 == 0 && b3 && l->owed) {
		l->cr0c = l->pending_c;
		l->cr0d = l->pending_d;
		l->owed = 0;
		l->latches++;
		did = 1;
	}
	l->last_b3 = b3;
	return did;
}

unsigned wd90c24_cpu_addr(uint8_t pr0a, unsigned off)
{
	return ((unsigned)(pr0a & 0x7f) << 12) + (off & 0xffffu);
}

unsigned wd90c24_cpu_addr_split(uint8_t pr0a, uint8_t pr0b, unsigned off)
{
	off &= 0xffffu;
	if (off & 0x8000u)
		return wd90c24_cpu_addr(pr0a, off);
	return wd90c24_cpu_addr(pr0b, off);
}

unsigned wd90c24_start_byte(uint8_t lat_c, uint8_t lat_d, uint8_t cr14)
{
	unsigned unit = ((unsigned)lat_c << 8) | lat_d;

	if (cr14 & 0x40)
		return unit << 2;
	return unit << 1;
}

unsigned char wd90c24_dac6_to8(unsigned char v)
{
	return (unsigned char)(((unsigned)(v & 0x3f) * 255u) / 63u);
}

int wd90c24_render_13h(const uint8_t *vram, const uint8_t dac[256][3],
		       const uint8_t cr[256], const uint8_t ar[32],
		       const struct wd90c24_latch *lat, int sr01_screen_off,
		       unsigned char *rgb)
{
	unsigned rows, rep, pitch, base, y0, row, sub, col, x, y, idx;
	unsigned char r, g, b;

	if (!vram || !dac || !cr || !ar || !lat || !rgb)
		return -1;
	memset(rgb, 0, WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
	if (sr01_screen_off)
		return 0;
	if (!(cr[0x14] & 0x40) || cr[0x13] != 0x28)
		return -1;
	rep = (cr[0x09] & 0x1f) + 1u;
	rows = 200;
	if (rows * rep > WD90C24_PANEL_H)
		return -1;
	if (!(ar[0x10] & 0x40))
		return -1;
	pitch = 320;
	base = wd90c24_start_byte(lat->cr0c, lat->cr0d, cr[0x14]);
	y0 = (WD90C24_PANEL_H - rows * rep) / 2u;
	for (row = 0; row < rows; row++) {
		for (sub = 0; sub < rep; sub++) {
			y = y0 + row * rep + sub;
			for (col = 0; col < pitch; col++) {
				unsigned addr = base + row * pitch + col;

				if (addr >= WD90C24_VRAM_BYTES)
					return -1;
				idx = vram[addr];
				r = wd90c24_dac6_to8(dac[idx][0]);
				g = wd90c24_dac6_to8(dac[idx][1]);
				b = wd90c24_dac6_to8(dac[idx][2]);
				for (x = 0; x < 2u; x++) {
					unsigned o = (y * WD90C24_PANEL_W +
						      col * 2u + x) * 3u;

					rgb[o] = r;
					rgb[o + 1] = g;
					rgb[o + 2] = b;
				}
			}
		}
	}
	return 0;
}

int wd90c24_is_packed8(const uint8_t cr[256])
{
	if (!cr)
		return 0;
	/* std_640x480x8: CR13=50h (640-byte pitch as CR13<<3),
	 * CR14 bit 6 dword, CR09 max-scan 0 (one scanline per row). */
	return (cr[0x14] & 0x40) && cr[0x13] == 0x50 &&
	       (cr[0x09] & 0x1f) == 0;
}

int wd90c24_render_packed8(const uint8_t *vram, const uint8_t dac[256][3],
			   const uint8_t cr[256],
			   const struct wd90c24_latch *lat, int sr01_screen_off,
			   unsigned char *rgb)
{
	unsigned pitch, base, row, col, idx, y;
	unsigned char r, g, b;

	if (!vram || !dac || !cr || !lat || !rgb)
		return -1;
	memset(rgb, 0, WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
	if (sr01_screen_off)
		return 0;
	if (!wd90c24_is_packed8(cr))
		return -1;
	pitch = (unsigned)cr[0x13] << 3;
	if (pitch != WD90C24_PANEL_W)
		return -1;
	base = wd90c24_start_byte(lat->cr0c, lat->cr0d, cr[0x14]);
	for (row = 0; row < WD90C24_PANEL_H; row++) {
		y = row;
		for (col = 0; col < pitch; col++) {
			unsigned addr = base + row * pitch + col;
			unsigned o;

			if (addr >= WD90C24_VRAM_BYTES)
				return -1;
			idx = vram[addr];
			r = wd90c24_dac6_to8(dac[idx][0]);
			g = wd90c24_dac6_to8(dac[idx][1]);
			b = wd90c24_dac6_to8(dac[idx][2]);
			o = (y * WD90C24_PANEL_W + col) * 3u;
			rgb[o] = r;
			rgb[o + 1] = g;
			rgb[o + 2] = b;
		}
	}
	return 0;
}

int wd90c24_sr06_unlocked(uint8_t sr06)
{
	return (sr06 & 0x58) == 0x48;
}

uint8_t wd90c24_sr_index_mask(uint8_t sr06)
{
	return wd90c24_sr06_unlocked(sr06) ? 0xff : 0x07;
}
