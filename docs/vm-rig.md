# WD90C24 QEMU virtual testing rig

Self-contained tree under `tools/wd24-vm-rig/`. It does not change
`wd24adv`, `wd90c24fb`, `tools/wd24-validate/`, or packaging.

The guest is `qemu-system-i386 -M isapc -cpu 486 -m 36` with a WD90C24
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

## Live run (this VM)

Guest: `qemu-system-i386 -M isapc -cpu 486 -m 36 -accel tcg` with device
`wd90c24`. Kernel `6.18.57-wd24vm` `CONFIG_M486`. Module vermagic
`6.18.57-wd24vm mod_unload 486`.

| check | result | measured |
| --- | --- | --- |
| QEMU `wd90c24` device | PASS | listed on ISA bus |
| host `test_model` | PASS | `field_millihz=70086 latches=1` |
| host `test_analyze` | PASS | magenta fixture 256 px |
| live insmod 13h | PASS | `live mode 320x200-8: 0`, mismatches 0 |
| VAL page0 | PASS | `cr0c=00 pr0a=10 edges=1 sum=0` |
| VAL page1 | PASS | `cr0c=40 pr0a=20 edges=1 sum=0` |
| VAL page2 | PASS | `cr0c=80 pr0a=00 edges=1 sum=0` |
| VAL markers | PASS | `cards=5 readback=0` |
| VAL strobe | FAIL | `holds=6 fields=0` — 35 consecutive 3DA edges in userspace on TCG did not complete; latch itself passed |
| FLIP=1 sprite fixture | PASS | 8 flips, `cr0c` 00/40/80 |
| FLIP=0 sprite fixture | PASS | 8 draws on the scanned page |
| sprite magenta/cyan/torn | PASS | **(255,0,255)=0 (0,255,255)=0 torn=0** over 62 fields. Index 5 in the default 6-bit CGA DAC records as (170,0,170); that is the fixture body/hole colour, not a (255,0,255) punch-through. |
| first 13h field | PASS | `13h-solid` after the mode set (BIOS text fields first) |
| rmmod text restore | PASS | `live text: 0` mismatches 0 |
| see-through off-hardware | **no** | holes filled; LCD blending is unmodeled |

See-through / glass sprites did not reproduce on this QEMU model in either
flip mode: no (255,0,255) punch-through and no torn scanlines. The fixture
stores hole pixels as CGA index 5, which the 6-bit DAC records as
(170,0,170); those dots are drawn into VRAM, not LCD blending. That is an
off-hardware result, not a 755C pass.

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
