/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Host unit tests: ABI model, mock Xfbdev cases, driver source contract.
 * Zero hardware. Run: make -C tools/wd24-fbtest test
 */
#include "wd24_fb_abi.h"
#include "wd24_fb_cases.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "wd24adv_13h_map.h"
#include "wd24adv_fbops.h"

static int scan_has(const char *buf, const char *s)
{
	return buf && s && strstr(buf, s) != NULL;
}

static void run_abi(struct wd24_tally *t)
{
	struct fb_var_screeninfo info, req;
	struct fb_fix_screeninfo fix;
	struct wd24_13h_map plan;
	struct wd24_pan pan;
	u8 sr;
	int did, err;

	memset(&info, 0, sizeof(info));
	info.xres = 640;
	info.yres = 480;
	info.xres_virtual = 640;
	info.yres_virtual = 480;
	info.bits_per_pixel = 8;
	info.activate = FB_ACTIVATE_NOW;
	req = info;
	err = wd24_abi_check_var(&req, &info);
	wd24_ok(t, err == 0, "check_var identity");
	req.xres = 641;
	err = wd24_abi_check_var(&req, &info);
	wd24_ok(t, err == -EINVAL, "check_var xres mismatch");
	req = info;
	req.bits_per_pixel = 16;
	err = wd24_abi_check_var(&req, &info);
	wd24_ok(t, err == -EINVAL, "check_var bpp mismatch");
	req = info;
	req.pixclock = 12345;
	req.activate = FB_ACTIVATE_TEST;
	err = wd24_abi_check_var(&req, &info);
	wd24_ok(t, err == 0, "check_var copies published var");
	wd24_ok(t, req.pixclock == info.pixclock, "check_var drops pixclock");
	wd24_ok(t, req.activate == FB_ACTIVATE_NOW,
		"check_var copies activate NOW");

	req = info;
	did = -1;
	err = wd24_abi_put_var(&info, &req, 0, &did);
	wd24_ok(t, err == 0 && did == 0, "PUT identical skips set_par");

	req = info;
	req.pixclock = 99;
	req.activate = FB_ACTIVATE_TEST;
	did = 0;
	err = wd24_abi_put_var(&info, &req, 0, &did);
	wd24_ok(t, err == 0 && did == 1, "PUT TEST clobbers to NOW set_par");
	wd24_ok(t, info.activate == FB_ACTIVATE_NOW, "info activate stays NOW");
	wd24_ok(t, info.pixclock == 0, "info pixclock not 99");

	req = info;
	req.xres = 800;
	req.activate = FB_ACTIVATE_NOW;
	did = 0;
	err = wd24_abi_put_var(&info, &req, 0, &did);
	wd24_ok(t, err == -EINVAL && did == 0, "PUT reject no set_par");

	memset(&fix, 0, sizeof(fix));
	fix.ypanstep = 0;
	fix.xpanstep = 0;
	wd24_ok(t, wd24_abi_pan_generic(&fix, &info, 0, 0) == 0, "pan origin");
	wd24_ok(t, wd24_abi_pan_generic(&fix, &info, 0, 1) == -EINVAL,
		"640 yoffset refused (ypanstep 0)");
	wd24_ok(t, wd24_abi_pan_generic(&fix, &info, 1, 0) == -EINVAL,
		"xoffset refused (xpanstep 0)");
	fix.ypanstep = 1;
	wd24_ok(t, wd24_abi_pan_generic(&fix, &info, 0, 1) == -EINVAL,
		"yoffset > virtual-visible");

	wd24_ok(t, wd24_blank_sr01(0, 0x00, &sr) == 0 && sr == 0x00,
		"abi unblank");
	wd24_ok(t, wd24_blank_sr01(1, 0x01, &sr) == 0 && (sr & 0x20),
		"abi blank bit 5");
	wd24_ok(t, wd24_blank_sr01(2, 0x01, &sr) == 0 && (sr & 0x20),
		"abi vsync still bit 5");

	wd24_pan_start(0, 0, 320, 1, &pan);
	wd24_ok(t, pan.err == 0 && pan.cr0c == 0 && pan.cr0d == 0, "pan origin CR");
	wd24_ok(t, wd24_13h_map_plan(0, 65536, &plan) == 0 &&
		    plan.map_len == 65536 && plan.frame == 64000 &&
		    plan.setwin == 0 && plan.regs == 0,
		"13h map 64K no SETWIN");
	wd24_ok(t, wd24_13h_map_plan(0, 64000, &plan) != 0,
		"13h map 64000 refused");
}

