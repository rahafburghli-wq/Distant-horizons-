#pragma once
#include "AndroidWorldLocator.hpp"
#include <memory>
#include <filesystem>
#include <string>
#include <pl/Logger.hpp>
namespace horizon::lod_engine { class LodEngine; }
namespace horizon::android {
class AndroidLodRuntime {
public:
 static AndroidLodRuntime& instance();
 bool start(JavaVM* vm,const std::filesystem::path& data,const std::filesystem::path& config,pl::log::Logger* logger);
 void stop();
 void setCamera(const float* vp,const float* view,const float* projection);
 void onFrame();
private:
 AndroidLodRuntime()=default;
 std::unique_ptr<horizon::lod_engine::LodEngine> engine_;
 JavaVM* vm_{};pl::log::Logger* logger_{};
 std::filesystem::path data_,config_;
 std::int64_t epoch_{};
 std::uint64_t worldHash_{};
 int minY_{-64},maxY_{320};float vanillaDistance_{128.f};
 unsigned radiusChunks_{64};
};
}
