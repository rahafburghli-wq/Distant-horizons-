#include "EglHooks.hpp"
#include "AndroidLodRuntime.hpp"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <pl/memory/Hook.hpp>
#include <android/log.h>
#include <dlfcn.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace horizon::android {
namespace {
using SwapFn=EGLBoolean(*)(EGLDisplay,EGLSurface);
using UniformFn=void(*)(GLint,GLsizei,GLboolean,const GLfloat*);
void* swapTarget{};void* swapOriginal{};void* uniformTarget{};void* uniformOriginal{};
void* eglHandle{};void* glesHandle{};std::mutex mutex;bool installed{};
enum class Role{None,View,Projection,Combined};
struct Program{bool scanned{};std::unordered_map<GLint,Role> loc;};
std::unordered_map<GLuint,Program> programs;std::array<float,16> view{},proj{},combined{};
GLuint viewProgram{},projProgram{},combinedProgram{};bool haveView{},haveProj{},haveCombined{};
std::string lower(std::string s){std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return char(std::tolower(c));});return s;}
Role classify(const std::string& raw){auto n=lower(raw);
 // Combined camera matrices must be recognized before the world/model-name filter.
 // RenderDragon shaders commonly call these WorldViewProjection or MVP.
 if(n.find("viewprojection")!=n.npos||n.find("view_projection")!=n.npos||
    n.find("viewproj")!=n.npos||n.find("view_proj")!=n.npos||
    n.find("projectionview")!=n.npos||n=="mvp"||
    n.find("modelviewprojection")!=n.npos||n.find("worldviewprojection")!=n.npos||
    n.find("world_view_projection")!=n.npos||n.find("worldviewproj")!=n.npos)
     return Role::Combined;
 if(n.find("model")!=n.npos||n.find("world")!=n.npos||n.find("normal")!=n.npos)return Role::None;
 bool v=n.find("view")!=n.npos&&n.find("viewport")==n.npos;
 bool p=n.find("projection")!=n.npos||n.find("proj")!=n.npos;
 if(v&&!p)return Role::View;if(p&&!v)return Role::Projection;return Role::None;
}
void multiply(const float* a,const float* b,float* o){
 for(int c=0;c<4;++c)for(int r=0;r<4;++r)o[c*4+r]=a[r]*b[c*4]+a[4+r]*b[c*4+1]+a[8+r]*b[c*4+2]+a[12+r]*b[c*4+3];
}
void inspect(GLuint p,Program& info){
 if(info.scanned)return;info.scanned=true;GLint count=0,len=0;glGetProgramiv(p,GL_ACTIVE_UNIFORMS,&count);glGetProgramiv(p,GL_ACTIVE_UNIFORM_MAX_LENGTH,&len);
 if(count<=0)return;len=std::clamp(len,1,512);std::vector<GLchar> name(len+1);
 for(GLint i=0;i<count;++i){GLsizei n=0;GLint size=0;GLenum type=0;glGetActiveUniform(p,i,len,&n,&size,&type,name.data());if(type!=GL_FLOAT_MAT4||n<=0)continue;
  std::string s(name.data(),size_t(n));Role r=classify(s);if(r!=Role::None){GLint loc=glGetUniformLocation(p,s.c_str());if(loc>=0)info.loc[loc]=r;}
 }
}
void publish(){
 std::array<float,16> vp{};const float* v=nullptr;const float* p=nullptr;
 if(haveCombined){
  vp=combined;
  // A combined VP matrix is sufficient to draw LODs, but the separate view
  // matrix is still required to recover the real camera position for streaming.
  if(haveView&&viewProgram==combinedProgram)v=view.data();
  if(haveProj&&projProgram==combinedProgram)p=proj.data();
 } else if(haveView&&haveProj&&viewProgram==projProgram){
  multiply(proj.data(),view.data(),vp.data());v=view.data();p=proj.data();
 } else return;
 for(float x:vp)if(!std::isfinite(x))return;
 horizon::android::AndroidLodRuntime::instance().setCamera(vp.data(),v,p);
}
void uniformDetour(GLint loc,GLsizei count,GLboolean transpose,const GLfloat* value){
 if(value&&count>0&&eglGetCurrentContext()!=EGL_NO_CONTEXT){
  GLint active=0;glGetIntegerv(GL_CURRENT_PROGRAM,&active);
  if(active>0){std::lock_guard lock(mutex);auto& info=programs[GLuint(active)];inspect(GLuint(active),info);auto it=info.loc.find(loc);
   if(it!=info.loc.end()){switch(it->second){case Role::View:std::copy_n(value,16,view.begin());viewProgram=GLuint(active);haveView=true;break;
    case Role::Projection:std::copy_n(value,16,proj.begin());projProgram=GLuint(active);haveProj=true;break;
    case Role::Combined:std::copy_n(value,16,combined.begin());combinedProgram=GLuint(active);haveCombined=true;break;default:break;}publish();}
  }
 }
 auto fn=reinterpret_cast<UniformFn>(uniformOriginal);if(fn)fn(loc,count,transpose,value);
}
EGLBoolean swapDetour(EGLDisplay d,EGLSurface s){
 if(eglGetCurrentContext()!=EGL_NO_CONTEXT)AndroidLodRuntime::instance().onFrame();
 auto fn=reinterpret_cast<SwapFn>(swapOriginal);return fn?fn(d,s):EGL_FALSE;
}
}
bool installEglHooks(){
 std::lock_guard lock(mutex);if(installed)return true;
 swapTarget=dlsym(RTLD_DEFAULT,"eglSwapBuffers");if(!swapTarget){eglHandle=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);if(eglHandle)swapTarget=dlsym(eglHandle,"eglSwapBuffers");}
 uniformTarget=dlsym(RTLD_DEFAULT,"glUniformMatrix4fv");if(!uniformTarget){glesHandle=dlopen("libGLESv2.so",RTLD_NOW|RTLD_LOCAL);if(glesHandle)uniformTarget=dlsym(glesHandle,"glUniformMatrix4fv");}
 if(!swapTarget||!uniformTarget)return false;
 if(pl::memory::hook(swapTarget,reinterpret_cast<void*>(&swapDetour),&swapOriginal)!=0||!swapOriginal)return false;
 if(pl::memory::hook(uniformTarget,reinterpret_cast<void*>(&uniformDetour),&uniformOriginal)!=0||!uniformOriginal){
  (void)pl::memory::unhook(swapTarget,reinterpret_cast<void*>(&swapDetour));swapOriginal=nullptr;return false;
 }
 installed=true;__android_log_print(ANDROID_LOG_INFO,"LLLayerRidge","Android EGL and matrix probes installed");return true;
}
void uninstallEglHooks(){
 std::lock_guard lock(mutex);if(installed){(void)pl::memory::unhook(uniformTarget,reinterpret_cast<void*>(&uniformDetour));(void)pl::memory::unhook(swapTarget,reinterpret_cast<void*>(&swapDetour));}
 installed=false;uniformOriginal=swapOriginal=nullptr;uniformTarget=swapTarget=nullptr;programs.clear();haveView=haveProj=haveCombined=false;viewProgram=projProgram=combinedProgram=0;
 if(eglHandle){dlclose(eglHandle);eglHandle=nullptr;}if(glesHandle){dlclose(glesHandle);glesHandle=nullptr;}
}
}
