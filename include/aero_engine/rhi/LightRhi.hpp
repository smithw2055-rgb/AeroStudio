#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace aero_engine {

enum class LightRhiBackendKind : std::uint8_t {
    Software = 0,
    OpenGL33 = 1,
};

using RhiTextureHandle = std::uint32_t;
constexpr RhiTextureHandle kInvalidRhiTexture = 0u;

enum class RhiShadingMode : std::uint8_t {
    Lit = 0,
    Unlit = 1,
    Wireframe = 2,
    Normals = 3,
    EntityIdDebug = 4,
};

constexpr std::size_t kMaxRhiPointLights = 8u;
constexpr std::size_t kMaxRhiSpotLights = 4u;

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

    float emissiveColor[3] = {0.0f, 0.0f, 0.0f};
    RhiTextureHandle baseColorTex = kInvalidRhiTexture;
    RhiTextureHandle normalTex = kInvalidRhiTexture;
    RhiTextureHandle metallicRoughnessTex = kInvalidRhiTexture;
    RhiTextureHandle emissiveTex = kInvalidRhiTexture;
    std::string customShaderKey;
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
    bool castShadows = false;
    float shadowBias = 0.0025f;
    float shadowOrthoExtent = 18.0f;
};

struct RhiPointLight {
    float posX = 0.0f;
    float posY = 2.0f;
    float posZ = 0.0f;
    float colorR = 1.0f;
    float colorG = 0.95f;
    float colorB = 0.85f;
    float intensity = 2.0f;
    float range = 12.0f;
    bool castShadows = false;
};

struct RhiSpotLight {
    float posX = 0.0f;
    float posY = 3.0f;
    float posZ = 0.0f;
    float dirX = 0.0f;
    float dirY = -1.0f;
    float dirZ = 0.0f;
    float colorR = 1.0f;
    float colorG = 0.98f;
    float colorB = 0.92f;
    float intensity = 3.0f;
    float range = 16.0f;
    float innerConeDeg = 20.0f;
    float outerConeDeg = 35.0f;
};

struct RhiEnvironmentSettings {
    float skyTop[3] = {0.08f, 0.14f, 0.26f};
    float skyHorizon[3] = {0.22f, 0.30f, 0.42f};
    float groundColor[3] = {0.10f, 0.11f, 0.13f};
    float fogColor[3] = {0.20f, 0.27f, 0.38f};
    float fogDensity = 0.0f;
    float exposure = 1.0f;
    bool enableTonemapping = true;
    bool useProceduralSky = false;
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

    // 2D Texture upload/destroy cache (Software + OpenGL 3.3 parity)
    [[nodiscard]] RhiTextureHandle UploadTexture2D(
        std::uint32_t width,
        std::uint32_t height,
        const std::uint8_t* rgbaPixels,
        bool linearFilter = true,
        bool repeatWrap = true);
    void DestroyTexture(RhiTextureHandle handle) noexcept;
    [[nodiscard]] bool HasTexture(RhiTextureHandle handle) const noexcept;

    // Dynamic lights, environment & shading mode controls
    void SetPointLights(const RhiPointLight* lights, std::size_t count);
    void SetSpotLights(const RhiSpotLight* lights, std::size_t count);
    void ClearDynamicLights() noexcept;

    void SetEnvironment(const RhiEnvironmentSettings& env) noexcept;
    [[nodiscard]] const RhiEnvironmentSettings& Environment() const noexcept { return env_; }

    void SetShadingMode(RhiShadingMode mode) noexcept { shadingMode_ = mode; }
    [[nodiscard]] RhiShadingMode ShadingMode() const noexcept { return shadingMode_; }

    void SetElapsedTime(float seconds) noexcept { elapsedTime_ = seconds; }

