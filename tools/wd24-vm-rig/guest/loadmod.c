/* SPDX-License-Identifier: GPL-2.0 */
/* finit_module wrapper. Busybox insmod on this config drops parameters. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>

#ifndef __NR_finit_module
#define __NR_finit_module 350
#endif

int main(int argc, char **argv)
{
	char opts[512];
	int fd, i, n, rc;

	if (argc < 2) {
		fprintf(stderr, "usage: loadmod file.ko [param=val ...]\n");
		return 2;
	}
	fd = open(argv[1], O_RDONLY);
	if (fd < 0) {
		perror(argv[1]);
		return 1;
	}
	n = 0;
	opts[0] = 0;
	for (i = 2; i < argc; i++) {
		int w = snprintf(opts + n, sizeof(opts) - (size_t)n, "%s%s",
				 n ? " " : "", argv[i]);
		if (w < 0 || n + w >= (int)sizeof(opts))
			break;
		n += w;
	}
	rc = (int)syscall(__NR_finit_module, fd, opts, 0);
	if (rc != 0)
		perror("finit_module");
	else
		printf("WD24-LOADMOD opts='%s'\n", opts);
	close(fd);
	return rc ? 1 : 0;
}
