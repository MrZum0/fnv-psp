#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="2.0.0-alpha.1"
ARCH="$(uname -m)"
PKG_NAME="FNV-PSP-Builder-${VERSION}-Linux-${ARCH}"
STAGE="$ROOT/dist/${PKG_NAME}"
TAR_OUT="$ROOT/dist/${PKG_NAME}.tar.gz"

echo "[1/4] Building native Linux fnv-pipeline (v2)..."
make -C "$ROOT/pipeline_core" clean all

echo "[2/4] Generating Controls Guide PDF..."
python3 "$ROOT/scripts/make_controls_guide_pdf.py"

echo "[3/4] Running fnv-pipeline --self-test verification..."
rm -rf /tmp/fnv_linux_selftest
"$ROOT/pipeline_core/fnv-pipeline" --self-test --output /tmp/fnv_linux_selftest --report-json /tmp/fnv_linux_selftest/budget.json
test -f /tmp/fnv_linux_selftest/data/packs/world_core.ppak
test -f /tmp/fnv_linux_selftest/data/voice_index.pvox
rm -rf /tmp/fnv_linux_selftest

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
for bin in EBOOT.PBP fnv_edram.prx; do
    if [ -f "$ROOT/psp_engine/$bin" ]; then
        cp "$ROOT/psp_engine/$bin" "$STAGE/$bin"
    elif [ -f "$ROOT/dist/$bin" ]; then
        cp "$ROOT/dist/$bin" "$STAGE/$bin"
    fi
done

cat > "$STAGE/FNV-PSP-Builder.sh" << 'EOF'
#!/usr/bin/env bash
DIR="$(cd "$(dirname "$0")" && pwd)"
exec python3 "$DIR/fnv_psp_builder.py" "$@"
EOF
chmod +x "$STAGE/FNV-PSP-Builder.sh"

tar -C "$ROOT/dist" -czf "$TAR_OUT" "$PKG_NAME"
rm -rf "$STAGE"
echo "Done! Linux package created: $TAR_OUT"
