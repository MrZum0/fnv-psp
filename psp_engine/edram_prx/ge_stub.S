.set noreorder

#include "pspstub.s"

/* Verified sceGe_driver NID 0xD8633888 (matches uofw, mcidclan/edram-0x400000 & PPSSPP sceGe.cpp) */
STUB_START "sceGe_driver", 0x40090000, 0x00010005
STUB_FUNC  0xD8633888, sceGeEdramSetSize
STUB_END
