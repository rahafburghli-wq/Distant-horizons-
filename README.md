# LLLayerRidge — Android port

Android ARM64 / LeviLauncher port of the uploaded **LLLayerRidge 0.1.2** Bedrock LOD mod.

**Android port creator:** Ice. Original LLLayerRidge authorship, contributors, and LGPL-3.0 notices are preserved; the Android port credit does not replace upstream attribution.

## Porting approach

This is a port of [Cascatelle/LLLayerRidge](https://github.com/Cascatelle/LLLayerRidge) at release [v0.1.2](https://github.com/Cascatelle/LLLayerRidge/releases/tag/v0.1.2), not a rewrite of Distant Horizons.

The Android target reuses the upstream portable LOD engine, voxel mesher, LevelDB importer, cache/storage layer and scheduler. The Windows-only Direct3D 12 renderer and LeviLamina adapter are excluded from the Android build and replaced by a GLES 3 tile renderer plus a LeviLauncher Android Preloader entry.

## Target

- Minecraft Bedrock Android: **1.26.70.03_RC2**
- ABI: **ARM64 / arm64-v8a**
- Loader/package: **LeviLauncher Android Preloader / .levipack**
- Renderer: **OpenGL ES 3**
- Mobile starting radius: **64 chunks** (configurable)
- Worker count: **2 mesh workers**
- The initial Android path imports saved Bedrock worlds from LevelDB. A live multiplayer / loaded-chunk capture adapter is a separate integration step.

## Current implementation

- Native Preloader mod entry credited to Ice.
- Android JNI world-folder discovery, with a manual `world_path` override.
- Upstream LLLayerRidge portable engine build target.
- OpenGL ES mesh upload and drawing for LLLayerRidge `TileMesh` output.
- EGL swap hook and best-effort camera matrix uniform probe.
- Android portability patch for stop-aware threads, cache file leases and NDK-incompatible formatting.

**This is still an experimental port, not a verified release.** A successful compiler run does not establish that RenderDragon's camera uniforms are captured correctly or that LOD meshes render correctly in-game. Saved-world scanning, camera matching, GL state interaction, and on-device stability must be tested before calling it complete. The Android package should be treated as a development build until those tests pass.

See [ANDROID_PORT_STATUS.md](ANDROID_PORT_STATUS.md) for build and integration status.
