# Tiny Core packaging for wd24adv

This tree ships **wd24adv** as Tiny Core 32-bit i486 `.tcz` extensions.
The builder lives under `packaging/tcz/` and does not modify kernel
sources, `wd90c24fb`, or the validation/QEMU rigs. The stable
framebuffer driver stays in `fb-wd90c24.tcz`; these archives never
overwrite it.

A loadable kernel module still needs vermagic
`6.18.57-tc755x mod_unload 486` from the floppy kernel tree. The CI
compile is an i486 out-of-tree check against pinned Linux 6.18.57
headers. It catches missing prototypes and bad exports. It does not
replace a floppy-tree build.

## What is produced

From the repository root:

```
make -C packaging/tcz module      # optional: i486 compile check
make -C packaging/tcz tcz         # build archives
make -C packaging/tcz verify      # unsquashfs / md5 / .info / wd90c24fb guard
```

Or, with a module that already exists at `modules/wd24adv/wd24adv.ko`:

```
sh packaging/tcz/build-tcz.sh --ko modules/wd24adv/wd24adv.ko
sh packaging/tcz/verify-tcz.sh
```

`--stub` writes a layout fixture whose `.ko` is not a module and must
not be loaded.

Output directory: `packaging/tcz/out/`.

| file | role |
|---|---|
| `wd24adv-<kver>.tcz` | `wd24adv.ko` at `/usr/local/lib/modules/<kver>/kernel/drivers/video/fbdev/wd24adv.ko` |
| `wd24adv-<kver>.tcz.dep` | `modutils.tcz` |
| `wd24adv-<kver>.tcz.info` | Tiny Core metadata (Title, Description, Version, Author, Original-site, Copying-policy, Size, Extension_by, Tags, Comments, Change-log, Current) |
| `wd24adv-<kver>.tcz.list` | sorted file list, paths start with `/` |
| `wd24adv-<kver>.tcz.md5.txt` | `md5sum` of the archive |
| `wd24adv-tools.tcz` (+ `.dep` `.info` `.list` `.md5.txt`) | validation/userland tools; `libwd24` header + `libwd24.a` (and `wd24-partial` when `tools/libwd24` is present) |

The module extension's `/usr/local/tce.installed/wd24adv-<kver>` hook
runs `depmod -a` (and `depmod -a -b /usr/local` when the packaged
module tree exists). It does **not** `insmod` or `modprobe`. Dry-run
or live load is a later command.

`verify-tcz.sh` fails if `wd90c24fb` appears in a squashfs listing or
`.list` / `.dep`. `--self-test` plants a fake `wd90c24fb.ko` and
checks that the guard would catch it.

Reproducible squashfs flags: xz, `-all-root`, `-mkfs-time` /
`-all-time` from `SOURCE_DATE_EPOCH` (default `1767225600`).

## CF card layout

