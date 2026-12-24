/* SPDX-License-Identifier: GPL-2.0 */
/*
 * VGA RAMDAC entry programming, host-testable.
 *
 * The loaded module calls this only from the s6d_cmap=1 fb_setcmap hook.
 * s6d_cmap defaults off. The numbers -1, -5, -16, -19, and -22 are
 * -EPERM, -EIO, -EBUSY, -ENODEV, and -EINVAL on Linux. The module build
 * checks those values against this kernel.
 *
 * Port sequence, matching this tree's VGA model (tests/vgamodel.c) and
 * the vgastate order used by wd24_save_cmap / wd24_restore_cmap:
 *   3C6 write sets the pixel mask and does not reset the colour component.
 *   3C6 is never read: a read is the hidden-register sequence, and the
 *   model counts it as a violation.
 *   3C8 write selects the write index and sets the component to red.
 *   3C7 write selects the read index and sets the component to red.
 *   3C9 write stores the low 6 bits and advances the component. After
 *   blue, the write index increments. 3C9 read does the same on the
 *   read index. The component counter is one counter for both.
 * A batch writes 3C6=FFh once, then for each entry 3C8, three 3C9
 * writes, 3C7, and three 3C9 reads. It does not stop between the three
 * data cycles. The saved 768-byte snapshot is not an argument and is
 * not modified. A caller that sees -EIO writes that snapshot back with
 * wd24_restore_cmap.
 *
 * X's 16-bit channel becomes the 3C9 byte by >> 10. fbcon publishes
 * v<<10. Xfbdev publishes v*65535/63 when red.length is 6. Both
 * round-trip through that shift. The low 10 bits are not required
 * to be zero.
 *
 * This is the model contract. It is not a measurement of the 755C.
 */
#ifndef WD24ADV_DAC_ENTRY_H
#define WD24ADV_DAC_ENTRY_H

#ifndef WD24ADV_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
#endif
#endif

#define WD24_DAC_PEL	0x3c6
#define WD24_DAC_RI	0x3c7
#define WD24_DAC_WI	0x3c8
#define WD24_DAC_D	0x3c9

struct wd24_dac_entry {
	u8 index;
	u8 pel;		/* 3C6, same FFh the full restore writes */
	u8 rgb[3];	/* 3C9, already masked to 6 bits */
};

struct wd24_dac_io {
	void (*outb)(void *p, u8 v, u16 port);
	u8 (*inb)(void *p, u16 port);
	void *p;
};

/* bind=0 is the Xfbdev load. A cleared s6d_cmap there still publishes
 * the colormap, because Xfbdev ignores a failed FBIOPUTCMAP.
 */
static inline int wd24_cmap_desktop_default(int cmap, int s6d, int dryrun,
					    int live, int bind, int fbcon)
{
	return !cmap && s6d && !dryrun && live && !bind && fbcon;
}

/* Opt-in is refused unless every live condition holds. cmap==0 is not a refuse. */
static inline int wd24_cmap_param_refuse(int cmap, int s6d, int dryrun,
					 int live, int bind, int fbcon,
					 int mode_640, int other)
{
	if (!cmap)
		return 0;
	if (!s6d || dryrun || !live || bind || !fbcon || !mode_640 || other)
		return -22;
	return 0;
}

/*
 * The load-time checks in wd24adv_main.c for present_mode, s6d_cmap,
 * and the live trial window. Defaults match the module_param defaults:
 * dryrun 1, live 0, s6d 0, bind 1, fbcon 1, cmap 0, trial 15, mode "".
 * mode_640 for the cmap check is 640x480-8 or present_mode=13h.
 * out_13h is optional.
 */
struct wd24_load_params {
	int dryrun, live, s6d, bind, fbcon, cmap;
	int s1, s2, s3, s4, s5, s6, s6b, s6c;
	unsigned int trial;
	const char *mode;
	const char *present_mode;
};

static inline int wd24_load_streq(const char *a, const char *b)
{
	if (!a || !b)
		return 0;
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == 0 && *b == 0;
}

