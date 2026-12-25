#pragma once

namespace dh::android::gl_probe {

/// Installs a guarded probe on GLES matrix uploads. It only publishes a camera
/// view-projection matrix after a matching active mat4 uniform is discovered.
bool install();

/// Removes the GLES detour and clears cached program metadata.
void uninstall();

} // namespace dh::android::gl_probe
