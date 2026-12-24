/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Host mock of Linux 6.18 fb_chrdev/fbmem plus wd24adv S6d.
 * No ports, no kernel. Models published fix/var, check_var copy,
 * exclusive open, one VMA, blank=SR01 bit 5, pan generic refusal.
 */
#include "wd24_fbtest.h"
#include "wd24_fb_abi.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/kd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "wd24adv_ioctl.h"

#define WD24_SR01_SCREEN_OFF 0x20u

static void mock_fill_fix_var(struct wd24_fb *fb)
{
	struct fb_var_screeninfo *var = &fb->var;
	struct fb_fix_screeninfo *fix = &fb->fix;

	memset(var, 0, sizeof(*var));
	memset(fix, 0, sizeof(*fix));
	if (fb->mode_13h) {
		var->xres = WD24_FB_13H_XRES;
		var->yres = WD24_FB_13H_YRES;
		var->xres_virtual = WD24_FB_13H_XRES;
		var->yres_virtual = WD24_FB_13H_YRES;
		var->vmode = FB_VMODE_DOUBLE;
		fix->line_length = WD24_FB_13H_XRES;
		fix->smem_len = WD24_FB_13H_FRAME;
		fix->ypanstep = 1;
	} else {
		var->xres = WD24_FB_XRES;
		var->yres = WD24_FB_YRES;
		var->xres_virtual = WD24_FB_XRES;
		var->yres_virtual = WD24_FB_YRES;
		var->vmode = FB_VMODE_NONINTERLACED;
		fix->line_length = WD24_FB_XRES;
		fix->smem_len = WD24_FB_FRAME;
		fix->ypanstep = 0;
	}
	var->bits_per_pixel = WD24_FB_BPP;
	var->red.length = 6;
	var->green.length = 6;
	var->blue.length = 6;
	var->activate = FB_ACTIVATE_NOW;
	var->height = (__u32)-1;
	var->width = (__u32)-1;
	memcpy(fix->id, WD24_FB_ID, sizeof(WD24_FB_ID));
	fix->type = FB_TYPE_PACKED_PIXELS;
	fix->visual = FB_VISUAL_PSEUDOCOLOR;
	fix->smem_start = 0;
	fix->accel = FB_ACCEL_NONE;
	fix->xpanstep = 0;
	fix->ywrapstep = 0;
}

int wd24_fb_mock_init(struct wd24_fb *fb, const struct wd24_fb_cfg *cfg)
{
	unsigned i;

	if (!fb)
		return -EINVAL;
	memset(fb, 0, sizeof(*fb));
	fb->kind = WD24_FB_MOCK;
	fb->fd = -1;
	fb->vtfd = -1;
	fb->cmap_on = cfg && cfg->cmap_on;
	fb->mode_13h = cfg && cfg->mode_13h;
	fb->active = 1;
	fb->armed = 1;
	fb->vt_mode = KD_TEXT;
	fb->sr01 = 0x01;
	fb->cmap_len = fb->cmap_on ? 256u : 0u;
	mock_fill_fix_var(fb);
	fb->vram_bytes = fb->mode_13h ? WD24_FB_13H_WIN : WD24_FB_FRAME;
	fb->vram = calloc(1, fb->vram_bytes);
	if (!fb->vram)
		return -ENOMEM;
	for (i = 0; i < 256; i++) {
		unsigned char pel = (unsigned char)(i & 0x3f);

		fb->dac[i][0] = pel;
		fb->dac[i][1] = pel;
		fb->dac[i][2] = pel;
		fb->cred[i] = (__u16)(pel << 10);
		fb->cgreen[i] = (__u16)(pel << 10);
		fb->cblue[i] = (__u16)(pel << 10);
	}
	return 0;
}

void wd24_fb_mock_fini(struct wd24_fb *fb)
{
	if (!fb)
		return;
	free(fb->vram);
	fb->vram = NULL;
	fb->map = NULL;
}

void wd24_fb_mock_unbind(struct wd24_fb *fb)
{
	if (!fb || fb->kind != WD24_FB_MOCK)
		return;
	fb->stopping = 1;
	fb->active = 0;
	fb->armed = 0;
	fb->busy = 0;
	fb->mapped = 0;
	fb->map = NULL;
	fb->in_text = 1;
}

static int mock_put_cmap(struct wd24_fb *fb, struct fb_cmap *cmap)
{
	unsigned i;

	if (!cmap || !cmap->len)
		return -EINVAL;
	if (cmap->start > 255 || cmap->start + cmap->len > 256)
		return -EINVAL;
	if (!cmap->red || !cmap->green || !cmap->blue)
		return -EINVAL;
	if (!fb->cmap_on || !fb->cmap_len)
		return -EINVAL;
	if (!fb->busy || !fb->active || fb->stopping || fb->in_text)
		return -ENODEV;
	for (i = 0; i < cmap->len; i++) {
		unsigned idx = cmap->start + i;
		unsigned char r = (unsigned char)((cmap->red[i] >> 10) & 0x3f);
		unsigned char g = (unsigned char)((cmap->green[i] >> 10) & 0x3f);
		unsigned char b = (unsigned char)((cmap->blue[i] >> 10) & 0x3f);

		fb->dac[idx][0] = r;
		fb->dac[idx][1] = g;
		fb->dac[idx][2] = b;
		fb->cred[idx] = (__u16)(r << 10);
		fb->cgreen[idx] = (__u16)(g << 10);
		fb->cblue[idx] = (__u16)(b << 10);
	}
	fb->cmap_puts++;
	return 0;
}

