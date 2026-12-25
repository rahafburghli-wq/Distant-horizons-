#include "platform/EglSwapHook.hpp"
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
        if (!egl_hook::install()) {
            GlesVertexSink::instance().setEnabled(false);
            if (mLogger) mLogger->error("Failed to install Android EGL render hook");
            return false;
        }
        if (mLogger) {
            mLogger->info("Android GLES mesh sink enabled; awaiting Bedrock camera/world bridge");
        }
        return true;
    }

    bool disable() {
        GlesVertexSink::instance().setEnabled(false);
        if (mLogger) mLogger->info("Android GLES mesh sink disabled");
        return true;
    }

    bool unload() {
        GlesVertexSink::instance().setEnabled(false);
        egl_hook::uninstall();
        if (mLogger) mLogger->info("Distant Horizons Android port unloaded");
        return true;
    }

private:
    pl::log::Logger* mLogger = nullptr;
};

} // namespace
} // namespace dh::android

PL_REGISTER_MOD(dh::android::DistantHorizonsMod, dh::android::DistantHorizonsMod{})
