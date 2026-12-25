#include "GlesTileRenderer.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <android/log.h>

namespace horizon::android {
namespace {
constexpr const char* TAG="LLLayerRidge";
void logError(const char* s){__android_log_print(ANDROID_LOG_ERROR,TAG,"%s",s);}
bool shader(GLenum type,const char* src,GLuint& out){
 out=glCreateShader(type); if(!out)return false;
 glShaderSource(out,1,&src,nullptr); glCompileShader(out);
 GLint ok=0; glGetShaderiv(out,GL_COMPILE_STATUS,&ok); if(ok)return true;
 char msg[768]{}; glGetShaderInfoLog(out,sizeof(msg),nullptr,msg);
 __android_log_print(ANDROID_LOG_ERROR,TAG,"shader: %s",msg); glDeleteShader(out); out=0; return false;
}
struct State {
 GLint program{},vao{},array{},depthFunc{},blendSrc{},blendDst{},blendSrcA{},blendDstA{};
 GLboolean depthMask{GL_TRUE},blend{GL_FALSE},depth{GL_FALSE},cull{GL_FALSE};
 State(){
  glGetIntegerv(GL_CURRENT_PROGRAM,&program); glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&array); glGetIntegerv(GL_DEPTH_FUNC,&depthFunc);
  glGetIntegerv(GL_BLEND_SRC_RGB,&blendSrc); glGetIntegerv(GL_BLEND_DST_RGB,&blendDst);
  glGetIntegerv(GL_BLEND_SRC_ALPHA,&blendSrcA); glGetIntegerv(GL_BLEND_DST_ALPHA,&blendDstA);
  glGetBooleanv(GL_DEPTH_WRITEMASK,&depthMask); blend=glIsEnabled(GL_BLEND);
  depth=glIsEnabled(GL_DEPTH_TEST); cull=glIsEnabled(GL_CULL_FACE);
 }
 ~State(){
  glUseProgram(program); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,array);
  if(blend)glEnable(GL_BLEND);else glDisable(GL_BLEND);
  if(depth)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);
  if(cull)glEnable(GL_CULL_FACE);else glDisable(GL_CULL_FACE);
  glDepthFunc(depthFunc);glDepthMask(depthMask);
  glBlendFuncSeparate(blendSrc,blendDst,blendSrcA,blendDstA);
 }
};
}
GlesTileRenderer& GlesTileRenderer::instance(){static GlesTileRenderer x;return x;}
bool GlesTileRenderer::enqueue(std::vector<lod::TileUpdate>&& batch){
 std::lock_guard lock(mutex_); if(queue_.size()+batch.size()>2048)return false;
 for(auto& x:batch)queue_.push_back(std::move(x)); return true;
}
void GlesTileRenderer::setCamera(const float* m,float x,float y,float z,float depthScale){
 if(!m)return;std::copy_n(m,16,vp_.begin());cx_=x;cy_=y;cz_=z;depthScale_=std::clamp(depthScale,0.0f,2.0f);cameraReady_=true;
}
void GlesTileRenderer::clear(){clear_.store(true,std::memory_order_release);}
bool GlesTileRenderer::ensureProgram(){
 if(program_)return true;
 static constexpr char vs[]="#version 300 es\nprecision highp float;layout(location=0) in vec3 p;layout(location=1) in vec4 c;layout(location=2) in vec3 n;layout(location=3) in vec2 l;uniform mat4 vp;out vec4 C;out vec3 N;out vec2 L;void main(){gl_Position=vp*vec4(p,1.0);C=c;N=n;L=l;}";
 static constexpr char fs[]="#version 300 es\nprecision highp float;in vec4 C;in vec3 N;in vec2 L;uniform float depthScale;out vec4 o;void main(){float d=max(dot(normalize(N),normalize(vec3(-.35,.82,.28))),0.0);float b=clamp(.22+.56*d+.28*max(L.x,L.y),.16,1.18);gl_FragDepth=clamp(gl_FragCoord.z*depthScale,0.0,1.0);o=vec4(C.rgb*b,C.a);}";
 GLuint v=0,f=0;if(!shader(GL_VERTEX_SHADER,vs,v)||!shader(GL_FRAGMENT_SHADER,fs,f)){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return false;}
 program_=glCreateProgram();glAttachShader(program_,v);glAttachShader(program_,f);glLinkProgram(program_);glDeleteShader(v);glDeleteShader(f);
 GLint ok=0;glGetProgramiv(program_,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(program_);program_=0;return false;}
 vpLocation_=glGetUniformLocation(program_,"vp");depthScaleLocation_=glGetUniformLocation(program_,"depthScale");return vpLocation_>=0&&depthScaleLocation_>=0;
}
bool GlesTileRenderer::upload(const std::vector<lod::LodVertex>& src,const std::vector<std::uint32_t>& idx,
 std::int64_t ox,std::int64_t oz,std::uint8_t lod,Layer& dst){
 destroy(dst);if(src.empty()||idx.empty())return true;
 if(src.size()>static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())||
    idx.size()>static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()))return false;
 const float scale=static_cast<float>(1u<<std::min<unsigned>(lod,20));
 std::vector<Vertex> vertices;vertices.reserve(src.size());
 for(const auto& a:src){
  const auto light=static_cast<std::uint16_t>(a.packedLight);
  vertices.push_back({float(ox)+float(a.x)*scale,float(a.y),float(oz)+float(a.z)*scale,
   a.rgba[0]/255.f,a.rgba[1]/255.f,a.rgba[2]/255.f,a.rgba[3]/255.f,
   a.normal[0]/127.f,a.normal[1]/127.f,a.normal[2]/127.f,
   float(light&15u)/15.f,float((light>>4u)&15u)/15.f});
 }
 glGenVertexArrays(1,&dst.vao);glGenBuffers(1,&dst.vbo);glGenBuffers(1,&dst.ebo);
 if(!dst.vao||!dst.vbo||!dst.ebo){destroy(dst);return false;}
 glBindVertexArray(dst.vao);glBindBuffer(GL_ARRAY_BUFFER,dst.vbo);
 glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STATIC_DRAW);
 glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,dst.ebo);
 glBufferData(GL_ELEMENT_ARRAY_BUFFER,idx.size()*sizeof(std::uint32_t),idx.data(),GL_STATIC_DRAW);
 glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,x)));
 glEnableVertexAttribArray(1);glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,r)));
 glEnableVertexAttribArray(2);glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,nx)));
 glEnableVertexAttribArray(3);glVertexAttribPointer(3,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,sky)));
 dst.count=static_cast<GLsizei>(idx.size());return glGetError()==GL_NO_ERROR;
}
void GlesTileRenderer::destroy(Layer& x){
 if(x.ebo)glDeleteBuffers(1,&x.ebo);if(x.vbo)glDeleteBuffers(1,&x.vbo);if(x.vao)glDeleteVertexArrays(1,&x.vao);x={};
}
void GlesTileRenderer::pump(){
 if(clear_.exchange(false)){for(auto& [k,t]:tiles_){(void)k;destroy(t.opaque);destroy(t.water);}tiles_.clear();std::lock_guard l(mutex_);queue_.clear();}
 for(int n=0;n<8;++n){
  lod::TileUpdate u;{std::lock_guard l(mutex_);if(queue_.empty())break;u=std::move(queue_.front());queue_.pop_front();}
  auto old=tiles_.find(u.key);if(old!=tiles_.end()){destroy(old->second.opaque);destroy(old->second.water);tiles_.erase(old);}
  if(!u.mesh)continue;const auto& m=*u.mesh;Tile t{};
  bool ok=upload(m.opaqueVertices,m.opaqueIndices,m.originBlockX,m.originBlockZ,m.lod,t.opaque)&&
          upload(m.waterVertices,m.waterIndices,m.originBlockX,m.originBlockZ,m.lod,t.water);
  if(ok){const float s=float(1u<<std::min<unsigned>(m.lod,20));t.x=float(m.originBlockX)+16*s;t.z=float(m.originBlockZ)+16*s;t.y=128.f;tiles_.emplace(u.key,std::move(t));}
  else{destroy(t.opaque);destroy(t.water);}
 }
}
void GlesTileRenderer::draw(){
 if(!cameraReady_||tiles_.empty()||!ensureProgram())return;State restore;
 glUseProgram(program_);glUniformMatrix4fv(vpLocation_,1,GL_FALSE,vp_.data());glUniform1f(depthScaleLocation_,depthScale_);
 glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);glDepthMask(GL_TRUE);
 for(const auto& [k,t]:tiles_){(void)k;if(t.opaque.count){glBindVertexArray(t.opaque.vao);glDrawElements(GL_TRIANGLES,t.opaque.count,GL_UNSIGNED_INT,nullptr);}}
 std::vector<const Tile*> water;for(const auto& [k,t]:tiles_){(void)k;if(t.water.count)water.push_back(&t);}
 std::sort(water.begin(),water.end(),[this](auto a,auto b){auto d=[this](auto t){float x=t->x-cx_,y=t->y-cy_,z=t->z-cz_;return x*x+y*y+z*z;};return d(a)>d(b);});
 glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
 for(auto t:water){glBindVertexArray(t->water.vao);glDrawElements(GL_TRIANGLES,t->water.count,GL_UNSIGNED_INT,nullptr);}
}
void GlesTileRenderer::onFrame(){
 pump();
 // A lightweight periodic trace lets device logcat distinguish an inactive EGL hook
 // from a missing camera uniform or an empty LevelDB/LOD import.
 static std::uint32_t frame = 0;
 if ((++frame % 300u) == 0u) {
  std::size_t queued = 0;
  { std::lock_guard lock(mutex_); queued = queue_.size(); }
  __android_log_print(ANDROID_LOG_INFO,TAG,
      "frame hook active: camera=%d uploadedTiles=%zu queuedTiles=%zu",
      cameraReady_ ? 1 : 0, tiles_.size(), queued);
 }
 draw();
}
}
