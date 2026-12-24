/* SPDX-License-Identifier: GPL-2.0 */
/* Read 0x3DA so the QEMU device latches CR0C/CR0D and captures a field.
 * 3DA bit 3 is vertical retrace (WD90C24 datasheet 15.8). */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	int fd, n, i;
	unsigned char b;
	int edges = 0, last = -1;

	n = argc > 1 ? atoi(argv[1]) : 16;
	if (n < 1)
		n = 1;
	if (n > 4096)
		n = 4096;
	fd = open("/dev/port", O_RDONLY);
	if (fd < 0) {
		perror("/dev/port");
		return 1;
	}
	/* TCG inb is fast; 3DA bit 3 follows wall-clock virtual time
	 * (~70.086 Hz in 13h). Spin like wd24_run's retrace_edge. */
	for (i = 0; i < 2000000 && edges < n; i++) {
		if (pread(fd, &b, 1, 0x3da) != 1)
			break;
		if (last == 0 && (b & 8))
			edges++;
		last = (b & 8) ? 1 : 0;
	}
	close(fd);
	printf("WD24-POLL3DA edges=%d reads=%d last=%d\n", edges, i + 1, last);
	return edges > 0 ? 0 : 2;
}
