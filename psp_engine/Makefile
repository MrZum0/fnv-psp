# Fallout: New Vegas PSP Hybrid Engine Makefile
# Builds EBOOT.PBP via pspdev (PSP-2000/3000 333 MHz, 64 MB RAM)

TARGET = fnv_psp
PSP_LARGE_MEMORY = 1
PSP_EBOOT_TITLE = Fallout: New Vegas PSP (v0.10)
PSP_EBOOT_ICON = assets/ICON0.PNG

OBJS = src/main.o \
       src/engine_logic_bridge.o \
       src/engine_audio.o \
       src/engine_save.o \
       src/engine_rpg.o \
       src/engine_assets.o \
       src/engine_dialogue.o \
       src/engine_physics.o \
       src/engine_anim.o \
       src/engine_quest.o \
       src/engine_vats.o \
       src/engine_world.o \
       src/engine_input.o \
       src/engine_gfx.o \
       src/engine_ui.o

INCDIR = src ../common ../fnv_decomp_bridge
CFLAGS = -O2 -G0 -Wall -Wextra -DTARGET_PSP
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBDIR =
LIBS = -lpspgum -lpspgu -lpspaudio -lpsppower -lpspctrl -lpspdisplay -lm

EXTRA_TARGETS = EBOOT.PBP

PSPDEV ?= $(shell psp-config --pspdev-path 2>/dev/null || echo $(HOME)/pspdev)
PSPSDK = $(PSPDEV)/psp/sdk
include $(PSPSDK)/lib/build.mak
