# wd24-fbtest: Tiny Core Xfbdev / fbdev compliance

Host-mock unit tests and a live `/dev/fb0` tool for `wd24adv` S6d. They
exercise what Tiny Core's `Xfbdev` (kdrive fbdev) and a standard Linux
fbdev client issue, without modifying `wd24adv`, `wd90c24fb`,
`tools/wd24-validate/`, `tools/wd24-vm-rig/`, or `packaging/`.

The desktop and power-management audit that these cases map onto is
`docs/desktop-pm.md`.

## Build and run (host, zero hardware)

```
make -C tools/wd24-fbtest test
```

That builds `test_fbtest` and runs the ABI model, a source-contract scan
of `wd24adv_main.c`, and three mock suites (640x480 cmap=0, 640x480
cmap=1, 320x200-8).

```
make -C tools/wd24-fbtest wd24_fbtest
./tools/wd24-fbtest/wd24_fbtest --mock
./tools/wd24-fbtest/wd24_fbtest --mock --cmap
./tools/wd24-fbtest/wd24_fbtest --mock --mode 320x200-8
```

## Live (QEMU VM rig or 755C)

After `wd24adv` has registered `/dev/fb0` (`s6d=1 s6d_fbcon=1 s6d_bind=0`):

```
./wd24_fbtest --device /dev/fb0
./wd24_fbtest --device /dev/fb0 --vt /dev/tty1
```

`--vt` is optional. Xfbdev itself issues `KDSETMODE KD_GRAPHICS` on a
free VT; this tool only does that when a VT path is given.

## What is covered

| Case | Mock | Live |
|---|---|---|
| `FBIOGET_FSCREENINFO` / `FBIOGET_VSCREENINFO` contract | yes | yes |
| `FBIOPUT_VSCREENINFO` identity `FB_ACTIVATE_NOW` | yes | yes |
| `FB_ACTIVATE_TEST` vs `NOW` (check_var copy clobber) | yes | GET after PUT |
| Mode reject (`xres+1`, bpp 16) | yes | yes |
| `FBIOPUTCMAP` / `FBIOGETCMAP` (cmap=0 `-EINVAL`, cmap=1 DAC) | yes | yes |
| `FBIOBLANK` levels 0–4 (all non-zero = SR01 bit 5) | yes | yes |
| `FBIOPAN_DISPLAY` origin / yoffset 1 / xoffset 1 | yes | yes |
| `mmap` `smem_len`, readback, second map `-EBUSY` | yes | yes (`paint_ok` uses `volatile` at `0xffff`/`0x10000` so gcc -O2 does not store-merge across 64 KiB banks) |
| `WD24S6D_IOC_PRESENT` while mapped | yes (`LETTER2X`/`DIRECT` + 64000-byte src, then `-EBUSY`) | yes |
| `open`/`mmap`/`munmap`/`close` cycles | yes | yes |
| mmap/open after unbind `-ENODEV` | yes | no (needs rmmod) |
| `KD_GRAPHICS` / `KD_TEXT` | yes | if `--vt` |
| `read`/`write` of `/dev/fb0` `-ENODEV` | yes | yes |

## What is already tested elsewhere (not cloned)

- SR01 / CR0C bit math: `modules/wd24adv/tests/test_fbops.c`
- `lock_fb_info` void ABI: `test_fb_api_61857.c`
- DAC 3C9 sequence: `test_cmap_*.c`
- fault-bank SETWIN plan: `test_s6d_fault.c`
- Xfbdev launch argv: `test_xfbdev_launch.sh`

## Current driver behaviour the mock encodes

`s6d_fb_check_var` copies `*var = info->var`
(`modules/wd24adv/wd24adv_main.c:3476-3477`), and setup publishes
`activate = FB_ACTIVATE_NOW` (`:3674`). Linux 6.18 `fb_set_var` then
treats a `FB_ACTIVATE_TEST` PUT whose geometry matches as `NOW` and
calls `fb_set_par`. The mock counts that `set_par` so a later driver
fix (preserve `activate`) will fail this named case on purpose.
