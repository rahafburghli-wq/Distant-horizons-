#include "platform/GlesVertexSink.hpp"

#include "dh/pos/SectionPos.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <utility>

#include <android/log.h>

namespace dh::android {
namespace {

constexpr const char* kLogTag = "DistantHorizons";

void logError(const char* message) {
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s", message);
}

void logInfo(const char* message) {
    __android_log_print(ANDROID_LOG_INFO, kLogTag, "%s", message);
}

bool compileShader(GLenum type, const char* source, GLuint& shader) {
    shader = glCreateShader(type);
    if (shader == 0) return false;

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok == GL_TRUE) return true;

    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    if (length > 1) {
        char info[1024]{};
        glGetShaderInfoLog(shader, sizeof(info), nullptr, info);
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "GLES shader compile failed: %s", info);
    }
    glDeleteShader(shader);
    shader = 0;
    return false;
}

struct GlState {
    GLint program = 0;
    GLint vao = 0;
    GLint arrayBuffer = 0;
    GLint blendSrcRgb = 0;
    GLint blendDstRgb = 0;
    GLint blendSrcAlpha = 0;
    GLint blendDstAlpha = 0;
    GLint blendEqRgb = 0;
    GLint blendEqAlpha = 0;
    GLboolean depthMask = GL_TRUE;
    GLboolean blend = GL_FALSE;
    GLboolean depth = GL_FALSE;
    GLboolean cull = GL_FALSE;

    GlState() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
        glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &blendEqRgb);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blendEqAlpha);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        blend = glIsEnabled(GL_BLEND);
        depth = glIsEnabled(GL_DEPTH_TEST);
        cull = glIsEnabled(GL_CULL_FACE);
    }

    ~GlState() {
        glUseProgram(static_cast<GLuint>(program));
        glBindVertexArray(static_cast<GLuint>(vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayBuffer));

        if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        if (depth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        if (cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);

        glDepthMask(depthMask);
        glBlendFuncSeparate(static_cast<GLenum>(blendSrcRgb),
                            static_cast<GLenum>(blendDstRgb),
                            static_cast<GLenum>(blendSrcAlpha),
                            static_cast<GLenum>(blendDstAlpha));
        glBlendEquationSeparate(static_cast<GLenum>(blendEqRgb),
                                static_cast<GLenum>(blendEqAlpha));
    }
};

GlesVertex readVertex(const std::byte* bytes, float originX, float originZ, float worldMinY) {
    std::int16_t x = 0, y = 0, z = 0;
    std::memcpy(&x, bytes + 0, sizeof(x));
    std::memcpy(&y, bytes + 2, sizeof(y));
    std::memcpy(&z, bytes + 4, sizeof(z));

    GlesVertex out{};
    out.x = originX + static_cast<float>(x);
    out.y = worldMinY + static_cast<float>(y);
    out.z = originZ + static_cast<float>(z);
    out.r = std::to_integer<std::uint8_t>(bytes[8]);
    out.g = std::to_integer<std::uint8_t>(bytes[9]);
    out.b = std::to_integer<std::uint8_t>(bytes[10]);
    out.a = std::to_integer<std::uint8_t>(bytes[11]);
    return out;
}

} // namespace

GlesVertexSink& GlesVertexSink::instance() {
    static GlesVertexSink sink;
    return sink;
}

GlesVertexSink::CpuLayer GlesVertexSink::convertBuffers(
    const std::vector<std::vector<std::byte>>& buffers,
    float originX, float originZ, float worldMinY) {
    CpuLayer out;

    std::size_t totalBytes = 0;
    for (const auto& buffer : buffers) {
        if (buffer.size() <= std::numeric_limits<std::size_t>::max() - totalBytes) {
            totalBytes += buffer.size();
        }
    }
    const std::size_t quadCount = totalBytes / dh::kQuadBytes;
    if (quadCount > out.vertices.max_size() / 6) return out;
    out.vertices.reserve(quadCount * 6);

    for (const auto& buffer : buffers) {
        const std::size_t completeBytes = buffer.size() - (buffer.size() % dh::kQuadBytes);
        for (std::size_t offset = 0; offset < completeBytes; offset += dh::kQuadBytes) {
            const std::byte* q = buffer.data() + offset;
            const GlesVertex v0 = readVertex(q + 0 * dh::kVertexBytes, originX, originZ, worldMinY);
            const GlesVertex v1 = readVertex(q + 1 * dh::kVertexBytes, originX, originZ, worldMinY);
            const GlesVertex v2 = readVertex(q + 2 * dh::kVertexBytes, originX, originZ, worldMinY);
            const GlesVertex v3 = readVertex(q + 3 * dh::kVertexBytes, originX, originZ, worldMinY);

            // DH buffers contain quads in the shared Bedrock-independent vertex order.
            // Expand to triangles because GLES has no quad primitive.
            out.vertices.insert(out.vertices.end(), {v0, v1, v2, v0, v2, v3});
        }
    }
    return out;
}

