#include "platform/EglSwapHook.hpp"
#include "platform/GlCameraProbe.hpp"
#include "platform/GlesVertexSink.hpp"

#include <pl/Mod.hpp>

#include <android/log.h>

namespace dh::android {
namespace {

constexpr const char* kLogTag = "DistantHorizons";

class DistantHorizonsMod {
public:
    bool load(pl::mod::ModContext& context) {
        mLogger = &context.logger();
        mLogger->info("Distant Horizons Android port loading (creator: Ice)");
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                            "Native Preloader entry loaded; waiting for enable");
        return true;
    }

    bool enable() {
        GlesVertexSink::instance().setEnabled(true);

        // The probe is best-effort: the mod remains safely loaded if the game
        // exposes GLES through a dispatch table that cannot be detoured here.
        if (!gl_probe::install() && mLogger) {
            mLogger->warn("Camera matrix probe unavailable; LOD drawing stays gated");
        }

        if (!egl_hook::install()) {
            GlesVertexSink::instance().setEnabled(false);
            gl_probe::uninstall();
            if (mLogger) mLogger->error("Failed to install Android EGL render hook");
            return false;
        }
        if (mLogger) {
            mLogger->info("Android GLES mesh sink enabled; waiting for Bedrock chunk ingestion");
        }
        return true;
    }

    bool disable() {
        GlesVertexSink::instance().setEnabled(false);
        egl_hook::uninstall();
        gl_probe::uninstall();
        if (mLogger) mLogger->info("Disabled");
        return true;
    }

    bool unload() {
        GlesVertexSink::instance().setEnabled(false);
        egl_hook::uninstall();
        gl_probe::uninstall();
        if (mLogger) mLogger->info("Unloaded");
        return true;
    }

private:
    pl::log::Logger* mLogger = nullptr;
};

} // namespace
} // namespace dh::android

PL_REGISTER_MOD(dh::android::DistantHorizonsMod, dh::android::DistantHorizonsMod{})
