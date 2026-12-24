/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Host-testable WD90C24 13h / Paradise subset used by the QEMU device.
 *
 * Citations for picture-changing behaviour:
 *   CR0C/CR0D load at vertical retrace: WD90C24 datasheet 10.12.
 *   3DA bit 3 is that retrace: datasheet 15.8.
 *   Start shift in doubleword mode (CR14 bit 6): wd24adv_flip.h,
 *   the same shift vga16fb_pan_var uses.
 *   PR0A (GR09) bits 0-7 add to CPU address bits 12-19: VGADOC
 *   paradise.txt, and wd24adv_flip.h.
 *   PR5 (GR0F) = 05h unlocks PR0-PR4: wd24adv_core.h / hw.c 187.
 *   std_13h bytes and the 25.175 MHz clock: wd24adv_modes.c.
 *   320-wide pixels are doubled by AR10 bit 6. Fewer than 480 lines
 *   are centred, not stretched: wd24adv_modes.c (PR19 b3:b2, live 54h).
 *   DAC channels are 6 bits: wd24adv_cmap_cache.h.
 *   6-bit value expanded as v*255/63 in the recording: assumed
 *   (docs/validation-harness.md). The panel analog map is not claimed.
 *   PR18=C7 PR19=54 CR34=A0 SR06=0F: live 755C, wd24_boot_model /
 *   docs/WD24ADV-REGS.txt / wd24adv_core.c entry check.
 *
 * This file does not invent BITBLT, LCD blending, or VRAM wait states.
 */
#ifndef WD90C24_MODEL_H
#define WD90C24_MODEL_H

#include <stddef.h>
#include <stdint.h>

#define WD90C24_VRAM_BYTES (1u << 20)
#define WD90C24_PANEL_W 640u
#define WD90C24_PANEL_H 480u
#define WD90C24_CLOCK_25 25175000u

/* Live-verified panel state (wd24adv_core.h). */
#define WD90C24_LIVE_PR18 0xc7
#define WD90C24_LIVE_PR19 0x54
#define WD90C24_PR1B_FP   0xa0

struct wd90c24_timing {
	unsigned hd, vl, vd, vs, vw;
};

struct wd90c24_latch {
	uint8_t pending_c, pending_d; /* last CR0C/CR0D write */
	uint8_t cr0c, cr0d;           /* values loaded at retrace */
	int owed;
	int last_b3;
	unsigned latches;
};

/* 0 if CRTC totals are the modeled 25.175 MHz set. */
int wd90c24_timing_ok(const uint8_t cr[256], uint8_t misc,
		      struct wd90c24_timing *t);

unsigned wd90c24_field_millihz(const uint8_t cr[256], uint8_t misc);

int wd90c24_in_vsync(const uint8_t cr[256], uint8_t misc, unsigned long long dot);
int wd90c24_in_active(const uint8_t cr[256], uint8_t misc, unsigned long long dot);

void wd90c24_latch_init(struct wd90c24_latch *l);
void wd90c24_latch_arm(struct wd90c24_latch *l, uint8_t cr0c, uint8_t cr0d);
/* b3 is 3DA bit 3. Returns 1 if this edge loaded the start. */
int wd90c24_latch_edge(struct wd90c24_latch *l, int b3);

/* PR0A bits 0-6 << 12, plus the 64 KiB window offset. */
unsigned wd90c24_cpu_addr(uint8_t pr0a, unsigned off);

/*
 * S6b dual-window (wd24adv_s6b.h, live S6): PR1 bit 3 splits the
 * 64 KiB aperture. A0000-A7FFF uses PR0B; A8000-AFFFF uses PR0A
 * with PR0A = w1-8 so the high half lands at w1*4K.
 */
unsigned wd90c24_cpu_addr_split(uint8_t pr0a, uint8_t pr0b, unsigned off);

/* CR14 bit 6: start is in doublewords. */
unsigned wd90c24_start_byte(uint8_t lat_c, uint8_t lat_d, uint8_t cr14);

/* 6-bit DAC channel to 8-bit recording sample. Assumed map: v*255/63. */
unsigned char wd90c24_dac6_to8(unsigned char v);

/*
 * Render one 640x480 field of mode 13h into rgb (W*H*3).
 * Returns 0, or -1 if the scale is not the 13h set (caller counts unmodeled).
 * sr01_screen_off: SR01 bit 5, datasheet / IBM VGA clocking mode.
 */
int wd90c24_render_13h(const uint8_t *vram, const uint8_t dac[256][3],
		       const uint8_t cr[256], const uint8_t ar[32],
		       const struct wd90c24_latch *lat, int sr01_screen_off,
		       unsigned char *rgb);

/*
 * Packed 8 bpp 640x480 (wd24adv_modes.c std_640x480x8): CR13=50h,
 * CR14 bit 6, CR09 max-scan 0, chain-4 linear. Pitch is CR13<<3.
 * Not doubled; 480 lines fill the panel.
 */
int wd90c24_is_packed8(const uint8_t cr[256]);
int wd90c24_render_packed8(const uint8_t *vram, const uint8_t dac[256][3],
			   const uint8_t cr[256],
			   const struct wd90c24_latch *lat, int sr01_screen_off,
			   unsigned char *rgb);

/* SR06 lock: (val & 0x58) == 0x48 is unlocked (vgamodel.c / wd24probe3). */
int wd90c24_sr06_unlocked(uint8_t sr06);
uint8_t wd90c24_sr_index_mask(uint8_t sr06);

#endif
