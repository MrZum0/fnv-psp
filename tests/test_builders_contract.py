#!/usr/bin/env python3
"""TDD contract verification for macOS SwiftUI, Windows/Linux Tkinter builders, pipeline stdout, and CI."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def main():
    models_swift = read("macos_app/Sources/Models.swift")
    content_swift = read("macos_app/Sources/ContentView.swift")
    runner_swift = read("macos_app/Sources/PipelineRunner.swift")
    desktop_py = read("desktop_builder/fnv_psp_builder.py")
    cli_c = read("pipeline_core/pipeline_cli.c")
    ci_yml = read(".github/workflows/build-cross-platform.yml")

    # 1. Control Preset IDs MUST match psp_engine/src/core/input.c (0=Classic D-Pad, 1=Face Cam, 2=Southpaw)!
    assert "case classicDPad = 0" in models_swift or "case classicTPS = 0" in models_swift, \
        "Models.swift ControlPreset 0 must be Classic D-Pad (matching input.c)"
    assert "case faceCam = 1" in models_swift or "case peaceWalker = 1" in models_swift, \
        "Models.swift ControlPreset 1 must be Face Camera (matching input.c)"
    assert "case southpaw = 2" in models_swift, \
        "Models.swift ControlPreset 2 must be Southpaw (matching input.c)"

    # 2. Both GUIs expose edram_4mb_prx opt-in toggle (default OFF) + PLUGINS.TXT hint!
    assert "edramPrxOptIn" in runner_swift and "edramPrxOptIn: Bool = false" in runner_swift, \
        "PipelineRunner.swift must expose edramPrxOptIn = false"
    assert "PLUGINS.TXT" in content_swift and "edramPrxOptIn" in content_swift, \
        "ContentView.swift must expose 4 MiB eDRAM PRX opt-in toggle and PLUGINS.TXT hint"
    assert "var_edram_prx" in desktop_py and "BooleanVar(value=False)" in desktop_py, \
        "fnv_psp_builder.py must expose var_edram_prx defaulting to False"
    assert "PLUGINS.TXT" in desktop_py, "fnv_psp_builder.py must show PLUGINS.TXT hint"

    # 3. Both GUIs pass user settings (--control-preset, --hud-theme, --edram-prx, --include-dlc, --fog-preset)
    for flag in ("--control-preset", "--hud-theme", "--edram-prx", "--include-dlc", "--fog-preset"):
        assert flag in runner_swift, f"PipelineRunner.swift missing {flag}"
        assert flag in desktop_py, f"fnv_psp_builder.py missing {flag}"

    # 4. Zero stale legacy FNVPSP000 or v0.21.1 roadmap copy!
    assert "FNVPSP000" not in content_swift, "Stale FNVPSP000 found in ContentView.swift"
    assert "FNVPSP000" not in desktop_py, "Stale FNVPSP000 found in fnv_psp_builder.py"
    assert "FNVPSP2" in content_swift and "FNVPSP2" in desktop_py, "Both GUIs must reference FNVPSP2"
    assert "IMPLEMENTED IN v0.21.1" not in desktop_py, "Stale v0.21.1 copy still in fnv_psp_builder.py Tab 5!"
    assert "v2.0.0-alpha.1" in desktop_py, "fnv_psp_builder.py Tab 5 must document v2.0.0-alpha.1"

    # 5. Pipe-delimited [STAGE] id|status|detail and [SUMMARY] tex=... matching GUI parsers!
    assert "[STAGE] bsa|active|" in cli_c and "[STAGE] package|done|" in cli_c, \
        "pipeline_cli.c must emit pipe-delimited [STAGE] markers"
    assert "[SUMMARY] tex=" in cli_c, "pipeline_cli.c must emit key=value [SUMMARY] marker"

    # 6. Frozen converter passes hybrid_limit_mb=1792 & CI runs test_exporter_hybrid.py!
    conv_block = desktop_py[desktop_py.index("def run_converter"):]
    assert "hybrid_limit_mb=1792" in conv_block, "Frozen converter must pass hybrid_limit_mb=1792"
    assert "test_exporter_hybrid.py" in ci_yml, "CI workflow must run test_exporter_hybrid.py"
    assert "test_builders_contract.py" in ci_yml, "CI workflow must run test_builders_contract.py"

    print("ALL BUILDER & CI CONTRACT TESTS PASSED")


if __name__ == "__main__":
    main()
