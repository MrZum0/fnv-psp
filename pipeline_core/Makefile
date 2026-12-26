CC      ?= clang
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Werror -arch arm64 -pthread
LDFLAGS ?= -lz -lm -pthread

SRCS = pipeline_main.c bsa_tool.c tex_tool.c nif_tool.c esm_tool.c profile_tool.c
BIN  = fnv-pipeline

.PHONY: all clean

all: $(BIN)

$(BIN): $(SRCS) pipeline.h ../common/fnvpsp_formats.h
	$(CC) $(CFLAGS) $(SRCS) -o $(BIN) $(LDFLAGS)

clean:
	rm -f $(BIN)
