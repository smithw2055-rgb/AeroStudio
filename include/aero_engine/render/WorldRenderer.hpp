#pragma once

#include "aero_engine/assets/GltfLoader.hpp"
#include "aero_engine/rhi/LightRhi.hpp"
#include "aero_engine/world/SceneDocument.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>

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
    std::uint64_t selectedEntityId = 0;
    TransformGizmoMode gizmoMode = TransformGizmoMode::Translate;
    GizmoAxis activeGizmoAxis = GizmoAxis::None;
    GizmoAxis hoveredGizmoAxis = GizmoAxis::None;
    std::filesystem::path assetRootDir;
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
        float hitRadiusPx = 14.0f) const noexcept;

private:
    const GltfSceneAsset* GetOrLoadGltf(const std::filesystem::path& fullPath);

    MeshData cubeMesh_;
    MeshData sphereMesh_;
    MeshData planeMesh_;
    MeshData spriteQuadMesh_;
    std::unordered_map<std::string, GltfSceneAsset> gltfCache_;
};

} // namespace aero_engine
