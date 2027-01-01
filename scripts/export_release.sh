#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIST="$ROOT/dist"
APP_NAME="FNV PSP Builder.app"
APP_PATH="$DIST/$APP_NAME"
VERSION="2.0.0-alpha.1"
BASENAME="FNV-PSP-Builder-${VERSION}-arm64"
ZIP_PATH="$DIST/${BASENAME}.zip"
DMG_PATH="$DIST/${BASENAME}.dmg"
DMG_STAGE="$DIST/.dmg_stage"
SUMS_PATH="$DIST/SHA256SUMS.txt"

echo "=== Building fresh macOS installer, pipeline, and PSP EBOOT.PBP ==="
"$ROOT/scripts/build_app.sh"

echo "=== Exporting standalone EBOOT.PBP + fnv_edram.prx ==="
if [ -f "$ROOT/psp_engine/EBOOT.PBP" ]; then
    cp "$ROOT/psp_engine/EBOOT.PBP" "$DIST/EBOOT.PBP"
fi
if [ -f "$ROOT/psp_engine/fnv_edram.prx" ]; then
    cp "$ROOT/psp_engine/fnv_edram.prx" "$DIST/fnv_edram.prx"
fi

echo "=== Exporting .zip archive (ditto preserves bundle signature & perms) ==="
rm -f "$ZIP_PATH"
ditto -c -k --sequesterRsrc --keepParent "$APP_PATH" "$ZIP_PATH"

echo "=== Exporting drag-to-Applications .dmg image ==="
rm -rf "$DMG_STAGE" "$DMG_PATH"
mkdir -p "$DMG_STAGE"
ditto "$APP_PATH" "$DMG_STAGE/$APP_NAME"
ln -s /Applications "$DMG_STAGE/Applications"
if [ -f "$ROOT/README.md" ]; then
    cp "$ROOT/README.md" "$DMG_STAGE/README.md"
fi
if [ -f "$ROOT/docs/FNV_PSP_Controls_Guide.pdf" ]; then
    cp "$ROOT/docs/FNV_PSP_Controls_Guide.pdf" "$DMG_STAGE/FNV_PSP_Controls_Guide.pdf"
    cp "$ROOT/docs/FNV_PSP_Controls_Guide.pdf" "$DIST/FNV_PSP_Controls_Guide.pdf"
fi
hdiutil create -volname "FNV PSP Builder ${VERSION}" -srcfolder "$DMG_STAGE" -ov -format UDZO "$DMG_PATH"
rm -rf "$DMG_STAGE"

echo "=== Verifying exports & generating SHA-256 checksums ==="
codesign --verify --deep --strict "$APP_PATH"
(
    cd "$DIST"
    shasum -a 256 "$APP_NAME/Contents/MacOS/FNVPSPBuilder" \
                  "${BASENAME}.dmg" \
                  "${BASENAME}.zip" \
                  "EBOOT.PBP" \
                  "fnv_edram.prx" \
                  "FNV_PSP_Controls_Guide.pdf" > "$SUMS_PATH"
)

ls -lh "$DIST"
cat "$SUMS_PATH"
