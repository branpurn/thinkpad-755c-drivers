/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Xfbdev / fbdev cases. Complement, do not clone, modules/wd24adv/tests:
 *   test_fbops.c          SR01 / pan_start bit math
 *   test_fb_api_61857.c   lock_fb_info void
 *   test_cmap_*           DAC 3C9 sequence
 *   test_s6d_fault.c      SETWIN/zap plan
 *   test_xfbdev_launch.sh script argv
 */
#include "wd24_fb_cases.h"
#include "wd24_fb_abi.h"

#include <errno.h>
#include <linux/kd.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "wd24adv_ioctl.h"

void wd24_ok(struct wd24_tally *t, int cond, const char *name)
{
	if (!t)
		return;
	if (cond) {
		t->pass++;
		return;
	}
	t->fail++;
	printf("FAIL %s\n", name);
}

static void ok_err(struct wd24_tally *t, int err, int want, const char *name)
{
	if (err == want) {
		wd24_ok(t, 1, name);
		return;
	}
	t->fail++;
	printf("FAIL %s (got %d want %d)\n", name, err, want);
}

static volatile sig_atomic_t bus_hit;
static sigjmp_buf bus_env;

static void on_bus(int sig)
{
	(void)sig;
	bus_hit = 1;
	siglongjmp(bus_env, 1);
}

static int paint_ok(struct wd24_fb *fb, unsigned char *p, size_t n)
{
	struct sigaction sa, oldbus, oldseg;
	int ok = 0;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_bus;
	sigemptyset(&sa.sa_mask);
	bus_hit = 0;
	sigaction(SIGBUS, &sa, &oldbus);
	sigaction(SIGSEGV, &sa, &oldseg);
	if (sigsetjmp(bus_env, 1) == 0) {
		volatile unsigned char *vp = p;

		/*
		 * gcc -O2 on i486 merges adjacent 1-byte stores into one
		 * unaligned 16-bit write. At the 64 KiB fault-bank boundary
		 * that straddles 0xffff (bank 0) and 0x10000 (bank 1), so
		 * the restart-fault livelock trips S6d's thrash latch.
		 * volatile keeps each store a single-byte access.
		 */
		memset(p, 0x5a, n > 64 ? 64 : n);
		if (n > 64)
			vp[n - 1] = 0xa5;
		if (n > 0x10000u) {
			vp[0xffffu] = 0x11;
			vp[0x10000u] = 0x22;
		}
		ok = (vp[0] == 0x5a);
		if (n > 64)
			ok = ok && (vp[n - 1] == 0xa5);
	}
	sigaction(SIGBUS, &oldbus, NULL);
	sigaction(SIGSEGV, &oldseg, NULL);
	(void)fb;
	return ok && !bus_hit;
}

