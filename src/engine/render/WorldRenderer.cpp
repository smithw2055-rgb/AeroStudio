#include "aero_engine/render/WorldRenderer.hpp"

#include <algorithm>
#include <cmath>

namespace aero_engine {

namespace {
constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
} // namespace

void ViewportCamera::Orbit(float deltaYawDeg, float deltaPitchDeg) noexcept {
    const float dx = position.x - target.x;
    const float dy = position.y - target.y;
    const float dz = position.z - target.z;
    const float dist = std::max(0.5f, std::sqrt(dx * dx + dy * dy + dz * dz));

    float yaw = std::atan2(dx, dz) + deltaYawDeg * kDegToRad;
    float pitch = std::asin(std::clamp(dy / dist, -0.98f, 0.98f)) + deltaPitchDeg * kDegToRad;
    pitch = std::clamp(pitch, -1.45f, 1.45f);

    position.x = target.x + dist * std::cos(pitch) * std::sin(yaw);
    position.y = target.y + dist * std::sin(pitch);
    position.z = target.z + dist * std::cos(pitch) * std::cos(yaw);
}

void ViewportCamera::Zoom(float deltaUnits) noexcept {
    if (projection == CameraProjectionKind::Orthographic2D) {
        orthoHalfHeight = std::clamp(orthoHalfHeight - deltaUnits * 0.6f, 0.5f, 120.0f);
        return;
    }
    float fx = target.x - position.x;
    float fy = target.y - position.y;
    float fz = target.z - position.z;
    const float dist = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (dist < 1e-4f) return;
    fx /= dist; fy /= dist; fz /= dist;
    const float nextDist = std::clamp(dist - deltaUnits, 0.6f, 250.0f);
    position.x = target.x - fx * nextDist;
    position.y = target.y - fy * nextDist;
    position.z = target.z - fz * nextDist;
}

void ViewportCamera::Pan(float dxUnits, float dyUnits) noexcept {
    position.x += dxUnits;
    target.x += dxUnits;
    position.y += dyUnits;
    target.y += dyUnits;
}

FloatMat4 ViewportCamera::ViewMatrix() const noexcept {
    if (projection == CameraProjectionKind::Orthographic2D) {
        return FloatMat4::LookAt(
            position.x, position.y, 20.0f,
            position.x, position.y, 0.0f,
            0.0f, 1.0f, 0.0f);
    }
    return FloatMat4::LookAt(
        position.x, position.y, position.z,
        target.x, target.y, target.z,
        0.0f, 1.0f, 0.0f);
}

FloatMat4 ViewportCamera::ProjMatrix(float aspect) const noexcept {
    const float safeAspect = aspect > 0.01f ? aspect : 1.0f;
    if (projection == CameraProjectionKind::Orthographic2D) {
        return FloatMat4::Orthographic(
            orthoHalfHeight * safeAspect,
            orthoHalfHeight,
            -100.0f,
            100.0f);
    }
    return FloatMat4::Perspective(fovDegrees * kDegToRad, safeAspect, nearPlane, farPlane);
}

FloatMat4 ViewportCamera::ViewProjMatrix(float aspect) const noexcept {
    return ProjMatrix(aspect).Multiply(ViewMatrix());
}

WorldRenderer::WorldRenderer()
    : cubeMesh_(GltfLoader::MakeCubeMesh(1.0f)),
      sphereMesh_(GltfLoader::MakeSphereMesh(0.5f, 12, 20)),
      planeMesh_(GltfLoader::MakePlaneMesh(1.0f)),
      spriteQuadMesh_(GltfLoader::MakeSpriteQuadMesh(1.0f, 1.0f)) {}

const GltfSceneAsset* WorldRenderer::GetOrLoadGltf(const std::filesystem::path& fullPath) {
    const std::string key = fullPath.generic_string();
    const auto it = gltfCache_.find(key);
    if (it != gltfCache_.end()) {
        return it->second.Empty() ? nullptr : &it->second;
    }
    GltfSceneAsset asset;
    (void)GltfLoader::LoadFromFile(fullPath, asset, nullptr);
    auto [insertedIt, _] = gltfCache_.emplace(key, std::move(asset));
    return insertedIt->second.Empty() ? nullptr : &insertedIt->second;
}

void WorldRenderer::RenderDocument(
    LightRhiTarget& target,
    const SceneDocument& document,
    const ViewportCamera& camera,
    const WorldRenderOptions& options,
    const PrefabResolverFn& resolver) {
    const std::vector<FlattenedEntity> flat = document.Flatten(resolver);
    RenderFlattenedScene(target, flat, camera, options);
}

void WorldRenderer::RenderFlattenedScene(
    LightRhiTarget& target,
    const std::vector<FlattenedEntity>& entities,
    const ViewportCamera& camera,
    const WorldRenderOptions& options) {
    if (target.Width() == 0 || target.Height() == 0) return;

    if (camera.projection == CameraProjectionKind::Orthographic2D) {
        target.BeginFrame(0.06f, 0.09f, 0.16f, 0.09f, 0.14f, 0.23f);
    } else {
        target.BeginFrame(0.08f, 0.12f, 0.21f, 0.15f, 0.20f, 0.28f);
    }

    const float aspect = static_cast<float>(target.Width()) / static_cast<float>(target.Height());
    const FloatMat4 viewProj = camera.ViewProjMatrix(aspect);

    // Build parent lookup & world matrices
    std::unordered_map<std::uint64_t, std::size_t> idMap;
    idMap.reserve(entities.size());
    for (std::size_t i = 0; i < entities.size(); ++i) {
        idMap[entities[i].resolved.id] = i;
    }

    auto isActiveHierarchy = [&](std::size_t idx) -> bool {
        std::size_t cur = idx;
        int guard = 0;
        while (guard++ < 128) {
            if (!entities[cur].resolved.active) return false;
            const std::uint64_t pid = entities[cur].resolved.parentId;
            if (pid == 0) return true;
            const auto pIt = idMap.find(pid);
            if (pIt == idMap.end()) return true;
            cur = pIt->second;
        }
        return true;
    };

    auto worldMatrixOf = [&](std::size_t idx) -> FloatMat4 {
        FloatMat4 m = entities[idx].resolved.localTransform.ToMatrix();
        std::uint64_t pid = entities[idx].resolved.parentId;
        int guard = 0;
        while (pid != 0 && guard++ < 128) {
            const auto pIt = idMap.find(pid);
            if (pIt == idMap.end()) break;
            m = entities[pIt->second].resolved.localTransform.ToMatrix().Multiply(m);
            pid = entities[pIt->second].resolved.parentId;
        }
        return m;
    };

    // Extract active DirectionalLight3D (or default studio sun)
    RhiDirectionalLight sun{};
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const EntityRecord& e = entities[i].resolved;
        if (!e.dirLight3D.has_value() || !isActiveHierarchy(i)) continue;
        const FloatMat4 wm = worldMatrixOf(i);
        const Float4 fwd = wm.TransformVec4(0.0f, -0.7f, -0.7f, 0.0f);
        sun.dirX = fwd.x;
        sun.dirY = fwd.y;
        sun.dirZ = fwd.z;
        sun.colorR = e.dirLight3D->color.r;
        sun.colorG = e.dirLight3D->color.g;
        sun.colorB = e.dirLight3D->color.b;
        sun.intensity = e.dirLight3D->intensity;
        break;
    }

