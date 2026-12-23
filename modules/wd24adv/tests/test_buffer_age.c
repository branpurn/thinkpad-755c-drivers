/* SPDX-License-Identifier: GPL-2.0 */
#include <stdio.h>
#include <string.h>
#include "../wd24adv_age.h"
#include "../wd24adv_flip.h"

static int fails, passes;
#define T(c, w) do { if (c) passes++; else { fails++; printf("FAIL %s\n", w); } } while (0)
#define WD24_FRAME_BYTES 64000

/* Three pages. A partial update paints only the new box unless the
 * library rule is applied: age 0 draws all, age N redraws the last N
 * damage lists. The shown page must match a full redraw. */
static void simulate(unsigned pages, int *bad_partial, int *bad_age)
{
	unsigned char page[3][WD24_FRAME_BYTES];
	unsigned char ref[WD24_FRAME_BYTES];
	unsigned char seen[3];
	unsigned frame = 0, cpu = 0, show = 0;
	unsigned f, i, x;

	memset(page, 0, sizeof(page));
	memset(ref, 7, sizeof(ref));
	memset(seen, 0, sizeof(seen));
	*bad_partial = 0;
	*bad_age = 0;
	for (f = 0; f < 12; f++) {
		unsigned age = seen[cpu] ? frame - seen[cpu] : 0;
		unsigned box = 8u + f * 3u;

		if (age == 0) {
			memcpy(page[cpu], ref, WD24_FRAME_BYTES);
		} else {
			for (i = 0; i < 320; i++)
				page[cpu][40 * 320 + i] = page[show][40 * 320 + i];
		}
		/* One moving box. The previous box position returns to the background. */
		if (f) {
			unsigned prev = 8u + (f - 1u) * 3u;

			for (i = 0; i < 6; i++) {
				ref[40 * 320 + prev + i] = 7;
				page[cpu][40 * 320 + prev + i] = 7;
			}
		}
		for (i = 0; i < 6; i++) {
			ref[40 * 320 + box + i] = 15;
			page[cpu][40 * 320 + box + i] = 15;
		}
		for (x = 0; x < 320; x++) {
			ref[180 * 320 + x] = 4;
			if (age == 0)
				page[cpu][180 * 320 + x] = 4;
		}
		show = cpu;
		frame++;
		seen[show] = (unsigned char)frame;
		cpu = (cpu + 1u) % pages;
		if (memcmp(page[show], ref, WD24_FRAME_BYTES))
			(*bad_age)++;
	}
	/* Same motion without repair must leave a stale box once a page returns. */
	memset(page, 0, sizeof(page));
	memset(ref, 7, sizeof(ref));
	cpu = 0;
	show = 0;
	for (f = 0; f < 12; f++) {
		unsigned box = 8u + f * 3u;

		if (f) {
			unsigned prev = 8u + (f - 1u) * 3u;

			for (i = 0; i < 6; i++)
				ref[40 * 320 + prev + i] = 7;
		}
		for (i = 0; i < 6; i++) {
			ref[40 * 320 + box + i] = 15;
			page[cpu][40 * 320 + box + i] = 15;
		}
		show = cpu;
		cpu = (cpu + 1u) % pages;
		if (memcmp(page[show], ref, WD24_FRAME_BYTES))
			(*bad_partial)++;
	}
}

int main(void)
{
	struct wd24_age a;
	struct wd24_flip_step s;
	int stale2 = 0, stale3 = 0, bad2 = 0, bad3 = 0;

	wd24_age_reset(&a);
	T(wd24_age_of(&a, 0) == 0 && wd24_age_of(&a, 1) == 0 &&
	  wd24_age_of(&a, 2) == 0, "reset age is 0");
	wd24_flip_step(0, &s);
	wd24_age_present(&a, s.show, s.cpu);
	T(s.show == 0 && s.cpu == 1, "first present shows page 0");
	T(wd24_age_of(&a, 1) == 0, "untouched back page stays 0");
	T(wd24_age_of(&a, 0) == 0, "page just shown is the current frame");
	wd24_flip_step(s.cpu, &s);
	wd24_age_present(&a, s.show, s.cpu);
	wd24_flip_step(s.cpu, &s);
	wd24_age_present(&a, s.show, s.cpu);
	T(a.frame == 3 && a.cpu == 0, "third present returns to page 0");
	T(wd24_age_of(&a, 0) == 2, "page 0 is two presents old");
	T(wd24_age_of(&a, 2) == 0, "page just shown has age 0 until the next frame");
	T(wd24_age_page_of_byte(0) == 0 && wd24_age_page_of_byte(65536) == 1 &&
	  wd24_age_page_of_byte(131072) == 2 &&
	  wd24_age_page_of_byte(320) == 3, "page bases");
	wd24_age_pan(&a, 0);
	T(wd24_age_of(&a, 0) == 0 && a.show == 0, "pan onto page 0 stamps it");

	simulate(2, &stale2, &bad2);
	simulate(3, &stale3, &bad3);
	T(stale2 > 0 && stale3 > 0, "partial update without repair goes stale");
	T(bad2 == 0, "2-page age repair matches the full frame");
	T(bad3 == 0, "3-page age repair matches the full frame");

	printf("test_buffer_age: %d passed, %d failed\n", passes, fails);
	return fails ? 1 : 0;
}
