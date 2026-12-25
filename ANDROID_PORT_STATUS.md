# Android port status

## Verified inputs

- Target repository: `rahafburghli-wq/Distant-horizons-`.
- Upstream source: `theaddonn/Distant-Horizons-Bedrock`, pinned in `upstream`.
- Android loader interface: `LiteLDev/preloader-android`, pinned in `third_party/preloader-android`.
- Supplied game binary: `70v2/libminecraftpe.so`, ELF64 AArch64, target build string previously extracted as `1.26.70.03_RC2`.
- Binary SHA-256: `4058988bd6af48371201d46ef54795a495f44d33b9bc87a00223654f89072c26`.

The game binary is a reverse-engineering reference only. It is deliberately not committed to this public repository.

## What is present in this branch

- Upstream Distant Horizons Bedrock source pinned as a Git submodule.
- Android Preloader headers/runtime pinned as a Git submodule.
- An Android NDK CMake target for the reusable `dh_core` static library.
- Android build workflow for an ARM64 core compile check.

## Required before a real .levipack release

1. Port Bedrock world/chunk ingestion from the Windows LeviLamina client driver to verified Android 1.26.70.03_RC2 interfaces.
2. Resolve and validate Android ARM64 hook targets for the camera/render pass and chunk lifecycle. Do not reuse Windows offsets or assume signatures match.
3. Implement the OpenGL ES mesh uploader, terrain material/shader, render-state restoration, and camera/fog handover for RenderDragon's Android path.
4. Connect the upstream LOD generation, meshing, cache, and culling pipeline to Android-safe storage and bounded worker budgets.
5. Wire settings persistence and Mod Menu controls, including the 8–256 chunk radius and terrain detail selector.
6. Build the native Preloader entry library, package it as `.levipack`, and verify loading, rendering, stability, and performance on the actual device.

A native library that only loads or exposes settings is not a Distant Horizons release. No .levipack is published by this branch until the LOD terrain is actually drawn in-game.
