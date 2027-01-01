UNAME_S := $(shell uname -s)
UNAME_M := $(shell uname -m)

CC      ?= cc
ARCH_FLAGS :=
ifeq ($(UNAME_S),Darwin)
  CC := clang
  ifeq ($(UNAME_M),arm64)
    ARCH_FLAGS := -arch arm64
  endif
endif

CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror -Wno-format-truncation $(ARCH_FLAGS) -pthread
LDFLAGS ?= -lz -lm -pthread

SRCS = pipeline_main.c bsa_tool.c tex_tool.c nif_tool.c esm_tool.c profile_tool.c
BIN  = fnv-pipeline

.PHONY: all clean

all: $(BIN)

$(BIN): $(SRCS) pipeline.h ../common/fnvpsp_formats.h
	$(CC) $(CFLAGS) $(SRCS) -o $(BIN) $(LDFLAGS)

clean:
	rm -f $(BIN)
