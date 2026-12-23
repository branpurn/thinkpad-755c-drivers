/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Tiny Core Xfbdev / Linux fbdev compliance handle.
 * Host mock (kind == 0) models Linux 6.18 fbmem.c plus wd24adv S6d.
 * Live (kind == 1) talks to a real /dev/fbN.
 */
#ifndef WD24_FBTEST_H
#define WD24_FBTEST_H

#include <linux/fb.h>
#include <stddef.h>

#define WD24_FB_MOCK 0
#define WD24_FB_LIVE 1

#define WD24_FB_XRES		640u
#define WD24_FB_YRES		480u
#define WD24_FB_13H_XRES	320u
#define WD24_FB_13H_YRES	200u
#define WD24_FB_BPP		8u
#define WD24_FB_FRAME		0x4b000u
#define WD24_FB_13H_FRAME	64000u
#define WD24_FB_13H_WIN		0x10000u
#define WD24_FB_ID		"wd24s6d"

struct wd24_fb_cfg {
	int cmap_on;	/* s6d_cmap=1 */
	int mode_13h;	/* 320x200-8 */
};

struct wd24_fb {
	int kind;
	int fd;
	int vtfd;
	int cmap_on;
	int mode_13h;
	int busy;
	int mapped;
	int active;
	int armed;
	int stopping;
	int in_text;
	int vt_mode;
	int set_par_calls;
	int cmap_puts;
	int opens;
	int mmap_calls;
	unsigned blank_level;
	unsigned char sr01;
	unsigned char *vram;
	size_t vram_bytes;
	size_t map_len;
	void *map;
	struct fb_fix_screeninfo fix;
	struct fb_var_screeninfo var;
	unsigned char dac[256][3];
	unsigned int cmap_len;
	unsigned short cred[256];
	unsigned short cgreen[256];
	unsigned short cblue[256];
};

struct wd24_tally {
	int pass;
	int fail;
	int skip;
};

void wd24_ok(struct wd24_tally *t, int cond, const char *name);

int wd24_fb_mock_init(struct wd24_fb *fb, const struct wd24_fb_cfg *cfg);
void wd24_fb_mock_fini(struct wd24_fb *fb);
void wd24_fb_mock_unbind(struct wd24_fb *fb);

int wd24_fb_live_open(struct wd24_fb *fb, const char *dev, const char *vt);
void wd24_fb_live_close(struct wd24_fb *fb);

int wd24_fb_open(struct wd24_fb *fb);
int wd24_fb_release(struct wd24_fb *fb);
int wd24_fb_ioctl(struct wd24_fb *fb, unsigned long req, unsigned long arg);
void *wd24_fb_mmap(struct wd24_fb *fb, size_t len);
int wd24_fb_munmap(struct wd24_fb *fb, void *p, size_t len);
int wd24_fb_vt(struct wd24_fb *fb, unsigned long cmd, int *argp);
int wd24_fb_read(struct wd24_fb *fb, void *buf, size_t n);
int wd24_fb_write(struct wd24_fb *fb, const void *buf, size_t n);

#endif
