#include "AndroidLodRuntime.hpp"
#include "GlesTileRenderer.hpp"
#include "horizon/lod_engine/lod_engine.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>

namespace horizon::android {
namespace {
std::atomic<std::int64_t> nextEpoch{1};
void multiply(const float* a,const float* b,float* out){
 for(int c=0;c<4;++c)for(int r=0;r<4;++r)
  out[c*4+r]=a[r]*b[c*4]+a[4+r]*b[c*4+1]+a[8+r]*b[c*4+2]+a[12+r]*b[c*4+3];
}
}
AndroidLodRuntime& AndroidLodRuntime::instance(){static AndroidLodRuntime r;return r;}
bool AndroidLodRuntime::start(JavaVM* vm,const std::filesystem::path& data,
 const std::filesystem::path& config,pl::log::Logger* logger){
 stop();vm_=vm;data_=data;config_=config;logger_=logger;
 std::filesystem::path overridePath;unsigned radius=64;
 try{std::ifstream f(config_/"android.json");if(f){nlohmann::json j;f>>j;
  if(j.contains("world_path")&&j["world_path"].is_string())overridePath=j["world_path"].get<std::string>();
  if(j.contains("radius_chunks")&&j["radius_chunks"].is_number_unsigned())radius=std::clamp(j["radius_chunks"].get<unsigned>(),16u,256u);
 }}catch(const std::exception& e){if(logger_)logger_->warn("Android config ignored: {}",e.what());}
 radiusChunks_=radius;
 auto world=locateSavedWorld(vm_,overridePath);
 if(!world){if(logger_)logger_->warn("No readable Bedrock world found. Set world_path in config/android.json.");return false;}
 std::error_code ec;std::filesystem::create_directories(data_/"worlds",ec);
 epoch_=nextEpoch.fetch_add(1);worldHash_=horizon::lod_engine::hashWorldIdentity(world->name,0);
 auto log=[this](std::string_view message){if(logger_)logger_->info("{}",message);};
 engine_=std::make_unique<horizon::lod_engine::LodEngine>(
  [](std::int64_t epoch,std::vector<horizon::lod::TileUpdate> updates){
   if(epoch!=AndroidLodRuntime::instance().epoch_)return true;
   return GlesTileRenderer::instance().enqueue(std::move(updates));
  },
  [this](std::string_view message){if(logger_)logger_->error("LOD engine: {}",message);});
 horizon::lod_engine::WorldSessionConfig cfg;
 cfg.worldEpoch=epoch_;cfg.worldHash=worldHash_;cfg.dimension=0;
 cfg.dbPath=data_/"worlds"/(std::to_string(worldHash_)+".sqlite");
 cfg.singleplayerWorldDir=world->path;cfg.lodRadiusChunks=radius;
 cfg.enableSingleplayerPreImport=true;cfg.enableSavedDemandImport=true;
 cfg.maxActiveGpuTiles=256;cfg.meshWorkers=2;cfg.sectionRange=horizon::lod::SectionRange{-4,19};
 cfg.cacheIdentity=horizon::lod_storage::CacheIdentity{world->name,"save/"+world->name,0,0};
 cfg.log=std::move(log);
 if(!engine_->openWorld(cfg)){engine_.reset();if(logger_)logger_->error("LOD engine rejected saved world");return false;}
 if(logger_)logger_->info("Loaded saved world source: {}",world->path.string());
 return true;
}
void AndroidLodRuntime::stop(){
 if(engine_){engine_->closeWorld();engine_.reset();}
 GlesTileRenderer::instance().clear();epoch_=0;worldHash_=0;
}
void AndroidLodRuntime::setCamera(const float* vp,const float* view,const float* projection){
 if(!engine_||!vp)return;
 float x=0,y=64,z=0,fx=0,fy=0,fz=-1;
 if(view){
  // GL matrices are column-major: recover the camera position with R-transpose * translation.
  x=-(view[0]*view[12]+view[4]*view[13]+view[8]*view[14]);
  y=-(view[1]*view[12]+view[5]*view[13]+view[9]*view[14]);
  z=-(view[2]*view[12]+view[6]*view[13]+view[10]*view[14]);
  fx=-view[2];fy=-view[6];fz=-view[10];
 }
 std::array<float,16> expandedVp{};
 const float* renderVp=vp;
 float depthScale=1.0f;
 if(view&&projection){
  std::array<float,16> expandedProjection{};
  std::copy_n(projection,16,expandedProjection.begin());
  const float a=projection[10],b=projection[14];
  // Standard OpenGL perspective depth: keep the vanilla near plane, extend only
  // the far plane to the configured LOD radius, and map fragment depth back to
  // the original vanilla depth buffer so nearby terrain still occludes the LOD.
  if(std::isfinite(a)&&std::isfinite(b)&&a<-1.0001f&&b<0.0f){
   const float nearPlane=b/(a-1.0f);
   const float oldFar=b/(a+1.0f);
   const float targetFar=std::max(oldFar,float(radiusChunks_)*16.0f+64.0f);
   if(nearPlane>0.0001f&&oldFar>nearPlane&&targetFar>oldFar+1.0f){
    expandedProjection[10]=-(targetFar+nearPlane)/(targetFar-nearPlane);
    expandedProjection[14]=-(2.0f*targetFar*nearPlane)/(targetFar-nearPlane);
    depthScale=(oldFar*(targetFar-nearPlane))/(targetFar*(oldFar-nearPlane));
    multiply(expandedProjection.data(),view,expandedVp.data());
    renderVp=expandedVp.data();
   }
  }
 }
 GlesTileRenderer::instance().setCamera(renderVp,x,y,z,depthScale);
 horizon::lod_engine::Camera c;c.epoch=epoch_;c.dimension=0;c.x=x;c.y=y;c.z=z;
 c.vanillaRenderDistanceBlocks=vanillaDistance_;c.forwardX=fx;c.forwardY=fy;c.forwardZ=fz;
 c.minY=minY_;c.maxY=maxY_;if(projection&&projection[0]!=0)c.aspectRatio=projection[5]/projection[0];
 if(projection)c.verticalProjectionScale=projection[5];
 (void)engine_->updateCamera(c);
}
void AndroidLodRuntime::onFrame(){
 // This is called by the EGL swap hook while the game's GLES context is current.
 // Drain worker-produced TileUpdates, upload them to GPU buffers, and draw the LODs
 // before the frame is presented. Without this call the queue grows but nothing renders.
 GlesTileRenderer::instance().onFrame();
}
}
