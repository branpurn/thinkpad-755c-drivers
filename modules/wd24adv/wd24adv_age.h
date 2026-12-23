/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Per-page buffer age for the 320x200-8 session.
 *
 * age 0 means the page has not been presented since the mode set, so
 * its contents are undefined. Otherwise age is the number of completed
 * presents since that page was last shown. A page shown on the previous
 * present has age 1. The contract is in docs/buffer-age.md.
 */
#ifndef WD24ADV_AGE_H
#define WD24ADV_AGE_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdint.h>
typedef uint32_t u32;
#endif

#define WD24_AGE_PAGES 3u

struct wd24_age {
	u32 frame;
	u32 seen[WD24_AGE_PAGES];
	u32 cpu;
	u32 show;
};

static inline void wd24_age_reset(struct wd24_age *a)
{
	unsigned int i;

	if (!a)
		return;
	a->frame = 0;
	a->cpu = 0;
	a->show = 0;
	for (i = 0; i < WD24_AGE_PAGES; i++)
		a->seen[i] = 0;
}

static inline u32 wd24_age_of(const struct wd24_age *a, u32 page)
{
	if (!a || page >= WD24_AGE_PAGES || !a->seen[page])
		return 0;
	/* EGL age: 1 means this page was the previous present. A 3-page
	 * ring returns the page shown three presents ago with age 3.
	 */
	return a->frame - a->seen[page] + 1u;
}

/* A present showed `show` and left the CPU window on `cpu`. */
static inline void wd24_age_present(struct wd24_age *a, u32 show, u32 cpu)
{
	if (!a || show >= WD24_AGE_PAGES || cpu >= WD24_AGE_PAGES)
		return;
	a->frame++;
	a->seen[show] = a->frame;
	a->show = show;
	a->cpu = cpu;
}

/* FBIOPAN_DISPLAY landed on a page start. The CPU window does not move. */
static inline void wd24_age_pan(struct wd24_age *a, u32 show)
{
	if (!a || show >= WD24_AGE_PAGES)
		return;
	a->frame++;
	a->seen[show] = a->frame;
	a->show = show;
}

/* Page index for a CRTC start byte, or WD24_AGE_PAGES if it is not a page. */
static inline u32 wd24_age_page_of_byte(u32 byte)
{
	if (byte == 0)
		return 0;
	if (byte == 65536u)
		return 1;
	if (byte == 131072u)
		return 2;
	return WD24_AGE_PAGES;
}

#endif
