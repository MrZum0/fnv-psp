# Build FNV PSP Builder (v2.0.0-alpha.1) for Windows x64
$ErrorActionPreference = "Stop"

$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Version = "2.0.0-alpha.1"
$PkgName = "FNV-PSP-Builder-$Version-Windows-x64"
$Stage = Join-Path $Root "dist\$PkgName"
$ZipOut = Join-Path $Root "dist\$PkgName.zip"

Write-Host "[1/4] Compiling native Windows x64 fnv-pipeline.exe (v2)..."
$PipeDir = Join-Path $Root "pipeline_core"
$PipeExe = Join-Path $PipeDir "fnv-pipeline.exe"

if (Get-Command gcc -ErrorAction SilentlyContinue) {
    $Sources = @(
        "pipeline_cli.c", "bsa_reader.c", "esm_parser.c",
        "nif_compiler.c", "kf_compiler.c", "tex_compiler.c",
        "pack_writer.c", "audio_video_stage.c", "self_test_fixture.c"
    ) | ForEach-Object { Join-Path $PipeDir $_ }
    $IncCommon = Join-Path $Root "common"
    $IncBridge = Join-Path $Root "fnv_decomp_bridge"
    & gcc -std=c11 -O2 -Wall -Wextra -Werror "-I$IncCommon" "-I$IncBridge" "-I$PipeDir" @Sources -o $PipeExe "-Wl,-Bstatic" -lz -lpthread "-Wl,-Bdynamic" -lm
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

Write-Host "[2/4] Generating Controls Guide PDF & running fnv-pipeline.exe --self-test..."
python (Join-Path $Root "scripts\make_controls_guide_pdf.py")
$TestOut = Join-Path $env:TEMP "fnv2_win_selftest"
if (Test-Path $TestOut) { Remove-Item -Recurse -Force $TestOut }
& $PipeExe --self-test --output $TestOut --report-json (Join-Path $TestOut "budget.json")
if ($LASTEXITCODE -ne 0) { throw "fnv-pipeline.exe --self-test failed" }
if (-not (Test-Path (Join-Path $TestOut "data\packs\world_core.ppak"))) { throw "world_core.ppak missing" }
Remove-Item -Recurse -Force $TestOut -ErrorAction SilentlyContinue

Write-Host "[3/4] Staging Windows release package..."
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
if (Test-Path $ZipOut) { Remove-Item -Force $ZipOut }
New-Item -ItemType Directory -Force -Path $Stage | Out-Null

Copy-Item $PipeExe (Join-Path $Stage "fnv-pipeline.exe")
Copy-Item (Join-Path $Root "scripts\psp_image_export.py") (Join-Path $Stage "psp_image_export.py")
Copy-Item (Join-Path $Root "desktop_builder\fnv_psp_builder.py") (Join-Path $Stage "fnv_psp_builder.py")
Copy-Item (Join-Path $Root "docs\FNV_PSP_Controls_Guide.pdf") (Join-Path $Stage "FNV_PSP_Controls_Guide.pdf")
Copy-Item (Join-Path $Root "README.md") (Join-Path $Stage "README.md")

foreach ($bin in @("EBOOT.PBP", "fnv_edram.prx")) {
    foreach ($cand in @((Join-Path $Root "psp_engine\$bin"), (Join-Path $Root "dist\$bin"))) {
        if (Test-Path $cand) {
            Copy-Item $cand (Join-Path $Stage $bin)
            break
        }
    }
}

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
