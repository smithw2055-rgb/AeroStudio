#pragma once

#include "aero_engine/assets/GltfLoader.hpp"
#include "aero_engine/assets/MaterialAsset.hpp"
#include "aero_engine/rhi/LightRhi.hpp"
#include "aero_engine/world/SceneDocument.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace aero_engine {

enum class TransformGizmoMode : std::uint8_t {
    Translate = 0,
    Rotate = 1,
    Scale = 2,
};

enum class GizmoAxis : std::uint8_t {
    None = 0,
    X = 1,
    Y = 2,
    Z = 3,
    XY = 4,
    XZ = 5,
    YZ = 6,
    Center = 7,
    CornerTL = 8,
    CornerTR = 9,
    CornerBL = 10,
    CornerBR = 11,
};

enum class OrientationCubeFace : std::uint8_t {
    None = 0,
    PosX = 1,
    NegX = 2,
    PosY = 3,
    NegY = 4,
    PosZ = 5,
    NegZ = 6,
};

struct ViewportCamera {
    CameraProjectionKind projection = CameraProjectionKind::Perspective3D;
    FloatVec3 position{0.0f, 4.5f, 10.5f};
    FloatVec3 target{0.0f, 0.8f, 0.0f};
    float fovDegrees = 55.0f;
    float orthoHalfHeight = 6.0f;
    float nearPlane = 0.1f;
    float farPlane = 400.0f;

    void Orbit(float deltaYawDeg, float deltaPitchDeg) noexcept;
    void Zoom(float deltaUnits) noexcept;
    void Pan(float dxUnits, float dyUnits) noexcept;
    void FocusOn(const FloatVec3& worldCenter, float radius = 2.0f) noexcept;
    void FlyMove(float forwardUnits, float rightUnits, float upUnits) noexcept;

    [[nodiscard]] FloatMat4 ViewMatrix() const noexcept;
    [[nodiscard]] FloatMat4 ProjMatrix(float aspect) const noexcept;
    [[nodiscard]] FloatMat4 ViewProjMatrix(float aspect) const noexcept;
};

struct WorldRenderOptions {
    bool drawWorldGrid = true;
    bool drawSelectionOutline = true;
    bool draw2DColliderGizmos = false;
    bool drawColliderGizmos = false;
    bool drawCameraGizmos = false;
    bool drawLightGizmos = false;
    bool gizmoLocalSpace = false;
    bool enableShadows = true;
    bool drawOrientationCube = false;
    RhiShadingMode shadingMode = RhiShadingMode::Lit;
    std::uint64_t selectedEntityId = 0;
    std::vector<std::uint64_t> selectedEntityIds;
    TransformGizmoMode gizmoMode = TransformGizmoMode::Translate;
    GizmoAxis activeGizmoAxis = GizmoAxis::None;
    GizmoAxis hoveredGizmoAxis = GizmoAxis::None;
    std::filesystem::path assetRootDir;
    float elapsedTimeSec = 0.0f;
};

class WorldRenderer {
public:
    WorldRenderer();

    void RenderFlattenedScene(
        LightRhiTarget& target,
        const std::vector<FlattenedEntity>& entities,
        const ViewportCamera& camera,
        const WorldRenderOptions& options = {});

    void RenderDocument(
        LightRhiTarget& target,
        const SceneDocument& document,
        const ViewportCamera& camera,
        const WorldRenderOptions& options = {},
        const PrefabResolverFn& resolver = nullptr);

    [[nodiscard]] bool ProjectWorldToScreen(
        const FloatVec3& worldPos,
        const ViewportCamera& camera,
        std::uint32_t viewportWidth,
        std::uint32_t viewportHeight,
        float& outScreenX,
        float& outScreenY) const noexcept;

    [[nodiscard]] static float ComputeGizmoWorldLength(
        const FloatVec3& worldPos,
        const ViewportCamera& camera) noexcept;

    [[nodiscard]] GizmoAxis HitTestTransformGizmo(
        const FloatVec3& entityWorldPos,
        const ViewportCamera& camera,
        std::uint32_t viewportWidth,
        std::uint32_t viewportHeight,
        float normX,
        float normY,
        TransformGizmoMode mode = TransformGizmoMode::Translate,
        float hitRadiusPx = 14.0f,
        const FloatMat4* localBasisMatrix = nullptr,
        bool includePlaneAndCenterHandles = true) const noexcept;

    [[nodiscard]] GizmoAxis HitTestSpriteCornerHandles(
        const FloatMat4& entityWorldMatrix,
        const FloatVec2& spriteSize,
        const ViewportCamera& camera,
        std::uint32_t viewportWidth,
        std::uint32_t viewportHeight,
        float normX,
        float normY,
        float hitRadiusPx = 12.0f) const noexcept;

    [[nodiscard]] OrientationCubeFace HitTestOrientationCube(
        const ViewportCamera& camera,
        std::uint32_t viewportWidth,
        std::uint32_t viewportHeight,
        float normX,
        float normY,
        float widgetSizePx = 76.0f,
        float marginPx = 14.0f) const noexcept;

private:
    struct CachedMaterialEntry {
        bool valid = false;
        MaterialAsset asset{};
    };

    const GltfSceneAsset* GetOrLoadGltf(const std::filesystem::path& fullPath);
    const MaterialAsset* GetOrLoadMaterial(const std::filesystem::path& fullPath);
    RhiTextureHandle GetOrUploadTextureFromFile(LightRhiTarget& target, const std::filesystem::path& fullPath);
    RhiTextureHandle GetOrUploadTextureImage(
        LightRhiTarget& target,
        const std::string& cacheKey,
        const TextureImageData& img);
    std::string GetOrCompileMaterialShader(
        LightRhiTarget& target,
        const std::filesystem::path& fullPath);

    MeshData cubeMesh_;
    MeshData sphereMesh_;
    MeshData planeMesh_;
    MeshData spriteQuadMesh_;
    std::unordered_map<std::string, GltfSceneAsset> gltfCache_;
    std::unordered_map<std::string, CachedMaterialEntry> materialCache_;
    std::unordered_map<std::string, RhiTextureHandle> textureHandleCache_;
    std::unordered_map<std::string, std::string> shaderKeyCache_;
};

} // namespace aero_engine