static inline int wd24_load_params_refuse(const struct wd24_load_params *p,
					  int *out_13h, const char **why)
{
	int present_13h = 0;
	int other;
	int mode_ok;

	if (out_13h)
		*out_13h = 0;
	if (!p) {
		if (why)
			*why = "load params missing";
		return -22;
	}
	if (p->present_mode && p->present_mode[0]) {
		if (!wd24_load_streq(p->present_mode, "13h")) {
			if (why)
				*why = "present_mode must be empty or 13h";
			return -22;
		}
		present_13h = 1;
	}
	if (present_13h &&
	    (!p->s6d || p->dryrun || !p->live || !p->mode ||
	     !wd24_load_streq(p->mode, "320x200-8") ||
	     p->s1 || p->s2 || p->s3 || p->s4 || p->s5 || p->s6 ||
	     p->s6b || p->s6c)) {
		if (why)
			*why = "present_mode=13h needs s6d=1 dryrun=0 live=1 mode=320x200-8 and no other stage";
		return -22;
	}
	other = p->s1 || p->s2 || p->s3 || p->s4 || p->s5 || p->s6 ||
		p->s6b || p->s6c;
	mode_ok = (p->mode && wd24_load_streq(p->mode, "640x480-8")) ||
		  present_13h;
	if (wd24_cmap_param_refuse(p->cmap, p->s6d, p->dryrun, p->live,
				   p->bind, p->fbcon, mode_ok, other)) {
		if (why)
			*why = "s6d_cmap=1 refused: needs s6d=1 s6d_fbcon=1 s6d_bind=0 dryrun=0 live=1 mode=640x480-8 or present_mode=13h mode=320x200-8, and no other stage";
		return -22;
	}
	if (p->live && p->trial != 0u && (p->trial < 5u || p->trial > 600u)) {
		if (why)
			*why = "live: trial refused (0 or 5..600 s)";
		return -22;
	}
	if (out_13h)
		*out_13h = present_13h;
	if (why)
		*why = NULL;
	return 0;
}

/* What the hook may do. Filled by the caller under hw_lock. */
struct wd24_cmap_view {
	unsigned int param, dryrun, live, bind, fbcon;
	unsigned int armed, active, stopping, busy, registering;
	unsigned int in_text, hw_dead, have_cmap, bad, published, frozen;
};

static inline int wd24_cmap_allow(const struct wd24_cmap_view *v)
{
	if (!v || !v->param || v->dryrun || !v->live || v->bind || !v->fbcon)
		return -1;
	if (!v->armed || !v->active || v->stopping || !v->busy ||
	    v->registering || v->frozen)
		return -16;
	if (v->in_text || v->hw_dead || !v->have_cmap || v->bad || !v->published)
		return -19;
	return 0;
}

/* Publish reads only when this is 0. A latched mismatch is `bad`. */
static inline int wd24_cmap_before_read(unsigned int frozen, unsigned int dead,
					unsigned int have, unsigned int in_text,
					unsigned int bad)
{
	if (frozen || dead || !have || in_text || bad)
		return -19;
	return 0;
}

/* What the hook does with info->cmap after a PUT or a publish read.
 * rewrite: store the load snapshot (<<10). The kernel must not also
 * copy the rejected request.
 * invalidate: set len to 0 and keep the arrays. FBIOGETCMAP then
 * returns -EINVAL. Do not kfree them here: a GET may already have
 * copied the pointers and be in copy_to_user.
 * latch: this decision itself sets failed and nmismatch. A restore
 * that already called mismatch() must not ask for it again.
 */
struct wd24_cmap_fault {
	int err;
	unsigned int published;
	unsigned int rewrite;
	unsigned int invalidate;
	unsigned int latch;
};

static inline struct wd24_cmap_fault wd24_cmap_settle(int put_err,
						      int restore_err,
						      unsigned int had_arrays)
{
	struct wd24_cmap_fault f;

	f.err = put_err;
	f.published = 0;
	f.rewrite = 0;
	f.invalidate = 0;
	f.latch = 0;
	if (!put_err) {
		f.published = 1;
		return f;
	}
	if (!restore_err && had_arrays) {
		f.rewrite = 1;
		f.published = 1;
		return f;
	}
	f.invalidate = 1;
	return f;
}

static inline struct wd24_cmap_fault wd24_cmap_read_mismatch(void)
{
	struct wd24_cmap_fault f;

	f.err = -5;
	f.published = 0;
	f.rewrite = 0;
	f.invalidate = 1;
	f.latch = 1;
	return f;
}

static inline void wd24_cmap_latch(unsigned int *failed, unsigned int *nmismatch)
{
	*failed = 1;
	if (nmismatch)
		*nmismatch += 1;
}

