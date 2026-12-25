# Distant Horizons — Android Port

Android ARM64 port of the Bedrock [Distant Horizons](https://github.com/theaddonn/Distant-Horizons-Bedrock) client mod.

**Android port creator:** Ice.

## Upstream source

The original Distant Horizons Bedrock source is included as the `upstream` git submodule, pinned to the inspected upstream commit. Original project credits, source history reference, and upstream license files remain authoritative for the files in that submodule. The Android port credit does not replace upstream authorship.

The LeviLauncher Android Preloader API is included as `third_party/preloader-android`.

## Target specification

- Minecraft Bedrock Android: **1.26.70.03_RC2**
- ABI: **ARM64 / arm64-v8a**
- Loader/package target: **LeviLauncher Preloader / .levipack**
- LOD distance target: **8–256 chunks**
- Terrain detail target: **1 block / 2 blocks / 4 blocks / ½ chunk / 1 chunk**
- Graphics backend: **OpenGL ES**
- Mobile performance goals: bounded generation queues, bounded worker count, persistent LOD cache, frustum/occlusion culling, low-allocation mesh upload and adaptive detail.

## Build state

The Android ARM64 native runtime now compiles successfully in GitHub Actions. It includes a Preloader native-mod entry, an EGL swap hook, an OpenGL ES mesh sink for Distant Horizons core buffers, and a best-effort shader-uniform camera-matrix probe.

**This is not yet a finished or installable Distant Horizons release.** The Android renderer has not been validated in Minecraft, and no Android Bedrock chunk/world ingestion is connected. Without live chunk snapshots and a confirmed camera matrix, the core receives no real world data to turn into distant terrain. No working `.levipack` is published yet.

See [ANDROID_PORT_STATUS.md](ANDROID_PORT_STATUS.md) for the verified build and remaining integration work.
