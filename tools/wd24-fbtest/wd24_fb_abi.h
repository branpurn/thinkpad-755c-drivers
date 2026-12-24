/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Host model of Linux 6.18 fb_set_var / fb_pan_display plus S6d
 * s6d_fb_check_var. Citations:
 *   modules/wd24adv/wd24adv_main.c:3468-3478 (*var = info->var)
 *   modules/wd24adv/wd24adv_main.c:3674     (activate = FB_ACTIVATE_NOW)
 *   modules/wd24adv/wd24adv_fbops.h:20-32   (SR01 bit 5 blank)
 *   modules/wd24adv/wd24adv_fbops.h:41-64   (CR0C/CR0D pan; datasheet 10.12)
 * Kernel generic path: drivers/video/fbdev/core/fbmem.c
 * (fb_set_var, fb_pan_display). Not vendored in this tree.
 */
#ifndef WD24_FB_ABI_H
#define WD24_FB_ABI_H

#include <linux/fb.h>
#include <string.h>
#include <errno.h>

#ifndef FB_ACTIVATE_MASK
#define FB_ACTIVATE_MASK 15
#endif

/* Mirrors s6d_fb_check_var. Match geometry or -EINVAL; else copy published
 * var, including activate=FB_ACTIVATE_NOW. No register write.
 */
static inline int wd24_abi_check_var(struct fb_var_screeninfo *var,
				     const struct fb_var_screeninfo *info)
{
	if (!var || !info)
		return -EINVAL;
	if (var->xres != info->xres || var->yres != info->yres ||
	    var->bits_per_pixel != info->bits_per_pixel)
		return -EINVAL;
	*var = *info;
	return 0;
}

/* Mirrors Linux 6.18 fb_set_var after the driver check_var copy.
 * *did_now is 1 if FB_ACTIVATE_NOW ran (set_par would be called).
 */
static inline int wd24_abi_put_var(struct fb_var_screeninfo *info,
				   struct fb_var_screeninfo *req,
				   int force, int *did_now)
{
	struct fb_var_screeninfo tmp;
	int ret;

	if (!info || !req || !did_now)
		return -EINVAL;
	*did_now = 0;
	tmp = *req;
	if (!force && !memcmp(info, &tmp, sizeof(tmp)))
		return 0;
	ret = wd24_abi_check_var(&tmp, info);
	if (ret)
		return ret;
	if ((tmp.activate & FB_ACTIVATE_MASK) != FB_ACTIVATE_NOW)
		return 0;
	*info = tmp;
	*did_now = 1;
	return 0;
}

/* Kernel fb_pan_display checks that run before s6d_fb_pan_display. */
static inline int wd24_abi_pan_generic(const struct fb_fix_screeninfo *fix,
				       const struct fb_var_screeninfo *var,
				       unsigned int xoff, unsigned int yoff)
{
	if (!fix || !var)
		return -EINVAL;
	if (yoff > 0) {
		if (!fix->ypanstep)
			return -EINVAL;
		if (yoff % fix->ypanstep)
			return -EINVAL;
	}
	if (xoff > 0 && !fix->xpanstep)
		return -EINVAL;
	if (var->yres_virtual < var->yres)
		return -EINVAL;
	if (yoff > var->yres_virtual - var->yres)
		return -EINVAL;
	if (var->xres_virtual < var->xres)
		return -EINVAL;
	if (xoff > var->xres_virtual - var->xres)
		return -EINVAL;
	return 0;
}

#endif
