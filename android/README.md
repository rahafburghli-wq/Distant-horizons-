# Android build target

This directory builds the platform-independent Distant Horizons core for Android ARM64 using the Android NDK. It intentionally does not yet emit a `.levipack`: the Android Bedrock ingestion and GLES renderer are not implemented in this target.

## Build

From the repository root, with both submodules initialized:

```sh
git submodule update --init --recursive
git -C upstream apply ../android/patches/0001-android-ndk-thread-stop.patch
cmake -S android -B build/android-arm64 \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-24 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/android-arm64 --target dh_core
```

The patch replaces the upstream optional `std::jthread` cleanup worker with a portable `std::thread` plus atomic stop flag and condition variable because Android NDK 27's libc++ lacks the required stop-token implementation. It preserves the cache's periodic cleanup and synchronous shutdown behavior.

The target uses the upstream core sources and vendored headers. The Android Preloader runtime is tracked separately because it is the loader dependency for the eventual native mod.
