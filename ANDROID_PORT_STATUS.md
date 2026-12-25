# Android port status

## Verified inputs

- Target repository: `rahafburghli-wq/Distant-horizons-`.
- Upstream source: `theaddonn/Distant-Horizons-Bedrock`, pinned in `upstream`.
- Android loader interface: `LiteLDev/preloader-android`, pinned in `third_party/preloader-android`.
- Supplied game binary: `70v2/libminecraftpe.so`, ELF64 AArch64, target build string previously extracted as `1.26.70.03_RC2`.
- Binary SHA-256: `4058988bd6af48371201d46ef54795a495f44d33b9bc87a00223654f89072c26`.
- The game binary is a reverse-engineering reference only; it is not committed to this public repository.

## Build verification

- Android NDK: `27.1.12297006`.
- ABI: `arm64-v8a`.
- The upstream platform-independent `dh_core` compiled successfully in GitHub Actions:
  [Android ARM64 core compile — successful run](https://github.com/rahafburghli-wq/Distant-horizons-/actions/runs/51758714133).
- An Android-only portability patch replaces the upstream optional `std::jthread` cleanup worker with `std::thread`, an atomic stop flag, and a condition variable. The cleanup cadence and synchronous shutdown are preserved.

## What is present in this branch

- The upstream Distant Horizons Bedrock project pinned as a Git submodule.
- LeviLauncher Android Preloader source pinned as a Git submodule.
- An Android NDK CMake target for the reusable `dh_core` static library.
- An Actions workflow that installs NDK, applies the Android portability patch, configures ARM64, and builds the core.
- Creator credit for this Android port: **Ice**. Original upstream credits and license notices remain separate.

## Required before a real .levipack release

1. Port Bedrock world/chunk ingestion from the Windows LeviLamina client driver to verified Android 1.26.70.03_RC2 interfaces.
2. Resolve and validate Android ARM64 hook targets for the camera/render pass and chunk lifecycle. Do not reuse Windows offsets or assume signatures match.
3. Implement the OpenGL ES mesh uploader, terrain material/shader, render-state restoration, and camera/fog handover for Android RenderDragon.
4. Connect upstream LOD generation, meshing, cache, and culling to Android-safe storage and bounded worker budgets.
5. Wire persistent settings and in-game controls, including the 8–256 chunk radius and 1-block / 2-block / 4-block / half-chunk / full-chunk terrain resolution.
6. Build the native Preloader entry library, package it as `.levipack`, and verify loading, rendering, stability, and performance on the actual device.

The successful `dh_core` compile is not an installable mod. A native library that only loads or exposes settings is not a Distant Horizons release. No `.levipack` is published by this branch until the LOD terrain is actually drawn in-game.