    // Custom GLSL 330 material fragment shader cache (falls back to default PBR on compile error)
    bool CompileCustomMaterialShader(
        const std::string& key,
        const std::string& fragSource,
        std::string* outError = nullptr);
    [[nodiscard]] bool HasCustomMaterialShader(const std::string& key) const noexcept;
    void ClearCustomMaterialShaders() noexcept;

    // Directional shadow map depth pass (GL 3.3 2048x2048 PCF + Software 512x512 depth buffer)
    void BeginShadowPass(
        const RhiDirectionalLight& light,
        float focusX = 0.0f,
        float focusY = 0.0f,
        float focusZ = 0.0f);
    void DrawShadowCaster(
        const RhiVertex* vertices,
        std::size_t vertexCount,
        const std::uint32_t* indices,
        std::size_t indexCount,
        const FloatMat4& modelMatrix);
    void EndShadowPass();
    [[nodiscard]] bool HasActiveShadowMap() const noexcept { return shadowMapValid_; }
    [[nodiscard]] std::uint32_t ShadowMapResolution() const noexcept { return shadowMapRes_; }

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
    [[nodiscard]] std::uint64_t TargetGeneration() const noexcept { return targetGeneration_; }

    [[nodiscard]] const std::vector<std::uint8_t>& ColorPixels() const noexcept { return colorRgba_; }
    [[nodiscard]] bool ReadbackColorRgba(std::vector<std::uint8_t>& outRgba) const;
    [[nodiscard]] const std::vector<std::uint64_t>& EntityIds() const noexcept { return entityIds_; }
    [[nodiscard]] std::uint64_t PickEntityAt(std::uint32_t x, std::uint32_t y) const noexcept;
    [[nodiscard]] std::uint32_t DrawCallCount() const noexcept { return drawCalls_; }
    [[nodiscard]] std::uint32_t TriangleCount() const noexcept { return triangles_; }

private:
    struct GlPipelineState;
    struct CpuTextureRecord {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        bool linearFilter = true;
        bool repeatWrap = true;
        std::uint32_t glTextureId = 0;
        std::vector<std::uint8_t> rgba;
    };

    void SampleCpuTexture(
        RhiTextureHandle handle,
        float u,
        float v,
        float& outR,
        float& outG,
        float& outB,
        float& outA) const noexcept;

    [[nodiscard]] float SampleShadowMapSw(
        float worldX,
        float worldY,
        float worldZ,
        float bias) const noexcept;

    bool TryInitOpenGlFbo();
    bool TryResizeOpenGlAttachments(std::uint32_t newWidth, std::uint32_t newHeight);
    void DestroyOpenGlFbo() noexcept;
    void BeginGlShadowPass();
    void DrawGlShadowCaster(
        const RhiVertex* vertices,
        std::size_t vertexCount,
        const std::uint32_t* indices,
        std::size_t indexCount,
        const FloatMat4& modelMatrix);
    void EndGlShadowPass();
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
    std::uint64_t targetGeneration_ = 0;
    std::unique_ptr<GlPipelineState> gl_;

    std::vector<std::uint8_t> colorRgba_;
    std::vector<float> depthBuffer_;
    std::vector<std::uint64_t> entityIds_;
    std::uint32_t drawCalls_ = 0;
    std::uint32_t triangles_ = 0;

    RhiTextureHandle nextTextureHandle_ = 1u;
    std::unordered_map<RhiTextureHandle, CpuTextureRecord> textures_;

    std::vector<RhiPointLight> pointLights_;
    std::vector<RhiSpotLight> spotLights_;
    RhiEnvironmentSettings env_{};
    RhiShadingMode shadingMode_ = RhiShadingMode::Lit;
    float elapsedTime_ = 0.0f;

    bool inShadowPass_ = false;
    bool shadowMapValid_ = false;
    std::uint32_t shadowMapRes_ = 512u;
    FloatMat4 lightViewProj_ = FloatMat4::Identity();
    std::vector<float> shadowDepthBuffer_;

    std::unordered_map<std::string, std::string> swValidatedCustomShaders_;
};

} // namespace aero_engine
