/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Userspace 13h frame helper. begin_frame returns the back-page pointer
 * and the buffer age. end_frame records the damage drawn this frame and
 * presents. When age is greater than 1, begin_frame first copies the
 * union of the last `age` damage lists from the front page onto the
 * back page. age 0 means the back page is undefined and the caller
 * draws the full frame. If the driver has no age ioctl, every frame is
 * age 0 and the caller draws the full frame.
 */
#ifndef WD24_H
#define WD24_H

#include <stdint.h>

#define WD24_WIDTH 320
#define WD24_HEIGHT 200
#define WD24_FRAME (WD24_WIDTH * WD24_HEIGHT)

struct wd24_damage {
	uint32_t x, y, w, h;
};

struct wd24;

/* fd is an open /dev/fb0 already in 320x200-8. map is the 64 KiB window. */
int wd24_attach(struct wd24 **out, int fd, uint8_t *map);
void wd24_detach(struct wd24 *d);

/* Repair the back page when age > 1, then return it. age is 0 when the
 * page contents are undefined. */
uint8_t *wd24_begin_frame(struct wd24 *d, uint32_t *age);

/* Record damage and flip. count 0 means the full frame was drawn. */
int wd24_end_frame(struct wd24 *d, const struct wd24_damage *damage,
		   uint32_t count);

int wd24_age_supported(const struct wd24 *d);

#endif
