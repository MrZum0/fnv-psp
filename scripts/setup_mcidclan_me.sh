#!/usr/bin/env bash
set -euo pipefail

# Fallout: New Vegas PSP — Optional mcidclan Media Engine Custom Core + MIST Installer (v0.21.0)
# Installs MIT-licensed mcidclan/psp-media-engine-custom-core & mcidclan/psp-media-engine-mist
# into $PSPDEV so `make -C psp_engine ENABLE_ME_MIST=1` unlocks bare-metal 2nd-core ME + VME
# job dispatch ALONGSIDE Sony's official sceMp3/sceMpeg AV hardware modules & PSP sleep/wake!

PSPDEV="${PSPDEV:-$HOME/pspdev}"
export PSPDEV
export PATH="$PSPDEV/bin:$PATH"

if ! command -v psp-gcc >/dev/null 2>&1; then
  echo "ERROR: psp-gcc not found. Install pspdev at \$PSPDEV ($PSPDEV) first."
  exit 1
fi

TMP_DIR="${TMPDIR:-/tmp}/fnv_mcidclan_me_setup"
rm -rf "$TMP_DIR"
mkdir -p "$TMP_DIR"

echo "[1/2] Building & installing mcidclan/psp-media-engine-custom-core (me-core + me-lib + vme-lib)..."
git clone --depth=1 https://github.com/mcidclan/psp-media-engine-custom-core.git "$TMP_DIR/me-core"
(cd "$TMP_DIR/me-core" && make clean && make install)

echo "[2/2] Building & installing mcidclan/psp-media-engine-mist (MIST syscall injection via DMACPLUS)..."
git clone --depth=1 https://github.com/mcidclan/psp-media-engine-mist.git "$TMP_DIR/me-mist"
mkdir -p "$TMP_DIR/me-mist/build"
(cd "$TMP_DIR/me-mist/build" && psp-cmake -DPRX_FREE=0 .. && make clean && make install)

echo ""
echo "Done! Build FNV PSP with live dual-core ME MIST + VME offload enabled:"
echo "  make -C psp_engine clean all ENABLE_ME_MIST=1"
