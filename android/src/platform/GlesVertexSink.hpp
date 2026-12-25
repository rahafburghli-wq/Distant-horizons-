#pragma once

#include "dh/platform/IVertexSink.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <GLES3/gl3.h>

namespace dh::android {

/// OpenGL ES 3.0 mesh sink for the platform-independent Distant Horizons core.
///
/// Core workers may call upload/remove from any thread. CPU conversion and queue
/// management happen there; every GL object is created, replaced, drawn, and
/// deleted only from onFrame(), while the game's EGL context is current.
class GlesVertexSink final : public dh::IVertexSink {
public:
    static GlesVertexSink& instance();

    void upload(std::uint64_t sectionPos, dh::MeshBuffers&& buffers,
                UploadCallback onDone) override;
    UploadId uploadWithId(std::uint64_t sectionPos, dh::MeshBuffers&& buffers,
                          UploadCallback onDone) override;
    void remove(std::uint64_t sectionPos) override;
    void removeIf(std::uint64_t sectionPos, UploadId id) override;

    /// Called from the EGL swap hook on the render thread.
    void onFrame();

    /// Camera integration supplies the world-to-clip matrix from the active
    /// Bedrock view. Rendering remains safely disabled until a valid matrix is set.
    void setViewProjection(const float* columnMajor16,
                           float cameraX, float cameraY, float cameraZ);
    void clearViewProjection();

    void setEnabled(bool enabled);
    bool enabled() const noexcept { return enabled_.load(std::memory_order_relaxed); }
    void setWorldMinY(float y) noexcept { worldMinY_.store(y, std::memory_order_relaxed); }

private:
    struct Vertex {
        float x, y, z;
        std::uint8_t r, g, b, a;
    };

    struct CpuLayer {
        std::vector<Vertex> vertices;
    };

    struct CpuSection {
        CpuLayer opaque;
        CpuLayer transparent;
    };

    struct GpuLayer {
        GLuint vao = 0;
        GLuint vbo = 0;
        GLsizei vertexCount = 0;
    };

    struct GpuSection {
        GpuLayer opaque;
        GpuLayer transparent;
        float centerX = 0.0f;
        float centerZ = 0.0f;
    };

    struct Operation {
        bool remove = false;
        CpuSection section;
        UploadCallback callback;
        UploadId id = 0;
    };

    GlesVertexSink() = default;
    ~GlesVertexSink() = default;
    GlesVertexSink(const GlesVertexSink&) = delete;
    GlesVertexSink& operator=(const GlesVertexSink&) = delete;

    static CpuLayer convertBuffers(const std::vector<std::vector<std::byte>>& buffers,
                                   float originX, float originZ, float worldMinY);
    static bool buildProgram(GLuint& program, GLint& matrixLocation);
    static bool uploadLayer(const CpuLayer& source, GpuLayer& target);
    static void destroyLayer(GpuLayer& layer);
    static void destroySection(GpuSection& section);

    void pumpUploads(std::size_t budget);
    void draw();

    std::mutex mutex_;
    std::unordered_map<std::uint64_t, Operation> pending_;
    std::deque<std::uint64_t> order_;
    std::unordered_map<std::uint64_t, UploadId> newestId_;
    std::unordered_map<std::uint64_t, GpuSection> resident_;
    std::atomic<UploadId> lastId_{0};
    std::atomic<bool> enabled_{false};
    std::atomic<bool> clearRequested_{false};
    std::atomic<float> worldMinY_{-64.0f};

    std::array<float, 16> viewProjection_{};
    float cameraX_ = 0.0f;
    float cameraY_ = 0.0f;
    float cameraZ_ = 0.0f;
    bool cameraReady_ = false;

    GLuint program_ = 0;
    GLint matrixLocation_ = -1;
};

} // namespace dh::android