    // World Grid
    if (options.drawWorldGrid) {
        if (camera.projection == CameraProjectionKind::Orthographic2D) {
            for (int g = -12; g <= 12; ++g) {
                const float gf = static_cast<float>(g);
                const float alpha = (g == 0) ? 0.55f : 0.16f;
                target.DrawLine3D(-12.0f, gf, -0.05f, 12.0f, gf, -0.05f, viewProj, 0.35f, 0.45f, 0.62f, alpha);
                target.DrawLine3D(gf, -12.0f, -0.05f, gf, 12.0f, -0.05f, viewProj, 0.35f, 0.45f, 0.62f, alpha);
            }
        } else {
            for (int g = -10; g <= 10; ++g) {
                const float gf = static_cast<float>(g);
                if (g == 0) {
                    target.DrawLine3D(-10.0f, 0.0f, 0.0f, 10.0f, 0.0f, 0.0f, viewProj, 0.85f, 0.25f, 0.28f, 0.75f);
                    target.DrawLine3D(0.0f, 0.0f, -10.0f, 0.0f, 0.0f, 10.0f, viewProj, 0.25f, 0.52f, 0.92f, 0.75f);
                } else {
                    target.DrawLine3D(-10.0f, 0.0f, gf, 10.0f, 0.0f, gf, viewProj, 0.32f, 0.38f, 0.48f, 0.28f);
                    target.DrawLine3D(gf, 0.0f, -10.0f, gf, 0.0f, 10.0f, viewProj, 0.32f, 0.38f, 0.48f, 0.28f);
                }
            }
        }
    }

    // 1. Opaque 3D Meshes
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const EntityRecord& e = entities[i].resolved;
        if (!e.mesh3D.has_value() || !isActiveHierarchy(i)) continue;