static int mock_get_cmap(struct wd24_fb *fb, struct fb_cmap *cmap)
{
	unsigned i, n;

	if (!cmap || !fb->cmap_len)
		return -EINVAL;
	if (cmap->start >= fb->cmap_len || !cmap->len)
		return -EINVAL;
	if (!cmap->red || !cmap->green || !cmap->blue)
		return -EINVAL;
	n = cmap->len;
	if (cmap->start + n > fb->cmap_len)
		n = fb->cmap_len - cmap->start;
	for (i = 0; i < n; i++) {
		cmap->red[i] = fb->cred[cmap->start + i];
		cmap->green[i] = fb->cgreen[cmap->start + i];
		cmap->blue[i] = fb->cblue[cmap->start + i];
		if (cmap->transp)
			cmap->transp[i] = 0;
	}
	return 0;
}

int wd24_fb_open(struct wd24_fb *fb)
{
	if (!fb)
		return -EINVAL;
	if (fb->kind == WD24_FB_LIVE)
		return 0;
	if (fb->stopping || !fb->armed || fb->in_text)
		return -ENODEV;
	if (fb->busy)
		return -EBUSY;
	fb->busy = 1;
	fb->opens++;
	return 0;
}

int wd24_fb_release(struct wd24_fb *fb)
{
	if (!fb)
		return -EINVAL;
	if (fb->kind == WD24_FB_LIVE)
		return 0;
	if (fb->mapped) {
		fb->mapped = 0;
		fb->map = NULL;
	}
	fb->busy = 0;
	return 0;
}

int wd24_fb_ioctl(struct wd24_fb *fb, unsigned long req, unsigned long arg)
{
	if (!fb)
		return -EINVAL;
	if (fb->kind == WD24_FB_LIVE) {
		int err;

		if (fb->fd < 0)
			return -EBADF;
		err = ioctl(fb->fd, req, arg);
		return err < 0 ? -errno : 0;
	}
	if (req == FBIOGET_FSCREENINFO) {
		if (!arg)
			return -EFAULT;
		memcpy((void *)arg, &fb->fix, sizeof(fb->fix));
		return 0;
	}
	if (req == FBIOGET_VSCREENINFO) {
		if (!arg)
			return -EFAULT;
		memcpy((void *)arg, &fb->var, sizeof(fb->var));
		return 0;
	}
	if (req == FBIOPUT_VSCREENINFO) {
		struct fb_var_screeninfo *reqv;
		int did = 0, err;

		if (!arg)
			return -EFAULT;
		reqv = (struct fb_var_screeninfo *)arg;
		err = wd24_abi_put_var(&fb->var, reqv, 0, &did);
		if (!err) {
			*reqv = fb->var;
			if (did)
				fb->set_par_calls++;
		}
		return err;
	}
	if (req == FBIOPUTCMAP)
		return mock_put_cmap(fb, (struct fb_cmap *)arg);
	if (req == FBIOGETCMAP)
		return mock_get_cmap(fb, (struct fb_cmap *)arg);
	if (req == FBIOBLANK) {
		int blank = (int)arg;

		if (fb->in_text || !fb->armed)
			return -ENODEV;
		if (blank < 0)
			blank = 0;
		if (blank > FB_BLANK_POWERDOWN)
			blank = FB_BLANK_POWERDOWN;
		fb->blank_level = (unsigned)blank;
		if (blank == FB_BLANK_UNBLANK)
			fb->sr01 = (unsigned char)(fb->sr01 & ~WD24_SR01_SCREEN_OFF);
		else
			fb->sr01 = (unsigned char)(fb->sr01 | WD24_SR01_SCREEN_OFF);
		return 0;
	}
	if (req == FBIOPAN_DISPLAY) {
		struct fb_var_screeninfo *v;
		int err;

		if (!arg)
			return -EFAULT;
		v = (struct fb_var_screeninfo *)arg;
		err = wd24_abi_pan_generic(&fb->fix, &fb->var, v->xoffset,
					   v->yoffset);
		if (err)
			return err;
		if (!fb->mode_13h && (v->xoffset || v->yoffset))
			return -EINVAL;
		if (fb->in_text)
			return -ENODEV;
		fb->var.xoffset = 0;
		fb->var.yoffset = v->yoffset;
		return 0;
	}
	if (req == FBIO_WAITFORVSYNC) {
		__u32 crt = 0;

		if (!arg)
			return -EFAULT;
		crt = *(__u32 *)arg;
		if (crt)
			return -EINVAL;
		if (!fb->armed || fb->in_text)
			return -ENODEV;
		return 0;
	}
	if (req == WD24S6D_IOC_FLIP)
		return fb->mode_13h ? 0 : -ENODEV;
	if (req == WD24S6D_IOC_PRESENT) {
		struct wd24s6d_present *pr;

		if (!arg)
			return -EFAULT;
		pr = (struct wd24s6d_present *)arg;
		if (!pr->pixels || pr->src_w != 320 || pr->src_h != 200 ||
		    pr->dst_x || pr->dst_y ||
		    pr->nbytes != WD24S6D_PRESENT_SRC)
			return -EINVAL;
		if (fb->mode_13h) {
			if (pr->op != WD24ADV_BLIT_DIRECT || pr->scale != 1)
				return -EINVAL;
		} else if (pr->op != WD24ADV_BLIT_LETTER2X || pr->scale != 2) {
			return -EINVAL;
		}
		if (!fb->active || !fb->armed || fb->stopping)
			return -ENODEV;
		if (fb->mapped)
			return -EBUSY;
		return 0;
	}
	return -ENOTTY;
}