static inline int wd24_dac_entry(u32 regno, u16 r, u16 g, u16 b,
				 struct wd24_dac_entry *e)
{
	if (!e || regno > 255)
		return -22;
	e->index = (u8)regno;
	e->pel = 0xff;
	e->rgb[0] = (u8)((r >> 10) & 0x3f);
	e->rgb[1] = (u8)((g >> 10) & 0x3f);
	e->rgb[2] = (u8)((b >> 10) & 0x3f);
	return 0;
}

static inline void wd24_dac_entry_store(u8 image[768],
					const struct wd24_dac_entry *e)
{
	unsigned int n = (unsigned int)e->index * 3;

	image[n] = e->rgb[0];
	image[n + 1] = e->rgb[1];
	image[n + 2] = e->rgb[2];
}

static inline unsigned int wd24_dac_diff6(const u8 *a, const u8 *b)
{
	unsigned int i, n = 0;

	for (i = 0; i < 768; i++)
		n += ((a[i] ^ b[i]) & 0x3f) != 0;
	return n;
}

static inline void wd24_dac_expand_image(const u8 image[768],
					 u16 *r, u16 *g, u16 *b)
{
	unsigned int i;

	for (i = 0; i < 256; i++) {
		r[i] = (u16)(image[i * 3] & 0x3f) << 10;
		g[i] = (u16)(image[i * 3 + 1] & 0x3f) << 10;
		b[i] = (u16)(image[i * 3 + 2] & 0x3f) << 10;
	}
}

/* Inverse of the publish expand: the 6-bit DAC byte is channel >> 10.
 * Compare in place. A second 768-byte stack image pushes s6d_cmap_publish
 * over the 1280-byte frame limit.
 */
static inline unsigned int wd24_dac_diff_cache(const u8 live[768],
					       const u16 *r, const u16 *g,
					       const u16 *b)
{
	unsigned int i, n = 0;

	for (i = 0; i < 256; i++) {
		n += ((live[i * 3] ^ (u8)((r[i] >> 10) & 0x3f)) & 0x3f) != 0;
		n += ((live[i * 3 + 1] ^ (u8)((g[i] >> 10) & 0x3f)) & 0x3f) != 0;
		n += ((live[i * 3 + 2] ^ (u8)((b[i] >> 10) & 0x3f)) & 0x3f) != 0;
	}
	return n;
}

/* Close leaves published set. A later open then matches the cache, because
 * FBIOPUTCMAP may have changed colour RAM. The load snapshot stays the
 * restore image and is not the compare target on that later open.
 */
static inline int wd24_cmap_publish_reopen(unsigned int published,
					   unsigned int len, int have_rgb)
{
	return published && len == 256 && have_rgb;
}

static inline void wd24_dac_mask_ff(const struct wd24_dac_io *io)
{
	io->outb(io->p, 0xff, WD24_DAC_PEL);
}

/* One entry. No 3C6 access. Returns -EIO when the three reads differ. */
static inline int wd24_dac_put_entry(const struct wd24_dac_io *io,
				     u8 index, u8 r, u8 g, u8 b)
{
	u8 rgb[3], back[3], i;

	if (!io || !io->outb || !io->inb)
		return -22;
	rgb[0] = r & 0x3f;
	rgb[1] = g & 0x3f;
	rgb[2] = b & 0x3f;
	io->outb(io->p, index, WD24_DAC_WI);
	io->outb(io->p, rgb[0], WD24_DAC_D);
	io->outb(io->p, rgb[1], WD24_DAC_D);
	io->outb(io->p, rgb[2], WD24_DAC_D);
	io->outb(io->p, index, WD24_DAC_RI);
	for (i = 0; i < 3; i++)
		back[i] = io->inb(io->p, WD24_DAC_D) & 0x3f;
	for (i = 0; i < 3; i++)
		if (back[i] != rgb[i])
			return -5;
	return 0;
}

struct wd24_dac_span {
	u8 index;
	u8 r, g, b;
};

/* Validate, then one 3C6=FFh, then each entry. n==0 writes nothing. */
static inline int wd24_dac_put_span(const struct wd24_dac_io *io,
				    const struct wd24_dac_span *e, unsigned int n)
{
	unsigned int i;
	int err;

	if (!io || !io->outb || !io->inb || (!e && n) || !n)
		return -22;
	wd24_dac_mask_ff(io);
	for (i = 0; i < n; i++) {
		err = wd24_dac_put_entry(io, e[i].index, e[i].r, e[i].g, e[i].b);
		if (err)
			return err;
	}
	return 0;
}

#endif
