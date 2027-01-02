# Build FNV PSP Builder (v0.23.2) for Windows x64
# Supports MinGW-w64 (MSYS2) or CMake/MSVC + optional PyInstaller standalone .exe.
$ErrorActionPreference = "Stop"

$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Version = "0.23.2"
$PkgName = "FNV-PSP-Builder-$Version-Windows-x64"
$Stage = Join-Path $Root "dist\$PkgName"
$ZipOut = Join-Path $Root "dist\$PkgName.zip"

Write-Host "[1/4] Compiling native Windows x64 fnv-pipeline.exe..."
$PipeDir = Join-Path $Root "pipeline_core"
$PipeExe = Join-Path $PipeDir "fnv-pipeline.exe"

if (Get-Command gcc -ErrorAction SilentlyContinue) {
    $Sources = @(
        "pipeline_main.c", "bsa_tool.c", "tex_tool.c",
        "nif_tool.c", "esm_tool.c", "profile_tool.c"
    ) | ForEach-Object { Join-Path $PipeDir $_ }
    & gcc -std=c11 -O2 -Wall -Wextra -Wno-format-truncation @Sources -o $PipeExe "-Wl,-Bstatic" -lz -lpthread "-Wl,-Bdynamic" -lm
    if ($LASTEXITCODE -ne 0) { throw "gcc compilation of fnv-pipeline.exe failed" }
} else {
    $BuildDir = Join-Path $PipeDir "build"
    cmake -S $PipeDir -B $BuildDir -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }
    cmake --build $BuildDir --config Release
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed" }
    $Found = Get-ChildItem -Path $BuildDir -Recurse -Filter "fnv-pipeline.exe" | Select-Object -First 1
    if (-not $Found) { throw "fnv-pipeline.exe not produced by CMake" }
    Copy-Item $Found.FullName $PipeExe -Force
}

Write-Host "[2/4] Generating Controls Guide PDF & running fnv-pipeline.exe selftest verification..."
python (Join-Path $Root "scripts\make_controls_guide_pdf.py")
$TestFix = Join-Path $env:TEMP "fnv_win_selftest"
$TestOut = Join-Path $env:TEMP "fnv_win_out"
if (Test-Path $TestFix) { Remove-Item -Recurse -Force $TestFix }
if (Test-Path $TestOut) { Remove-Item -Recurse -Force $TestOut }
& $PipeExe selftest-fixture --out $TestFix
if ($LASTEXITCODE -ne 0) { throw "fnv-pipeline.exe selftest-fixture failed" }
& $PipeExe build --data $TestFix --out $TestOut
if ($LASTEXITCODE -ne 0) { throw "fnv-pipeline.exe build failed" }
Remove-Item -Recurse -Force $TestFix, $TestOut -ErrorAction SilentlyContinue
python (Join-Path $Root "tests\test_v22_exporter_and_builders.py")
if ($LASTEXITCODE -ne 0) { throw "test_v22_exporter_and_builders.py failed" }

Write-Host "[3/4] Staging Windows release package..."
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
if (Test-Path $ZipOut) { Remove-Item -Force $ZipOut }
New-Item -ItemType Directory -Force -Path $Stage | Out-Null

Copy-Item $PipeExe (Join-Path $Stage "fnv-pipeline.exe")
Copy-Item (Join-Path $Root "scripts\psp_image_export.py") (Join-Path $Stage "psp_image_export.py")
Copy-Item (Join-Path $Root "desktop_builder\fnv_psp_builder.py") (Join-Path $Stage "fnv_psp_builder.py")
Copy-Item (Join-Path $Root "docs\FNV_PSP_Controls_Guide.pdf") (Join-Path $Stage "FNV_PSP_Controls_Guide.pdf")
Copy-Item (Join-Path $Root "README.md") (Join-Path $Stage "README.md")

$EbootCands = @(
    (Join-Path $Root "psp_engine\EBOOT.PBP"),
    (Join-Path $Root "dist\EBOOT.PBP")
)
foreach ($eb in $EbootCands) {
    if (Test-Path $eb) {
        Copy-Item $eb (Join-Path $Stage "EBOOT.PBP")
        break
    }
}
$PrxCands = @(
    (Join-Path $Root "psp_engine\fnv_edram.prx"),
    (Join-Path $Root "dist\fnv_edram.prx")
)
foreach ($px in $PrxCands) {
    if (Test-Path $px) {
        Copy-Item $px (Join-Path $Stage "fnv_edram.prx")
        break
    }
}

# Build standalone GUI FNV-PSP-Builder.exe if PyInstaller is installed
$HasPyInstaller = $false
try {
    python -m PyInstaller --version | Out-Null
    $HasPyInstaller = ($LASTEXITCODE -eq 0)
} catch { $HasPyInstaller = $false }

if ($HasPyInstaller) {
    Write-Host "Building standalone FNV-PSP-Builder.exe with PyInstaller..."
    $PyDist = Join-Path $Root "dist\.pyinstaller_win"
    python -m PyInstaller --noconfirm --onefile --windowed --name "FNV-PSP-Builder" `
        --distpath $PyDist `
        --add-data "$PipeExe;." `
        --add-data "$(Join-Path $Root 'scripts\psp_image_export.py');." `
        --add-data "$(Join-Path $Root 'docs\FNV_PSP_Controls_Guide.pdf');." `
        (Join-Path $Root "desktop_builder\fnv_psp_builder.py")
    if ($LASTEXITCODE -eq 0 -and (Test-Path (Join-Path $PyDist "FNV-PSP-Builder.exe"))) {
        Copy-Item (Join-Path $PyDist "FNV-PSP-Builder.exe") (Join-Path $Stage "FNV-PSP-Builder.exe")
    }
    Remove-Item -Recurse -Force $PyDist, (Join-Path $Root "build"), (Join-Path $Root "FNV-PSP-Builder.spec") -ErrorAction SilentlyContinue
}

# Always include a clean double-click .bat launcher as fallback
@"
@echo off
cd /d "%~dp0"
if exist "FNV-PSP-Builder.exe" (
    start "" "FNV-PSP-Builder.exe"
) else (
    pythonw fnv_psp_builder.py || python fnv_psp_builder.py
)
"@ | Set-Content -Encoding ASCII (Join-Path $Stage "Launch-FNV-PSP-Builder.bat")

Write-Host "[4/4] Creating $ZipOut..."
Compress-Archive -Path $Stage -DestinationPath $ZipOut -Force
Remove-Item -Recurse -Force $Stage
Write-Host "Done! Windows x64 package created: $ZipOut"
