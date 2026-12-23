#!/bin/sh
# The three live-rig failures: trial=0 load, 640x480 reopen, 3-page age.
set -u
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../.." && pwd)
MAIN=$ROOT/modules/wd24adv/wd24adv_main.c
AGE=$ROOT/modules/wd24adv/wd24adv_age.h
PART=$ROOT/tools/libwd24/wd24_partial.c
fail=0
pass=0
ok() { pass=$((pass + 1)); }
bad() { fail=$((fail + 1)); echo "FAIL $1"; }

if grep -q 'trial != 0 && (trial < TRIAL_MIN' "$MAIN"; then ok; else bad "trial=0 load"; fi
if grep -q 'trial=0 refused' "$MAIN"; then bad "trial=0 still refused"; else ok; fi
if grep -q 'if (trial < TRIAL_MIN' "$MAIN"; then bad "old trial gate"; else ok; fi

rel=$(sed -n '/static int s6d_fb_release(/,/^}/p' "$MAIN")
if printf '%s\n' "$rel" | grep -q 's6d_st->stopping = false'; then ok; else bad "reopen clears stopping"; fi
if printf '%s\n' "$rel" | grep -q 'schedule_work(&s6d_release_work)'; then
	bad "640 close still ends the session"
else
	ok
fi
if printf '%s\n' "$rel" | grep -q 's6d_cmap_frozen = false'; then ok; else bad "reopen unfreezes"; fi
pub=$(sed -n '/static int s6d_cmap_publish(/,/^}/p' "$MAIN")
if printf '%s\n' "$pub" | grep -q 'wd24_dac_diff_cache'; then ok; else bad "reopen matches published cache"; fi
if printf '%s\n' "$pub" | grep -q 'u8 expect\[768\]'; then bad "publish frame too large"; else ok; fi
if printf '%s\n' "$pub" | grep -q 'wd24_dac_diff6(live_dac, hw->cmap)'; then ok; else bad "first open matches snapshot"; fi

if grep -q '.fb_read	= s6d_fb_read' "$MAIN"; then ok; else bad "fb_read stub"; fi
if grep -q '.fb_write	= s6d_fb_write' "$MAIN"; then ok; else bad "fb_write stub"; fi
flip=$(sed -n '/if (cmd == WD24S6D_IOC_FLIP)/,/if (cmd == WD24S6D_IOC_PAGE_AGE)/p' "$MAIN")
if printf '%s\n' "$flip" | grep -q 'if (!s6d_13h)'; then ok; else bad "FLIP mode before copy"; fi

if grep -q 'a->frame - a->seen\[page\] + 1u' "$AGE"; then ok; else bad "age 3"; fi
if grep -q 'dmg\[2\]' "$PART"; then ok; else bad "erase damage"; fi

echo "test_live_bugs: $pass passed, $fail failed"
[ "$fail" = 0 ]
