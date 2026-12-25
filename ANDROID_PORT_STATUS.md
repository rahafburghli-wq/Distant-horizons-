# Android port status

## Verified target inputs

- Target repository: `rahafburghli-wq/Distant-horizons-`.
- Upstream source: `theaddonn/Distant-Horizons-Bedrock`, pinned in `upstream`.
- Android loader interface: `LiteLDev/preloader-android`, pinned in `third_party/preloader-android`.
- Supplied game binary: `70v2/libminecraftpe.so`, ELF64 AArch64, target build string previously extracted as `1.26.70.03_RC2`.
- Binary SHA-256: `4058988bd6af48371201d46ef54795a495f44d33b9bc87a00223654f89072c26`.
- The game binary is a reverse-engineering reference only; it is not committed to this public repository.

## Verified Android build

- Android NDK: `27.1.12297006`.
- ABI: `arm64-v8a`.
- The platform-independent Distant Horizons core compiles successfully.
- The pinned Android Preloader target compiles successfully.
- The Android native mod target `libdistant_horizons_android.so` compiles successfully.
- Successful full runtime build: [Android ARM64 runtime build](https://github.com/rahafburghli-wq/Distant-horizons-/actions/runs/51777490143).
- The Android portability patch replaces the upstream optional `std::jthread` cleanup worker with `std::thread`, an atomic stop flag, and a condition variable. The cleanup cadence and synchronous shutdown are preserved.

## Android implementation committed

- `android/src/DistantHorizonsMod.cpp`: LeviLauncher Preloader native-mod lifecycle entry, with creator credit **Ice**.
- `android/src/platform/EglSwapHook.cpp`: EGL swap detour that runs on the render thread while the game's EGL context is current.
- `android/src/platform/GlesVertexSink.cpp`: Android OpenGL ES 3 mesh sink implementing the upstream `dh::IVertexSink` contract. It converts the core's 16-byte DH vertices, expands quads into triangles, queues uploads from worker threads, and creates/draws GPU buffers on the render thread.
- `android/src/platform/GlCameraProbe.cpp`: best-effort probe for active mat4 shader uniforms named like view-projection, view, or projection. It only supplies a candidate matrix; real RenderDragon uniform matching and world-coordinate correctness still need in-game verification.
- `android/manifest.json`: native Preloader package manifest for Bedrock `1.26.70.03_RC2`.

## What is still missing before a real .levipack release

1. **Android Bedrock world/chunk ingestion.** Port the upstream client ingestion design to verified Android 1.26.70.03_RC2 interfaces: chunk-load/subchunk-load notifications, safe live chunk snapshots, block-change invalidation, block/biome serialization, and bounded update queues. The upstream Windows LeviLamina hooks cannot be reused as Android offsets or signatures.
2. **Camera/render integration validation.** Confirm the matrix probe captures the real world camera (not UI/shadow passes), verify coordinate origin and build-height conversion, and ensure the render hook runs at a safe point in RenderDragon's frame.
3. **Core world lifecycle.** Instantiate and tick the Distant Horizons world with Android-safe logger, clock, storage, block table, worker budget, and vertex sink; feed it independent chunk snapshots.
4. **RenderDragon compatibility.** Validate depth, blend, culling, fog, transparency, shader/material handover and GL state restoration against the actual in-game frame graph. The current GLES shader is only a first backend stage.
5. **On-device testing and packaging.** Load the native mod on the target phone, verify terrain is actually drawn and remains stable while moving, then create and test the final `.levipack`.

A successful native compile is not a functioning LOD renderer. A package that only loads hooks or reports settings is not a Distant Horizons release. No final `.levipack` is published until it ingests real Bedrock chunks and visibly renders distant terrain in-game.