void GlesVertexSink::upload(std::uint64_t sectionPos, dh::MeshBuffers&& buffers,
                            UploadCallback onDone) {
    (void)uploadWithId(sectionPos, std::move(buffers), std::move(onDone));
}

dh::IVertexSink::UploadId GlesVertexSink::uploadWithId(
    std::uint64_t sectionPos, dh::MeshBuffers&& buffers, UploadCallback onDone) {
    const UploadId id = ++lastId_;
    const float originX = static_cast<float>(dh::sec::minCornerBlockX(sectionPos));
    const float originZ = static_cast<float>(dh::sec::minCornerBlockZ(sectionPos));
    const float minY = worldMinY_.load(std::memory_order_relaxed);

    Operation operation;
    operation.id = id;
    operation.callback = std::move(onDone);
    operation.section.opaque = convertBuffers(buffers.opaque, originX, originZ, minY);
    operation.section.transparent = convertBuffers(buffers.transparent, originX, originZ, minY);

    UploadCallback superseded;
    {
        std::lock_guard lock(mutex_);
        auto [it, inserted] = pending_.try_emplace(sectionPos);
        if (!inserted) superseded = std::move(it->second.callback);
        else order_.push_back(sectionPos);

        it->second = std::move(operation);
        newestId_[sectionPos] = id;
    }
    if (superseded) superseded(false);
    return id;
}

void GlesVertexSink::remove(std::uint64_t sectionPos) {
    UploadCallback superseded;
    {
        std::lock_guard lock(mutex_);
        auto [it, inserted] = pending_.try_emplace(sectionPos);
        if (!inserted) superseded = std::move(it->second.callback);
        else order_.push_back(sectionPos);

        Operation operation;
        operation.remove = true;
        it->second = std::move(operation);
        newestId_.erase(sectionPos);
    }
    if (superseded) superseded(false);
}

void GlesVertexSink::removeIf(std::uint64_t sectionPos, UploadId id) {
    UploadCallback superseded;
    {
        std::lock_guard lock(mutex_);
        const auto newest = newestId_.find(sectionPos);
        if (id == 0 || newest == newestId_.end() || newest->second != id) return;

        auto [it, inserted] = pending_.try_emplace(sectionPos);
        if (!inserted) superseded = std::move(it->second.callback);
        else order_.push_back(sectionPos);

        Operation operation;
        operation.remove = true;
        it->second = std::move(operation);
        newestId_.erase(newest);
    }
    if (superseded) superseded(false);
}

bool GlesVertexSink::buildProgram(GLuint& program, GLint& matrixLocation) {
    static constexpr char kVertexShader[] = R"glsl(#version 300 es
precision highp float;
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;
uniform mat4 uViewProjection;
out vec4 vColor;
void main() {
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
    vColor = aColor;
}
)glsl";

    static constexpr char kFragmentShader[] = R"glsl(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 fragColor;
void main() {
    fragColor = vColor;
}
)glsl";

    GLuint vs = 0, fs = 0;
    if (!compileShader(GL_VERTEX_SHADER, kVertexShader, vs) ||
        !compileShader(GL_FRAGMENT_SHADER, kFragmentShader, fs)) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }

    program = glCreateProgram();
    if (program == 0) {
        glDeleteShader(vs);
        glDeleteShader(fs);
        return false;
    }

    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        if (length > 1) {
            char info[1024]{};
            glGetProgramInfoLog(program, sizeof(info), nullptr, info);
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "GLES program link failed: %s", info);
        }
        glDeleteProgram(program);
        program = 0;
        return false;
    }

    matrixLocation = glGetUniformLocation(program, "uViewProjection");
    return matrixLocation >= 0;
}

bool GlesVertexSink::uploadLayer(const CpuLayer& source, GpuLayer& target) {
    destroyLayer(target);
    if (source.vertices.empty()) return true;

    if (source.vertices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        return false;
    }

    glGenVertexArrays(1, &target.vao);
    glGenBuffers(1, &target.vbo);
    if (!target.vao || !target.vbo) {
        destroyLayer(target);
        return false;
    }

    glBindVertexArray(target.vao);
    glBindBuffer(GL_ARRAY_BUFFER, target.vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(source.vertices.size() * sizeof(GlesVertex)),
                 source.vertices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GlesVertex),
                          reinterpret_cast<const void*>(offsetof(GlesVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlesVertex),
                          reinterpret_cast<const void*>(offsetof(GlesVertex, r)));

    target.vertexCount = static_cast<GLsizei>(source.vertices.size());
    return glGetError() == GL_NO_ERROR;
}

