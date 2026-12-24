# Buffer age

The 320x200-8 session keeps three 64 KiB pages. The contract follows
`EGL_EXT_buffer_age`.

## Age

`WD24S6D_IOC_PAGE_AGE` (`'W'` `0x42`) returns the age of one page.
`page` `0xffffffff` asks for the page the CPU window currently maps,
which is the back page `wd24_begin_frame` draws.

| age | meaning |
| --- | --- |
| 0 | This page has not been presented since the mode set. Contents are undefined. Draw the full frame. |
| 1 | This page was shown on the present just completed. Redraw that frame's damage, plus the new frame. |
| 3 | A 3-page ring returns the page shown three presents ago. The last 3 damage lists are still missing from it. |
| N | This page was last presented N frames ago. The last N damage lists are still missing from it. |

After `s6d_arm` and after the mapping is closed, every age is 0 and the
frame counter is 0. Each successful `WD24S6D_IOC_FLIP` increments the
frame counter and stamps the page that was shown. Age of a stamped page
is `frame - seen + 1`.

`FBIOPAN_DISPLAY` uses the same stamp when the programmed start address
is a page base: byte 0, 65536, or 131072. A row pan that is not a page
base does not change the age.

## Preserve

`WD24S6D_IOC_PRESERVE` (`'W'` `0x43`) with `WD24_FLIP_FLAG_PRESERVE`
copies rectangles from the page now on screen to the CPU page. The copy
is a CPU read and write through the A0000 window. PR0A selects the bank
the same way a flip does, and the CPU bank is restored. The start
address is not written. Count 0 copies the 320x200 frame.

## libwd24

`wd24_begin_frame` reads the age. When age is 1 or more it asks
the driver to preserve the union of the last `age` damage lists, then
returns the back-page pointer. `wd24_end_frame` stores the damage the
caller just drew and flips. If the age ioctl is absent, age stays 0 and
the caller draws the full frame.

## What this does not claim

Age says which pixels the caller must redraw. It does not say the panel
has latched the page. The latch is still 3DA bit 3, datasheet 10.12 and
15.8.
