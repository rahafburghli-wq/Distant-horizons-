#include "AndroidLodRuntime.hpp"
#include "EglHooks.hpp"
#include <pl/Mod.hpp>
#include <android/log.h>
namespace horizon::android {
namespace {
class LLLayerRidgeAndroidMod {
public:
 bool load(pl::mod::ModContext& context){
  vm_=context.javaVm();data_=context.dataDir();config_=context.configDir();logger_=&context.logger();
  logger_->info("LLLayerRidge Android port by Ice loading (upstream LLLayerRidge 0.1.2)");
  return true;
 }
 bool enable(){
  if(!AndroidLodRuntime::instance().start(vm_,data_,config_,logger_)){
   logger_->error("No saved world could be opened. Check world_path in config/android.json.");return false;
  }
  if(!installEglHooks()){AndroidLodRuntime::instance().stop();logger_->error("Could not install Android EGL hooks");return false;}
  logger_->info("LLLayerRidge Android runtime enabled; offline saved-world import started");return true;
 }
 bool disable(){uninstallEglHooks();AndroidLodRuntime::instance().stop();logger_->info("Disabled");return true;}
 bool unload(){uninstallEglHooks();AndroidLodRuntime::instance().stop();logger_->info("Unloaded");return true;}
private:JavaVM* vm_{};std::filesystem::path data_,config_;pl::log::Logger* logger_{};
};
}
}
PL_REGISTER_MOD(horizon::android::LLLayerRidgeAndroidMod,horizon::android::LLLayerRidgeAndroidMod{})