        const FloatMat4 worldMat = worldMatrixOf(i);
        const std::uint64_t pickId = entities[i].documentEntityId != 0 ? entities[i].documentEntityId : e.id;

        RhiMaterial mat{};
        mat.baseColor[0] = e.mesh3D->albedo.r;
        mat.baseColor[1] = e.mesh3D->albedo.g;
        mat.baseColor[2] = e.mesh3D->albedo.b;
        mat.baseColor[3] = e.mesh3D->albedo.a;
        mat.metallic = e.mesh3D->metallic;
        mat.roughness = e.mesh3D->roughness;
        mat.unlit = e.mesh3D->unlit;

        const MeshData* meshPtr = &cubeMesh_;
        if (e.mesh3D->primitive == MeshPrimitiveKind::Sphere) {
            meshPtr = &sphereMesh_;
        } else if (e.mesh3D->primitive == MeshPrimitiveKind::Plane) {
            meshPtr = &planeMesh_;
        } else if (e.mesh3D->primitive == MeshPrimitiveKind::ExternalGltf && !e.mesh3D->meshPath.empty()) {
            const std::filesystem::path fullPath = options.assetRootDir.empty()
                ? std::filesystem::path(e.mesh3D->meshPath)
                : (options.assetRootDir / e.mesh3D->meshPath);
            if (const GltfSceneAsset* gltf = GetOrLoadGltf(fullPath); gltf && !gltf->meshes.empty()) {
                for (const auto& gm : gltf->meshes) {
                    target.DrawIndexedTriangles(
                        gm.vertices.data(), gm.vertices.size(),
                        gm.indices.data(), gm.indices.size(),
                        worldMat, viewProj, mat, sun,
                        camera.position.x, camera.position.y, camera.position.z,
                        pickId);
                }
                meshPtr = nullptr;
            }
        }

