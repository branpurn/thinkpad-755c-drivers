/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Tiny Core Xfbdev / fbdev compliance tool.
 *   wd24_fbtest                 host mock (CI)
 *   wd24_fbtest --mock --cmap
 *   wd24_fbtest --mock --mode 320x200-8
 *   wd24_fbtest --device /dev/fb0 [--vt /dev/tty1]
 */
#include "wd24_fb_cases.h"

#include <stdio.h>
#include <string.h>

static void usage(void)
{
	fprintf(stderr,
		"usage: wd24_fbtest [--mock] [--cmap] [--mode 640x480-8|320x200-8]\n"
		"                   [--device /dev/fbN] [--vt /dev/ttyN]\n");
}

static void report(const char *tag, const struct wd24_tally *t)
{
	printf("%s: %d passed, %d failed, %d skipped\n",
	       tag, t->pass, t->fail, t->skip);
}

int main(int argc, char **argv)
{
	struct wd24_fb fb;
	struct wd24_fb_cfg cfg;
	struct wd24_tally t;
	const char *dev = NULL;
	const char *vt = NULL;
	int mock = 1;
	int i, rc = 0;

	memset(&cfg, 0, sizeof(cfg));
	memset(&t, 0, sizeof(t));
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--mock")) {
			mock = 1;
		} else if (!strcmp(argv[i], "--cmap")) {
			cfg.cmap_on = 1;
		} else if (!strcmp(argv[i], "--mode") && i + 1 < argc) {
			i++;
			if (!strcmp(argv[i], "320x200-8"))
				cfg.mode_13h = 1;
			else if (strcmp(argv[i], "640x480-8") != 0) {
				usage();
				return 1;
			}
		} else if (!strcmp(argv[i], "--device") && i + 1 < argc) {
			dev = argv[++i];
			mock = 0;
		} else if (!strcmp(argv[i], "--vt") && i + 1 < argc) {
			vt = argv[++i];
		} else if (!strcmp(argv[i], "--help")) {
			usage();
			return 0;
		} else {
			usage();
			return 1;
		}
	}

	if (mock) {
		if (wd24_fb_mock_init(&fb, &cfg)) {
			fprintf(stderr, "wd24_fbtest: mock init failed\n");
			return 1;
		}
		if (wd24_fb_open(&fb)) {
			fprintf(stderr, "wd24_fbtest: mock open failed\n");
			wd24_fb_mock_fini(&fb);
			return 1;
		}
		wd24_fb_run_cases(&fb, &t);
		wd24_fb_run_mock_extra(&fb, &t);
		wd24_fb_release(&fb);
		wd24_fb_mock_fini(&fb);
		report("wd24_fbtest mock", &t);
		return t.fail ? 1 : 0;
	}

	rc = wd24_fb_live_open(&fb, dev, vt);
	if (rc) {
		fprintf(stderr, "wd24_fbtest: open %s failed (%d)\n", dev, rc);
		return 1;
	}
	if (cfg.cmap_on)
		fb.cmap_on = 1;
	wd24_fb_run_cases(&fb, &t);
	wd24_fb_live_close(&fb);
	report("wd24_fbtest live", &t);
	return t.fail ? 1 : 0;
}
