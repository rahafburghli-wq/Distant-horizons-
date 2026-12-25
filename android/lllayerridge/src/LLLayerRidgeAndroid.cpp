#include "AndroidLodRuntime.hpp"
#include "EglHooks.hpp"

#include <pl/Mod.hpp>
#include <pl/ModMenu.hpp>
#include <android/log.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace horizon::android {
namespace {

constexpr std::string_view kModuleId = "lllayerridge_android";
constexpr std::string_view kRadiusKey = "radius_chunks";
constexpr std::string_view kWorldPathKey = "world_path";

class LLLayerRidgeAndroidMod {
public:
    bool load(pl::mod::ModContext& context) {
        vm_ = context.javaVm();
        data_ = context.dataDir();
        config_ = context.configDir();
        logger_ = &context.logger();
        modId_ = context.id();

        logger_->info("LLLayerRidge Android port by Ice loading (upstream LLLayerRidge 0.1.2)");

        const auto settings = readSettings();
        const auto radius = std::to_string(settings.value("radius_chunks", 64));
        const auto worldPath = settings.value("world_path", std::string{});

        const bool registered = pl::modmenu::ModuleBuilder(
                std::string(kModuleId), "LLLayerRidge")
            .description("Distant terrain LOD for saved Bedrock worlds. Imports terrain from the selected world's local database.")
            .modId(modId_)
            .defaultEnabled(false)
            .config(std::string(kRadiusKey), "LOD radius", pl::modmenu::ConfigType::SliderInt,
                    radius, "16", "256")
            .config(std::string(kWorldPathKey), "Saved world path", pl::modmenu::ConfigType::Text,
                    worldPath)
            .onToggle([this](std::string_view, bool enabled) {
                if (enabled) {
                    if (!activateRuntime()) {
                        // Keep the visible module state honest when no world can be opened.
                        pl::modmenu::setModuleEnabled(kModuleId, false);
                    }
                } else {
                    deactivateRuntime();
                }
            })
            .onConfigChanged([this](std::string_view, std::string_view key, std::string_view value) {
                handleConfigChanged(key, value);
            })
            .registerModule();

        if (!registered) {
            logger_->error("Could not register LLLayerRidge in the LeviLauncher Mod Menu");
            return false;
        }

        logger_->info("Registered LLLayerRidge in the LeviLauncher Mod Menu");
        return true;
    }

    bool enable() {
        // Route lifecycle activation through the same toggle shown in the launcher menu.
        pl::modmenu::setModuleEnabled(kModuleId, true);
        return true;
    }

    bool disable() {
        pl::modmenu::setModuleEnabled(kModuleId, false);
        return true;
    }

    bool unload() {
        deactivateRuntime();
        pl::modmenu::unregisterModule(kModuleId);
        logger_ = nullptr;
        return true;
    }

private:
    JavaVM* vm_{};
    std::filesystem::path data_;
    std::filesystem::path config_;
    pl::log::Logger* logger_{};
    std::string modId_;
    bool hooksInstalled_{};
    bool runtimeActive_{};

    nlohmann::json readSettings() const {
        nlohmann::json settings = {
            {"world_path", ""},
            {"radius_chunks", 64}
        };
        try {
            std::ifstream input(config_ / "android.json");
            if (input) {
                nlohmann::json parsed;
                input >> parsed;
                if (parsed.is_object()) {
                    if (parsed.contains("world_path") && parsed["world_path"].is_string()) {
                        settings["world_path"] = parsed["world_path"];
                    }
                    if (parsed.contains("radius_chunks") && parsed["radius_chunks"].is_number_integer()) {
                        const int radius = parsed["radius_chunks"].get<int>();
                        settings["radius_chunks"] = std::clamp(radius, 16, 256);
                    }
                }
            }
        } catch (const std::exception& e) {
            if (logger_) logger_->warn("Ignoring invalid Android settings: {}", e.what());
        }
        return settings;
    }

    void handleConfigChanged(std::string_view key, std::string_view value) {
        if (key != kRadiusKey && key != kWorldPathKey) return;

        try {
            auto settings = readSettings();
            if (key == kRadiusKey) {
                const int parsed = std::stoi(std::string(value));
                settings["radius_chunks"] = static_cast<unsigned>(std::clamp(parsed, 16, 256));
            } else {
                settings["world_path"] = std::string(value);
            }

            std::error_code ec;
            std::filesystem::create_directories(config_, ec);
            std::ofstream output(config_ / "android.json", std::ios::trunc);
            if (!output) throw std::runtime_error("cannot write config/android.json");
            output << settings.dump(2) << '\n';
            output.close();
            if (!output) throw std::runtime_error("failed while saving config/android.json");

            if (runtimeActive_) {
                // Settings affect import radius and world selection; restart the importer,
                // but leave EGL hooks installed while the game is running.
                AndroidLodRuntime::instance().stop();
                runtimeActive_ = false;
                if (!startRuntime()) {
                    logger_->error("LLLayerRidge could not restart after the setting change");
                    pl::modmenu::setModuleEnabled(kModuleId, false);
                }
            }
        } catch (const std::exception& e) {
            if (logger_) logger_->error("Could not save LLLayerRidge setting: {}", e.what());
        }
    }

    bool startRuntime() {
        if (!AndroidLodRuntime::instance().start(vm_, data_, config_, logger_)) {
            logger_->error("No readable saved Bedrock world was found. Set Saved world path in the LLLayerRidge menu.");
            return false;
        }

        if (!hooksInstalled_) {
            if (!installEglHooks()) {
                AndroidLodRuntime::instance().stop();
                logger_->error("Could not install Android EGL hooks");
                return false;
            }
            hooksInstalled_ = true;
        }

        runtimeActive_ = true;
        logger_->info("LLLayerRidge runtime enabled; offline saved-world import started");
        return true;
    }

    bool activateRuntime() {
        if (runtimeActive_) return true;
        return startRuntime();
    }

    void deactivateRuntime() {
        if (hooksInstalled_) {
            uninstallEglHooks();
            hooksInstalled_ = false;
        }
        AndroidLodRuntime::instance().stop();
        runtimeActive_ = false;
    }
};

} // namespace
} // namespace horizon::android

PL_REGISTER_MOD(horizon::android::LLLayerRidgeAndroidMod, horizon::android::LLLayerRidgeAndroidMod{})
