/* SPDX-License-Identifier: GPL-2.0 */
#ifndef WD24_FB_CASES_H
#define WD24_FB_CASES_H

#include "wd24_fbtest.h"

/* Common Xfbdev / fbdev cases against mock or live. */
int wd24_fb_run_cases(struct wd24_fb *fb, struct wd24_tally *t);

/* Mock-only: unbind -ENODEV, TEST clobber, cmap=0 vs 1, cycles. */
int wd24_fb_run_mock_extra(struct wd24_fb *fb, struct wd24_tally *t);

#endif
