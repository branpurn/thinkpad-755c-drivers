# wd24adv Tiny Core desktop and power-management readiness

Audit of `wd24adv` S6d on branch `cursor/s6d-reg-mmap-bfe5` (the head of
GitHub [PR #14](https://github.com/branpurn/thinkpad-755c-drivers/pull/14),
*wd24adv: register S6d fbdev without fbcon takeover*). This file and
`tools/wd24-fbtest/` are the only additions. They do not modify `wd24adv`
kernel source, `wd90c24fb`, `tools/wd24-validate/`, `tools/wd24-vm-rig/`,
or `packaging/`.

PR #14 commit `04abc4b` landed a dummy `platform_device` + `dev_pm_ops`
(suspend hands text back; resume stays in text). Remaining desktop gaps
and the panel/backlight plan in §5 are still for a later driver PR.

Host proof of the fbdev side: `make -C tools/wd24-fbtest test`
(270 passed, 0 failed, 0 skipped on this tree).

---

## 1. What Tiny Core `Xfbdev` actually issues

In-repo evidence, not an external X tree:

- `docs/s6d-xfbdev-runbook.txt` — kdrive `hw/kdrive/fbdev/fbdev.c` (X
  1.14.7) against Linux 6.18.57 `fb_chrdev.c` / `fbcmap.c` / `fbmem.c`
- `docs/s6d-x-accel.txt` — mmap + RAM shadow; no fill/copy ioctls
- `docs/s6d-xfbdev-smoke.txt` — `Xfbdev -help` under qemu `-cpu 486`
- `docs/WD24ADV-DESKTOP-DESIGN.md` — TinyX + jwm + rxvt target
- `docs/s6d-cmap.txt` — GET/PUT colormap vs Xfbdev

Required for a stock `Xfbdev` start (runbook :23–36, :60–62):

1. `FBIOGET_FSCREENINFO` + `FBIOGET_VSCREENINFO`
2. `FBIOPUT_VSCREENINFO` must succeed (`fbdevEnable`)
3. one `mmap(fix.smem_len)` of packed 8 bpp `FB_VISUAL_PSEUDOCOLOR`
4. `FBIOPUTCMAP` for 8 bpp — **this binary ignores failure**
5. `KDSETMODE KD_GRAPHICS` on a free VT (fatal to X if it fails);
   `KD_TEXT` on the way out
6. optional `FBIOPAN_DISPLAY`; Xfbdev does **not** call
   `fb_fillrect` / `fb_copyarea` / `fb_imageblit`

Xorg `xf86-video-fbdev` also PUTs var and can call the draw ops
(`docs/s6d-x-accel.txt:15-16`). This tree does not launch Xorg.
`docs/WD24ADV-DESKTOP-DESIGN.md:176-181` rejects Xorg on RAM.

---

## 2. Current `wd24adv` registration

`wd24adv` is an ISA VGA `module_init` driver
(`modules/wd24adv/wd24adv_main.c`). The 755C has no PCI
(`docs/HARDWARE.md:4-5,27`). As of `04abc4b` it registers a dummy
`platform_device` named `wd24adv` with `dev_pm_ops` (`:3840-3943`) so
APM can hand text back on suspend. Resume stays in text (`:3871-3878`).

S6d framebuffer setup (`wd24adv_main.c:3945-4016`):

| Field | Value | Line |
|---|---|---|
| parent device | `framebuffer_alloc(0, s6d_pdev ? &s6d_pdev->dev : NULL)` | :3970 |
| `fbops` | `s6d_fbops` or `s6d_fbops_cmap` | :3644, :3559-3590 |
| `flags` | `FBINFO_VIRTFB` | :3645 |
| `screen_base` | `NULL` (fault-banked mmap) | :3646 |
| `fix.id` | `"wd24s6d"` | :3679-3681 |
| `fix.type` | `FB_TYPE_PACKED_PIXELS` | :3682 |
| `fix.visual` | `FB_VISUAL_PSEUDOCOLOR` | :3683 |
| `fix.smem_start` | `0` (no linear phys) | :3685 |
| `fix.smem_len` | `0x4b000` or `64000` (13h) | :3686 |
| `var.activate` | `FB_ACTIVATE_NOW` | :3674 |
| RGB length | 6 (VGA RAMDAC) | :3668-3673 |
| `ypanstep` | 0 (640x480) / 1 (13h) | :3691-3693 |
| `xres_virtual` | equals `xres` | :3653-3660 |

Default load is dry-run (`:133-135`). Live needs `dryrun=0 live=1`
(`:137-139`). `allow_routing` / `allow_crt` are refused at load
(`:154-160`, `:4012-4014`). `wd90c24fb` already loaded → `-EBUSY`
(`:4016-4018`).

`docs/WD24ADV-INSTALL.txt:42-46` still says there is no `struct device`.
That is stale as of `04abc4b`: suspend now hands text back; resume still
does not re-enter graphics.

PRODUCT parks blank/DPMS/APM as milestone M6
(`docs/WD24ADV-PRODUCT.txt:112-115`) until a cited sequence is gated.

---

## 3. `fb_ops` vs Xfbdev / Linux fbdev clients

Two tables. `s6d_cmap=0` (default, `:445-447`) uses `s6d_fbops`;
`s6d_cmap=1` adds `fb_setcmap` (`:3575-3590`).

| op | Installed | Line | Xfbdev need |
|---|---|---|---|
| `fb_open` | `s6d_fb_open` | :2545 | exclusive user=1; user=0 `-EBUSY` if `s6d_bind=0` |
| `fb_release` | `s6d_fb_release` | :2617 | munmap/close; session may stay `active` |
| `fb_read` / `fb_write` | `s6d_fb_read` / `s6d_fb_write` | :2397-2414, :3788-3789 | still `-ENODEV` (mmap-only) |
| `fb_check_var` | `s6d_fb_check_var` | :3468 | geometry lock; copies `*var = info->var` |
| `fb_set_par` | `s6d_fb_set_par` | :3483 | always 0, no register write |
| `fb_setcolreg` | `s6d_fb_setcolreg` | :3493 | **does not program the DAC** |
| `fb_setcmap` | only `s6d_cmap=1` | :2498, :3589 | PUT colormap |
| `fb_blank` | `s6d_fb_blank` | :3511 | SR01 bit 5 only |
| `fb_pan_display` | `s6d_fb_pan_display` | :3529 | installed; generic checks make it useless |
| `fb_mmap` | `s6d_fb_mmap` | :2343 | one VMA; 13h 64 KiB chain-4 |
| `fb_ioctl` | `s6d_fb_ioctl` | :3327 | WAITFORVSYNC / FLIP / PRESENT only |
| `fb_fillrect` / `copyarea` / `imageblit` | yes | :2925-3060 | **Xfbdev never calls these** |
| `fb_cursor` / `fb_sync` / `fb_destroy` / `fb_get_caps` | **NULL** | — | unused by Xfbdev |

Standard ioctls (`FBIOGET_FSCREENINFO`, `FBIOGET_VSCREENINFO`,
`FBIOPUT_VSCREENINFO`, `FBIOGETCMAP`, `FBIOPUTCMAP`, `FBIOBLANK`,
`FBIOPAN_DISPLAY`) are handled by generic `fb_chrdev.c` / `fbmem.c` /
`fbcmap.c`. They never enter `s6d_fb_ioctl` (`:3360` returns `-ENOTTY`
for anything except `FBIO_WAITFORVSYNC`, `WD24S6D_IOC_FLIP`,
`WD24S6D_IOC_PRESENT`).

`WD24ADV_IOC_CAPS` / `WD24ADV_IOC_SUBMIT` from
`docs/WD24ADV-DESKTOP-DESIGN.md:219-225` are **not implemented**.
`WD24ADV_IOC_MODEINFO` is reserved (`wd24adv_ioctl.h:30-31`).

---

## 4. Exact Xfbdev compatibility gaps (prioritized)

Evidence is this tree. `tools/wd24-fbtest` encodes the current ABI so a
later driver PR can flip a named case when it fixes a gap.

### P0 — blocks a world-class Tiny Core desktop

| Gap | Evidence | fbtest case |
|---|---|---|
| Trial cannot be disabled (5–600 s). Expiry unmaps under a live X | `wd24adv_dac_entry.h:143-146`; `docs/s6d-xfbdev-runbook.txt:54-56`; PRODUCT M7 | documented, not mocked as a timer |
| Default `s6d_cmap=0`: no real colormap; X starts on the BIOS/mode DAC. Xfbdev ignores PUT failure | `wd24adv_main.c:50,445-447`; `s6d_fb_setcolreg` :3493-3504; `docs/s6d-x-accel.txt:21-23`; `docs/s6d-xfbdev-runbook.txt:34-36` | `FBIOPUTCMAP cmap=0 EINVAL` |
| X shadow `memcpy` across 64 KiB windows can thrash-latch → SIGBUS. Stamp tests are single-byte. Live QEMU `--cmap` on `04abc4b` was 58/2/5 until `paint_ok()` used `volatile` at `0xffff`/`0x10000` (gcc -O2 store-merge) | `wd24adv_s6d_thrash.h`; runbook :43-50; bound 32 | live mmap paint (SIGBUS caught); mock is linear RAM |
| `check_var` copies `*var = info->var`, turning `FB_ACTIVATE_TEST` into `NOW` + `fb_set_par` / `fb_set_cmap` | `:3476-3477`, `:3674`; Linux 6.18 `fb_set_var` | `PUT TEST clobbers to NOW` |
| No stock-X accel path. Xfbdev never calls fill/copy; `WD24ADV_IOC_SUBMIT` is not built | `docs/s6d-x-accel.txt:12-13`; DESKTOP-DESIGN :219-225 vs `wd24adv_ioctl.h` | unknown ioctl `-ENOTTY` |

### P1 — works for a first X, wrong for a desktop driver

| Gap | Evidence | fbtest case |
|---|---|---|
| `s6d_cmap=1` needs `s6d_bind=0`; second `/dev/fb0` open `-EBUSY` | `:51-56`, `:2560-2561`; `wd24adv_dac_entry.h:65-73,162-171` | `second open EBUSY` |
| `fb_setcolreg` never programs the DAC even when cmap=1; only `fb_setcmap` | `:3490-3504` | source scan |
| `yres_virtual == yres` and `ypanstep=0` (640) make `FBIOPAN_DISPLAY` fail in generic `fb_pan_display` before CR0C/CR0D | `:3659-3660`, `:3689-3693`; pan hook `:3529-3556`; `wd24adv_fbops.h:41-64` (datasheet **10.12**) | `yoffset 1` / `xoffset 1` `-EINVAL` |
| 13h `smem_len=64000` vs mmap window 65536 | `:3686`; `wd24adv_13h_map.h:5-11,51-56` | `13h mmap(64000) rounds to 64K` |
| `smem_start=0`, `screen_base=NULL` → read/write `-ENODEV` | `:3646`, `:3685` | `read/write /dev/fb0 ENODEV` |
| Blank: every `FB_BLANK_*` except UNBLANK is SR01 bit 5. No vsync wait. No panel/backlight | `:3507-3523`; `wd24adv_core.c:618-621`; INSTALL.txt :49-50 | `FBIOBLANK` 0–4 |
| mmap only the visible frame (`0x4b000`), not 1 MB VRAM from the design | `wd24adv_s6d.h:23-24`; DESKTOP-DESIGN :254-255 | GET `smem_len` |
| One VMA; munmap-then-close does not end the 640×480 dual-window | `:2360-2362`, `:2651-2653` | cycles + extra |
| `FBINFO_VIRTFB` with no RAM shadow | `:3645` | source scan |
| Driver does not `KDSETMODE` on X open (except 13h hold at mode set) | `:704-717`, `:2545-2614`; runbook :60-62 | `KDSETMODE` GRAPHICS/TEXT |
| `pixclock` / timings are 0 | `:3649-3676` | GET var |

### P2 — polish / later milestones

| Gap | Evidence |
|---|---|
| `fb_cursor` / `fb_sync` / `fb_destroy` / `fb_get_caps` NULL | ops `:3559-3590`; PRODUCT M5: `fb_cursor` not connected |
| imageblit depth≠1 dropped; 13h draw ops no-op | `:3070`, `:2673-2676` |
| No APM; `IOC_MODEINFO` reserved | INSTALL.txt :42-46; `wd24adv_ioctl.h:30-31` |
| Runbook `:34-40` still describes baseline `7da0fffe` with **neither** `fb_setcolreg` nor `fb_setcmap`; this branch always installs `fb_setcolreg` | docs drift |

What already matches a working Xfbdev client: packed 8 bpp
PSEUDOCOLOR, `line_length` 640, GET fix/var, PUT on matching geometry,
one mmap of `smem_len`, `s6d_bind=0` so vgacon stays, `KDSETMODE` left
to X.

---

## 5. `platform_device` + `dev_pm_ops` architecture (follow-up driver PR)

Do **not** implement this in this PR. Sibling `wd90c24fb` is the only
in-tree video PM pattern. Cite it; do not copy panel writes until a
gated 755C measurement exists (`docs/WD24ADV-PRODUCT.txt:30-33,112-115`;
`docs/WD24ADV-DESKTOP-DESIGN.md:32-36,494-505`).

### 5.1 Sibling reference (do not modify `wd90c24fb`)

Dummy platform glue after `register_framebuffer`
(`modules/wd90c24fb/wd90c24fb_main.c:1473-1481`):

```
DEFINE_SIMPLE_DEV_PM_OPS(wd_pm_ops, wd_pm_suspend, wd_pm_resume);
platform_driver  name "wd90c24fb", .pm = pm_sleep_ptr(&wd_pm_ops)
platform_device_register_simple("wd90c24fb", -1, NULL, 0)
```

Linux 6.18 `DEFINE_SIMPLE_DEV_PM_OPS` / `SYSTEM_SLEEP_PM_OPS` wires the
**same two functions** to:

| `dev_pm_ops` slot | Sibling function | Lines |
|---|---|---|
| `.suspend` / `.freeze` / `.poweroff` | `wd_pm_suspend` | :1262-1285 |
| `.resume` / `.thaw` / `.restore` | `wd_pm_resume` | :1287-1312 |

There are no separately named freeze/thaw/poweroff/restore symbols.

**Suspend policy** (`:1238-1244`, `:1272-1281`): before the APM BIOS
call, hand back **BIOS text + BIOS outputs + panel power**, then
re-`save_vga` so later rmmod still has a snapshot.

**Resume policy** (`:1302-1307`): full 640x480x8 mode set; on failure
unregister the fb and stay in text.

Kernel already keeps the platform symbols for OOT modules
(`config/ksyms-keep.txt:7,37-39`): `__platform_driver_register`,
`platform_device_register_full`, `platform_device_unregister`,
`platform_driver_unregister`, plus `console_blank_hook` (`:14`).
`docs/HARDWARE.md:140` notes the older `platform_device_register`
helper is **not** exported; use `platform_device_register_simple` /
`platform_device_register_full` as the sibling does.

### 5.2 What the follow-up `wd24adv` PR should add

**P0 — APM can see the driver; fail closed**

1. After a successful live S6d `register_framebuffer`, register
   `platform_driver` + `platform_device_register_simple("wd24adv", …)`
   (sibling `:1473-1481`). Prefer parenting `framebuffer_alloc` on that
   device instead of `NULL` (`wd24adv_main.c:3639`).
2. `DEFINE_SIMPLE_DEV_PM_OPS` with **named wrappers** so freeze / thaw /
   poweroff / restore are explicit even if they alias:
   - **suspend / freeze / poweroff:** `console_lock`; existing S6d stop
     (unmap, end dual-window, PR31 bit 7 off — `wd24adv_s6d_fault.h`
     stop order); `wd24_vc_release_graphics` if held; `wd24_restore_all()`
     (`wd24adv_core.c:1009-1044`); re-save vgastate like sibling
     `:1273-1280`. **Do not write PR19 / PR57 / PR4 bit 5** — they were
     never changed (`wd24adv_core.c:1039`; `docs/WD24ADV-REGS.txt:10-11,57-62`).
   - **resume / thaw / restore:** default **stay in text**
     (INSTALL.txt:44-45) **or**, after a measured `apm -s` on the 755C,
     re-run the proven `640x480-8` plan and re-arm S6d. Fail → text,
     unregister fb (sibling `:1304-1307`).
3. Zap mappings with the existing S6d fault-stop order
   (`wd24adv_s6d_fault.h:179-183`): quiesce → unmap → end-session →
   unregister → text-restore.
4. Hold `console_lock` around VT/text restore (sibling `:1271-1283`;
   wd24adv already uses it in `hw_run`).
5. Host tests: a mock PM cycle that only calls existing restore, **without**
   `wd_panel_off`, until panel writes are gated.
6. Live gate: `docs/HW-CHECKLIST.md` §1.5 / §5 on **wd24adv**, serial,
   trial still on.

**P1 — Resume into graphics + VT**

1. `s6d_bind=1`: fbcon redraw after the mode set.
2. `s6d_bind=0`: keep vgacon; re-hold `KD_GRAPHICS` only for 13h
   (`wd24adv_main.c:704-717`).
3. Re-arm dual-window **after** the mode set; do not leave PR31 bit 7
   across the BIOS call (`wd24adv_s6.h:19-22`; `docs/WD24ADV-REGS.txt:39`).
4. Document that a live Xfbdev across suspend is unproven; X must remap.
5. `apm -s` (RAM) vs `apm -S` (standby): same text hand-back; resume
   may be shallower (`tools/apm` `APM_IOC_SUSPEND` / `APM_IOC_STANDBY`).
6. Hibernate on this machine is BIOS PHDISK, not kernel freeze/restore
   (`docs/HARDWARE.md:36`). Treat `.freeze` / `.restore` as aliases
   unless `CONFIG_HIBERNATION` appears.

**P2 — Panel power, backlight, DPMS (blocked on hardware)**

1. **Do not** enable PR57 / PR19 writes until a live script shows the
   backlight actually off. Sibling already failed that on this 755C
   (`docs/WD90C24.md:255-260`; `docs/HW-CHECKLIST.md:238-239`).
2. If a sequence is found: gate it; keep PNLOFF-before-PR19 order
   (`modules/wd90c24fb/wd90c24_hw.c:606-611`); 100 ms steps
   (`wd90c24_hw.h:229-230`; `stage0/README.md:126-127` “datasheet panel
   power delays (~100 ms)”); restore via something equivalent to
   `wd_restore_panel`.
3. Backlight: measure Fn+F3 / EC vs PR57 vs APM `console_blank_hook`
   with the battery installed (`docs/HW-CHECKLIST.md:100-103`).
4. CRT: `output=` is sibling-only; wd24adv still refuses CRT
   (`wd24adv_main.c:4012-4014`).
5. DPMS: do not rewrite CRTC sync (`wd24adv_main.c:3507-3509`;
   INSTALL.txt:49-50).
6. PRODUCT M6: 800x600x4 + blank + DPMS + APM as its own milestone.

---

## 6. ThinkPad 755C LCD / panel-power / APM (verified vs not)

### 6.1 BIOS/POST panel state (live-verified; wd24adv never writes it)

| Item | Live value | Meaning | Citations |
|---|---|---|---|
| PR18 (CR 31) | `C7h` | single TFT, LCD-only | `wd24adv_core.h:99`; `docs/s4-live-2026-11-05.txt:9` |
| PR19 (CR 32) | `54h` | b4 LCD on, b5 CRT off, b3:2 centre | `wd24adv_core.h:87-100`; `wd24adv_modes.c:12-16`; `docs/WD24ADV-REGS.txt:59-62` |
| PR1B (CR 34) | reads `A0h` | panel regs readable | `wd24adv_core.c:427-431` |
| 3CC bit 0 | 1 | colour CRTC at 3D4 | `wd24adv_core.c:361-364` |

Load/mode **refuse** unless that triad holds (`wd24adv_core.c:356-372`,
`:407-438`). PR18 / PR19 data are **never written**
(`docs/WD24ADV-REGS.txt:10-11,57-62`).

### 6.2 Power / backlight (sibling sequence; **not** in wd24adv)

Power-down, and only while PR19 LCD enable stays set so PNLOFF is
heard (`docs/WD90C24.md:87-90`):

1. **PR57 bit 2 = 0** — PNLOFF / panel power (`wd90c24_hw.h:77`;
   `PR57_PNLOFF=0x04`)
2. **PR4 bit 5 = 1** — tri-state flat-panel pins (`wd90c24_hw.h:76`;
   `PR4_FP_TRISTATE=0x20`; `wd24adv_core.h:92`)
3. **PR19 bit 4 = 0** — LCD interface off (`wd90c24_hw.h:78`)

Then optional APM display standby via `console_blank_hook`. Power-up is
the reverse with **100 ms** between steps.

**Hardware result on this 755C:** that sequence **does not cut the
CCFL**. Fn+F3 does. APM display standby “probably needs the battery”.
BIOS returned `apm: set display: Unrecognized device ID`
(`docs/WD90C24.md:255-260`; `docs/HW-CHECKLIST.md:238-239`). **Parked.**

wd24adv blank is sequencer only: `wd24_screen_on` writes SR01 bit 5
(`wd24adv_core.c:618-621`, “hw.c 354”; `wd24adv_fbops.h:4-5,20`). That
is the VGA sequencer clocking-mode bit `vga16fb` also uses. Equating
every VESA DPMS level to this bit is **driver policy, not a WD90C24
datasheet section**.

### 6.3 APM on the 755C

| Layer | Status | Citation |
|---|---|---|
| Machine | APM BIOS, **no ACPI**; Fn+F4 RAM, Fn+F12 disk (0xA0 / PHDISK) | `docs/HARDWARE.md:36`; `docs/ROADMAP.md:69-77` |
| Kernel | `CONFIG_APM`, `/proc/apm`, `/dev/apm_bios`; `CONFIG_APM_DISPLAY_BLANK=y` | `docs/HARDWARE.md:36`; `config/kernel-drivers.fragment` |
| Userspace | `apm-tools.tcz` | `-s` suspend, `-S` standby |
| QEMU | SeaBIOS APM 1.2; suspend returns immediately but still runs device PM | `tests/harness.py`; `docs/EMULATORS.md` |
| Real 755C | `apm -s` / Fn+F4 **unchecked** | `docs/HW-CHECKLIST.md:115-125,213-221`; `docs/WD90C24.md:14,274` |

If APM suspends while S6d is live **with no `struct device`**, the BIOS
sees graphics + unlocked banks + possible PR31 bit 7, not text. That is
the failure mode INSTALL.txt is avoiding.

`wd24_restore_all()` already restores in `wd90c24fb` `wd_restore_text`
order **minus panel** (`wd24adv_core.c:1009-1044`). Note at `:1039`:
*“wd_restore_panel() omitted: PR19, PR57, PR4 b5 were never changed”*.

**Naming clash:** wd24adv stages S4/S5 are on-screen BITBLT
(`docs/s4-live-2026-11-05.txt`, `docs/s5-live-2026-11-05.txt`), **not**
power management. Sibling “stage 4/5” in `docs/WD90C24.md:13-14` is
LCD + APM.

---

## 7. Register citation table

Every WD90C24 register named in this document. **V** = live-verified on
this 755C; **S** = sibling implements; **G** = wd24adv guard
allows/refuses; **U** = UNPROVEN / needs datasheet or HW; **F** = HW
test failed. “requires datasheet verification” means this repo does not
cite a numbered WD90C24 section for that claim.

| Register | Role in this audit | Status | Exact citations |
|---|---|---|---|
| **SR01 bit 5** (`0x20`) | blank / screen off | **G**; standard VGA | `wd24adv_fbops.h:4-5,20-32`; `wd24adv_core.c:618-621`. **No numbered WD90C24 section** in-repo. Mapping all DPMS levels to this bit **requires datasheet verification** (policy, not DS). |
| **CR0C / CR0D** | refresh start / pan / 13h flip | **V** | `wd24adv_fbops.h:5-7`; `wd24adv_ioctl.h:64-65`; datasheet **10.12**. Byte = register×4 in doubleword 8 bpp is **vga16fb_pan_var**, not a WD section. |
| **3DA bit 3** | vertical retrace | **V** | `wd24adv_fbops.h:8`; datasheet **15.8** |
| **DAC 3C6/3C7/3C8/3C9** | cmap | **V** (VGA) | `docs/WD24ADV-REGS.txt:26`; `wd24adv_dac_entry.h`. VGA model, **not a WD datasheet section**. |
| **PR0A** (GR 09) | CPU window / 13h bank | **V** | `docs/WD24ADV-REGS.txt:43`; `wd24adv_core.h:55` |
| **PR0B** (GR 0A) | write bank (S6) | **V** | `docs/WD24ADV-REGS.txt:44`; `wd24adv_s6.h` |
| **PR1 bits 5:4** | linear aperture | **never** | `wd24adv_core.h:16,94`; `docs/WD24ADV-REGS.txt:45`; DESKTOP-DESIGN :39 |
| **PR1 bit 3** | PR0B split | **V** S6 only | `wd24adv_core.h:80`; `wd24adv_s6.h:21` |
| **PR4 bit 5** | tri-state panel pins | **G refuse**; sibling **S** | `wd24adv_core.h:60,92`; `docs/WD24ADV-REGS.txt:47`; sibling `wd90c24_hw.h:76` |
| **PR18** (CR 31) | FP status | **V** `C7h`; never written | `wd24adv_core.h:69,99`; `docs/WD24ADV-REGS.txt:59-62` |
| **PR19** (CR 32) | LCD/CRT/centre | **V** `54h`; never written by wd24adv | `wd24adv_core.h:87-91,100`; `docs/WD24ADV-REGS.txt:10-11,59-62` |
| **PR1B** (CR 34) | FP unlock `A0`; shadow key `06` forbidden | **V** reads `A0`; latch-while-closed **U** | `wd24adv_core.c:175-182,385-387`; `docs/WD24ADV-REGS.txt:55`. Latch claim **requires datasheet verification**. |
| **PR31** (SR 11) | system interface; b7 R/W split | **V** live packed-8 `5Dh` | `wd24adv_core.h:76-77`; `wd24adv_modes.c:72`; `wd24adv_s6.c:168-170`; `docs/WD24ADV-REGS.txt:39`. Sibling/XFree86 template `5Ch` (`wd90c24_hw.c:345`; `docs/WD90C24.md:46-47`) **does not match** this 755C’s packed-8 value. |
| **PR31 bit 7** | dual-window COPY | **V** S6/S6b | `wd24adv_s6.h:19-22`; `wd24adv_s6b.h:8-24` |
| **PR57 bit 2** | PNLOFF / panel power | **G refuse**; sibling **S**; backlight cut **F** | `wd24adv_core.h:14-15,82`; `docs/WD24ADV-REGS.txt:59`; sibling `wd90c24_hw.h:77`. Equating PNLOFF to CCFL off **failed on this panel** and **requires datasheet verification** before any wd24adv write. |
| **PR3 bits 4:3** as start 16–17 | page flip | **U** | `wd24adv_flip.h:15`; `wd24adv_modes.c:86` UNPROVEN |
| **PR68 bits 4:3** | VCLK select | **G** only if `allow_clock` | `wd24adv_core.c:127-130`; MCLK bits 2:0 **never** (`docs/WD90C24.md:51-54`) |
| **23C0h** | BITBLT/cursor block select | **V** S1/S2 | `wd24adv_s1.h`; `docs/WD24ADV-REGS.txt:59` (cursor block never written on the text path) |
| **PM ports 24h–27h, 0D00h, CMOS** | EC/PM | **not representable** | `wd24adv_core.h:15-16`; DESKTOP-DESIGN :37 |

Unverified if cited as a WD90C24 fact: SR01 as VESA hsync/vsync
suspend; CR0C unit = byte/4 (vga16fb analogy); blank without a vsync
wait; PR57 = backlight on this TFT.

---

## 8. Prioritized checklist (driver PR after #14)

Copy this into the follow-up PR. Do not start it from this audit PR.

### P0

- [x] `platform_driver` + dummy `platform_device` named `wd24adv` (`04abc4b`)
- [x] Parent `framebuffer_alloc` on that device (`04abc4b`)
- [x] `dev_pm_ops`: suspend/freeze/poweroff → text hand-back (`04abc4b`; not yet `wd24_restore_all`)
- [x] Resume/thaw/restore default: **stay in text** until `apm -s` is measured on the 755C
- [ ] Unmap every VMA before the BIOS call (existing S6d stop order)
- [ ] `s6d_cmap=1` as a load default for X, or document why BIOS DAC is the X palette
- [ ] Preserve `FB_ACTIVATE_TEST` in `s6d_fb_check_var` (stop copying `activate`)
- [ ] Disable or pause the trial while `/dev/fb0` is held (PRODUCT M7)
- [ ] Live mmap paint that `memcpy`s across 64 KiB boundaries without SIGBUS, or a documented X-side constraint
- [ ] Host test of the PM cycle against `wd24_restore_all` only (no PR57)

### P1

- [ ] Optional resume-to-`640x480-8` behind a measured gate
- [ ] Re-arm dual-window after resume; PR31 bit 7 off across the BIOS call
- [ ] `FBIOPAN_DISPLAY`: either publish `yres_virtual` that allows a pan, or keep virtual=visible and leave pan as `-EINVAL` with the GET contract documented
- [ ] `fb_setcolreg` programs the DAC when `s6d_cmap=1`, or fbcon is kept off
- [ ] VT: `KD_GRAPHICS` hold documented for bind=0 + X; restore `KD_TEXT` on last close / suspend
- [ ] QEMU `apm -s` against the new platform device (SeaBIOS returns immediately; still exercises callbacks)

### P2

- [ ] Panel/backlight: **new live measurement only**; do not copy sibling PR57/PR19
- [ ] DPMS CRTC sync: leave unimplemented unless a cited sequence exists
- [ ] `WD24ADV_IOC_CAPS` / `SUBMIT` for TinyX accel (DESKTOP-DESIGN S7+)
- [ ] `fb_cursor` connected (PRODUCT M5)
- [ ] mmap of 1 MB VRAM (DESKTOP-DESIGN :254-255) after the visible-frame path is solid
- [ ] Update `docs/s6d-xfbdev-runbook.txt` so it matches this branch’s `fb_setcolreg`

---

## 9. How `tools/wd24-fbtest` maps to this audit

| Audit item | Host mock | Live `/dev/fb0` |
|---|---|---|
| GET fix/var contract | `test_fbtest` | `wd24_fbtest --device /dev/fb0` |
| PUT NOW / TEST / reject | yes | yes |
| cmap=0 vs cmap=1 | `--cmap` | depends on module param |
| blank 0–4 = SR01 bit 5 | yes | yes |
| pan refused | yes | yes |
| mmap + cycles + `-ENODEV` after unbind | yes | unbind needs rmmod |
| `PRESENT while mapped` | valid `LETTER2X`/`DIRECT` + 64000-byte src → `-EBUSY` | same (`04abc4b` live: 60/60) |
| `KDSETMODE` | mock VT | `--vt /dev/ttyN` |
| `platform_device` + `dev_pm_ops` present | source scan of `wd24adv_main.c` | — |

Not cloned from existing tests: SR01 bit math (`test_fbops.c`),
`lock_fb_info` void (`test_fb_api_61857.c`), DAC 3C9 model
(`test_cmap_*`), SETWIN fault plan (`test_s6d_fault.c`), launch-script
argv (`test_xfbdev_launch.sh`).

---

## 10. What this audit PR must not do

- Write PR57, PR19, PR18, PR4 bit 5, PR1 aperture bits, PR68/PR69, or
  PM ports 24h–27h / 0D00h / CMOS (`docs/WD24ADV-DESKTOP-DESIGN.md:32-39`;
  `docs/WD24ADV-REGS.txt:57-62`).
- Copy sibling `wd_panel_off` / `wd_apm_standby` without a cited 755C
  pass (`docs/WD90C24.md:255-260`).
- Enable `allow_routing` (`wd24adv_main.c:4012-4014`).
- Claim PNLOFF turns this CCFL off.
- Touch `modules/wd24adv/`, `modules/wd90c24fb/`, `tools/wd24-validate/`,
  `tools/wd24-vm-rig/`, or `packaging/`.
