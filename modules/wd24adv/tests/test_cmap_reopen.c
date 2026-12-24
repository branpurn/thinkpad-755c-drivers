/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Host replay of 640x480 (and the same cmap path in Mode 13h):
 * open -> FBIOPUTCMAP -> mmap -> close -> reopen.
 * The DAC is vgamodel. This is not the kernel and not the 755C.
 */
#include <stdio.h>
#include <string.h>
#include "vgamodel.h"
#include "../wd24adv_dac_entry.h"

static int fails, passes;
#define T(c, w) do { \
	if (c) \
		passes++; \
	else { \
		fails++; \
		printf("FAIL %s\n", w); \
	} \
} while (0)

static struct vgamodel vm;
static struct wd24_io vio;
static u8 snap[768];
static u16 cache_r[256], cache_g[256], cache_b[256];
static unsigned published, frozen, busy, mapped;

static void dac_read_live(u8 live[768])
{
	struct wd24_dac_io dio;
	unsigned i;

	dio.outb = vio.outb;
	dio.inb = vio.inb;
	dio.p = vio.priv;
	dio.outb(dio.p, 0xff, WD24_DAC_PEL);
	dio.outb(dio.p, 0x00, WD24_DAC_RI);
	for (i = 0; i < 768; i++)
		live[i] = dio.inb(dio.p, WD24_DAC_D) & 0x3f;
}

/* Same compare the module uses: first open vs snapshot, later open vs cache. */
static int publish_open(void)
{
	u8 live[768];
	int have_rgb = 1;

	if (frozen)
		return -19;
	dac_read_live(live);
	if (published) {
		if (!wd24_cmap_publish_reopen(published, 256, have_rgb))
			return -19;
		if (wd24_dac_diff_cache(live, cache_r, cache_g, cache_b))
			return -5;
		busy = 1;
		frozen = 0;
		return 0;
	}
	if (wd24_dac_diff6(live, snap))
		return -5;
	wd24_dac_expand_image(snap, cache_r, cache_g, cache_b);
	published = 1;
	busy = 1;
	frozen = 0;
	return 0;
}

static int put_full(u16 r, u16 g, u16 b)
{
	struct wd24_dac_io dio;
	struct wd24_dac_entry ent;
	unsigned i;
	int err;

	if (!published || frozen || !busy)
		return -16;
	dio.outb = vio.outb;
	dio.inb = vio.inb;
	dio.p = vio.priv;
	wd24_dac_mask_ff(&dio);
	for (i = 0; i < 256; i++) {
		err = wd24_dac_entry(i, r, g, b, &ent);
		if (!err)
			err = wd24_dac_put_entry(&dio, ent.index, ent.rgb[0],
						 ent.rgb[1], ent.rgb[2]);
		if (err)
			return err;
		cache_r[i] = r;
		cache_g[i] = g;
		cache_b[i] = b;
	}
	return 0;
}

static void close_fd(void)
{
	mapped = 0;
	busy = 0;
	frozen = 0;
}

static void load_model(void)
{
	unsigned i;

	vm_init(&vm, VM_WD24, 1);
	for (i = 0; i < 768; i++)
		vm.dac[i] = (u8)((i * 5 + 3) & 0x3f);
	vm_io(&vio, &vm);
	memcpy(snap, vm.dac, 768);
	published = frozen = busy = mapped = 0;
	memset(cache_r, 0, sizeof cache_r);
	memset(cache_g, 0, sizeof cache_g);
	memset(cache_b, 0, sizeof cache_b);
}

