# Fallout: New Vegas PSP — 4 MiB eDRAM Kernel PRX Makefile (v0.21.0)
TARGET = fnv_edram
OBJS = main.o ge_stub.o

BUILD_PRX = 1
PRX_EXPORTS = exports.exp
USE_KERNEL_LIBC = 1
USE_KERNEL_LIBS = 1

CFLAGS = -O2 -G0 -Wall -Wextra -fsingle-precision-constant
ASFLAGS = $(CFLAGS)
LDFLAGS = -nostartfiles

PSPDEV ?= $(shell psp-config --pspdev-path 2>/dev/null || echo $(HOME)/pspdev)
PSPSDK = $(PSPDEV)/psp/sdk
include $(PSPSDK)/lib/build_prx.mak