        if (meshPtr) {
            target.DrawIndexedTriangles(
                meshPtr->vertices.data(), meshPtr->vertices.size(),
                meshPtr->indices.data(), meshPtr->indices.size(),
                worldMat, viewProj, mat, sun,
                camera.position.x, camera.position.y, camera.position.z,
                pickId);
        }
    }

    // 2. 2D Tilemaps & Z-Sorted Sprites
    struct SpriteDrawItem {
        std::size_t index = 0;
        int order = 0;
    };
    std::vector<SpriteDrawItem> spriteItems;

    for (std::size_t i = 0; i < entities.size(); ++i) {
        const EntityRecord& e = entities[i].resolved;
        if (!isActiveHierarchy(i)) continue;
        if (e.tilemap2D.has_value()) {
            const auto& tm = *e.tilemap2D;
            const FloatMat4 baseWorld = worldMatrixOf(i);
            const std::uint64_t pickId = entities[i].documentEntityId != 0 ? entities[i].documentEntityId : e.id;
            RhiMaterial tmMat{};
            tmMat.baseColor[0] = tm.tileColor.r;
            tmMat.baseColor[1] = tm.tileColor.g;
            tmMat.baseColor[2] = tm.tileColor.b;
            tmMat.baseColor[3] = tm.tileColor.a;
            tmMat.unlit = true;
            tmMat.doubleSided = true;

            for (int ty = 0; ty < tm.height; ++ty) {
                for (int tx = 0; tx < tm.width; ++tx) {
                    const std::size_t cIdx = static_cast<std::size_t>(ty * tm.width + tx);
                    if (cIdx >= tm.cells.size() || tm.cells[cIdx] <= 0) continue;
                    const FloatMat4 cellOffset = FloatMat4::Trs(
                        (static_cast<float>(tx) + 0.5f) * tm.tileSize,
                        (static_cast<float>(ty) + 0.5f) * tm.tileSize,
                        0.0f,
                        0.0f, 0.0f, 0.0f, 1.0f,
                        tm.tileSize * 0.96f, tm.tileSize * 0.96f, 1.0f);
                    target.DrawIndexedTriangles(
                        spriteQuadMesh_.vertices.data(), spriteQuadMesh_.vertices.size(),
                        spriteQuadMesh_.indices.data(), spriteQuadMesh_.indices.size(),
                        baseWorld.Multiply(cellOffset), viewProj, tmMat, sun,
                        camera.position.x, camera.position.y, camera.position.z,
                        pickId);
                }
            }
        }
        if (e.sprite2D.has_value()) {
            spriteItems.push_back(SpriteDrawItem{i, e.sprite2D->sortingOrder});
        }
    }

    std::stable_sort(spriteItems.begin(), spriteItems.end(), [](const SpriteDrawItem& a, const SpriteDrawItem& b) {
        return a.order < b.order;
    });

    for (const auto& item : spriteItems) {
        const EntityRecord& e = entities[item.index].resolved;
        const auto& sp = *e.sprite2D;
        const FloatMat4 worldMat = worldMatrixOf(item.index).Multiply(
            FloatMat4::Trs(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, sp.size.x, sp.size.y, 1.0f));
        const std::uint64_t pickId = entities[item.index].documentEntityId != 0 ? entities[item.index].documentEntityId : e.id;

        RhiMaterial spMat{};
        spMat.baseColor[0] = sp.color.r;
        spMat.baseColor[1] = sp.color.g;
        spMat.baseColor[2] = sp.color.b;
        spMat.baseColor[3] = sp.color.a;
        spMat.unlit = true;
        spMat.alphaBlend = sp.color.a < 0.999f;
        spMat.doubleSided = true;

        target.DrawIndexedTriangles(
            spriteQuadMesh_.vertices.data(), spriteQuadMesh_.vertices.size(),
            spriteQuadMesh_.indices.data(), spriteQuadMesh_.indices.size(),
            worldMat, viewProj, spMat, sun,
            camera.position.x, camera.position.y, camera.position.z,
            pickId);
    }

    // 3. Selection Highlight Wireframe Box + Transform Axis Triad
    if (options.drawSelectionOutline && options.selectedEntityId != 0) {
        for (std::size_t i = 0; i < entities.size(); ++i) {
            const std::uint64_t docId = entities[i].documentEntityId != 0
                ? entities[i].documentEntityId
                : entities[i].resolved.id;
            if (docId != options.selectedEntityId) continue;

            const FloatMat4 wm = worldMatrixOf(i);
            const Float4 origin = wm.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
            // RGB XYZ Gizmo Axes rendered in overlay depth-free pass
            const float gizmoLen = 1.35f;
            target.DrawLine3D(origin.x, origin.y, origin.z, origin.x + gizmoLen, origin.y, origin.z, viewProj, 0.96f, 0.26f, 0.28f, 1.0f, false);
            target.DrawLine3D(origin.x, origin.y, origin.z, origin.x, origin.y + gizmoLen, origin.z, viewProj, 0.24f, 0.88f, 0.42f, 1.0f, false);
            target.DrawLine3D(origin.x, origin.y, origin.z, origin.x, origin.y, origin.z + gizmoLen, viewProj, 0.24f, 0.58f, 0.98f, 1.0f, false);

            // Selection bounding box
            const float h = 0.54f;
            const FloatVec3 corners[8] = {
                {-h,-h,-h}, { h,-h,-h}, { h, h,-h}, {-h, h,-h},
                {-h,-h, h}, { h,-h, h}, { h, h, h}, {-h, h, h}};
            Float4 wc[8];
            for (int k = 0; k < 8; ++k) {
                wc[k] = wm.TransformVec4(corners[k].x, corners[k].y, corners[k].z, 1.0f);
            }
            constexpr int edges[12][2] = {
                {0,1},{1,2},{2,3},{3,0},
                {4,5},{5,6},{6,7},{7,4},
                {0,4},{1,5},{2,6},{3,7}};
            for (const auto& ed : edges) {
                target.DrawLine3D(
                    wc[ed[0]].x, wc[ed[0]].y, wc[ed[0]].z,
                    wc[ed[1]].x, wc[ed[1]].y, wc[ed[1]].z,
                    viewProj, 1.0f, 0.72f, 0.16f, 0.95f, false);
            }
            break;
        }
    }

    target.EndFrame();
}

bool WorldRenderer::ProjectWorldToScreen(
    const FloatVec3& worldPos,
    const ViewportCamera& camera,
    std::uint32_t viewportWidth,
    std::uint32_t viewportHeight,
    float& outScreenX,
    float& outScreenY) const noexcept {
    if (viewportWidth == 0 || viewportHeight == 0) return false;
    const float aspect = static_cast<float>(viewportWidth) / static_cast<float>(viewportHeight);
    const Float4 clip = camera.ViewProjMatrix(aspect).TransformVec4(worldPos.x, worldPos.y, worldPos.z, 1.0f);
    if (clip.w <= 0.001f) return false;
    const float ndcX = clip.x / clip.w;
    const float ndcY = clip.y / clip.w;
    outScreenX = (ndcX * 0.5f + 0.5f) * static_cast<float>(viewportWidth);
    outScreenY = (0.5f - ndcY * 0.5f) * static_cast<float>(viewportHeight);
    return true;
}

} // namespace aero_engine