static char *slurp(const char *path, size_t *out)
{
	FILE *f;
	char *buf;
	size_t n, cap = 512 * 1024;

	f = fopen(path, "r");
	if (!f)
		return NULL;
	buf = malloc(cap);
	if (!buf) {
		fclose(f);
		return NULL;
	}
	n = fread(buf, 1, cap - 1, f);
	fclose(f);
	buf[n] = 0;
	if (out)
		*out = n;
	return buf;
}

static void run_scan(struct wd24_tally *t)
{
	static const char *const paths[] = {
		"../../modules/wd24adv/wd24adv_main.c",
		"modules/wd24adv/wd24adv_main.c",
		NULL
	};
	char *buf = NULL;
	unsigned i;

	for (i = 0; paths[i] && !buf; i++)
		buf = slurp(paths[i], NULL);
	if (!buf) {
		printf("FAIL open wd24adv_main.c\n");
		t->fail++;
		return;
	}
	wd24_ok(t, scan_has(buf, ".fb_check_var"), "scan fb_check_var");
	wd24_ok(t, scan_has(buf, ".fb_set_par"), "scan fb_set_par");
	wd24_ok(t, scan_has(buf, ".fb_setcolreg"), "scan fb_setcolreg");
	wd24_ok(t, scan_has(buf, ".fb_blank"), "scan fb_blank");
	wd24_ok(t, scan_has(buf, ".fb_pan_display"), "scan fb_pan_display");
	wd24_ok(t, scan_has(buf, ".fb_mmap"), "scan fb_mmap");
	wd24_ok(t, scan_has(buf, ".fb_ioctl"), "scan fb_ioctl");
	wd24_ok(t, scan_has(buf, "*var = info->var"), "scan check_var copy");
	wd24_ok(t, scan_has(buf, "var->activate = FB_ACTIVATE_NOW"),
		"scan published NOW");
	wd24_ok(t, scan_has(buf, "framebuffer_alloc(0, s6d_pdev ? &s6d_pdev->dev : NULL)"),
		"scan parent device");
	wd24_ok(t, scan_has(buf, "screen_base = NULL"), "scan screen_base NULL");
	wd24_ok(t, scan_has(buf, "fix->smem_start = 0"), "scan smem_start 0");
	wd24_ok(t, scan_has(buf, "FBINFO_VIRTFB"), "scan FBINFO_VIRTFB");
	wd24_ok(t, scan_has(buf, "FB_TYPE_PACKED_PIXELS"), "scan packed pixels");
	wd24_ok(t, scan_has(buf, "FB_VISUAL_PSEUDOCOLOR"), "scan pseudocolor");
	wd24_ok(t, scan_has(buf, "platform_device_register_simple"),
		"scan platform_device");
	wd24_ok(t, scan_has(buf, "dev_pm_ops"), "scan dev_pm_ops");
	wd24_ok(t, scan_has(buf, ".fb_read") && scan_has(buf, ".fb_write") &&
		    scan_has(buf, "return -ENODEV"),
		"scan fb_read/fb_write ENODEV");
	free(buf);
}

static int run_mock_cfg(struct wd24_tally *t, int cmap_on, int mode_13h,
			const char *tag)
{
	struct wd24_fb fb;
	struct wd24_fb_cfg cfg;
	struct wd24_tally local;
	int err;

	memset(&cfg, 0, sizeof(cfg));
	memset(&local, 0, sizeof(local));
	cfg.cmap_on = cmap_on;
	cfg.mode_13h = mode_13h;
	err = wd24_fb_mock_init(&fb, &cfg);
	if (err) {
		printf("FAIL %s mock init %d\n", tag, err);
		t->fail++;
		return 1;
	}
	err = wd24_fb_open(&fb);
	if (err) {
		printf("FAIL %s mock open %d\n", tag, err);
		wd24_fb_mock_fini(&fb);
		t->fail++;
		return 1;
	}
	wd24_fb_run_cases(&fb, &local);
	wd24_fb_run_mock_extra(&fb, &local);
	wd24_fb_release(&fb);
	wd24_fb_mock_fini(&fb);
	t->pass += local.pass;
	t->fail += local.fail;
	t->skip += local.skip;
	printf("  %s: %d passed, %d failed, %d skipped\n",
	       tag, local.pass, local.fail, local.skip);
	return local.fail ? 1 : 0;
}

int main(void)
{
	struct wd24_tally t;

	memset(&t, 0, sizeof(t));
	run_abi(&t);
	printf("  abi: so far %d passed, %d failed\n", t.pass, t.fail);
	run_scan(&t);
	run_mock_cfg(&t, 0, 0, "mock 640x480 cmap=0");
	run_mock_cfg(&t, 1, 0, "mock 640x480 cmap=1");
	run_mock_cfg(&t, 0, 1, "mock 320x200-8");
	printf("test_fbtest: %d passed, %d failed, %d skipped\n",
	       t.pass, t.fail, t.skip);
	return t.fail ? 1 : 0;
}
