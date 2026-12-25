#pragma once
#include <jni.h>
#include <filesystem>
#include <optional>
#include <string>
namespace horizon::android {
struct SavedWorld { std::filesystem::path path; std::string name; };
std::optional<SavedWorld> locateSavedWorld(JavaVM* vm,const std::filesystem::path& configured);
}
