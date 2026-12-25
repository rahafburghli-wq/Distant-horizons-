# LLLayerRidge Android port status

## Source and target

- User-provided source archive: `LLLayerRidge-0.1.2.zip`.
- Matching upstream source and release: [Cascatelle/LLLayerRidge v0.1.2](https://github.com/Cascatelle/LLLayerRidge/releases/tag/v0.1.2).
- Original project is Windows x64 / Direct3D 12 and targets Bedrock 1.26.60.5 with LeviLamina 26.60.x. The Android port targets Bedrock 1.26.70.03_RC2 and uses the LeviLauncher Android Preloader. 
- Android game binary supplied for version matching: `70v2/libminecraftpe.so`, ELF64 AArch64, SHA-256 `4058988bd6af48371201d46ef54795a495f44d33b9bc87a00223654f89072c26`. It is a reference only and is not committed to this repository.
- Android port creator: **Ice**. Preserve upstream project credits and LGPL-3.0 license notices.

## Reused upstream components

The Android build reuses the original portable modules:

- `lod_core`: world sampling, voxel data, LOD generation and CPU meshing.
- `lod_storage`: SQLite / LMDB cache and persistence.
- `leveldb_importer`: offline Bedrock LevelDB and subchunk decoding.
- `lod_engine`: scheduling, import orchestration and tile output.

The original Windows DX12 renderer, DXIL shader build, LeviLamina hooks, pause menu and Windows adapter are not included in the Android target.

## Android code added

- `android/lllayerridge/src/LLLayerRidgeAndroid.cpp`: native Preloader lifecycle.
- `AndroidWorldLocator.cpp`: JNI-based lookup of Android Bedrock world folders; supports `config/android.json` with `world_path` and `radius_chunks`.
- `AndroidLodRuntime.cpp`: constructs the upstream `LodEngine`, opens a saved-world LevelDB source, and forwards camera updates.
- `GlesTileRenderer.cpp`: GLES 3 upload and draw path for the upstream CPU `TileMesh` output.
- `EglHooks.cpp`: EGL swap hook and best-effort probe of mat4 view/projection uniforms.
- `prepare_source.py`: scoped NDK compatibility changes and an Android xmake target; Windows code paths are retained for the original build.
- `manifest.json`: LeviLauncher `preload-native` package metadata, author Ice.

## What must still be verified

1. The Android ARM64 build must compile and link the LLLayerRidge engine, Preloader and GLES mod library together.
2. The world locator must find the target phone's actual Bedrock saves. If automatic lookup fails, provide a full folder path in `config/android.json`.
3. RenderDragon's actual camera uniforms must match the probe; UBO-based matrix paths may not be seen by the current `glUniformMatrix4fv` probe.
4. LOD geometry must render with correct camera origin, depth, blending, fog and native HUD ordering on Android.
5. Test on the target device for import completion, movement, world switching, memory usage and shutdown safety.
6. Live multiplayer and current in-memory chunk capture are not implemented in this first offline-import path.

A development `.levipack` is not a finished release. Do not call the port complete until it visibly renders distant terrain on-device and remains stable.