static int cycle(const char *mode, u16 r, u16 g, u16 b)
{
	int err;
	u8 live[768];
	char what[80];

	snprintf(what, sizeof what, "%s first open", mode);
	err = publish_open();
	T(err == 0 && published && busy, what);

	snprintf(what, sizeof what, "%s FBIOPUTCMAP", mode);
	err = put_full(r, g, b);
	T(err == 0 && (cache_r[7] >> 10) == ((r >> 10) & 0x3f), what);
	T(!memcmp(vm.dac, snap, 768) == 0, "PUT changes colour RAM");

	mapped = 1;
	snprintf(what, sizeof what, "%s mmap", mode);
	T(mapped && busy, what);

	close_fd();
	snprintf(what, sizeof what, "%s close leaves published", mode);
	T(published && !busy && !frozen && !mapped, what);

	dac_read_live(live);
	snprintf(what, sizeof what, "%s snapshot compare after PUT is the old -EIO",
		 mode);
	T(wd24_dac_diff6(live, snap) != 0, what);

	snprintf(what, sizeof what, "%s reopen", mode);
	err = publish_open();
	T(err == 0 && published && busy, what);
	snprintf(what, sizeof what, "%s reopen keeps the PUT cache", mode);
	T((cache_r[0] >> 10) == ((r >> 10) & 0x3f) &&
	  (cache_g[0] >> 10) == ((g >> 10) & 0x3f) &&
	  (cache_b[0] >> 10) == ((b >> 10) & 0x3f), what);
	close_fd();
	return err;
}

int main(void)
{
	FILE *f;
	char src[256 * 1024];
	size_t n;
	u8 live[768];
	int err;

	load_model();
	T(cycle("640x480", (u16)(0x20 << 10), (u16)(0x11 << 10),
		(u16)(0x02 << 10)) == 0,
	  "640x480 open put mmap close reopen");
	T(cycle("640x480 again", (u16)(0x3f << 10), (u16)(0x00 << 10),
		(u16)(0x15 << 10)) == 0,
	  "640x480 second cycle");

	load_model();
	T(cycle("13h", (u16)(0x01 << 10), (u16)(0x2a << 10),
		(u16)(0x3e << 10)) == 0,
	  "13h open put mmap close reopen");

	load_model();
	T(publish_open() == 0, "open without PUT");
	close_fd();
	T(publish_open() == 0, "reopen without PUT");
	close_fd();

	load_model();
	T(publish_open() == 0, "open before tamper");
	T(put_full((u16)(0x20 << 10), (u16)(0x11 << 10), (u16)(0x02 << 10)) == 0,
	  "put before tamper");
	close_fd();
	vm.dac[0] ^= 0x01;
	err = publish_open();
	T(err == -5, "reopen after a changed DAC is -EIO");

	load_model();
	vm.dac[3] ^= 0x01;
	err = publish_open();
	T(err == -5 && !published, "first open still requires the snapshot");

	load_model();
	wd24_dac_expand_image(snap, cache_r, cache_g, cache_b);
	dac_read_live(live);
	T(!wd24_dac_diff_cache(live, cache_r, cache_g, cache_b),
	  "cache compare round-trips the snapshot");
	T(wd24_cmap_publish_reopen(1, 256, 1) == 1, "reopen ready");
	T(wd24_cmap_publish_reopen(0, 256, 1) == 0, "first open is not reopen");
	T(wd24_cmap_publish_reopen(1, 0, 1) == 0, "short cache is not reopen");

	f = fopen("../wd24adv_main.c", "r");
	T(f != NULL, "open main");
	if (f) {
		n = fread(src, 1, sizeof src - 1, f);
		fclose(f);
		src[n] = 0;
		T(strstr(src, "wd24_dac_diff_cache") != NULL,
		  "publish compares the cache on reopen");
		T(strstr(src, "u8 expect[768]") == NULL,
		  "publish does not keep a second 768-byte frame");
		T(strstr(src, "wd24_cmap_publish_reopen") != NULL,
		  "publish uses the reopen gate");
		T(strstr(src, "if (s6d_cmap_published)") != NULL,
		  "later open branches on published");
	}

	printf("test_cmap_reopen: %d passed, %d failed\n", passes, fails);
	return fails ? 1 : 0;
}
