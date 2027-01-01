#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP_DIR="$ROOT/dist/FNV PSP Builder.app"
CONTENTS="$APP_DIR/Contents"
MACOS_DIR="$CONTENTS/MacOS"
RES_DIR="$CONTENTS/Resources"

echo "[1/5] Generating macOS AppIcon.icns, PSP ICON0.PNG & Controls Guide PDF..."
python3 "$ROOT/scripts/make_icons.py"
python3 "$ROOT/scripts/make_controls_guide_pdf.py"

echo "[2/5] Building native Apple Silicon fnv-pipeline..."
make -C "$ROOT/pipeline_core" clean all

echo "[3/5] Cross-compiling no_std Rust PSP Core (mipsel-sony-psp) & PSP EBOOT.PBP..."
if [ -d "$HOME/pspdev/bin" ]; then
    export PATH="$HOME/pspdev/bin:$PATH"
    export PSPDEV="$HOME/pspdev"
fi
if [ -d "$HOME/.cargo/bin" ]; then
    export PATH="$HOME/.cargo/bin:$PATH"
fi
if command -v cargo >/dev/null 2>&1; then
    RUST_NIGHTLY="$(rustup toolchain list 2>/dev/null | awk '/^nightly/{print $1; exit}' || true)"
    if [ -n "$RUST_NIGHTLY" ] && (cd "$ROOT/psp_rust_core" && cargo +"$RUST_NIGHTLY" build -Z build-std=core --target mipsel-sony-psp --release); then
        echo "Built psp_rust_core via rustup ($RUST_NIGHTLY -> mipsel-sony-psp)."
    else
        NIGHTLY_BIN="$(ls -d "$HOME"/.rustup/toolchains/nightly-*/bin 2>/dev/null | tail -n 1 || true)"
        if [ -n "$NIGHTLY_BIN" ] && [ -x "$NIGHTLY_BIN/cargo" ] && [ -x "$NIGHTLY_BIN/rustc" ]; then
            echo "Building psp_rust_core via direct nightly toolchain ($NIGHTLY_BIN -> mipsel-sony-psp)..."
            (cd "$ROOT/psp_rust_core" && RUSTC="$NIGHTLY_BIN/rustc" "$NIGHTLY_BIN/cargo" build -Z build-std=core --target mipsel-sony-psp --release)
        else
            echo "WARNING: Rust nightly toolchain not found; skipping mipsel-sony-psp Rust rebuild."
        fi
    fi
fi
if command -v psp-gcc >/dev/null 2>&1; then
    make -C "$ROOT/psp_engine" clean all
else
    echo "WARNING: psp-gcc not found; skipping EBOOT.PBP rebuild."
fi

echo "[4/5] Compiling SwiftUI macOS Installer (arm64)..."
rm -rf "$APP_DIR"
mkdir -p "$MACOS_DIR" "$RES_DIR"

swiftc \
    -O \
    -swift-version 5 \
    -target arm64-apple-macosx14.0 \
    -framework SwiftUI \
    -framework AppKit \
    -framework Foundation \
    "$ROOT/macos_app/Sources/Models.swift" \
    "$ROOT/macos_app/Sources/PipelineRunner.swift" \
    "$ROOT/macos_app/Sources/Components.swift" \
    "$ROOT/macos_app/Sources/ContentView.swift" \
    "$ROOT/macos_app/Sources/AppMain.swift" \
    -o "$MACOS_DIR/FNVPSPBuilder"

cp "$ROOT/pipeline_core/fnv-pipeline" "$RES_DIR/fnv-pipeline"
chmod +x "$RES_DIR/fnv-pipeline"
if [ -f "$ROOT/scripts/psp_image_export.py" ]; then
    cp "$ROOT/scripts/psp_image_export.py" "$RES_DIR/psp_image_export.py"
    chmod +x "$RES_DIR/psp_image_export.py"
fi
if [ -f "$ROOT/docs/FNV_PSP_Controls_Guide.pdf" ]; then
    cp "$ROOT/docs/FNV_PSP_Controls_Guide.pdf" "$RES_DIR/FNV_PSP_Controls_Guide.pdf"
fi
if [ -f "$ROOT/psp_engine/EBOOT.PBP" ]; then
    cp "$ROOT/psp_engine/EBOOT.PBP" "$RES_DIR/EBOOT.PBP"
fi
if [ -f "$ROOT/psp_engine/fnv_edram.prx" ]; then
    cp "$ROOT/psp_engine/fnv_edram.prx" "$RES_DIR/fnv_edram.prx"
fi
if [ -f "$ROOT/macos_app/Resources/AppIcon.icns" ]; then
    cp "$ROOT/macos_app/Resources/AppIcon.icns" "$RES_DIR/AppIcon.icns"
fi

cat > "$CONTENTS/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>en</string>
    <key>CFBundleExecutable</key>
    <string>FNVPSPBuilder</string>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>CFBundleIdentifier</key>
    <string>local.fnvpsp.builder</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>FNV PSP Builder</string>
    <key>CFBundleDisplayName</key>
    <string>FNV PSP Builder</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>2.0.0-alpha.1</string>
    <key>CFBundleVersion</key>
    <string>20</string>
    <key>LSMinimumSystemVersion</key>
    <string>14.0</string>
    <key>LSApplicationCategoryType</key>
    <string>public.app-category.utilities</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSPrincipalClass</key>
    <string>NSApplication</string>
</dict>
</plist>
PLIST

echo "[5/5] Ad-hoc signing FNV PSP Builder.app..."
codesign --force --deep --sign - "$APP_DIR"
codesign --verify --verbose "$APP_DIR"

echo "Done! Packaged installer: $APP_DIR"
