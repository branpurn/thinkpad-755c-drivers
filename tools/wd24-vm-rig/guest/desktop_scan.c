/* SPDX-License-Identifier: GPL-2.0 */
/*
 * 640x480-8 live desktop checks on /dev/fb0:
 * FB_ACTIVATE_TEST, FBIOPUTCMAP, mmap scan of every 64 KiB bank
 * (SIGBUS count), second open while mapped, reopen after close.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

static volatile sig_atomic_t bus_hits;
static sigjmp_buf bus_env;

static void on_bus(int sig)
{
	(void)sig;
	bus_hits++;
	siglongjmp(bus_env, 1);
}

static int put_cmap(int fd)
{
	unsigned short r[16], g[16], b[16], t[16];
	struct fb_cmap cmap;
	unsigned i;

	memset(&cmap, 0, sizeof(cmap));
	for (i = 0; i < 16; i++) {
		r[i] = (unsigned short)(i * 0x1111);
		g[i] = (unsigned short)((15 - i) * 0x1111);
		b[i] = (unsigned short)(0x8000);
		t[i] = 0;
	}
	cmap.start = 0;
	cmap.len = 16;
	cmap.red = r;
	cmap.green = g;
	cmap.blue = b;
	cmap.transp = t;
	if (ioctl(fd, FBIOPUTCMAP, &cmap) != 0) {
		printf("WD24-DESKTOP cmap_put errno=%d\n", errno);
		return -1;
	}
	printf("WD24-DESKTOP cmap_put=0\n");
	return 0;
}

static void paint(unsigned char *p, unsigned len)
{
	unsigned x, y, i;

	if (len < 640u * 480u)
		len = 640u * 480u;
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
	/* Marker block so the host can pick this field. */
	for (i = 0; i < 32; i++)
		memset(p + (16 + i) * 640 + 16, 15, 32);
}

int main(void)
{
	int fd, fd2, fd3, cmap_rc, test_rc, now_rc;
	struct fb_var_screeninfo var, var0;
	struct fb_fix_screeninfo fix;
	unsigned char *map = MAP_FAILED;
	unsigned len, off, banks, bad;
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_bus;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGBUS, &sa, NULL);
	sigaction(SIGSEGV, &sa, NULL);

	fd = open("/dev/fb0", O_RDWR);
	if (fd < 0) {
		printf("WD24-DESKTOP open1 errno=%d\n", errno);
		return 1;
	}
	memset(&var, 0, sizeof(var));
	memset(&fix, 0, sizeof(fix));
	if (ioctl(fd, FBIOGET_VSCREENINFO, &var) != 0) {
		printf("WD24-DESKTOP get_var errno=%d\n", errno);
		close(fd);
		return 1;
	}
	var0 = var;
	printf("WD24-DESKTOP var %ux%u bpp=%u activate=%u\n",
	       var.xres, var.yres, var.bits_per_pixel, var.activate);
	var.activate = FB_ACTIVATE_TEST;
	test_rc = ioctl(fd, FBIOPUT_VSCREENINFO, &var);
	printf("WD24-DESKTOP activate_test rc=%d errno=%d activate_out=%u\n",
	       test_rc, test_rc ? errno : 0, var.activate);
	var = var0;
	var.activate = FB_ACTIVATE_NOW;
	now_rc = ioctl(fd, FBIOPUT_VSCREENINFO, &var);
	printf("WD24-DESKTOP activate_now rc=%d errno=%d\n",
	       now_rc, now_rc ? errno : 0);
	if (ioctl(fd, FBIOGET_FSCREENINFO, &fix) != 0) {
		printf("WD24-DESKTOP get_fix errno=%d\n", errno);
		close(fd);
		return 1;
	}
	printf("WD24-DESKTOP fix line=%u smem=%u\n",
	       fix.line_length, fix.smem_len);
	cmap_rc = put_cmap(fd);

	len = fix.smem_len ? fix.smem_len : 640u * 480u;
	map = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (map == MAP_FAILED) {
		printf("WD24-DESKTOP mmap errno=%d\n", errno);
		close(fd);
		return 1;
	}
	banks = 0;
	bad = 0;
	for (off = 0; off < len; off += 65536u) {
		unsigned char save, mark, got;
		unsigned last = off + 65536u;

		if (last > len)
			last = len;
		mark = (unsigned char)(0xa0 + banks);
		if (sigsetjmp(bus_env, 1) == 0) {
			save = map[off];
			map[off] = mark;
			got = map[off];
			map[off] = save;
			if (got != mark)
				bad++;
			save = map[last - 1];
			map[last - 1] = (unsigned char)~mark;
			got = map[last - 1];
			map[last - 1] = save;
			if (got != (unsigned char)~mark)
				bad++;
		} else {
			bad++;
		}
		banks++;
	}
	if (sigsetjmp(bus_env, 1) == 0)
		paint(map, len);
	else
		printf("WD24-DESKTOP paint sigbus\n");
	printf("WD24-DESKTOP mmap_scan banks=%u bytes=%u bad=%u sigbus=%d\n",
	       banks, len, bad, (int)bus_hits);

	fd2 = open("/dev/fb0", O_RDWR);
	printf("WD24-DESKTOP open2_while_mapped fd=%d errno=%d\n",
	       fd2, fd2 < 0 ? errno : 0);
	if (fd2 >= 0)
		close(fd2);

	munmap(map, len);
	close(fd);

	fd3 = open("/dev/fb0", O_RDWR);
	printf("WD24-DESKTOP open3_after_close fd=%d errno=%d\n",
	       fd3, fd3 < 0 ? errno : 0);
	if (fd3 >= 0) {
		unsigned char *m2 = mmap(NULL, len, PROT_READ | PROT_WRITE,
					 MAP_SHARED, fd3, 0);

		if (m2 != MAP_FAILED) {
			paint(m2, len);
			munmap(m2, len);
		} else {
			printf("WD24-DESKTOP mmap3 errno=%d\n", errno);
		}
		close(fd3);
	}
	printf("WD24-DESKTOP done test=%d now=%d cmap=%d bus=%d bad=%d\n",
	       test_rc, now_rc, cmap_rc, (int)bus_hits, bad);
	return (test_rc || cmap_rc || bad || bus_hits) ? 1 : 0;
}
