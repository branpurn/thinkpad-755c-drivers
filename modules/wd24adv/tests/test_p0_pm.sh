#!/bin/sh
# PM source contract: platform device, sleep callbacks, text restore,
# and no panel-power register in the suspend path.
set -u
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../../.." && pwd)
MAIN=$ROOT/modules/wd24adv/wd24adv_main.c
fail=0
pass=0
ok() { pass=$((pass + 1)); }
bad() { fail=$((fail + 1)); echo "FAIL $1"; }

if grep -q 'platform_device_register_simple("wd24adv"' "$MAIN"; then ok; else bad "platform device"; fi
if grep -q 'platform_driver_register' "$MAIN"; then ok; else bad "platform driver"; fi
if grep -q 'wd24_pm_suspend' "$MAIN" && grep -q 'wd24_pm_freeze' "$MAIN" &&
	grep -q 'wd24_pm_poweroff' "$MAIN"; then ok; else bad "suspend slots"; fi
if grep -q 'wd24_pm_resume' "$MAIN" && grep -q 'wd24_pm_thaw' "$MAIN" &&
	grep -q 'wd24_pm_restore' "$MAIN"; then ok; else bad "resume slots"; fi
if grep -q 'hw_run(OP_TEXT' "$MAIN" && grep -q 'wd24_plan_load' "$MAIN"; then ok; else bad "text restore"; fi
sus=$(sed -n '/static int wd24_pm_suspend/,/^}/p' "$MAIN")
if printf '%s\n' "$sus" | grep -q 'PR57\|PR19\|0x57'; then
	bad "panel write in suspend"
else
	ok
fi
if grep -q 'resume: staying in text' "$MAIN"; then ok; else bad "resume stays text"; fi
if grep -q 'framebuffer_alloc(0, s6d_pdev' "$MAIN"; then ok; else bad "fb parent"; fi

echo "test_p0_pm: $pass passed, $fail failed"
[ "$fail" = 0 ]
