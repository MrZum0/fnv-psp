# Fallout: New Vegas PSP Hybrid Engine Makefile (v0.23.0)
# Builds EBOOT.PBP + fnv_edram.prx (4 MiB Slim/3000 eDRAM unlock) via pspdev + audited no_std Rust MIPS2 core
# Targets Sony PSP-2000/3000 (333 MHz + 333 MHz Media Engine/VME + VFPU, 64 MB RAM, 4 MB EDRAM)
# Pass ENABLE_ME_MIST=1 after running scripts/setup_mcidclan_me.sh to link mcidclan MIST dual-core ME!

TARGET = fnv_psp
PSP_LARGE_MEMORY = 1
PSP_EBOOT_TITLE = Fallout: New Vegas PSP (v0.23.0)
PSP_EBOOT_ICON = assets/ICON0.PNG

OBJS = src/main.o \
       src/rust_o32_trampoline.o \
       src/fnv_psp_rs_mips.o \
       src/engine_logic_bridge.o \
       src/engine_me.o \
       src/engine_audio.o \
       src/engine_media.o \
       src/engine_save.o \
       src/engine_rpg.o \
       src/engine_chems.o \
       src/engine_minigames.o \
       src/engine_companions.o \
       src/engine_casino.o \
       src/engine_assets.o \
       src/engine_ctda.o \
       src/engine_dialogue.o \
       src/engine_physics.o \
       src/engine_anim.o \
       src/engine_quest.o \
       src/engine_vats.o \
       src/engine_world.o \
       src/engine_input.o \
       src/engine_gfx.o \
       src/engine_ui.o

INCDIR = src ../common ../fnv_decomp_bridge ../psp_rust_core/include
CFLAGS = -O2 -G0 -Wall -Wextra -Wdouble-promotion -fsingle-precision-constant -ffunction-sections -fdata-sections -DTARGET_PSP
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

RUST_PSP_LIB = ../psp_rust_core/target/mipsel-sony-psp/release/libfnv_psp_rs.a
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

src/fnv_psp_rs_mips.o: $(RUST_PSP_LIB) ../scripts/prepare_rust_psp_obj.py
	python3 ../scripts/prepare_rust_psp_obj.py $(RUST_PSP_LIB) $@
