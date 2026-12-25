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
- LOD distance: **8–256 chunks**
- Terrain detail selector: **1 block / 2 blocks / 4 blocks / ½ chunk / 1 chunk**
- Graphics backend: **OpenGL ES**
- Mobile performance goals: bounded generation queues, bounded worker count, persistent LOD cache, frustum/occlusion culling, low-allocation mesh upload and adaptive detail.

## Build state

The Android port is **not yet a finished installable mod**. The upstream renderer and Bedrock integration are Windows/LeviLamina-specific. This repository separates the reusable platform-independent Distant Horizons core from the Android-specific game hooks, world ingestion, GLES renderer, and Preloader integration. The Android core CMake target is a build/compatibility step; it is not represented as a working LOD renderer or a release package.

See [ANDROID_PORT_STATUS.md](ANDROID_PORT_STATUS.md) and [android/README.md](android/README.md).
