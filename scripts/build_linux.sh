#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="0.21.0"
ARCH="$(uname -m)"
PKG_NAME="FNV-PSP-Builder-${VERSION}-Linux-${ARCH}"
STAGE="$ROOT/dist/${PKG_NAME}"
TAR_OUT="$ROOT/dist/${PKG_NAME}.tar.gz"

echo "[1/4] Building native Linux fnv-pipeline..."
make -C "$ROOT/pipeline_core" clean all

echo "[2/4] Generating Controls Guide PDF..."
python3 "$ROOT/scripts/make_controls_guide_pdf.py"

echo "[3/4] Running fnv-pipeline selftest-fixture & build verification..."
rm -rf /tmp/fnv_linux_selftest /tmp/fnv_linux_out
"$ROOT/pipeline_core/fnv-pipeline" selftest-fixture --out /tmp/fnv_linux_selftest
"$ROOT/pipeline_core/fnv-pipeline" build --data /tmp/fnv_linux_selftest --out /tmp/fnv_linux_out
rm -rf /tmp/fnv_linux_selftest /tmp/fnv_linux_out

echo "[4/4] Packaging $TAR_OUT..."
rm -rf "$STAGE" "$TAR_OUT"
mkdir -p "$STAGE"

cp "$ROOT/pipeline_core/fnv-pipeline" "$STAGE/fnv-pipeline"
chmod +x "$STAGE/fnv-pipeline"
cp "$ROOT/desktop_builder/fnv_psp_builder.py" "$STAGE/fnv_psp_builder.py"
chmod +x "$STAGE/fnv_psp_builder.py"
cp "$ROOT/scripts/psp_image_export.py" "$STAGE/psp_image_export.py"
chmod +x "$STAGE/psp_image_export.py"
cp "$ROOT/docs/FNV_PSP_Controls_Guide.pdf" "$STAGE/FNV_PSP_Controls_Guide.pdf"
cp "$ROOT/README.md" "$STAGE/README.md"
if [ -f "$ROOT/psp_engine/EBOOT.PBP" ]; then
    cp "$ROOT/psp_engine/EBOOT.PBP" "$STAGE/EBOOT.PBP"
elif [ -f "$ROOT/dist/EBOOT.PBP" ]; then
    cp "$ROOT/dist/EBOOT.PBP" "$STAGE/EBOOT.PBP"
fi
if [ -f "$ROOT/psp_engine/fnv_edram.prx" ]; then
    cp "$ROOT/psp_engine/fnv_edram.prx" "$STAGE/fnv_edram.prx"
elif [ -f "$ROOT/dist/fnv_edram.prx" ]; then
    cp "$ROOT/dist/fnv_edram.prx" "$STAGE/fnv_edram.prx"
fi

cat > "$STAGE/FNV-PSP-Builder.sh" << 'EOF'
#!/usr/bin/env bash
DIR="$(cd "$(dirname "$0")" && pwd)"
exec python3 "$DIR/fnv_psp_builder.py" "$@"
EOF
chmod +x "$STAGE/FNV-PSP-Builder.sh"

tar -C "$ROOT/dist" -czf "$TAR_OUT" "$PKG_NAME"
rm -rf "$STAGE"
echo "Done! Linux package created: $TAR_OUT"