int wd24_fb_run_cases(struct wd24_fb *fb, struct wd24_tally *t)
{
	struct fb_fix_screeninfo fix;
	struct fb_var_screeninfo var, put;
	unsigned char pix[16];
	__u32 crt;
	void *map;
	size_t mlen;
	int mode, err;
	unsigned i;

	if (!fb || !t)
		return -EINVAL;

	memset(&fix, 0, sizeof(fix));
	err = wd24_fb_ioctl(fb, FBIOGET_FSCREENINFO, (unsigned long)&fix);
	ok_err(t, err, 0, "FBIOGET_FSCREENINFO");
	wd24_ok(t, strncmp(fix.id, WD24_FB_ID, 7) == 0, "fix.id wd24s6d");
	wd24_ok(t, fix.type == FB_TYPE_PACKED_PIXELS, "FB_TYPE_PACKED_PIXELS");
	wd24_ok(t, fix.type != FB_TYPE_VGA_PLANES, "not VGA_PLANES");
	wd24_ok(t, fix.visual == FB_VISUAL_PSEUDOCOLOR,
		"FB_VISUAL_PSEUDOCOLOR");
	wd24_ok(t, fix.smem_start == 0, "smem_start banked zero");
	wd24_ok(t, fix.xpanstep == 0, "xpanstep 0");
	wd24_ok(t, fix.ywrapstep == 0, "ywrapstep 0");
	if (fb->mode_13h) {
		wd24_ok(t, fix.line_length == WD24_FB_13H_XRES, "line 320");
		wd24_ok(t, fix.smem_len == WD24_FB_13H_FRAME, "smem_len 64000");
		wd24_ok(t, fix.ypanstep == 1, "13h ypanstep 1");
	} else {
		wd24_ok(t, fix.line_length == WD24_FB_XRES, "line 640");
		wd24_ok(t, fix.smem_len == WD24_FB_FRAME, "smem_len 0x4b000");
		wd24_ok(t, fix.ypanstep == 0, "640 ypanstep 0");
	}

	memset(&var, 0, sizeof(var));
	err = wd24_fb_ioctl(fb, FBIOGET_VSCREENINFO, (unsigned long)&var);
	ok_err(t, err, 0, "FBIOGET_VSCREENINFO");
	wd24_ok(t, var.bits_per_pixel == WD24_FB_BPP, "bpp 8");
	wd24_ok(t, var.red.length == 6 && var.green.length == 6 &&
		    var.blue.length == 6, "6-bit DAC");
	wd24_ok(t, var.xres_virtual == var.xres && var.yres_virtual == var.yres,
		"virtual equals visible");
	wd24_ok(t, var.activate == FB_ACTIVATE_NOW, "published activate NOW");
	if (fb->mode_13h) {
		wd24_ok(t, var.xres == WD24_FB_13H_XRES &&
			    var.yres == WD24_FB_13H_YRES, "320x200");
	} else {
		wd24_ok(t, var.xres == WD24_FB_XRES && var.yres == WD24_FB_YRES,
			"640x480");
	}

	put = var;
	put.activate = FB_ACTIVATE_NOW;
	err = wd24_fb_ioctl(fb, FBIOPUT_VSCREENINFO, (unsigned long)&put);
	ok_err(t, err, 0, "FBIOPUT_VSCREENINFO identity NOW");

	put = var;
	put.pixclock = 12345;
	put.activate = FB_ACTIVATE_TEST;
	err = wd24_fb_ioctl(fb, FBIOPUT_VSCREENINFO, (unsigned long)&put);
	ok_err(t, err, 0, "FBIOPUT_VSCREENINFO TEST foreign pixclock");
	err = wd24_fb_ioctl(fb, FBIOGET_VSCREENINFO, (unsigned long)&put);
	ok_err(t, err, 0, "GET after TEST");
	wd24_ok(t, put.pixclock == var.pixclock, "TEST does not keep pixclock");
	wd24_ok(t, put.activate == FB_ACTIVATE_NOW, "TEST clobbered to NOW");

	put = var;
	put.xres = var.xres + 1;
	put.activate = FB_ACTIVATE_NOW;
	err = wd24_fb_ioctl(fb, FBIOPUT_VSCREENINFO, (unsigned long)&put);
	ok_err(t, err, -EINVAL, "PUT xres+1 EINVAL");
	err = wd24_fb_ioctl(fb, FBIOGET_VSCREENINFO, (unsigned long)&put);
	ok_err(t, err, 0, "GET after reject");
	wd24_ok(t, put.xres == var.xres, "reject leaves published xres");

	put = var;
	put.bits_per_pixel = 16;
	err = wd24_fb_ioctl(fb, FBIOPUT_VSCREENINFO, (unsigned long)&put);
	ok_err(t, err, -EINVAL, "PUT bpp 16 EINVAL");

	{
		__u16 r[4], g[4], b[4], tr[4];
		struct fb_cmap cmap;

		memset(&cmap, 0, sizeof(cmap));
		cmap.start = 0;
		cmap.len = 4;
		cmap.red = r;
		cmap.green = g;
		cmap.blue = b;
		cmap.transp = tr;
		for (i = 0; i < 4; i++) {
			r[i] = (__u16)((i * 16u) << 10);
			g[i] = r[i];
			b[i] = r[i];
			tr[i] = 0xffff;
		}
		err = wd24_fb_ioctl(fb, FBIOPUTCMAP, (unsigned long)&cmap);
		if (fb->cmap_on)
			ok_err(t, err, 0, "FBIOPUTCMAP cmap=1");
		else
			ok_err(t, err, -EINVAL, "FBIOPUTCMAP cmap=0 EINVAL");
		err = wd24_fb_ioctl(fb, FBIOGETCMAP, (unsigned long)&cmap);
		if (fb->cmap_on) {
			ok_err(t, err, 0, "FBIOGETCMAP cmap=1");
			wd24_ok(t, (r[0] >> 10) == ((0u * 16u) & 0x3f),
				"GET cmap 6-bit");
		} else {
			ok_err(t, err, -EINVAL, "FBIOGETCMAP cmap=0 EINVAL");
		}
		cmap.start = 256;
		cmap.len = 1;
		err = wd24_fb_ioctl(fb, FBIOPUTCMAP, (unsigned long)&cmap);
		ok_err(t, err, -EINVAL, "PUTCMAP start 256");
		cmap.start = 255;
		cmap.len = 2;
		err = wd24_fb_ioctl(fb, FBIOPUTCMAP, (unsigned long)&cmap);
		ok_err(t, err, -EINVAL, "PUTCMAP start+len overflow");
	}

	err = wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_UNBLANK);
	ok_err(t, err, 0, "FBIOBLANK UNBLANK");
	err = wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_NORMAL);
	ok_err(t, err, 0, "FBIOBLANK NORMAL");
	err = wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_VSYNC_SUSPEND);
	ok_err(t, err, 0, "FBIOBLANK VSYNC_SUSPEND");
	err = wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_HSYNC_SUSPEND);
	ok_err(t, err, 0, "FBIOBLANK HSYNC_SUSPEND");
	err = wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_POWERDOWN);
	ok_err(t, err, 0, "FBIOBLANK POWERDOWN");
	err = wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_UNBLANK);
	ok_err(t, err, 0, "FBIOBLANK unblank restore");

	put = var;
	put.xoffset = 0;
	put.yoffset = 0;
	err = wd24_fb_ioctl(fb, FBIOPAN_DISPLAY, (unsigned long)&put);
	ok_err(t, err, 0, "FBIOPAN_DISPLAY origin");
	put.yoffset = 1;
	err = wd24_fb_ioctl(fb, FBIOPAN_DISPLAY, (unsigned long)&put);
	ok_err(t, err, -EINVAL, "FBIOPAN_DISPLAY yoffset 1");
	put.yoffset = 0;
	put.xoffset = 1;
	err = wd24_fb_ioctl(fb, FBIOPAN_DISPLAY, (unsigned long)&put);
	ok_err(t, err, -EINVAL, "FBIOPAN_DISPLAY xoffset 1");

	crt = 0;
	err = wd24_fb_ioctl(fb, FBIO_WAITFORVSYNC, (unsigned long)&crt);
	wd24_ok(t, err == 0 || err == -ETIMEDOUT || err == -ENODEV,
		"FBIO_WAITFORVSYNC crt0");
	crt = 1;
	err = wd24_fb_ioctl(fb, FBIO_WAITFORVSYNC, (unsigned long)&crt);
	ok_err(t, err, -EINVAL, "FBIO_WAITFORVSYNC crt1");

	err = wd24_fb_ioctl(fb, WD24S6D_IOC_FLIP, 0);
	if (fb->mode_13h)
		wd24_ok(t, err == 0 || err == -EFAULT,
			"FLIP 13h accepted or needs struct");
	else
		ok_err(t, err, -ENODEV, "FLIP 640x480 ENODEV");
	err = wd24_fb_ioctl(fb, 0xdeadbeefu, 0);
	ok_err(t, err, -ENOTTY, "unknown ioctl ENOTTY");

	err = wd24_fb_read(fb, pix, sizeof(pix));
	ok_err(t, err, -ENODEV, "read /dev/fb0 ENODEV");
	err = wd24_fb_write(fb, pix, sizeof(pix));
	ok_err(t, err, -ENODEV, "write /dev/fb0 ENODEV");

	mlen = fix.smem_len;
	map = wd24_fb_mmap(fb, mlen);
	wd24_ok(t, map != (void *)-1 && map != NULL, "mmap smem_len");
	if (map && map != (void *)-1) {
		wd24_ok(t, paint_ok(fb, map, mlen > fb->map_len ? fb->map_len : mlen),
			"mmap write/readback");
		{
			void *map2 = wd24_fb_mmap(fb, mlen);

			wd24_ok(t, map2 == (void *)-1 && errno == EBUSY,
				"second mmap EBUSY");
		}
		{
			struct wd24s6d_present pr;
			static unsigned char src[WD24S6D_PRESENT_SRC];

			/*
			 * wd24_blit_allow rejects a zeroed request with
			 * -EINVAL before the mapped -EBUSY check. LETTER2X
			 * (640x480) / DIRECT (13h) plus a 64,000-byte source
			 * is the contract that reaches -EBUSY on live /dev/fb0.
			 */
			memset(&pr, 0, sizeof(pr));
			pr.pixels = (unsigned long)src;
			pr.src_w = 320;
			pr.src_h = 200;
			pr.nbytes = WD24S6D_PRESENT_SRC;
			if (fb->mode_13h) {
				pr.op = WD24ADV_BLIT_DIRECT;
				pr.scale = 1;
			} else {
				pr.op = WD24ADV_BLIT_LETTER2X;
				pr.scale = 2;
			}
			err = wd24_fb_ioctl(fb, WD24S6D_IOC_PRESENT,
					    (unsigned long)&pr);
			wd24_ok(t, err == -EBUSY || err == -EFAULT,
				"PRESENT while mapped");
		}
		ok_err(t, wd24_fb_munmap(fb, map, mlen), 0, "munmap");
	} else {
		t->skip += 4;
	}

	mode = KD_GRAPHICS;
	err = wd24_fb_vt(fb, KDSETMODE, &mode);
	if (fb->kind == WD24_FB_MOCK) {
		ok_err(t, err, 0, "KDSETMODE GRAPHICS");
		mode = -1;
		err = wd24_fb_vt(fb, KDGETMODE, &mode);
		ok_err(t, err, 0, "KDGETMODE");
		wd24_ok(t, mode == KD_GRAPHICS, "VT is GRAPHICS");
		mode = KD_TEXT;
		err = wd24_fb_vt(fb, KDSETMODE, &mode);
		ok_err(t, err, 0, "KDSETMODE TEXT");
		mode = -1;
		wd24_fb_vt(fb, KDGETMODE, &mode);
		wd24_ok(t, mode == KD_TEXT, "VT is TEXT");
	} else if (err == -ENOTTY) {
		t->skip += 5;
	} else {
		ok_err(t, err, 0, "KDSETMODE GRAPHICS live");
		mode = KD_TEXT;
		ok_err(t, wd24_fb_vt(fb, KDSETMODE, &mode), 0,
		       "KDSETMODE TEXT live");
		t->skip += 3;
	}

	wd24_fb_release(fb);
	for (i = 0; i < 8; i++) {
		void *p;

		err = wd24_fb_open(fb);
		if (i == 0)
			ok_err(t, err, 0, "reopen after munmap");
		p = wd24_fb_mmap(fb, mlen);
		if (p && p != (void *)-1) {
			((unsigned char *)p)[0] = (unsigned char)i;
			wd24_ok(t, ((unsigned char *)p)[0] == (unsigned char)i,
				"cycle readback");
			wd24_fb_munmap(fb, p, mlen);
		} else {
			wd24_ok(t, 0, "cycle mmap");
		}
		wd24_fb_release(fb);
	}

	return t->fail ? 1 : 0;
}