Tiny Core (and this repo's tc32 floppy + IDE/CF disk) loads extensions
from a `tce` directory. On a CompactFlash partition that directory is
usually the first FAT or ext filesystem the boot scripts find.

```
<cf-root>/
  tce/
    onboot.lst
    optional/
      modutils.tcz
      modutils.tcz.dep
      modutils.tcz.info
      modutils.tcz.md5.txt
      wd24adv-6.18.57-tc755x.tcz
      wd24adv-6.18.57-tc755x.tcz.dep
      wd24adv-6.18.57-tc755x.tcz.info
      wd24adv-6.18.57-tc755x.tcz.list
      wd24adv-6.18.57-tc755x.tcz.md5.txt
      wd24adv-tools.tcz
      wd24adv-tools.tcz.dep
      wd24adv-tools.tcz.info
      wd24adv-tools.tcz.list
      wd24adv-tools.tcz.md5.txt
```

Copy every sidecar file next to the `.tcz`. `tce-load` uses `.dep`
when it is present. tc32's loader does not always read `.dep`, so
`onboot.lst` order still matters.

Do **not** place `fb-wd90c24.tcz` on the same `onboot.lst` as
`wd24adv-<kver>.tcz`. Only one WD90C24 driver may be loaded.
`wd24adv` refuses to load while `wd90c24fb` is already in.

## onboot.lst

`tce/onboot.lst` is one extension name per line. `modutils.tcz` must
come first so `insmod` / `depmod` exist:

```
modutils.tcz
wd24adv-6.18.57-tc755x.tcz
wd24adv-tools.tcz
```

After boot, `tce-load` mounts each archive and runs
`/usr/local/tce.installed/<name>`. For the module extension that is
`depmod -a` only. The module stays unloaded until:

```
modprobe wd24adv
```

or an explicit `insmod` of the path under
`/usr/local/lib/modules/<kver>/kernel/drivers/video/fbdev/`. With no
parameters the driver is a dry run and does not program the panel.

A live session is not an onboot item. It is a separate `insmod` after
the console is known-good, as in `docs/WD24ADV-INSTALL.txt`.

## Manual install (already booted)

From a writable `tce/optional` directory on the CF card:

```
tce-load -i modutils.tcz
tce-load -i wd24adv-6.18.57-tc755x.tcz
tce-load -i wd24adv-tools.tcz
```

`tce-load -i` loads a local file. `tce-load -wi` would try the remote
repo; these extensions are not there.

Confirm the hook ran and the module is visible:

```
ls /usr/local/lib/modules/*/kernel/drivers/video/fbdev/wd24adv.ko
ls /sys/module/wd24adv        # should be absent until insmod/modprobe
```

Tools land in `/usr/local/bin` (`wd24-probe`, `wd24-run`,
`wd24-validate`, and `wd24-partial` when `tools/libwd24` is present)
and `/usr/local/share/wd24adv/`. `libwd24` is `/usr/local/lib/libwd24.a`
plus `/usr/local/include/libwd24/wd24.h`.

## Clean rollback

Nothing here writes into the squashfs Core. Rollback is unload, then
delete files, then drop `onboot.lst` lines.

1. If the module is loaded, restore text if needed (`echo text > /proc/wd24adv/control`
   on a live session) and unbind fbcon when a framebuffer console holds
   the VT (`echo 0 > /sys/class/vtconsole/vtcon1/bind`). Then:

   ```
   rmmod wd24adv
   ```

2. Tiny Core does not unmount a loaded `.tcz` as a first-class
   "unload extension" step on this core. After `rmmod`, remove the
   files from `tce/optional/` (the `.tcz` and every sidecar) and
   delete the matching lines from `tce/onboot.lst`. The next boot will
   not mount them.

3. Leave `modutils.tcz` if other extensions still need it. Remove it
   only when nothing in `onboot.lst` depends on `insmod` / `depmod`.

4. Leave `fb-wd90c24.tcz` untouched. This pipeline never copies or
   replaces that archive. Rolling back wd24adv does not restore or
   alter the stable driver.

5. `depmod -a` after removing the module tree is optional. If
   `modprobe wd24adv` still resolves, run `depmod -a` once more so
   `modules.dep` no longer names the deleted file.

A failed load that never `insmod`s needs only step 2.

## CI

`.github/workflows/wd24adv-ci.yml` runs on pushes and pull requests:

- host unit tests (`make -C tests/unit` and `make wd24adv-test`)
- `test_tree_scan` (current-tree PII / secret hygiene)
- i486 out-of-tree compile of `wd24adv` against cached Linux 6.18.57
  headers (`ARCH=x86`, `CONFIG_M486=y`)
- `build-tcz.sh` + `verify-tcz.sh`, with the archives uploaded as
  workflow artifacts
- a summary table on `$GITHUB_STEP_SUMMARY`

The existing `.github/workflows/wd24adv.yml` module job seeds
`Module.symvers` from `modules/wd24adv/floppy-exports.txt` via
`packaging/tcz/prepare-i486-kbuild.sh seed-symvers` before the
out-of-tree compile (`ARCH=i386`, `CC=gcc-14`). The seed is rewritten
from the current allowlist (CRC 0) so new exports are not dropped. A
kernel-generated table with non-zero CRCs is left alone.
