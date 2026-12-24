/* SPDX-License-Identifier: GPL-2.0 */
#include "wd24.h"

#include "../../modules/wd24adv/wd24adv_ioctl.h"

#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>

#define WD24_HIST 8

struct wd24_hist {
	struct wd24_damage r[8];
	uint32_t n;
	int full;
};

struct wd24 {
	int fd;
	uint8_t *map;
	int age_ok;
	uint32_t age;
	struct wd24_hist hist[WD24_HIST];
	uint32_t hist_n;
};

static void copy_rect(uint8_t *dst, const uint8_t *src, const struct wd24_damage *r)
{
	uint32_t x0 = r->x, y0 = r->y, x1, y1, y, x;

	if (x0 >= WD24_WIDTH || y0 >= WD24_HEIGHT)
		return;
	x1 = x0 + r->w;
	y1 = y0 + r->h;
	if (x1 > WD24_WIDTH)
		x1 = WD24_WIDTH;
	if (y1 > WD24_HEIGHT)
		y1 = WD24_HEIGHT;
	for (y = y0; y < y1; y++) {
		uint32_t off = y * WD24_WIDTH;

		for (x = x0; x < x1; x++)
			dst[off + x] = src[off + x];
	}
}

int wd24_attach(struct wd24 **out, int fd, uint8_t *map)
{
	struct wd24 *d;
	struct wd24_page_age ag;

	if (!out || fd < 0 || !map)
		return -1;
	d = calloc(1, sizeof(*d));
	if (!d)
		return -1;
	d->fd = fd;
	d->map = map;
	memset(&ag, 0, sizeof(ag));
	ag.page = 0xffffffffu;
	d->age_ok = ioctl(fd, WD24S6D_IOC_PAGE_AGE, &ag) == 0;
	*out = d;
	return 0;
}

void wd24_detach(struct wd24 *d)
{
	free(d);
}

int wd24_age_supported(const struct wd24 *d)
{
	return d && d->age_ok;
}

static void union_hist(struct wd24 *d, uint32_t age, struct wd24_damage *out,
		       uint32_t *n, int *full)
{
	uint32_t i, k, take;

	*n = 0;
	*full = 0;
	if (!age)
		return;
	take = age;
	if (take > d->hist_n)
		take = d->hist_n;
	for (i = 0; i < take; i++) {
		uint32_t slot = (d->hist_n - 1u - i) % WD24_HIST;
		struct wd24_hist *h = &d->hist[slot];

		if (h->full) {
			*full = 1;
			*n = 0;
			return;
		}
		for (k = 0; k < h->n && *n < 32; k++)
			out[(*n)++] = h->r[k];
	}
}

uint8_t *wd24_begin_frame(struct wd24 *d, uint32_t *age)
{
	struct wd24_page_age ag;
	struct wd24_damage rects[32];
	uint32_t n = 0;
	int full = 0;

	if (!d)
		return NULL;
	d->age = 0;
	if (d->age_ok) {
		memset(&ag, 0, sizeof(ag));
		ag.page = 0xffffffffu;
		if (ioctl(d->fd, WD24S6D_IOC_PAGE_AGE, &ag) == 0)
			d->age = ag.age;
		else
			d->age_ok = 0;
	}
	if (age)
		*age = d->age;
	/* age 0: caller draws the full frame. age N: the last N presents
	 * happened on other pages, so those damage lists are copied from
	 * the front page before the caller draws this frame.
	 */
	if (d->age >= 1) {
		union_hist(d, d->age, rects, &n, &full);
		if (full || n == 0) {
			struct wd24s6d_preserve pr;

			memset(&pr, 0, sizeof(pr));
			pr.flags = WD24_FLIP_FLAG_PRESERVE;
			if (ioctl(d->fd, WD24S6D_IOC_PRESERVE, &pr) != 0)
				d->age = 0;
		} else {
			struct wd24s6d_preserve pr;

			memset(&pr, 0, sizeof(pr));
			pr.flags = WD24_FLIP_FLAG_PRESERVE;
			pr.count = n;
			pr.rects = (uint64_t)(uintptr_t)rects;
			if (ioctl(d->fd, WD24S6D_IOC_PRESERVE, &pr) != 0)
				d->age = 0;
		}
		if (age)
			*age = d->age;
	}
	return d->map;
}

int wd24_end_frame(struct wd24 *d, const struct wd24_damage *damage,
		   uint32_t count)
{
	struct wd24s6d_flip fr;
	struct wd24_hist *h;
	uint32_t i;

	if (!d)
		return -1;
	h = &d->hist[d->hist_n % WD24_HIST];
	h->n = 0;
	h->full = 0;
	if (!count || !damage || d->age == 0 || !d->age_ok) {
		h->full = 1;
	} else {
		if (count > 8)
			count = 8;
		for (i = 0; i < count; i++)
			h->r[i] = damage[i];
		h->n = count;
	}
	d->hist_n++;
	memset(&fr, 0, sizeof(fr));
	return ioctl(d->fd, WD24S6D_IOC_FLIP, &fr) == 0 ? 0 : -1;
}

/* Host tests link this file with a fake ioctl. The copy helper is
 * exported for that test only through the header below. */
void wd24_test_copy_rect(uint8_t *dst, const uint8_t *src,
			 const struct wd24_damage *r)
{
	copy_rect(dst, src, r);
}
