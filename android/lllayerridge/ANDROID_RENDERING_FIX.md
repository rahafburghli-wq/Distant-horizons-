# Android rendering fix

This build includes the Android LOD render-distance correction:
- Extend the GLES LOD projection far plane to the configured chunk radius.
- Remap fragment depth to remain compatible with the vanilla depth buffer.
- Pair separate RenderDragon view and projection matrix uniforms.
- Recover camera position using column-major OpenGL matrix layout.

The output remains an experimental development build pending real-device visual verification.
