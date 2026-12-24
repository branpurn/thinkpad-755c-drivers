# WD90C24 QEMU virtual testing rig

Self-contained tree under `tools/wd24-vm-rig/`. It does not change
`wd24adv`, `wd90c24fb`, `tools/wd24-validate/`, or packaging.

The guest is `qemu-system-i386 -M isapc -cpu 486 -m 36` (override with
`WD24X_MEM`) with a WD90C24
ISA device. QEMU is pinned at **9.2.4**. The kernel is **Linux 6.18.57**
`CONFIG_M486` (the last LTS with i486, `docs/HARDWARE.md`).

## What is modeled (picture-changing)

Every row cites a document in this repository or the WD90C24 datasheet.
Nothing else moves the captured field.

| behaviour | class | basis |
| --- | --- | --- |
| 1 MiB VRAM, 64 KiB window at A0000 | cited | `docs/WD24ADV-DESKTOP-DESIGN.md`; mode table GR06=05 |
| PR5=05h unlocks PR0A; other values ignore the write | cited | `wd24adv_core.h`, hw.c 187 |
| PR0A bits 0-6 added at CPU address bit 12 | cited | VGADOC paradise.txt; `wd24adv_flip.h` |
| PR1 bit 3 splits A0000/A8000 through PR0B/PR0A | cited | `wd24adv_s6b.h` live S6 dual-window |
| Packed 8 640x480: CR13=50h, CR14 bit 6, CR09 max-scan 0, pitch CR13<<3 | cited | `wd24adv_modes.c` `std_640x480x8` |
| CR0C/CR0D load on 3DA bit 3 rising edge | cited | datasheet 10.12 and 15.8 |
| Field rate from CR00/CR06/CR07 and 25.175 MHz | cited | `std_13h` in `wd24adv_modes.c`; 70086 millihertz |
| 3DA bit 3 set for the CR10/CR11 retrace window | cited | datasheet 15.8 |
| 3DA bit 0 set outside CR01/CR12 display window | assumed | display-enable, not blank-start; same as `wd24_chip.c` |
| 640x480 panel, 320x200 doubled by AR10 bit 6, 400 lines centred | cited | `wd24adv_modes.c` (PR19 centring, live 54h, CR09=0x41) |
| DAC channels kept at 6 bits | cited | `wd24adv_cmap_cache.h` |
| 6-bit expanded as `v*255/63` in the recording | assumed | `docs/validation-harness.md`; panel analog map not claimed |
| SR01 bit 5 blanks the captured field | cited | IBM VGA sequencer clocking mode; `docs/WD90C24.md` blank level 1 |
| SR06=0x0F, 3C4 index bits 2:0 when locked | cited | wd24probe3 / `vgamodel.c` / `wd24adv_port.c` |
| CR34=A0, PR18=C7, PR19=54 at reset | cited | `wd24_boot_model` live values; entry check in `wd24adv_core.c` |
| No VBE LFB | cited | `docs/HARDWARE.md`: 755C video BIOS has no VBE |
| Precise retrace (`VGA_RETRACE_PRECISE`) plus the CRTC formula above | cited | 3DA bit 3 must be a real retrace, not QEMU's dumb toggle |

## What is not modeled

| behaviour | why it is omitted |
| --- | --- |
| LCD response blending / panel persistence | not in the datasheet path used here; would hide or invent sprite trails |
| Real VLB/ISA VRAM wait states | `wd24_chip_set_stall_ns` stays 0 until a measured figure exists |
| BITBLT at 23C0h / hardware cursor block 2 | unmodeled; 23C0h is not decoded (reads 0xFF from ISA). `s1=1` is not this run |
| PR19/PR18/PR57 writes | `docs/WD24ADV-REGS.txt`: never written by wd24adv |
| TFT gamma, BIOS font bit-exact glyphs | confirmation is the 755C; text-after-rmmod uses QEMU's VGA surface |
| 86Box / real 755C wait on the VL-bus | QEMU TCG copies are free besides `-icount` |

Unknown Paradise writes are stored for readback, counted in `unmodeled`,
and do not move the 13h picture.

## Build

```
sh tools/wd24-vm-rig/qemu/build-qemu.sh
sh tools/wd24-vm-rig/build-vm.sh
sh tools/wd24-vm-rig/qemu/run-qemu.sh
```

Host-only (no QEMU):

```
sh tools/wd24-vm-rig/run-rig.sh
```

Pins: `tools/wd24-vm-rig/qemu/pins.env`. Freedoom 0.13.0 is fetched as a
legal IWAD into the build cache (never committed). The 28 MiB wad is
packed into a partitionless ext2 image on the isapc ISA IDE bus
(`pata_legacy` at 0x1f0) and mounted `-o ro` in the guest, together
with Tiny Core-shaped `wd24adv-6.18.57.tcz` / `wd24adv-tools.tcz`
(live vermagic `6.18.57-wd24vm`, not the production `6.18.57-tc755x`
pin) and the extracted `/usr/local` tree. QEMU 9.2
`ide-hd` refuses a read-only block node, so RO is the guest mount.
`doomgeneric` still mallocs the IWAD, so the live Doom proof uses
`WD24X_MEM=64` (36 MiB is not enough once kernel, initramfs, wad, and
zone heap are resident). Copyrighted Doom WADs are not fetched or
committed.

