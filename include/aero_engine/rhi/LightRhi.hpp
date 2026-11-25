#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace aero_engine {

enum class LightRhiBackendKind : std::uint8_t {
    Software = 0,
    OpenGL33 = 1,
};

struct Float4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

struct FloatMat4 {
    std::array<float, 16> m{
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f};

    [[nodiscard]] static FloatMat4 Identity() noexcept;
    [[nodiscard]] static FloatMat4 Perspective(float fovYRadians, float aspect, float zNear, float zFar) noexcept;
    [[nodiscard]] static FloatMat4 Orthographic(float halfWidth, float halfHeight, float zNear, float zFar) noexcept;
    [[nodiscard]] static FloatMat4 LookAt(
        float eyeX, float eyeY, float eyeZ,
        float targetX, float targetY, float targetZ,
        float upX, float upY, float upZ) noexcept;
    [[nodiscard]] static FloatMat4 Trs(
        float tx, float ty, float tz,
        float qx, float qy, float qz, float qw,
        float sx, float sy, float sz) noexcept;

    [[nodiscard]] Float4 TransformVec4(float x, float y, float z, float w) const noexcept;
    [[nodiscard]] FloatMat4 Multiply(const FloatMat4& rhs) const noexcept;
};

struct RhiVertex {
    float px = 0.0f;
    float py = 0.0f;
    float pz = 0.0f;
    float nx = 0.0f;
    float ny = 1.0f;
    float nz = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct RhiMaterial {
    float baseColor[4] = {0.85f, 0.88f, 0.92f, 1.0f};
    float metallic = 0.1f;
    float roughness = 0.55f;
    bool unlit = false;
    bool alphaBlend = false;
    bool doubleSided = false;
};

struct RhiDirectionalLight {
    float dirX = -0.45f;
    float dirY = -0.80f;
    float dirZ = -0.39f;
    float colorR = 1.0f;
    float colorG = 0.98f;
    float colorB = 0.94f;
    float intensity = 1.15f;
    float ambientR = 0.16f;
    float ambientG = 0.20f;
    float ambientB = 0.28f;
};

class LightRhiTarget {
public:
    LightRhiTarget();
    ~LightRhiTarget() noexcept;
    LightRhiTarget(const LightRhiTarget&) = delete;
    LightRhiTarget& operator=(const LightRhiTarget&) = delete;

    bool Initialize(std::uint32_t width, std::uint32_t height, bool preferOpenGlFbo = true);
    bool Resize(std::uint32_t width, std::uint32_t height);
    void Shutdown() noexcept;

    void BeginFrame(
        float clearTopR, float clearTopG, float clearTopB,
        float clearBottomR, float clearBottomG, float clearBottomB);

    void DrawIndexedTriangles(
        const RhiVertex* vertices,
        std::size_t vertexCount,
        const std::uint32_t* indices,
        std::size_t indexCount,
        const FloatMat4& modelMatrix,
        const FloatMat4& viewProjMatrix,
        const RhiMaterial& material,
        const RhiDirectionalLight& light,
        float cameraPosX,
        float cameraPosY,
        float cameraPosZ,
        std::uint64_t entityId);

    void DrawLine3D(
        float x0, float y0, float z0,
        float x1, float y1, float z1,
        const FloatMat4& viewProjMatrix,
        float r, float g, float b, float a,
        bool depthTest = true,
        std::uint64_t entityId = 0);

    void EndFrame();

    [[nodiscard]] LightRhiBackendKind BackendKind() const noexcept { return backend_; }
    [[nodiscard]] const char* BackendName() const noexcept;
    [[nodiscard]] std::uint32_t Width() const noexcept { return width_; }
    [[nodiscard]] std::uint32_t Height() const noexcept { return height_; }
    [[nodiscard]] std::uint32_t GlColorTextureId() const noexcept { return glColorTex_; }
    [[nodiscard]] bool HasZeroCopyGlTexture() const noexcept {
        return backend_ == LightRhiBackendKind::OpenGL33 && glColorTex_ != 0u;
    }

    [[nodiscard]] const std::vector<std::uint8_t>& ColorPixels() const noexcept { return colorRgba_; }
    [[nodiscard]] bool ReadbackColorRgba(std::vector<std::uint8_t>& outRgba) const;
    [[nodiscard]] const std::vector<std::uint64_t>& EntityIds() const noexcept { return entityIds_; }
    [[nodiscard]] std::uint64_t PickEntityAt(std::uint32_t x, std::uint32_t y) const noexcept;
    [[nodiscard]] std::uint32_t DrawCallCount() const noexcept { return drawCalls_; }
    [[nodiscard]] std::uint32_t TriangleCount() const noexcept { return triangles_; }

private:
    struct GlPipelineState;

    bool TryInitOpenGlFbo();
    bool TryResizeOpenGlAttachments(std::uint32_t newWidth, std::uint32_t newHeight);
    void DestroyOpenGlFbo() noexcept;
    void BeginGlFrame(
        float clearTopR, float clearTopG, float clearTopB,
        float clearBottomR, float clearBottomG, float clearBottomB);
    void DrawGlIndexedTriangles(
        const RhiVertex* vertices,
        std::size_t vertexCount,
        const std::uint32_t* indices,
        std::size_t indexCount,
        const FloatMat4& modelMatrix,
        const FloatMat4& viewProjMatrix,
        const RhiMaterial& material,
        const RhiDirectionalLight& light,
        float cameraPosX,
        float cameraPosY,
        float cameraPosZ,
        std::uint64_t entityId);
    void FlushGlLineBatches();
    void EndGlFrame();
    [[nodiscard]] std::uint64_t PickEntityAtGl(std::uint32_t x, std::uint32_t y) const noexcept;

    LightRhiBackendKind backend_ = LightRhiBackendKind::Software;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t glFbo_ = 0;
    std::uint32_t glColorTex_ = 0;
    std::uint32_t glPickTex_ = 0;
    std::uint32_t glDepthRbo_ = 0;
    std::unique_ptr<GlPipelineState> gl_;

    std::vector<std::uint8_t> colorRgba_;
    std::vector<float> depthBuffer_;
    std::vector<std::uint64_t> entityIds_;
    std::uint32_t drawCalls_ = 0;
    std::uint32_t triangles_ = 0;
};

} // namespace aero_engine
