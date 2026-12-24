/*
 * QEMU ISA WD90C24 (ThinkPad 755C subset).
 *
 * Derived from QEMU 9.2.4 hw/display/vga-isa.c (MIT).
 * Paradise / 13h behaviour is the cited subset in wd90c24-model.h.
 *
 * Not modeled: LCD response blending, real VLB/ISA VRAM wait states,
 * BITBLT at 23C0h, hardware cursor block 2, PR19 writes, panel power.
 *
 * No VBE linear framebuffer: the 755C video BIOS has no VBE
 * (docs/HARDWARE.md).
 */

#include "qemu/osdep.h"
#include "hw/isa/isa.h"
#include "hw/display/vga.h"
#include "vga_int.h"
#include "ui/pixel_ops.h"
#include "qemu/module.h"
#include "qemu/timer.h"
#include "hw/loader.h"
#include "hw/qdev-properties.h"
#include "ui/console.h"
#include "ui/surface.h"
#include "qom/object.h"

#include "wd90c24-model.h"

#define TYPE_WD90C24 "wd90c24"
OBJECT_DECLARE_SIMPLE_TYPE(WD90C24State, WD90C24)

struct WD90C24State {
    ISADevice parent_obj;

    VGACommonState vga;
    PortioList portio_vga;
    MemoryRegion mem;
    struct wd90c24_latch latch;
    char *capture_dir;
    uint32_t capture_max;
    uint32_t fields;
    uint32_t unmodeled;
    uint8_t dac[256][3];
    int last_dac_comp;
};

static WD90C24State *wd90c24_from_vga(VGACommonState *s)
{
    return container_of(s, WD90C24State, vga);
}

static unsigned long long wd90c24_dot_now(VGACommonState *s)
{
    int64_t ns = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);

    if (ns < 0)
        ns = 0;
    return ((unsigned long long)ns * (unsigned long long)WD90C24_CLOCK_25) /
           1000000000ull;
}

static void wd90c24_apply_paradise(VGACommonState *s)
{
    /* wd24_boot_model live/POST Paradise bytes. Standard VGA CR/SR/GR
     * stay whatever SeaVGABIOS programmed. */
    s->sr[0x06] = 0x0f;
    s->sr[0x10] = 0xc1;
    s->sr[0x11] = 0x25;
    s->sr[0x19] = 0x35;
    s->sr[0x31] = 0x0d;
    s->sr[0x35] = 0x00;
    s->gr[0x09] = 0x00;
    s->gr[0x0a] = 0x00;
    s->gr[0x0b] = 0xc5;
    s->gr[0x0e] = 0x40;
    s->gr[0x0f] = 0x00;
    s->cr[0x29] = 0x00;
    s->cr[0x2a] = 0x80;
    s->cr[0x2f] = 0x42;
    s->cr[0x31] = WD90C24_LIVE_PR18;
    s->cr[0x32] = WD90C24_LIVE_PR19;
    s->cr[0x34] = WD90C24_PR1B_FP;
}

static int wd90c24_is_13h(const VGACommonState *s)
{
    return (s->cr[0x14] & 0x40) && s->cr[0x13] == 0x28 &&
           (s->ar[0x10] & 0x40);
}

static void wd90c24_write_ppm(const char *path, unsigned w, unsigned h,
                              const unsigned char *rgb)
{
    FILE *fp = fopen(path, "wb");

    if (!fp)
        return;
    fprintf(fp, "P6\n%u %u\n255\n", w, h);
    fwrite(rgb, 1, (size_t)w * h * 3u, fp);
    fclose(fp);
}

