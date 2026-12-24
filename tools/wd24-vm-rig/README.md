# WD90C24 virtual testing rig

See `docs/vm-rig.md` for the modeled/unmodeled table and citations.

```
sh tools/wd24-vm-rig/run-rig.sh
sh tools/wd24-vm-rig/qemu/build-qemu.sh
sh tools/wd24-vm-rig/build-vm.sh
sh tools/wd24-vm-rig/live-run.sh
```

Live proof (64 MiB guest): Tiny Core-shaped `wd24adv-6.18.57.tcz` +
`wd24adv-tools.tcz` on the ISA IDE disk, 640×480 desktop stress,
Freedoom `DEMO1` (`-timedemo demo1`, 220 frames, 3-page FLIP), return
to 640×480, FBIOBLANK/VT, then `rmmod` text. Host
`analyze/doom_demo_audit.py` requires a status-bar HUD on every
post-wipe gameplay field and real playfield motion.
