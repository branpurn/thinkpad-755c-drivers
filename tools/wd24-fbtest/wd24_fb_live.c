/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Live /dev/fbN backend. ioctl/mmap/vt dispatch lives in wd24_fb_mock.c
 * so both kinds share one call site. This file only opens the device.
 */
#include "wd24_fbtest.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

int wd24_fb_live_open(struct wd24_fb *fb, const char *dev, const char *vt)
{
	struct fb_fix_screeninfo fix;
	struct fb_var_screeninfo var;
	int err;

	if (!fb || !dev)
		return -EINVAL;
	memset(fb, 0, sizeof(*fb));
	fb->kind = WD24_FB_LIVE;
	fb->fd = open(dev, O_RDWR);
	fb->vtfd = -1;
	if (fb->fd < 0)
		return -errno;
	err = wd24_fb_ioctl(fb, FBIOGET_FSCREENINFO, (unsigned long)&fix);
	if (err) {
		close(fb->fd);
		fb->fd = -1;
		return err;
	}
	err = wd24_fb_ioctl(fb, FBIOGET_VSCREENINFO, (unsigned long)&var);
	if (err) {
		close(fb->fd);
		fb->fd = -1;
		return err;
	}
	fb->fix = fix;
	fb->var = var;
	fb->armed = 1;
	fb->active = 1;
	fb->mode_13h = (var.xres == WD24_FB_13H_XRES &&
			var.yres == WD24_FB_13H_YRES);
	fb->cmap_on = 0;
	if (vt) {
		fb->vtfd = open(vt, O_RDWR);
		if (fb->vtfd < 0)
			fb->vtfd = -1;
	}
	return 0;
}

void wd24_fb_live_close(struct wd24_fb *fb)
{
	if (!fb)
		return;
	if (fb->map && fb->map != (void *)-1 && fb->map_len)
		wd24_fb_munmap(fb, fb->map, fb->map_len);
	if (fb->fd >= 0)
		close(fb->fd);
	if (fb->vtfd >= 0)
		close(fb->vtfd);
	fb->fd = -1;
	fb->vtfd = -1;
}
