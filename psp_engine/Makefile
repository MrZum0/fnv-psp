# Fallout: New Vegas PSP (`fnv-psp` v2.0.0-alpha.1) Hybrid Engine Makefile
# Builds boot-verified EBOOT.PBP + CFW-safe fnv_edram.prx via pspdev + audited no_std Rust MIPS2 core
# Targets Sony PSP-2000/3000 (MEMSIZE=1 64 MB RAM, 2/4 MiB eDRAM, 333 MHz Allegrex + VFPU + Media Engine)

TARGET = fnv_psp
PSP_LARGE_MEMORY = 1
PSP_EBOOT_TITLE = Fallout: New Vegas PSP (v2.0.0-alpha.1)
PSP_EBOOT_ICON = assets/ICON0.PNG

OBJS = src/core/main.o \
       src/core/boot.o \
       src/core/pak_vfs.o \
       src/core/edram_me.o \
       src/core/config.o \
       src/core/input.o \
       src/core/save.o \
       src/rust_o32_trampoline.o \
       src/fnv_psp_rs_mips.o \
       src/gfx/gfx_device.o \
       src/gfx/gfx_texpool.o \
       src/gfx/gfx_mesh.o \
       src/gfx/gfx_terrain.o \
       src/gfx/gfx_sky.o \
       src/gfx/gfx_hud.o \
       src/gfx/gfx_pipboy.o \
       src/world/world_stream.o \
       src/world/world_cell.o \
       src/world/world_camera.o \
       src/world/world_physics.o \
       src/world/world_ai.o \
       src/audio/audio_me.o \
       src/audio/audio_radio.o \
       src/audio/audio_voice.o \
       src/audio/media_video.o \
       src/gameplay/fnv_logic.o \
       src/gameplay/rpg_system.o \
       src/gameplay/combat_vats.o \
       src/gameplay/dialogue_quest.o \
       src/gameplay/companions.o \
       src/gameplay/minigames.o

INCDIR = src ../common ../fnv_decomp_bridge ../psp_rust_core/include
CFLAGS = -std=c11 -O2 -G0 -Wall -Wextra -Werror -Wdouble-promotion -fsingle-precision-constant -ffunction-sections -fdata-sections -DTARGET_PSP
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LDFLAGS =
LIBDIR =
LIBS = -lm -lpspgum -lpspgu -lpspmp3 -lpspmpeg -lpspaudio -lpsppower

ifeq ($(ENABLE_ME_MIST),1)
CFLAGS += -DHAVE_MCIDCLAN_MIST
LIBS += -lme-mist -lme-core
endif

EXTRA_TARGETS = EBOOT.PBP fnv_edram.prx

PSPDEV ?= $(shell psp-config --pspdev-path 2>/dev/null || echo $(HOME)/pspdev)
PSPSDK = $(PSPDEV)/psp/sdk
include $(PSPSDK)/lib/build.mak

fnv_edram.prx: edram_prx/main.c edram_prx/ge_stub.S edram_prx/exports.exp edram_prx/Makefile
	$(MAKE) -C edram_prx PSPDEV=$(PSPDEV) clean all
	cp edram_prx/fnv_edram.prx fnv_edram.prx

RUST_PSP_LIB = ../psp_rust_core/target/mipsel-sony-psp/release/libfnv_psp_rs.a
src/fnv_psp_rs_mips.o: $(RUST_PSP_LIB) ../scripts/prepare_rust_psp_obj.py
	python3 ../scripts/prepare_rust_psp_obj.py $(RUST_PSP_LIB) $@