static void wd90c24_capture(WD90C24State *d)
{
    VGACommonState *s = &d->vga;
    char path[512];
    unsigned char *rgb;

    if (!d->capture_dir || !d->capture_dir[0])
        return;
    if (d->capture_max && d->fields >= d->capture_max)
        return;
    rgb = g_malloc(WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
    if (wd90c24_is_13h(s)) {
        uint8_t ar[32];

        memset(ar, 0, sizeof(ar));
        memcpy(ar, s->ar, sizeof(s->ar) < sizeof(ar) ? sizeof(s->ar) : sizeof(ar));
        if (wd90c24_render_13h(s->vram_ptr, d->dac, s->cr, ar, &d->latch,
                               !!(s->sr[1] & 0x20), rgb) != 0) {
            d->unmodeled++;
            memset(rgb, 0, WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
        }
    } else if (wd90c24_is_packed8(s->cr)) {
        if (wd90c24_render_packed8(s->vram_ptr, d->dac, s->cr, &d->latch,
                                   !!(s->sr[1] & 0x20), rgb) != 0) {
            d->unmodeled++;
            memset(rgb, 0, WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
        }
    } else {
        DisplaySurface *ds = qemu_console_surface(s->con);
        int w, h, x, y;
        uint8_t *src;

        memset(rgb, 0, WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
        if (ds) {
            w = surface_width(ds);
            h = surface_height(ds);
            src = surface_data(ds);
            if (w > 0 && h > 0 && src) {
                int cw = w < (int)WD90C24_PANEL_W ? w : (int)WD90C24_PANEL_W;
                int ch = h < (int)WD90C24_PANEL_H ? h : (int)WD90C24_PANEL_H;

                for (y = 0; y < ch; y++) {
                    for (x = 0; x < cw; x++) {
                        uint32_t pix = ((uint32_t *)(src + y * surface_stride(ds)))[x];
                        unsigned o = (y * WD90C24_PANEL_W + x) * 3u;

                        rgb[o] = (pix >> 16) & 0xff;
                        rgb[o + 1] = (pix >> 8) & 0xff;
                        rgb[o + 2] = pix & 0xff;
                    }
                }
            }
        }
        if (s->sr[1] & 0x20)
            memset(rgb, 0, WD90C24_PANEL_W * WD90C24_PANEL_H * 3u);
    }
    snprintf(path, sizeof(path), "%s/f%05u.ppm", d->capture_dir, d->fields);
    wd90c24_write_ppm(path, WD90C24_PANEL_W, WD90C24_PANEL_H, rgb);
    g_free(rgb);
    d->fields++;
}

static uint32_t wd90c24_ioport_read(void *opaque, uint32_t addr)
{
    VGACommonState *s = opaque;
    WD90C24State *d = wd90c24_from_vga(s);
    uint32_t val;
    unsigned long long dot;
    int b3, b0;

    if (addr == 0x3c4) {
        return s->sr_index;
    }
    if (addr == 0x3c5) {
        if (s->sr_index == 0x06)
            return s->sr[6] & 0x0f;
        if (s->sr_index > 4)
            return s->sr[s->sr_index];
        return vga_ioport_read(s, addr);
    }
    if (addr == 0x3ce)
        return s->gr_index;
    if (addr == 0x3cf) {
        if (s->gr_index == 0x0f)
            return s->gr[0x0f] & 0x07;
        if (s->gr_index == 0x09 || s->gr_index == 0x0a)
            return s->gr[s->gr_index] & 0x7f;
        if (s->gr_index > 8)
            return s->gr[s->gr_index];
        return vga_ioport_read(s, addr);
    }
    if (addr == 0x3d5 || addr == 0x3b5) {
        uint8_t i = s->cr_index;

        if ((i == 0x31 || i == 0x32) && (s->cr[0x34] & 0xf0) != 0xa0)
            return 0xff;
        if (i > 0x18)
            return s->cr[i];
        return vga_ioport_read(s, addr);
    }
    val = vga_ioport_read(s, addr);
    if (addr == 0x3da || addr == 0x3ba) {
        dot = wd90c24_dot_now(s);
        b3 = wd90c24_in_vsync(s->cr, s->msr, dot);
        b0 = !wd90c24_in_active(s->cr, s->msr, dot);
        {
            int prev = d->latch.last_b3;

            wd90c24_latch_edge(&d->latch, b3);
            if (prev == 0 && b3)
                wd90c24_capture(d);
        }
        val = (val & ~0x09u) | (b3 ? 0x08u : 0) | (b0 ? 0x01u : 0);
        s->st01 = (uint8_t)val;
    }
    return val;
}

static void wd90c24_ioport_write(void *opaque, uint32_t addr, uint32_t val)
{
    VGACommonState *s = opaque;
    WD90C24State *d = wd90c24_from_vga(s);

    val &= 0xff;

    if (addr == 0x3c4) {
        s->sr_index = val & wd90c24_sr_index_mask(s->sr[6]);
        return;
    }
    if (addr == 0x3c5) {
        if (s->sr_index == 0x06) {
            s->sr[6] = (uint8_t)val;
            return;
        }
        if (s->sr_index > 4) {
            s->sr[s->sr_index] = (uint8_t)val;
            d->unmodeled++;
            return;
        }
        vga_ioport_write(s, addr, val);
        return;
    }
    if (addr == 0x3ce) {
        s->gr_index = (uint8_t)val;
        return;
    }
    if (addr == 0x3cf) {
        uint8_t i = s->gr_index;

        if (i == 0x0f) {
            s->gr[0x0f] = (uint8_t)val;
            return;
        }
        if (i == 0x09) {
            if (s->gr[0x0f] != 0x05)
                return;
            s->gr[9] = (uint8_t)val;
            return;
        }
        if (i == 0x0a) {
            if (s->gr[0x0f] != 0x05)
                return;
            s->gr[0x0a] = (uint8_t)val;
            return;
        }
        if (i > 8) {
            s->gr[i] = (uint8_t)val;
            d->unmodeled++;
            return;
        }
        vga_ioport_write(s, addr, val);
        return;
    }
    if (addr == 0x3d4 || addr == 0x3b4) {
        s->cr_index = (uint8_t)val;
        return;
    }
    if (addr == 0x3d5 || addr == 0x3b5) {
        uint8_t i = s->cr_index;

        if (i == 0x0c || i == 0x0d) {
            vga_ioport_write(s, addr, val);
            wd90c24_latch_arm(&d->latch, s->cr[0x0c], s->cr[0x0d]);
            return;
        }
        if (i > 0x18) {
            s->cr[i] = (uint8_t)val;
            if (i != 0x29 && i != 0x34)
                d->unmodeled++;
            return;
        }
        vga_ioport_write(s, addr, val);
        return;
    }
    if (addr == 0x3c9) {
        int idx = s->dac_write_index & 255;
        int comp = s->dac_sub_index;

        val &= 0x3f;
        if (comp >= 0 && comp < 3)
            d->dac[idx][comp] = (uint8_t)val;
        vga_ioport_write(s, addr, val);
        return;
    }
    vga_ioport_write(s, addr, val);
}

static const MemoryRegionPortio wd90c24_portio[] = {
    { 0x04, 2, 1, .read = wd90c24_ioport_read, .write = wd90c24_ioport_write },
    { 0x0a, 1, 1, .read = wd90c24_ioport_read, .write = wd90c24_ioport_write },
    { 0x10, 16, 1, .read = wd90c24_ioport_read, .write = wd90c24_ioport_write },
    { 0x24, 2, 1, .read = wd90c24_ioport_read, .write = wd90c24_ioport_write },
    { 0x2a, 1, 1, .read = wd90c24_ioport_read, .write = wd90c24_ioport_write },
    PORTIO_END_OF_LIST(),
};

static uint64_t wd90c24_mem_read(void *opaque, hwaddr addr, unsigned size)
{
    VGACommonState *s = opaque;
    uint32_t lin;

    (void)size;
    if ((s->sr[4] & 0x08) && (s->gr[6] & 0x0c) == 0x04) {
        /* PR1 bit 3: dual-window split (wd24adv_s6b.h live S6). */
        if (s->gr[0x0b] & 0x08)
            lin = wd90c24_cpu_addr_split(s->gr[9], s->gr[0x0a],
                                         (unsigned)addr);
        else
            lin = wd90c24_cpu_addr(s->gr[9], (unsigned)addr);
        if (lin < s->vram_size)
            return s->vram_ptr[lin];
        return 0xff;
    }
    return vga_mem_readb(s, addr);
}

static void wd90c24_mem_write(void *opaque, hwaddr addr, uint64_t data,
                              unsigned size)
{
    VGACommonState *s = opaque;
    uint32_t lin;

    (void)size;
    if ((s->sr[4] & 0x08) && (s->gr[6] & 0x0c) == 0x04) {
        if (s->gr[0x0b] & 0x08)
            lin = wd90c24_cpu_addr_split(s->gr[9], s->gr[0x0a],
                                         (unsigned)addr);
        else
            lin = wd90c24_cpu_addr(s->gr[9], (unsigned)addr);
        if (lin < s->vram_size) {
            s->vram_ptr[lin] = (uint8_t)data;
            memory_region_set_dirty(&s->vram, lin, 1);
        }
        return;
    }
    vga_mem_writeb(s, addr, (uint32_t)data);
}

static const MemoryRegionOps wd90c24_mem_ops = {
    .read = wd90c24_mem_read,
    .write = wd90c24_mem_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .impl = {
        .min_access_size = 1,
        .max_access_size = 1,
    },
};

static void wd90c24_get_params(VGACommonState *s, VGADisplayParams *params)
{
    WD90C24State *d = wd90c24_from_vga(s);

    params->line_offset = s->cr[0x13] << 3;
    params->start_addr = ((unsigned)d->latch.cr0c << 8) | d->latch.cr0d;
    params->line_compare = s->cr[0x18] |
                           ((s->cr[0x07] & 0x10) << 4) |
                           ((s->cr[0x09] & 0x40) << 3);
    params->hpel = s->ar[0x13];
    params->hpel_split = s->ar[0x10] & 0x20;
}

static void wd90c24_reset(DeviceState *dev)
{
    WD90C24State *d = WD90C24(dev);

    vga_common_reset(&d->vga);
    wd90c24_apply_paradise(&d->vga);
    wd90c24_latch_init(&d->latch);
    memset(d->dac, 0, sizeof(d->dac));
    d->fields = 0;
    d->unmodeled = 0;
}

static void wd90c24_realize(DeviceState *dev, Error **errp)
{
    ISADevice *isadev = ISA_DEVICE(dev);
    WD90C24State *d = WD90C24(dev);
    VGACommonState *s = &d->vga;

    vga_retrace_method = VGA_RETRACE_PRECISE;
    s->global_vmstate = true;
    s->vram_size_mb = 1;
    if (!vga_common_init(s, OBJECT(dev), errp))
        return;
    s->get_params = wd90c24_get_params;
    s->legacy_address_space = isa_address_space(isadev);
    isa_register_portio_list(isadev, &d->portio_vga, 0x3b0,
                             wd90c24_portio, s, "wd90c24");
    memory_region_init_io(&d->mem, OBJECT(dev), &wd90c24_mem_ops, s,
                          "wd90c24-lowmem", 0x20000);
    memory_region_add_subregion_overlap(isa_address_space(isadev),
                                        0x000a0000, &d->mem, 3);
    s->con = graphic_console_init(dev, 0, s->hw_ops, s);
    rom_add_vga(VGABIOS_FILENAME);
    wd90c24_apply_paradise(s);
    if (d->capture_dir && d->capture_dir[0])
        g_mkdir_with_parents(d->capture_dir, 0755);
}

static Property wd90c24_properties[] = {
    DEFINE_PROP_UINT32("vgamem_mb", WD90C24State, vga.vram_size_mb, 1),
    DEFINE_PROP_STRING("capture-dir", WD90C24State, capture_dir),
    DEFINE_PROP_UINT32("capture-max", WD90C24State, capture_max, 0),
    DEFINE_PROP_END_OF_LIST(),
};

static void wd90c24_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    (void)data;
    dc->realize = wd90c24_realize;
    device_class_set_legacy_reset(dc, wd90c24_reset);
    dc->vmsd = &vmstate_vga_common;
    device_class_set_props(dc, wd90c24_properties);
    set_bit(DEVICE_CATEGORY_DISPLAY, dc->categories);
    dc->desc = "WD90C24 ISA VGA (755C 13h subset)";
}

static const TypeInfo wd90c24_info = {
    .name = TYPE_WD90C24,
    .parent = TYPE_ISA_DEVICE,
    .instance_size = sizeof(WD90C24State),
    .class_init = wd90c24_class_init,
};

static void wd90c24_register_types(void)
{
    type_register_static(&wd90c24_info);
}

type_init(wd90c24_register_types)
