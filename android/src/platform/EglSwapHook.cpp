#include "platform/EglSwapHook.hpp"

#include "platform/GlesVertexSink.hpp"

#include <dlfcn.h>
#include <mutex>

#include <EGL/egl.h>
#include <pl/memory/Hook.hpp>

#include <android/log.h>

namespace dh::android::egl_hook {
namespace {

using SwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);

constexpr const char* kLogTag = "DistantHorizons";
std::mutex gMutex;
void* gSwapTarget = nullptr;
void* gOriginalSwap = nullptr;
bool gInstalled = false;
void* gEglHandle = nullptr;

EGLBoolean swapBuffersDetour(EGLDisplay display, EGLSurface surface) {
    const auto original = reinterpret_cast<SwapBuffersFn>(gOriginalSwap);
    if (eglGetCurrentContext() != EGL_NO_CONTEXT) {
        GlesVertexSink::instance().onFrame();
    }
    return original ? original(display, surface) : EGL_FALSE;
}

} // namespace

bool install() {
    std::lock_guard lock(gMutex);
    if (gInstalled) return true;

    gSwapTarget = dlsym(RTLD_DEFAULT, "eglSwapBuffers");
    if (!gSwapTarget) {
        gEglHandle = dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL);
        if (gEglHandle) gSwapTarget = dlsym(gEglHandle, "eglSwapBuffers");
    }
    if (!gSwapTarget) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                            "Could not resolve eglSwapBuffers; render hook not installed");
        return false;
    }

    const int result = pl::memory::hook(
        gSwapTarget,
        reinterpret_cast<pl::memory::FuncPtr>(&swapBuffersDetour),
        &gOriginalSwap
    );
    if (result != 0 || !gOriginalSwap) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                            "Preloader could not detour eglSwapBuffers (code=%d)", result);
        gOriginalSwap = nullptr;
        return false;
    }

    gInstalled = true;
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
                        "Render-thread EGL swap hook installed");
    return true;
}

void uninstall() {
    std::lock_guard lock(gMutex);
    if (!gInstalled) return;

    (void)pl::memory::unhook(
        gSwapTarget,
        reinterpret_cast<pl::memory::FuncPtr>(&swapBuffersDetour)
    );
    gInstalled = false;
    gOriginalSwap = nullptr;
    gSwapTarget = nullptr;
    if (gEglHandle) {
        dlclose(gEglHandle);
        gEglHandle = nullptr;
    }
}

} // namespace dh::android::egl_hook
