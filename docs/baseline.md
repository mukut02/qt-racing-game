# Baseline (2026-11-28)

Recorded on Ubuntu 24.04, GCC 13.3, Qt 6.4.2 (distro packages), Ninja, before any plan work.

| Item | Result |
|---|---|
| Release build (clean, 38 steps) | about 23 s |
| Debug build | succeeds |
| Compiler warnings | 0 with the default flags (no `-Wall` yet). With `-Wall -Wextra -Wpedantic` (added in A2): **31** (18 `-Wunused-variable`, 13 `-Wunused-parameter`). |
| `ctest` | 1/1 passed (`network_auth`, 0.34 s) |
| Start-up (process start to window shown and two event-loop passes, offscreen) | about 310 ms (3 runs: 315, 311, 311 ms) |
| Minimum Qt that builds | **6.4.2** (Ubuntu 24.04 distro Qt). No newer API was needed. |
| Visual baseline | `docs/baseline/*.png`, 10 images from `capture_screenshots` |

## How to reproduce
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
ctest --test-dir build --output-on-failure
APEX_SCREENSHOT_DIR=docs/baseline QT_QPA_PLATFORM=offscreen ./build/capture_screenshots
```

## Notes
- `capture_screenshots` used to write to hardcoded Windows paths (`C:/Users/...`), so on any other machine the saves failed silently. It now writes to `$APEX_SCREENSHOT_DIR` (default: current directory), and `--export-assets` writes to `$APEX_ASSET_DIR` (default `relay_server/assets`).
- The offscreen platform has no real font engine on some systems, so the text in these images may differ from a desktop run. Compare like with like (offscreen against offscreen).
- Start-up time was measured with a temporary `QElapsedTimer` in `main.cpp`, which was removed afterwards.

## Update (E3)
- The screenshot tool now seeds cosmetic randomness, so two runs of the same build give identical pixels (checked on all 10 images). `docs/baseline/` was regenerated from the code at that point: it reflects the fixed-timestep, seeded-RNG engine rather than the original build.
- To compare against it: `APEX_GOLDEN_DIR=$PWD/docs/baseline ctest --test-dir build -R screenshots --output-on-failure` (per-channel tolerance 6/255, at most 0.2% of pixels may differ). It is opt-in because text rendering differs between operating systems.