int wd24_fb_run_mock_extra(struct wd24_fb *fb, struct wd24_tally *t)
{
	struct fb_var_screeninfo var, put;
	int err, before;

	if (!fb || !t || fb->kind != WD24_FB_MOCK)
		return -EINVAL;

	err = wd24_fb_ioctl(fb, FBIOGET_VSCREENINFO, (unsigned long)&var);
	ok_err(t, err, 0, "extra GET var");
	put = var;
	put.pixclock = 9;
	put.activate = FB_ACTIVATE_TEST;
	before = fb->set_par_calls;
	err = wd24_fb_ioctl(fb, FBIOPUT_VSCREENINFO, (unsigned long)&put);
	ok_err(t, err, 0, "extra PUT TEST");
	wd24_ok(t, fb->set_par_calls > before,
		"TEST clobber runs set_par (current S6d)");

	if (!fb->busy)
		wd24_fb_open(fb);
	if (fb->cmap_on) {
		wd24_ok(t, fb->cmap_puts >= 1, "cmap=1 programmed DAC");
		err = wd24_fb_open(fb);
		ok_err(t, err, -EBUSY, "second open EBUSY");
	}

	{
		int b;

		wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_NORMAL);
		wd24_ok(t, fb->sr01 & 0x20, "NORMAL sets SR01 bit 5");
		wd24_fb_ioctl(fb, FBIOBLANK,
			      (unsigned long)FB_BLANK_VSYNC_SUSPEND);
		wd24_ok(t, fb->sr01 & 0x20, "VSYNC_SUSPEND same bit");
		wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_POWERDOWN);
		wd24_ok(t, fb->sr01 & 0x20, "POWERDOWN same bit");
		wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_UNBLANK);
		wd24_ok(t, !(fb->sr01 & 0x20), "UNBLANK clears bit 5");
		b = fb->blank_level;
		wd24_ok(t, b == FB_BLANK_UNBLANK, "blank_level restored");
	}

	if (fb->mode_13h) {
		void *p = wd24_fb_mmap(fb, WD24_FB_13H_FRAME);

		wd24_ok(t, p != (void *)-1, "13h mmap(64000) rounds to 64K");
		if (p && p != (void *)-1) {
			wd24_ok(t, fb->map_len == WD24_FB_13H_WIN,
				"13h VMA 65536");
			((unsigned char *)p)[WD24_FB_13H_FRAME] = 0x77;
			wd24_ok(t, ((unsigned char *)p)[WD24_FB_13H_FRAME] == 0x77,
				"store past 64000 inside window");
			wd24_fb_munmap(fb, p, WD24_FB_13H_FRAME);
		} else {
			t->skip += 2;
		}
	}

	wd24_fb_mock_unbind(fb);
	err = wd24_fb_open(fb);
	ok_err(t, err, -ENODEV, "open after unbind ENODEV");
	{
		void *p = wd24_fb_mmap(fb, fb->fix.smem_len);

		wd24_ok(t, p == (void *)-1 && errno == ENODEV,
			"mmap after unbind ENODEV");
	}
	err = wd24_fb_ioctl(fb, FBIOBLANK, (unsigned long)FB_BLANK_UNBLANK);
	ok_err(t, err, -ENODEV, "blank after unbind ENODEV");

	return t->fail ? 1 : 0;
}
