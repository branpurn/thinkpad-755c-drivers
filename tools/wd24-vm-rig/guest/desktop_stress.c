/* SPDX-License-Identifier: GPL-2.0 */
/*
 * 640x480-8 desktop torture: write every 64 KiB bank, scroll a
 * multi-window pattern, move a cursor box, and cycle the colormap.
 * Optional argv: stress (default), repaint, probe.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

#ifndef FBIOBLANK
#define FBIOBLANK 0x4611
#endif

static int put_cmap_frame(int fd, unsigned frame)
{
	unsigned short r[16], g[16], b[16], t[16];
	struct fb_cmap cmap;
	unsigned i;

	memset(&cmap, 0, sizeof(cmap));
	for (i = 0; i < 16; i++) {
		unsigned rot = (i + frame) & 15u;

		r[i] = (unsigned short)(rot * 0x1111);
		g[i] = (unsigned short)((15 - rot) * 0x1111);
		b[i] = (unsigned short)(((rot * 3u) & 15u) * 0x1111);
		t[i] = 0;
	}
	cmap.start = 0;
	cmap.len = 16;
	cmap.red = r;
	cmap.green = g;
	cmap.blue = b;
	cmap.transp = t;
	if (ioctl(fd, FBIOPUTCMAP, &cmap) != 0) {
		printf("WD24-STRESS cmap errno=%d\n", errno);
		return -1;
	}
	return 0;
}

static void paint_split(unsigned char *p)
{
	unsigned x, y, i;

	for (y = 0; y < 480; y++) {
		for (x = 0; x < 640; x++) {
			unsigned char v;

			if (y >= 400)
				v = 4;
			else if (x < 320)
				v = 1;
			else
				v = 2;
			p[y * 640 + x] = v;
		}
	}
	for (i = 0; i < 32; i++)
		memset(p + (16 + i) * 640 + 16, 15, 32);
}

static void paint_stress(unsigned char *p, unsigned len, unsigned frame)
{
	unsigned off, banks, x, y, cx, cy, i;

	banks = 0;
	for (off = 0; off < len; off += 65536u) {
		unsigned n = 65536u;
		unsigned char mark = (unsigned char)(0x20 + ((banks + frame) & 7u));

		if (off + n > len)
			n = len - off;
		memset(p + off, mark, n);
		banks++;
	}
	for (y = 0; y < 480; y++) {
		unsigned src = (y + frame * 7u) % 480u;

		for (x = 0; x < 640; x++) {
			unsigned char v = (unsigned char)((src / 16u + x / 40u) & 15u);

			if (v == 0)
				v = 1;
			p[y * 640 + x] = v;
		}
	}
	/* Keep row 0 non-black so the host classifier does not treat
	 * a 640×480 packed-8 field as a 13h letterbox.
	 */
	memset(p, 15, 640);
	/* Three overlapping "windows" so redraws cross bank edges. */
	for (i = 0; i < 3; i++) {
		unsigned x0 = 40u + i * 90u;
		unsigned y0 = (20u + i * 50u + frame * 11u) % 400u;
		unsigned ww = 180;
		unsigned hh = 90;

		for (y = 0; y < hh; y++) {
			if (y0 + y >= 480)
				break;
			memset(p + (y0 + y) * 640 + x0, (unsigned char)(8 + i),
			       ww);
		}
	}
	cx = 40u + (frame * 17u) % 560u;
	cy = 40u + (frame * 9u) % 400u;
	for (y = 0; y < 16; y++)
		memset(p + (cy + y) * 640 + cx, 15, 16);
	printf("WD24-STRESS frame=%u banks=%u cursor=%u,%u\n", frame, banks,
	       cx, cy);
}

static int probe_mode(int fd)
{
	struct fb_var_screeninfo orig, req, now;
	int rc13, rc640;

	memset(&orig, 0, sizeof(orig));
	if (ioctl(fd, FBIOGET_VSCREENINFO, &orig) != 0) {
		printf("WD24-MODE-GET errno=%d\n", errno);
		return -1;
	}
	printf("WD24-MODE-NOW %ux%u bpp=%u\n", orig.xres, orig.yres,
	       orig.bits_per_pixel);
	memset(&req, 0, sizeof(req));
	req.xres = 320;
	req.yres = 200;
	req.xres_virtual = 320;
	req.yres_virtual = 200;
	req.bits_per_pixel = 8;
	req.activate = FB_ACTIVATE_NOW;
	rc13 = ioctl(fd, FBIOPUT_VSCREENINFO, &req);
	memset(&now, 0, sizeof(now));
	ioctl(fd, FBIOGET_VSCREENINFO, &now);
	printf("WD24-MODE-PUT-13H rc=%d errno=%d xres=%u yres=%u\n", rc13,
	       rc13 ? errno : 0, now.xres, now.yres);
	orig.activate = FB_ACTIVATE_NOW;
	rc640 = ioctl(fd, FBIOPUT_VSCREENINFO, &orig);
	memset(&now, 0, sizeof(now));
	ioctl(fd, FBIOGET_VSCREENINFO, &now);
	printf("WD24-MODE-PUT-640 rc=%d errno=%d xres=%u yres=%u\n", rc640,
	       rc640 ? errno : 0, now.xres, now.yres);
	return (rc640 == 0 && now.xres == 640) ? 0 : 1;
}

static int pm_blank(int fd)
{
	int rc1, rc2;

	rc1 = ioctl(fd, FBIOBLANK, 4);
	printf("WD24-PM-POWERDOWN rc=%d errno=%d\n", rc1, rc1 ? errno : 0);
	usleep(50000);
	rc2 = ioctl(fd, FBIOBLANK, 0);
	printf("WD24-PM-UNBLANK rc=%d errno=%d\n", rc2, rc2 ? errno : 0);
	return (rc1 || rc2) ? 1 : 0;
}

int main(int argc, char **argv)
{
	const char *mode = (argc > 1) ? argv[1] : "stress";
	int fd, rc = 0;
	struct fb_fix_screeninfo fix;
	unsigned char *map;
	unsigned len, frames, i;

	fd = open("/dev/fb0", O_RDWR);
	if (fd < 0) {
		printf("WD24-STRESS open errno=%d\n", errno);
		return 1;
	}
	memset(&fix, 0, sizeof(fix));
	if (ioctl(fd, FBIOGET_FSCREENINFO, &fix) != 0) {
		printf("WD24-STRESS get_fix errno=%d\n", errno);
		close(fd);
		return 1;
	}
	len = fix.smem_len ? fix.smem_len : 640u * 480u;
	map = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (map == MAP_FAILED) {
		printf("WD24-STRESS mmap errno=%d\n", errno);
		close(fd);
		return 1;
	}
	if (strcmp(mode, "probe") == 0) {
		munmap(map, len);
		rc = probe_mode(fd);
		close(fd);
		return rc;
	}
	if (strcmp(mode, "repaint") == 0) {
		put_cmap_frame(fd, 0);
		paint_split(map);
		printf("WD24-STRESS repaint bytes=%u\n", len);
		munmap(map, len);
		close(fd);
		return 0;
	}
	if (strcmp(mode, "pm") == 0) {
		munmap(map, len);
		rc = pm_blank(fd);
		close(fd);
		return rc;
	}
	frames = 12;
	for (i = 0; i < frames; i++) {
		if (put_cmap_frame(fd, i) != 0)
			rc = 1;
		paint_stress(map, len, i);
		usleep(40000);
	}
	printf("WD24-STRESS done frames=%u bytes=%u rc=%d\n", frames, len, rc);
	munmap(map, len);
	close(fd);
	return rc;
}
