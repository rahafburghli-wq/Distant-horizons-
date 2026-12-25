#include "AndroidWorldLocator.hpp"
#include <algorithm>
#include <system_error>
#include <vector>

namespace horizon::android {
namespace {
std::string javaString(JNIEnv* env,jstring value){
 if(!value)return {};const char* p=env->GetStringUTFChars(value,nullptr);
 std::string out=p?p:"";if(p)env->ReleaseStringUTFChars(value,p);return out;
}
std::filesystem::path externalRoot(JavaVM* vm,bool external){
 if(!vm)return {};JNIEnv* env=nullptr;bool attached=false;
 jint rc=vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6);
 if(rc==JNI_EDETACHED){if(vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return {};attached=true;}
 if(!env)return {};
 std::filesystem::path out; jclass activity=env->FindClass("android/app/ActivityThread");
 if(activity){
  jmethodID current=env->GetStaticMethodID(activity,"currentApplication","()Landroid/app/Application;");
  jobject app=current?env->CallStaticObjectMethod(activity,current):nullptr;
  if(app){
   jclass cls=env->GetObjectClass(app);jmethodID get=nullptr;
   if(external)get=env->GetMethodID(cls,"getExternalFilesDir","(Ljava/lang/String;)Ljava/io/File;");
   else get=env->GetMethodID(cls,"getFilesDir","()Ljava/io/File;");
   jobject file=get?(external?env->CallObjectMethod(app,get,nullptr):env->CallObjectMethod(app,get)):nullptr;
   if(file){jclass fc=env->GetObjectClass(file);jmethodID abs=env->GetMethodID(fc,"getAbsolutePath","()Ljava/lang/String;");
    jstring s=abs?static_cast<jstring>(env->CallObjectMethod(file,abs)):nullptr;out=javaString(env,s);
    if(s)env->DeleteLocalRef(s);env->DeleteLocalRef(fc);env->DeleteLocalRef(file);}
   env->DeleteLocalRef(cls);env->DeleteLocalRef(app);
  }env->DeleteLocalRef(activity);
 }
 if(env->ExceptionCheck())env->ExceptionClear();if(attached)vm->DetachCurrentThread();return out;
}
bool isWorld(const std::filesystem::path& p){
 std::error_code ec;return std::filesystem::is_regular_file(p/"db"/"CURRENT",ec)&&!ec;
}
}
std::optional<SavedWorld> locateSavedWorld(JavaVM* vm,const std::filesystem::path& configured){
 std::vector<std::filesystem::path> roots;
 if(!configured.empty()){
  if(isWorld(configured))return SavedWorld{configured,configured.filename().string()};
  roots.push_back(configured);
 }
 auto ext=externalRoot(vm,true);auto priv=externalRoot(vm,false);
 if(!ext.empty()){roots.push_back(ext/"games/com.mojang/minecraftWorlds");roots.push_back(ext/"games/com.mojang");}
 if(!priv.empty()){roots.push_back(priv/"games/com.mojang/minecraftWorlds");roots.push_back(priv/"games/com.mojang");}
 roots.emplace_back("/storage/emulated/0/games/com.mojang/minecraftWorlds");
 roots.emplace_back("/storage/emulated/0/Android/data/com.mojang.minecraftpe/files/games/com.mojang/minecraftWorlds");
 std::optional<SavedWorld> best;std::filesystem::file_time_type newest{};
 for(const auto& root:roots){
  std::error_code ec;if(!std::filesystem::is_directory(root,ec))continue;
  for(std::filesystem::directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;!ec&&it!=end;it.increment(ec)){
   if(!it->is_directory(ec)||ec)continue;auto p=it->path();if(!isWorld(p))continue;
   auto time=std::filesystem::last_write_time(p/"db"/"CURRENT",ec);if(ec){ec.clear();continue;}
   if(!best||time>newest){newest=time;best=SavedWorld{p,p.filename().string()};}
  }
 }
 return best;
}
}
