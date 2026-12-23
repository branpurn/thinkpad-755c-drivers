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
legal IWAD and is omitted from the 36 MiB guest unless
`WD24X_INCLUDE_IWAD=1`. Copyrighted Doom WADs are not fetched or committed.

## Live run against 5475662 (this VM)

Guest: `qemu-system-i386 -M isapc -cpu 486 -m 36 -accel tcg` with device
`wd90c24`. Kernel `6.18.57-wd24vm` `CONFIG_M486`. Module vermagic
`6.18.57-wd24vm mod_unload 486`. Driver is `5475662` (`wd24adv.ko` rebuilt
out of tree; this tree does not edit `modules/wd24adv/`). 331 captured
fields.

**20 PASS / 2 FAIL / 1 SKIP** (22 checks)

| check | result | measured |
| --- | --- | --- |
| host `test_model` | PASS | packed8 + PR1 split + `field_millihz=70086` |
| host `test_analyze` | PASS | desktop classifier + magenta fixture |
| `wd24adv.ko` i486 build | **FAIL** | stock `Kbuild` `-Werror=frame-larger-than=1280` rejects `s6d_cmap_publish` (`frame size of 1548 bytes is larger than 1280 bytes`). Live `.ko` was produced with a rig-only 2048-byte override; sources were not patched. |
| `trial=0` 640×480 load | PASS | `640x480-8 set: trial=0, mode stays until text or rmmod`; `WD24-LIVE-640-RC=0` |
| 640×480 Mode load | PASS | mismatches 0 |
| `FB_ACTIVATE_TEST` | PASS | `activate_test rc=0 errno=0 activate_out=2` |
| `FBIOPUTCMAP` | PASS | `cmap_put=0`; capture shows remapped teal split + magenta marker |
| 64 KiB mmap scan | PASS | `banks=5 bytes=307200 bad=0 sigbus=0` |
| second `/dev/fb0` while mapped | PASS | `open2_while_mapped fd=-1 errno=16` (`EBUSY`) |
| reopen `/dev/fb0` after close | PASS | `open3_after_close fd=3 errno=0`. 5475662 closed the cmap-publish `-EIO`. |
| `wd24_fbtest --device /dev/fb0 --cmap` | **FAIL** | opened `/dev/fb0` (no `-19`). No `wd24_fbtest live:` summary: `Bus error`, `WD24-FBTEST-RC=135`. Five printed FAILs, 45 silent passes before the crash (see below). |
| `s6d_bind=0` | PASS | fbcon did not steal `/dev/fb0` during the mapped scan |
| PARTIAL fake 2-page | PASS | `frames=16 stale=0` |
| PARTIAL fake 3-page | PASS | `frames=16 stale=0` |
| PARTIAL device 3-page | PASS | `frames=16 stale=0 age=3 supported=1`. Capture is a single white box, no trail. |
| VAL page0/1/2 + markers | PASS | `cr0c=00/40/80 pr0a=10/20/00`; `cards=5 readback=0` |
| VAL strobe | PASS | `holds=6 fields=210 readback=0` |
| FLIP=1 sprite fixture | PASS | 8 flips, `cr0c` 40/80/00 |
| FLIP=0 sprite fixture | PASS | 8 draws on the scanned page |
| sprite (255,0,255) / cyan / torn | PASS | **0 / 0 / 0** over 331 fields (`vga_magenta=65904` is index-5 6-bit DAC, not punch-through) |
| rmmod text restore | PASS | `live text: 0` after 640 and after 13h |
| Freedoom / `wd24x-doom` | SKIP | tiny i486 kernel has no ATA/FAT; 28 MiB IWAD is not in the 36 MiB RAM disk |

5475662 closed the 640×480 mapped reopen (`open3 errno=0`). Stock i486
module compile still hits the module's own 1280-byte frame cap because
`s6d_cmap_publish` now keeps two 768-byte DAC buffers. `wd24_fbtest`
now gets past open and dies later. This rig did not patch
`modules/wd24adv/`.

`wd24_fbtest` printed FAILs (passes are silent until the missing
summary line):

1. `FAIL FLIP 640x480 ENODEV (got -14 want -19)`
2. `FAIL read /dev/fb0 ENODEV (got -22 want -19)` plus `fb_WARN_ON_ONCE(!info->fbops->fb_read)`
3. `FAIL write /dev/fb0 ENODEV (got -22 want -19)` plus `fb_WARN_ON_ONCE(!info->fbops->fb_write)`
4. `FAIL mmap write/readback` (`S6d: fault off=10000: -5`)
5. `FAIL PRESENT while mapped` then `Bus error`

Reconstructed tally at the crash: **45 passed, 5 failed**, then SIGBUS
before `wd24_fbtest live: N passed, M failed, K skipped`.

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

## FLIP=1 vs FLIP=0

The guest runs `sprite_fixture` twice (`FLIP=1` then `FLIP=0`) through
the same `/dev/fb0` mmap and `WD24S6D_IOC_FLIP` path as `wd24x-doom`.
Freedoom 0.13.0 is 28 MiB and is not packed into the 36 MiB guest
unless `WD24X_INCLUDE_IWAD=1`. `build-vm.sh` still fetches the legal
IWAD for host-side use. `wd24x-doom` is built and included; it runs
only when that IWAD is present.

The QEMU device latches CR0C/CR0D on retrace in both flip modes.
See-through sprites that exist only as LCD blending will not appear
here; a zero magenta/torn count off-hardware is that result, not a
755C pass. The fixture draws hole pixels as index 255 (full-scale
magenta after `v*255/63`) so a leaked punch-through is counted.
