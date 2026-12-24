/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Moving boxes plus a static panel. WD24_PARTIAL_FAKE=1 runs the same
 * drawing against three host pages and writes a PPM. A real run opens
 * /dev/fb0. WD24_PARTIAL_PAGES=2 or 3 selects the host rotation.
 */
#include "wd24.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

static void panel(uint8_t *dst)
{
	unsigned x, y;

	for (y = 168; y < 200; y++)
		for (x = 0; x < 320; x++)
			dst[y * 320 + x] = 4;
}

static void box(uint8_t *dst, unsigned x0, uint8_t ink)
{
	unsigned x, y;

	for (y = 40; y < 56; y++)
		for (x = x0; x < x0 + 16 && x < 320; x++)
			dst[y * 320 + x] = ink;
}

static void reference(uint8_t *dst, unsigned frame)
{
	memset(dst, 1, WD24_FRAME);
	panel(dst);
	box(dst, 8u + frame * 3u, 15);
}

static void paint(uint8_t *dst, unsigned frame)
{
	if (frame) {
		unsigned prev = 8u + (frame - 1u) * 3u;
		unsigned x, y;

		for (y = 40; y < 56; y++)
			for (x = prev; x < prev + 16 && x < 320; x++)
				dst[y * 320 + x] = 1;
	}
	box(dst, 8u + frame * 3u, 15);
	panel(dst);
}

static int ppm(const char *path, const uint8_t *idx)
{
	FILE *f = fopen(path, "wb");
	unsigned i;

	if (!f)
		return -1;
	fprintf(f, "P6\n320 200\n255\n");
	for (i = 0; i < WD24_FRAME; i++) {
		unsigned char rgb[3];

		rgb[0] = idx[i] == 15 ? 220 : idx[i] == 4 ? 40 : 20;
		rgb[1] = idx[i] == 15 ? 220 : idx[i] == 4 ? 80 : 20;
		rgb[2] = idx[i] == 4 ? 160 : 20;
		if (fwrite(rgb, 1, 3, f) != 3) {
			fclose(f);
			return -1;
		}
	}
	fclose(f);
	return 0;
}

static int fake_run(unsigned pages, const char *ppm_path)
{
	uint8_t page[3][WD24_FRAME];
	uint8_t ref[WD24_FRAME];
	uint8_t seen[3];
	unsigned frame = 0, cpu = 0, show = 0, f, bad = 0;

	memset(page, 0, sizeof(page));
	memset(seen, 0, sizeof(seen));
	for (f = 0; f < 16; f++) {
		unsigned age = seen[cpu] ? frame - seen[cpu] : 0;
		struct wd24_damage dmg[2];

		reference(ref, f);
		if (age == 0) {
			memcpy(page[cpu], ref, WD24_FRAME);
		} else {
			unsigned x, y;

			/* The moving box stays inside rows 40..55. Copy that
			 * band from the front page, then draw this frame.
			 */
			for (y = 40; y < 56; y++)
				for (x = 0; x < 320; x++)
					page[cpu][y * 320 + x] =
						page[show][y * 320 + x];
			paint(page[cpu], f);
		}
		dmg[0].x = 8u + f * 3u;
		dmg[0].y = 40;
		dmg[0].w = 16;
		dmg[0].h = 16;
		dmg[1].x = 0;
		dmg[1].y = 168;
		dmg[1].w = 320;
		dmg[1].h = 32;
		(void)dmg;
		if (memcmp(page[cpu], ref, WD24_FRAME))
			bad++;
		frame++;
		seen[cpu] = (uint8_t)frame;
		if (ppm_path && f == 15)
			ppm(ppm_path, page[cpu]);
		show = cpu;
		cpu = (cpu + 1u) % pages;
	}
	printf("PARTIAL fake pages=%u frames=16 stale=%u\n", pages, bad);
	return bad ? 1 : 0;
}

static int device_run(unsigned frames)
{
	int fd = open("/dev/fb0", O_RDWR);
	uint8_t *map;
	struct wd24 *d = NULL;
	unsigned f, bad = 0, last_age = 0;
	uint8_t ref[WD24_FRAME];
	struct wd24_damage dmg[3];

	if (fd < 0)
		return 1;
	map = mmap(NULL, 65536, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (map == MAP_FAILED) {
		close(fd);
		return 1;
	}
	if (wd24_attach(&d, fd, map)) {
		munmap(map, 65536);
		close(fd);
		return 1;
	}
	for (f = 0; f < frames; f++) {
		uint32_t age = 0;
		uint8_t *back = wd24_begin_frame(d, &age);
		if (!back)
			break;
		reference(ref, f);
		if (age == 0)
			memcpy(back, ref, WD24_FRAME);
		else
			paint(back, f);
		dmg[0] = (struct wd24_damage){ 8u + f * 3u, 40, 16, 16 };
		dmg[1] = (struct wd24_damage){ 0, 168, 320, 32 };
		if (f)
			dmg[2] = (struct wd24_damage){ 8u + (f - 1u) * 3u, 40, 16, 16 };
		if (memcmp(back, ref, WD24_FRAME))
			bad++;
		if (wd24_end_frame(d, dmg, age == 0 ? 0 : (f ? 3u : 2u)))
			break;
		last_age = age;
	}
	printf("PARTIAL device frames=%u stale=%u age=%u supported=%d\n", f, bad,
	       last_age, wd24_age_supported(d));
	wd24_detach(d);
	munmap(map, 65536);
	close(fd);
	return bad || f != frames ? 1 : 0;
}

int main(int argc, char **argv)
{
	const char *fake = getenv("WD24_PARTIAL_FAKE");
	const char *pages_s = getenv("WD24_PARTIAL_PAGES");
	const char *ppm_path = getenv("WD24_PARTIAL_PPM");
	unsigned pages = pages_s && pages_s[0] == '2' ? 2u : 3u;

	(void)argc;
	(void)argv;
	if (fake && fake[0] == '1')
		return fake_run(pages, ppm_path);
	return device_run(16);
}
