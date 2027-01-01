# `fnv_decomp_bridge` (v2 FormID ABI)

This directory defines the portable C11 ABI bridge (`fnv_decomp_bridge.h`) linking `momusdigital/fnv_decomp`-compatible *Fallout: New Vegas* (v1.4.0.525) formulas and FormID-driven RPG state with the Sony PSP hybrid engine (`psp_engine/`) and `no_std` Rust MIPS2 core (`psp_rust_core/`).

- All weapons, armors, outfits (`MODS` -> `TXST`), NPCs, quests, map markers, world memory entries, and Save v2 records are keyed by retail `uint32_t` FormIDs.
- Use `scripts/sync_fnv_decomp.sh` to inspect or synchronize upstream `momusdigital/fnv_decomp` sources locally inside `external/` (git-ignored).
