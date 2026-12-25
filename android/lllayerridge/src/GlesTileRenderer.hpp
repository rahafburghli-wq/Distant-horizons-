#pragma once
#include "horizon/lod_core/mesher.hpp"
#include <array>
#include <atomic>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <GLES3/gl3.h>

namespace horizon::android {
class GlesTileRenderer {
public:
    static GlesTileRenderer& instance();
    bool enqueue(std::vector<lod::TileUpdate>&& updates);
    void setCamera(const float* viewProjection, float x, float y, float z, float depthScale);
    void onFrame();
    void clear();
private:
    struct Vertex { float x,y,z,r,g,b,a,nx,ny,nz,sky,block; };
    struct Layer { GLuint vao{},vbo{},ebo{}; GLsizei count{}; };
    struct Tile { Layer opaque,water; float x{},y{},z{}; };
    struct Hash { std::size_t operator()(const lod::TileKey& k) const noexcept { return lod::TileKeyHash{}(k); } };
    GlesTileRenderer()=default;
    bool ensureProgram();
    bool upload(const std::vector<lod::LodVertex>&,const std::vector<std::uint32_t>&,
                std::int64_t,std::int64_t,std::uint8_t,Layer&);
    void destroy(Layer&);
    void pump();
    void draw();
    std::mutex mutex_;
    std::deque<lod::TileUpdate> queue_;
    std::unordered_map<lod::TileKey,Tile,Hash> tiles_;
    std::atomic<bool> clear_{false};
    std::array<float,16> vp_{};
    float cx_{},cy_{},cz_{};
    float depthScale_{1.0f};
    bool cameraReady_{};
    GLuint program_{};
    GLint vpLocation_{-1};
    GLint depthScaleLocation_{-1};
};
}
