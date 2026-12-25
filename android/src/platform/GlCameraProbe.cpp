#include "platform/GlCameraProbe.hpp"

#include "platform/GlesVertexSink.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <dlfcn.h>
#include <pl/memory/Hook.hpp>

namespace dh::android::gl_probe {
namespace {

using UniformMatrix4fvFn = void (*)(GLint, GLsizei, GLboolean, const GLfloat*);

constexpr const char* kLogTag = "DistantHorizons";
std::mutex gMutex;
void* gTarget = nullptr;
void* gOriginal = nullptr;
void* gGlesHandle = nullptr;
bool gInstalled = false;

enum class MatrixRole : std::uint8_t { None, ViewProjection, View, Projection };

struct ProgramInfo {
    bool inspected = false;
    std::unordered_map<GLint, MatrixRole> locations;
};

std::unordered_map<GLuint, ProgramInfo> gPrograms;
std::array<float, 16> gView{};
std::array<float, 16> gProjection{};
std::array<float, 16> gDirectViewProjection{};
bool gHasView = false;
bool gHasProjection = false;
bool gHasDirectViewProjection = false;
GLuint gViewProgram = 0;
GLuint gProjectionProgram = 0;
std::uint32_t gPublishedCount = 0;

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool contains(const std::string& value, const char* needle) {
    return value.find(needle) != std::string::npos;
}

MatrixRole classifyUniform(const std::string& original) {
    const std::string name = lower(original);
    if (contains(name, "world") || contains(name, "model") ||
        contains(name, "inverse") || contains(name, "normal")) {
        return MatrixRole::None;
    }

    if (contains(name, "viewprojection") || contains(name, "view_projection") ||
        contains(name, "viewproj") || contains(name, "view_proj") ||
        contains(name, "projectionview") || contains(name, "projection_view")) {
        return MatrixRole::ViewProjection;
    }

    const bool isView = contains(name, "view") &&
                        !contains(name, "viewport") &&
                        !contains(name, "viewdirection");
    const bool isProjection = contains(name, "projection") ||
                              contains(name, "projmatrix") ||
                              contains(name, "proj_matrix");
    if (isView && !isProjection) return MatrixRole::View;
    if (isProjection && !isView) return MatrixRole::Projection;
    return MatrixRole::None;
}

void multiplyColumnMajor(const float* a, const float* b, float* out) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            out[column * 4 + row] =
                a[0 * 4 + row] * b[column * 4 + 0] +
                a[1 * 4 + row] * b[column * 4 + 1] +
                a[2 * 4 + row] * b[column * 4 + 2] +
                a[3 * 4 + row] * b[column * 4 + 3];
        }
    }
}

bool finiteMatrix(const float* matrix) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(matrix[i])) return false;
    }
    return true;
}

void cameraPositionFromView(const float* view, float& x, float& y, float& z) {
    // Inverse translation for a rigid camera view matrix (column-major).
    x = -(view[0] * view[12] + view[1] * view[13] + view[2] * view[14]);
    y = -(view[4] * view[12] + view[5] * view[13] + view[6] * view[14]);
    z = -(view[8] * view[12] + view[9] * view[13] + view[10] * view[14]);
}

void publishIfReady() {
    std::array<float, 16> result{};
    float cameraX = 0.0f, cameraY = 0.0f, cameraZ = 0.0f;

    if (gHasDirectViewProjection) {
        result = gDirectViewProjection;
    } else if (gHasView && gHasProjection && gViewProgram == gProjectionProgram) {
        multiplyColumnMajor(gProjection.data(), gView.data(), result.data());
    } else {
        return;
    }

    if (!finiteMatrix(result.data())) return;
    if (gHasView) cameraPositionFromView(gView.data(), cameraX, cameraY, cameraZ);

    GlesVertexSink::instance().setViewProjection(
        result.data(), cameraX, cameraY, cameraZ);

    if (gPublishedCount++ == 0) {
        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                            "Captured a candidate camera view-projection matrix");
    }
}