## Live run against 04abc4b (this VM)

Guest: `qemu-system-i386 -M isapc -cpu 486 -m 64 -accel tcg` with device
`wd90c24` and `ide-hd` on the machine's `isa-ide` bus. Kernel
`6.18.57-wd24vm` `CONFIG_M486` plus `CONFIG_ATA` / `CONFIG_ATA_SFF` /
`CONFIG_PATA_LEGACY` / `CONFIG_BLK_DEV_SD` / `CONFIG_EXT2_FS`. Module
vermagic `6.18.57-wd24vm mod_unload 486`. Driver is `04abc4b`
(`wd24adv.ko` rebuilt out of tree with stock `Kbuild`
`-Werror=frame-larger-than=1280`; this tree does not edit
`modules/wd24adv/`). Guest `wd24_fbtest` is PR #16 `c020672` unpatched
(volatile bank-edge stores and LETTER2X/DIRECT PRESENT fill). 777
captured fields. Guest `insmod` is from
`/usr/local/lib/modules/6.18.57-wd24vm/kernel/drivers/video/fbdev/wd24adv.ko`
after a bind of the extracted tcz tree.

**26 PASS / 1 FAIL (PR #14) / 0 SKIP** (27 checks)

| check | result | measured |
| --- | --- | --- |
| host `test_model` | PASS | packed8 + PR1 split + `field_millihz=70086` |
| host `test_analyze` | PASS | desktop classifier + magenta fixture |
| `wd24adv.ko` i486 build | PASS | stock 1280-byte frame cap; no compile or modpost errors against 6.18.57-wd24vm |
| `trial=0` 640×480 load | PASS | `640x480-8 set: trial=0, mode stays until text or rmmod`; `WD24-LIVE-640-RC=0` |
| 640×480 Mode load | PASS | mismatches 0 |
| `FB_ACTIVATE_TEST` | PASS | `activate_test rc=0 errno=0 activate_out=2` |
| `FBIOPUTCMAP` | PASS | `cmap_put=0`; capture shows remapped teal split + magenta marker |
| 64 KiB mmap scan | PASS | `banks=5 bytes=307200 bad=0 sigbus=0` |
| second `/dev/fb0` while mapped | PASS | `open2_while_mapped fd=-1 errno=16` (`EBUSY`) |
| reopen `/dev/fb0` after close | PASS | `open3_after_close fd=3 errno=0` |
| Tiny Core tcz path | PASS | squashfs `wd24adv-6.18.57.tcz` + `wd24adv-tools.tcz`; `WD24-TCZ-KO /usr/local/lib/modules/6.18.57-wd24vm/kernel/drivers/video/fbdev/wd24adv.ko` |
| desktop stress 640 | PASS | 12 mmap frames, 5 banks, cursor+cmap; `/proc/wd24adv/s6d` `thrash 0 latched 0` |
| `wd24_fbtest --device /dev/fb0 --cmap --vt /dev/tty0` | PASS | `wd24_fbtest live: 62 passed, 0 failed, 3 skipped` |
| `s6d_bind=0` | PASS | fbcon did not steal `/dev/fb0` during the mapped scan |
| PARTIAL fake 2-page | PASS | `frames=16 stale=0` |
| PARTIAL fake 3-page | PASS | `frames=16 stale=0` |
| PARTIAL device 3-page | PASS | `frames=16 stale=0 age=3 supported=1`. Capture is a single white box, no trail. |
| VAL page0/1/2 + markers | PASS | `cr0c=00/40/80 pr0a=10/20/00`; `cards=5 readback=0` |
| VAL strobe | PASS | `holds=6 fields=210 readback=0` |
| FLIP=1 sprite fixture | PASS | 8 flips, `cr0c` 40/80/00 |
| FLIP=0 sprite fixture | PASS | 8 draws on the scanned page |
| sprite (255,0,255) / cyan / torn | PASS | **0 / 0 / 0** on sprite fields (`vga_magenta` is index-5 6-bit DAC, not punch-through). Doom PLAYPAL contributes some exact (255,0,255) pixels in later fields. |
| rmmod text restore | PASS | `live text: 0` after 640 and after 13h |
| Freedoom DEMO1 | PASS | `-timedemo demo1` (IWAD lump; `couldn't open demo1.lmp` is the file probe); 220 frames; `WD24-DOOM-OK`; `framestats` min 71 med 85 p95 86 p99 87 max 88 render_ms 1304 copy_ms 7 flip_ms 17470; `flip skip 0 wait 260 latch_to 0`; VAL/sprite `cr0c` 00/40/80 |
| DEMO1 HUD + motion | PASS | 420 post-wipe gameplay fields, `hud_fail=0` (100%); `hud_combat_ok` seam≥0.70 hud_only≥0.012 after the first strict status bar; wipe 22 fields excluded; motion_max 0.902 moving 190/419 pairs |
| 640 after Doom | PASS | `WD24-LIVE-640-AFTER-RC=0`; packed-8 split + custom cmap (not PLAYPAL, not 13h letterbox) |
| FBIOBLANK PM | PASS | `WD24-PM-POWERDOWN rc=0`; `WD24-PM-UNBLANK rc=0`; then another 640 repaint |
| reopen after `wd24_fbtest --vt` | FAIL | next `/dev/fb0` open is `-EIO` (`wd24s6b_begin` in `wd24adv_main.c` ~2647), then `-ENODEV`. Flagged for PR #14; not patched here |

04abc4b (via `6df2870`) compiles under the module's own 1280-byte frame
cap. Read/write return `-ENODEV`, FLIP/PAGE_AGE refuse 640×480 before
`copy_from_user`, and reopen stays `errno=0`. PR #16 `c020672` volatile
`movb` stores keep the 64 KiB bank-edge paint from store-merging, and
PRESENT while mapped returns `-EBUSY` once the request passes
`wd24_blit_allow`. This rig did not patch `modules/wd24adv/` or
`tools/wd24-fbtest/`.

`wd24_fbtest live: 62 passed, 0 failed, 3 skipped`

`s6d_fb_check_var` (`wd24adv_main.c` ~3671) refuses a runtime
`FBIOPUT_VSCREENINFO` 320×200 from a 640×480 session (`WD24-MODE-PUT-13H
rc=-1 errno=22`). Mode switch in this rig is `rmmod` / `insmod` with
`mode=`; that is the documented load-time geometry, not a silent
workaround.

After `wd24_fbtest --vt /dev/tty0`, the next `open("/dev/fb0")` returns
`-EIO` from `wd24s6b_begin` (`wd24adv_main.c` ~2647) and the following
open is `-ENODEV` (s6b state OFF). Repro: 640×480 `s6d_cmap=1`,
`wd24_fbtest --device /dev/fb0 --cmap --vt /dev/tty0`, then another
open. FBIOBLANK before fbtest succeeded. This tree does not patch
`modules/wd24adv/` for that; it belongs on PR #14.

See-through / glass sprites did not reproduce on this QEMU model in either
flip mode: no (255,0,255) punch-through and no torn scanlines. Hole pixels
that the fixture stores as CGA index 5 record as (170,0,170) from the
6-bit DAC. That is an off-hardware result, not a 755C pass.

## Analyzers

`tools/wd24-vm-rig/analyze/ref_check.py` counts HUD and playfield pixel
diffs against a reference directory of `fNNNNN.ppm`.
`sprite_check.py` counts magenta/cyan punch-through and torn scanlines.
`console_check.py` checks a clean first 13h field and a non-13h console
after `rmmod`.
`pick_milestones.py` will not accept a Freedoom field on play-colour
count alone: source rows 168..199 must be a status-bar overlay (sharp
seam at row 168, colours the 3D view does not use, `hud_only ≥ 0.04`).
The screen-melt wipe and a sheared/corrupt frame fail that check and
cannot become `wd24-live-doom.png`.
`doom_demo_audit.py` walks every colourful 13h field: the first strict
status bar ends the wipe, then every later gameplay field must pass
`hud_combat_ok` (`hud_only ≥ 0.012`) so E1M6 combat PLAYPAL overlap
cannot fail a crisp HUD, and consecutive playfields must actually
move.

## FLIP=1 vs FLIP=0

The guest runs `sprite_fixture` twice (`FLIP=1` then `FLIP=0`) through
the same `/dev/fb0` mmap and `WD24S6D_IOC_FLIP` path as `wd24x-doom`.
Freedoom 0.13.0 is packed into `$WD24X_BUILD/freedoom.img` (ext2,
never committed) and attached on isapc `isa-ide`. `wd24x-doom` is
i486 musl static, links `libwd24` (`wd24_begin_frame` / `PAGE_AGE` /
3-page FLIP), and runs 220 Mode 13h frames of Freedoom `DEMO1`
(`-timedemo demo1`) with
`WD24X_DOOM_FB=aperture`, `WD24X_DOOM_PRESENT=13h`,
`WD24X_DOOM_PALETTE=put`, `WD24X_DOOM_FLIP=1`. Host gcc `-m32`
glibc objects emit CMOV; `build-vm.sh` rebuilds if `.comment`
contains Ubuntu.

The QEMU device latches CR0C/CR0D on retrace in both flip modes.
See-through sprites that exist only as LCD blending will not appear
here; a zero magenta/torn count off-hardware is that result, not a
755C pass. The fixture draws hole pixels as index 255 (full-scale
magenta after `v*255/63`) so a leaked punch-through is counted.
