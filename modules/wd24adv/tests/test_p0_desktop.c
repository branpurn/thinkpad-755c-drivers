/* SPDX-License-Identifier: GPL-2.0 */
/* Host checks for the five desktop P0 fixes. Not a kernel run. */
#include <stdio.h>
#include <string.h>
#include "../wd24adv_dac_entry.h"
#include "../wd24adv_fbops.h"
#include "../wd24adv_s6d_thrash.h"

static int fails, passes;
#define T(c, w) do { if (c) passes++; else { fails++; printf("FAIL %s\n", w); } } while (0)

static int refuse_trial(unsigned int trial)
{
	struct wd24_load_params p;
	const char *why = NULL;

	memset(&p, 0, sizeof(p));
	p.dryrun = 0;
	p.live = 1;
	p.trial = trial;
	p.mode = "";
	p.present_mode = "";
	return wd24_load_params_refuse(&p, NULL, &why);
}

int main(void)
{
	struct wd24s6d_thrash t;
	unsigned int activate = 0;
	unsigned int i;

	T(refuse_trial(0) == 0, "trial=0 accepted");
	T(refuse_trial(4) != 0, "trial=4 refused");
	T(refuse_trial(5) == 0, "trial=5 accepted");
	T(refuse_trial(600) == 0, "trial=600 accepted");
	T(refuse_trial(601) != 0, "trial=601 refused");

	T(wd24_cmap_desktop_default(0, 1, 0, 1, 0, 1) == 1,
	  "bind=0 live desktop publishes cmap");
	T(wd24_cmap_desktop_default(0, 1, 0, 1, 1, 1) == 0,
	  "bind=1 does not force cmap");
	T(wd24_cmap_desktop_default(1, 1, 0, 1, 0, 1) == 0,
	  "explicit cmap stays the caller value");

	wd24_check_var_keep_activate(1, &activate);
	T(activate == 1, "FB_ACTIVATE_TEST stays TEST");
	wd24_check_var_keep_activate(0, &activate);
	T(activate == 0, "FB_ACTIVATE_NOW stays NOW");

	wd24s6d_thrash_init(&t, 32);
	for (i = 0; i < 80; i++) {
		unsigned int win = (i % 5u) * 16u;

		T(wd24s6d_thrash_note(&t, win) == 0, "memcpy window scan");
	}
	T(!t.latched, "scan does not latch");

	wd24s6d_thrash_init(&t, 4);
	T(wd24s6d_thrash_note(&t, 0) == 0, "livelock start");
	T(wd24s6d_thrash_note(&t, 16) == 0, "livelock forward");
	T(wd24s6d_thrash_note(&t, 0) == 0, "livelock back 1");
	T(wd24s6d_thrash_note(&t, 16) == 0, "livelock forward 2");
	T(wd24s6d_thrash_note(&t, 0) == 0, "livelock back 2");
	T(wd24s6d_thrash_note(&t, 16) == -1, "adjacent alternation latches");

	printf("test_p0_desktop: %d passed, %d failed\n", passes, fails);
	return fails ? 1 : 0;
}