void GlesVertexSink::destroyLayer(GpuLayer& layer) {
    if (layer.vbo) glDeleteBuffers(1, &layer.vbo);
    if (layer.vao) glDeleteVertexArrays(1, &layer.vao);
    layer = {};
}

void GlesVertexSink::destroySection(GpuSection& section) {
    destroyLayer(section.opaque);
    destroyLayer(section.transparent);
}

void GlesVertexSink::pumpUploads(std::size_t budget) {
    if (clearRequested_.exchange(false, std::memory_order_acq_rel)) {
        for (auto& [position, section] : resident_) destroySection(section);
        resident_.clear();

        std::vector<UploadCallback> cancelled;
        {
            std::lock_guard lock(mutex_);
            for (auto& [position, operation] : pending_) {
                if (operation.callback) cancelled.push_back(std::move(operation.callback));
            }
            pending_.clear();
            newestId_.clear();
            order_.clear();
        }
        for (auto& callback : cancelled) callback(false);
    }

    for (std::size_t done = 0; done < budget; ++done) {
        std::uint64_t position = 0;
        Operation operation;
        {
            std::lock_guard lock(mutex_);
            while (!order_.empty() && pending_.find(order_.front()) == pending_.end()) {
                order_.pop_front();
            }
            if (order_.empty()) break;
            position = order_.front();
            order_.pop_front();
            auto it = pending_.find(position);
            if (it == pending_.end()) continue;
            operation = std::move(it->second);
            pending_.erase(it);
        }

        auto resident = resident_.find(position);
        if (resident != resident_.end()) {
            destroySection(resident->second);
            resident_.erase(resident);
        }

        bool ok = true;
        if (!operation.remove) {
            GpuSection gpu;
            gpu.centerX = static_cast<float>(dh::sec::centerBlockX(position));
            gpu.centerZ = static_cast<float>(dh::sec::centerBlockZ(position));
            ok = uploadLayer(operation.section.opaque, gpu.opaque) &&
                 uploadLayer(operation.section.transparent, gpu.transparent);
            if (ok) resident_.emplace(position, std::move(gpu));
            else destroySection(gpu);
        }

        if (operation.callback) operation.callback(ok);
    }
}

void GlesVertexSink::draw() {
    if (!cameraReady_ || !enabled_.load(std::memory_order_relaxed) || resident_.empty()) return;

    if (program_ == 0 && !buildProgram(program_, matrixLocation_)) {
        logError("Could not create OpenGL ES LOD shader program");
        return;
    }

    GlState restore;
    glUseProgram(program_);
    glUniformMatrix4fv(matrixLocation_, 1, GL_FALSE, viewProjection_.data());
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    for (const auto& [position, section] : resident_) {
        (void)position;
        if (section.opaque.vertexCount == 0) continue;
        glBindVertexArray(section.opaque.vao);
        glDrawArrays(GL_TRIANGLES, 0, section.opaque.vertexCount);
    }

    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                        GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    std::vector<const GpuSection*> transparent;
    transparent.reserve(resident_.size());
    for (const auto& [position, section] : resident_) {
        (void)position;
        if (section.transparent.vertexCount != 0) transparent.push_back(&section);
    }
    std::sort(transparent.begin(), transparent.end(), [this](const GpuSection* a, const GpuSection* b) {
        const float ax = a->centerX - cameraX_;
        const float az = a->centerZ - cameraZ_;
        const float bx = b->centerX - cameraX_;
        const float bz = b->centerZ - cameraZ_;
        return ax * ax + az * az > bx * bx + bz * bz;
    });

    for (const GpuSection* section : transparent) {
        glBindVertexArray(section->transparent.vao);
        glDrawArrays(GL_TRIANGLES, 0, section->transparent.vertexCount);
    }
}

void GlesVertexSink::onFrame() {
    pumpUploads(8);
    draw();
}

void GlesVertexSink::setViewProjection(const float* columnMajor16,
                                       float cameraX, float cameraY, float cameraZ) {
    if (!columnMajor16) return;
    std::copy(columnMajor16, columnMajor16 + 16, viewProjection_.begin());
    cameraX_ = cameraX;
    cameraY_ = cameraY;
    cameraZ_ = cameraZ;
    cameraReady_ = true;
}

void GlesVertexSink::clearViewProjection() {
    cameraReady_ = false;
}

void GlesVertexSink::setEnabled(bool enabled) {
    enabled_.store(enabled, std::memory_order_relaxed);
    if (!enabled) clearRequested_.store(true, std::memory_order_release);
}

} // namespace dh::android
