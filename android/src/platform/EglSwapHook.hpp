#pragma once

namespace dh::android::egl_hook {

/// Installs the render-thread callback at eglSwapBuffers.
bool install();

/// Removes the detour. Safe to call more than once.
void uninstall();

} // namespace dh::android::egl_hook
