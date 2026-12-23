/* SPDX-License-Identifier: GPL-2.0 */
/*
 * FLIP=1 vs FLIP=0 sprite fixture for the 36 MB guest.
 * Freedoom 0.13.0 is 28 MiB and does not fit beside the kernel.
 * This draws a playfield and a sprite with holes through the same
 * /dev/fb0 mmap and WD24S6D_IOC_FLIP path wd24x-doom uses.
 *
 * Hole index 255 is recorded as magenta after 6-bit DAC expansion
 * if those pixels are left as the punch-through colour. A correct
 * composite fills holes with the background. See-through that is
 * only LCD blending will not appear here.
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

#include "../../../modules/wd24adv/wd24adv_ioctl.h"

static void fill(unsigned char *p, unsigned v)
{
	memset(p, (int)v, 64000);
}

static void sprite(unsigned char *p, int x0, int y0, unsigned body, unsigned hole)
{
	int y, x;

	for (y = 0; y < 48; y++) {
		for (x = 0; x < 32; x++) {
			int dx = x - 16, dy = y - 24;
			unsigned char *d;

			if (x0 + x < 0 || x0 + x >= 320 || y0 + y < 0 || y0 + y >= 168)
				continue;
			d = p + (y0 + y) * 320 + (x0 + x);
			if (dx * dx + dy * dy > 16 * 16)
				continue;
			/* Two see-through holes. */
			if ((dx * dx + (dy + 8) * (dy + 8) < 25) ||
			    (dx * dx + (dy - 8) * (dy - 8) < 25))
				*d = (unsigned char)hole;
			else
				*d = (unsigned char)body;
		}
	}
}

int main(int argc, char **argv)
{
	int fd, flip, frames, i;
	unsigned char *win;
	unsigned char src[64000];
	struct wd24s6d_flip fr;

	flip = argc > 1 && argv[1][0] == '1';
	frames = argc > 2 ? atoi(argv[2]) : 8;
	if (frames < 1)
		frames = 1;
	if (frames > 32)
		frames = 32;
	fd = open("/dev/fb0", O_RDWR);
	if (fd < 0) {
		perror("/dev/fb0");
		return 1;
	}
	win = mmap(NULL, 65536, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (win == MAP_FAILED) {
		perror("mmap");
		close(fd);
		return 1;
	}
	printf("WD24-SPRITE-FIXTURE flip=%d frames=%d\n", flip, frames);
	for (i = 0; i < frames; i++) {
		unsigned bg = (unsigned)(1 + (i % 3));
		int x = 40 + (i * 11) % 200;
		int y = 20 + (i * 7) % 80;

		fill(src, bg);
		memset(src + 168 * 320, 14, 32 * 320); /* HUD bar */
		/* CGA index 5 is magenta; 6-bit DAC expands to 255,0,255.
		 * If those pixels leak, sprite_check counts them. */
		sprite(src, x, y, 4, 5);
		memcpy(win, src, 64000);
		if (flip) {
			memset(&fr, 0, sizeof(fr));
			if (ioctl(fd, WD24S6D_IOC_FLIP, &fr) != 0)
				printf("WD24-SPRITE-FLIP-REFUSED i=%d\n", i);
			else
				printf("WD24-SPRITE-FLIP i=%d cr0c=%02x pr0a=%02x\n",
				       i, fr.cr0c, fr.pr0a);
		}
	}
	munmap(win, 65536);
	close(fd);
	printf("WD24-SPRITE-FIXTURE-DONE\n");
	return 0;
}