void inspectProgram(GLuint program, ProgramInfo& info) {
    if (info.inspected) return;
    info.inspected = true;

    GLint uniformCount = 0;
    GLint maxNameLength = 0;
    glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &uniformCount);
    glGetProgramiv(program, GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxNameLength);
    if (uniformCount <= 0) return;
    maxNameLength = std::clamp(maxNameLength, 1, 512);

    std::vector<GLchar> name(static_cast<std::size_t>(maxNameLength) + 1);
    for (GLint index = 0; index < uniformCount; ++index) {
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(program, static_cast<GLuint>(index), maxNameLength,
                           &length, &size, &type, name.data());
        if (type != GL_FLOAT_MAT4 || length <= 0) continue;

        std::string uniformName(name.data(), static_cast<std::size_t>(length));
        const MatrixRole role = classifyUniform(uniformName);
        if (role == MatrixRole::None) continue;

        const GLint location = glGetUniformLocation(program, uniformName.c_str());
        if (location < 0) continue;
        info.locations[location] = role;

        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                            "Matrix probe: program=%u uniform=%s location=%d role=%d",
                            program, uniformName.c_str(), location,
                            static_cast<int>(role));
    }
}

void observeMatrixUpload(GLint location, GLsizei count,
                         GLboolean transpose, const GLfloat* value) {
    (void)transpose;
    if (count <= 0 || value == nullptr || eglGetCurrentContext() == EGL_NO_CONTEXT) return;

    GLint currentProgram = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
    if (currentProgram <= 0) return;

    std::lock_guard lock(gMutex);
    ProgramInfo& info = gPrograms[static_cast<GLuint>(currentProgram)];
    inspectProgram(static_cast<GLuint>(currentProgram), info);

    const auto found = info.locations.find(location);
    if (found == info.locations.end()) return;

    switch (found->second) {
    case MatrixRole::ViewProjection:
        std::copy(value, value + 16, gDirectViewProjection.begin());
        gHasDirectViewProjection = true;
        break;
    case MatrixRole::View:
        std::copy(value, value + 16, gView.begin());
        gViewProgram = static_cast<GLuint>(currentProgram);
        gHasView = true;
        break;
    case MatrixRole::Projection:
        std::copy(value, value + 16, gProjection.begin());
        gProjectionProgram = static_cast<GLuint>(currentProgram);
        gHasProjection = true;
        break;
    default:
        return;
    }

    publishIfReady();
}

void uniformMatrix4fvDetour(GLint location, GLsizei count,
                            GLboolean transpose, const GLfloat* value) {
    observeMatrixUpload(location, count, transpose, value);
    const auto original = reinterpret_cast<UniformMatrix4fvFn>(gOriginal);
    if (original) original(location, count, transpose, value);
}

} // namespace

bool install() {
    std::lock_guard lock(gMutex);
    if (gInstalled) return true;

    gTarget = dlsym(RTLD_DEFAULT, "glUniformMatrix4fv");
    if (!gTarget) {
        gGlesHandle = dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);
        if (gGlesHandle) gTarget = dlsym(gGlesHandle, "glUniformMatrix4fv");
    }
    if (!gTarget) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                            "Camera probe: glUniformMatrix4fv symbol unavailable");
        return false;
    }

    const int result = pl::memory::hook(
        gTarget,
        reinterpret_cast<pl::memory::FuncPtr>(&uniformMatrix4fvDetour),
        &gOriginal
    );
    if (result != 0 || !gOriginal) {
        __android_log_print(ANDROID_LOG_WARN, kLogTag,
                            "Camera probe: matrix upload detour failed (%d)", result);
        gOriginal = nullptr;
        return false;
    }

    gInstalled = true;
    __android_log_print(ANDROID_LOG_INFO, kLogTag,
                        "Camera matrix probe installed (uniform-name matching only)");
    return true;
}

void uninstall() {
    std::lock_guard lock(gMutex);
    if (gInstalled) {
        (void)pl::memory::unhook(
            gTarget,
            reinterpret_cast<pl::memory::FuncPtr>(&uniformMatrix4fvDetour)
        );
    }

    gInstalled = false;
    gOriginal = nullptr;
    gTarget = nullptr;
    gPrograms.clear();
    gHasView = false;
    gHasProjection = false;
    gHasDirectViewProjection = false;
    gViewProgram = 0;
    gProjectionProgram = 0;
    gPublishedCount = 0;
    GlesVertexSink::instance().clearViewProjection();

    if (gGlesHandle) {
        dlclose(gGlesHandle);
        gGlesHandle = nullptr;
    }
}

} // namespace dh::android::gl_probe
