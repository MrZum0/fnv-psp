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

CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror -I../common -I../fnv_decomp_bridge $(ARCH_FLAGS) -pthread
LDFLAGS ?= -lz -lm -pthread

SRCS = pipeline_cli.c bsa_reader.c esm_parser.c nif_compiler.c kf_compiler.c tex_compiler.c pack_writer.c audio_video_stage.c self_test_fixture.c
BIN  = fnv-pipeline

.PHONY: all clean

all: $(BIN)

$(BIN): $(SRCS) pipeline_v2.h ../common/fnvpsp_v2.h ../fnv_decomp_bridge/fnv_decomp_bridge.h
	$(CC) $(CFLAGS) $(SRCS) -o $(BIN) $(LDFLAGS)

clean:
	rm -f $(BIN)