void *wd24_fb_mmap(struct wd24_fb *fb, size_t len)
{
	size_t need;

	if (!fb) {
		errno = EINVAL;
		return (void *)-1;
	}
	if (fb->kind == WD24_FB_LIVE) {
		void *p;

		if (fb->fd < 0) {
			errno = EBADF;
			return (void *)-1;
		}
		p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED,
			 fb->fd, 0);
		if (p != (void *)-1) {
			fb->map = p;
			fb->map_len = len;
			fb->mapped = 1;
			fb->mmap_calls++;
		}
		return p;
	}
	if (!len) {
		errno = EINVAL;
		return (void *)-1;
	}
	if (!fb->active || !fb->armed || fb->stopping) {
		errno = ENODEV;
		return (void *)-1;
	}
	if (fb->mapped) {
		errno = EBUSY;
		return (void *)-1;
	}
	need = len;
	if (fb->mode_13h) {
		if (len == WD24_FB_13H_FRAME)
			need = WD24_FB_13H_WIN;
		if (need != WD24_FB_13H_WIN) {
			errno = EINVAL;
			return (void *)-1;
		}
	} else if (len > WD24_FB_FRAME) {
		errno = EINVAL;
		return (void *)-1;
	}
	fb->mapped = 1;
	fb->map = fb->vram;
	fb->map_len = need;
	fb->mmap_calls++;
	return fb->vram;
}

int wd24_fb_munmap(struct wd24_fb *fb, void *p, size_t len)
{
	if (!fb)
		return -EINVAL;
	if (fb->kind == WD24_FB_LIVE) {
		int err;

		if (!p || p == (void *)-1)
			return -EINVAL;
		err = munmap(p, len);
		fb->mapped = 0;
		fb->map = NULL;
		return err < 0 ? -errno : 0;
	}
	(void)p;
	(void)len;
	fb->mapped = 0;
	fb->map = NULL;
	return 0;
}

int wd24_fb_vt(struct wd24_fb *fb, unsigned long cmd, int *argp)
{
	if (!fb)
		return -EINVAL;
	if (fb->kind == WD24_FB_LIVE) {
		int err;

		if (fb->vtfd < 0)
			return -ENOTTY;
		if (!argp)
			return -EFAULT;
		if (cmd == KDSETMODE)
			err = ioctl(fb->vtfd, cmd, *argp);
		else
			err = ioctl(fb->vtfd, cmd, argp);
		return err < 0 ? -errno : 0;
	}
	if (cmd == KDSETMODE) {
		if (!argp)
			return -EFAULT;
		if (*argp != KD_TEXT && *argp != KD_GRAPHICS)
			return -EINVAL;
		fb->vt_mode = *argp;
		return 0;
	}
	if (cmd == KDGETMODE) {
		if (!argp)
			return -EFAULT;
		*argp = fb->vt_mode;
		return 0;
	}
	return -ENOTTY;
}

int wd24_fb_read(struct wd24_fb *fb, void *buf, size_t n)
{
	(void)buf;
	(void)n;
	if (!fb)
		return -EINVAL;
	if (fb->kind == WD24_FB_LIVE) {
		ssize_t r;

		if (fb->fd < 0)
			return -EBADF;
		r = read(fb->fd, buf, n);
		return r < 0 ? -errno : (int)r;
	}
	/* screen_base is NULL: generic fb_read is not installed. */
	return -ENODEV;
}

int wd24_fb_write(struct wd24_fb *fb, const void *buf, size_t n)
{
	(void)buf;
	(void)n;
	if (!fb)
		return -EINVAL;
	if (fb->kind == WD24_FB_LIVE) {
		ssize_t r;

		if (fb->fd < 0)
			return -EBADF;
		r = write(fb->fd, buf, n);
		return r < 0 ? -errno : (int)r;
	}
	return -ENODEV;
}
