#!/usr/bin/env bash
set -euo pipefail

# Inspects or clones a local checkout of momusdigital/fnv_decomp for hybrid logic integration.
TARGET_DIR="${1:-$(cd "$(dirname "$0")/.." && pwd)/external/fnv_decomp}"
REPO_URL="https://github.com/momusdigital/fnv_decomp.git"

if [ ! -d "$TARGET_DIR/.git" ]; then
    echo "[sync_fnv_decomp] Cloning $REPO_URL into $TARGET_DIR ..."
    mkdir -p "$(dirname "$TARGET_DIR")"
    git clone --depth 1 "$REPO_URL" "$TARGET_DIR"
else
    echo "[sync_fnv_decomp] Found existing checkout at $TARGET_DIR"
fi

echo "[sync_fnv_decomp] Scanning for portable game-logic candidate modules..."
if [ -d "$TARGET_DIR/src" ]; then
    find "$TARGET_DIR/src" -maxdepth 4 -type f \( -name "*VATS*" -o -name "*Actor*" -o -name "*Quest*" -o -name "*Weapon*" -o -name "*Combat*" -o -name "*Form*" \) | sort | head -n 40
else
    echo "[sync_fnv_decomp] Warning: src/ not found in $TARGET_DIR; inspect layout manually."
fi
echo "[sync_fnv_decomp] Done. Link portable units via FNVPSP_USE_UPSTREAM_DECOMP=1 when adapted for MIPS Allegrex."
