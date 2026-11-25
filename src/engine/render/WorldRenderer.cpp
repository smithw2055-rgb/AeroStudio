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
    if (projection == CameraProjectionKind::Orthographic2D) {
        position.x += dxUnits;
        target.x += dxUnits;
        position.y += dyUnits;
        target.y += dyUnits;
        return;
    }
    float fx = target.x - position.x;
    float fy = target.y - position.y;
    float fz = target.z - position.z;
    const float flen = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (flen > 1e-4f) {
        fx /= flen; fy /= flen; fz /= flen;
    } else {
        fx = 0.0f; fy = 0.0f; fz = -1.0f;
    }
    // right = normalize(cross(forward, worldUp))
    float rx = -fz;
    float ry = 0.0f;
    float rz = fx;
    const float rlen = std::sqrt(rx * rx + rz * rz);
    if (rlen > 1e-4f) {
        rx /= rlen; rz /= rlen;
    } else {
        rx = 1.0f; rz = 0.0f;
    }
    // up = cross(right, forward)
    const float ux = ry * fz - rz * fy;
    const float uy = rz * fx - rx * fz;
    const float uz = rx * fy - ry * fx;

    const float mx = rx * dxUnits + ux * dyUnits;
    const float my = ry * dxUnits + uy * dyUnits;
    const float mz = rz * dxUnits + uz * dyUnits;
    position.x += mx;
    position.y += my;
    position.z += mz;
    target.x += mx;
    target.y += my;
    target.z += mz;
}

void ViewportCamera::FocusOn(const FloatVec3& worldCenter, float radius) noexcept {
    const float safeRadius = std::max(0.25f, radius);
    if (projection == CameraProjectionKind::Orthographic2D) {
        position.x = worldCenter.x;
        position.y = worldCenter.y;
        target.x = worldCenter.x;
        target.y = worldCenter.y;
        orthoHalfHeight = std::clamp(safeRadius * 2.0f, 1.5f, 60.0f);
        return;
    }
    float dx = position.x - target.x;
    float dy = position.y - target.y;
    float dz = position.z - target.z;
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len > 1e-4f) {
        dx /= len; dy /= len; dz /= len;
    } else {
        dx = 0.0f; dy = 0.4f; dz = 0.9165f;
    }
    const float dist = std::clamp(safeRadius * 3.2f, 2.5f, 80.0f);
    target = worldCenter;
    position.x = target.x + dx * dist;
    position.y = target.y + dy * dist;
    position.z = target.z + dz * dist;
}

void ViewportCamera::FlyMove(float forwardUnits, float rightUnits, float upUnits) noexcept {
    if (projection == CameraProjectionKind::Orthographic2D) {
        position.x += rightUnits;
        target.x += rightUnits;
        position.y += upUnits + forwardUnits;
        target.y += upUnits + forwardUnits;
        return;
    }
    float fx = target.x - position.x;
    float fy = target.y - position.y;
    float fz = target.z - position.z;
    const float flen = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (flen > 1e-4f) {
        fx /= flen; fy /= flen; fz /= flen;
    } else {
        fx = 0.0f; fy = 0.0f; fz = -1.0f;
    }
    float rx = -fz;
    float rz = fx;
    const float rlen = std::sqrt(rx * rx + rz * rz);
    if (rlen > 1e-4f) {
        rx /= rlen; rz /= rlen;
    } else {
        rx = 1.0f; rz = 0.0f;
    }
    const float mx = fx * forwardUnits + rx * rightUnits;
    const float my = fy * forwardUnits + upUnits;
    const float mz = fz * forwardUnits + rz * rightUnits;
    position.x += mx;
    position.y += my;
    position.z += mz;
    target.x += mx;
    target.y += my;
    target.z += mz;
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
            const FloatVec3 originPos{origin.x, origin.y, origin.z};
            const float gizmoLen = ComputeGizmoWorldLength(originPos, camera);
            const bool is2D = (camera.projection == CameraProjectionKind::Orthographic2D);

            auto axisColor = [&](GizmoAxis ax, float& r, float& g, float& b) {
                if (options.activeGizmoAxis == ax || options.hoveredGizmoAxis == ax) {
                    r = 1.0f; g = 0.92f; b = 0.22f;
                    return;
                }
                if (ax == GizmoAxis::X) { r = 0.96f; g = 0.26f; b = 0.28f; }
                else if (ax == GizmoAxis::Y) { r = 0.24f; g = 0.88f; b = 0.42f; }
                else { r = 0.24f; g = 0.58f; b = 0.98f; }
            };

            if (options.gizmoMode == TransformGizmoMode::Rotate) {
                constexpr int kRingSegs = 16;
                constexpr float kTwoPi = 6.28318530718f;
                const float ringRadius = gizmoLen * 0.85f;
                auto drawRing = [&](GizmoAxis ax) {
                    float cr = 1.0f, cg = 1.0f, cb = 1.0f;
                    axisColor(ax, cr, cg, cb);
                    for (int s = 0; s < kRingSegs; ++s) {
                        const float a0 = kTwoPi * static_cast<float>(s) / static_cast<float>(kRingSegs);
                        const float a1 = kTwoPi * static_cast<float>(s + 1) / static_cast<float>(kRingSegs);
                        const float c0 = std::cos(a0) * ringRadius, s0 = std::sin(a0) * ringRadius;
                        const float c1 = std::cos(a1) * ringRadius, s1 = std::sin(a1) * ringRadius;
                        FloatVec3 p0{}, p1{};
                        if (ax == GizmoAxis::X) {
                            p0 = {origin.x, origin.y + c0, origin.z + s0};
                            p1 = {origin.x, origin.y + c1, origin.z + s1};
                        } else if (ax == GizmoAxis::Y) {
                            p0 = {origin.x + c0, origin.y, origin.z + s0};
                            p1 = {origin.x + c1, origin.y, origin.z + s1};
                        } else {
                            p0 = {origin.x + c0, origin.y + s0, origin.z};
                            p1 = {origin.x + c1, origin.y + s1, origin.z};
                        }
                        target.DrawLine3D(p0.x, p0.y, p0.z, p1.x, p1.y, p1.z, viewProj, cr, cg, cb, 1.0f, false);
                    }
                };
                if (!is2D) {
                    drawRing(GizmoAxis::X);
                    drawRing(GizmoAxis::Y);
                }
                drawRing(GizmoAxis::Z);
            } else {
                const float tipSize = gizmoLen * 0.14f;
                auto drawAxisHandle = [&](GizmoAxis ax, float dx, float dy, float dz, float p1x, float p1y, float p1z, float p2x, float p2y, float p2z) {
                    float cr = 1.0f, cg = 1.0f, cb = 1.0f;
                    axisColor(ax, cr, cg, cb);
                    const float tx = origin.x + dx * gizmoLen;
                    const float ty = origin.y + dy * gizmoLen;
                    const float tz = origin.z + dz * gizmoLen;
                    target.DrawLine3D(origin.x, origin.y, origin.z, tx, ty, tz, viewProj, cr, cg, cb, 1.0f, false);
                    if (options.gizmoMode == TransformGizmoMode::Translate) {
                        const float bx = tx - dx * tipSize * 1.4f;
                        const float by = ty - dy * tipSize * 1.4f;
                        const float bz = tz - dz * tipSize * 1.4f;
                        target.DrawLine3D(tx, ty, tz, bx + p1x * tipSize * 0.7f, by + p1y * tipSize * 0.7f, bz + p1z * tipSize * 0.7f, viewProj, cr, cg, cb, 1.0f, false);
                        target.DrawLine3D(tx, ty, tz, bx - p1x * tipSize * 0.7f, by - p1y * tipSize * 0.7f, bz - p1z * tipSize * 0.7f, viewProj, cr, cg, cb, 1.0f, false);
                        target.DrawLine3D(tx, ty, tz, bx + p2x * tipSize * 0.7f, by + p2y * tipSize * 0.7f, bz + p2z * tipSize * 0.7f, viewProj, cr, cg, cb, 1.0f, false);
                        target.DrawLine3D(tx, ty, tz, bx - p2x * tipSize * 0.7f, by - p2y * tipSize * 0.7f, bz - p2z * tipSize * 0.7f, viewProj, cr, cg, cb, 1.0f, false);
                    } else {
                        // Scale box/diamond cap
                        target.DrawLine3D(tx - p1x * tipSize, ty - p1y * tipSize, tz - p1z * tipSize, tx + p1x * tipSize, ty + p1y * tipSize, tz + p1z * tipSize, viewProj, cr, cg, cb, 1.0f, false);
                        target.DrawLine3D(tx - p2x * tipSize, ty - p2y * tipSize, tz - p2z * tipSize, tx + p2x * tipSize, ty + p2y * tipSize, tz + p2z * tipSize, viewProj, cr, cg, cb, 1.0f, false);
                    }
                };
                drawAxisHandle(GizmoAxis::X, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
                drawAxisHandle(GizmoAxis::Y, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
                if (!is2D) {
                    drawAxisHandle(GizmoAxis::Z, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
                }
            }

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

float WorldRenderer::ComputeGizmoWorldLength(
    const FloatVec3& worldPos,
    const ViewportCamera& camera) noexcept {
    if (camera.projection == CameraProjectionKind::Orthographic2D) {
        return std::clamp(camera.orthoHalfHeight * 0.28f, 0.5f, 5.0f);
    }
    const float dx = camera.position.x - worldPos.x;
    const float dy = camera.position.y - worldPos.y;
    const float dz = camera.position.z - worldPos.z;
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    return std::clamp(dist * 0.16f, 0.6f, 6.0f);
}

GizmoAxis WorldRenderer::HitTestTransformGizmo(
    const FloatVec3& entityWorldPos,
    const ViewportCamera& camera,
    std::uint32_t viewportWidth,
    std::uint32_t viewportHeight,
    float normX,
    float normY,
    TransformGizmoMode mode,
    float hitRadiusPx) const noexcept {
    if (viewportWidth == 0 || viewportHeight == 0) {
        return GizmoAxis::None;
    }
    const float mx = std::clamp(normX, 0.0f, 1.0f) * static_cast<float>(viewportWidth);
    const float my = std::clamp(normY, 0.0f, 1.0f) * static_cast<float>(viewportHeight);
    const float gizmoLen = ComputeGizmoWorldLength(entityWorldPos, camera);
    const bool is2D = (camera.projection == CameraProjectionKind::Orthographic2D);

    auto distPointToSeg = [](float px, float py, float ax, float ay, float bx, float by) noexcept -> float {
        const float vx = bx - ax;
        const float vy = by - ay;
        const float lenSq = vx * vx + vy * vy;
        if (lenSq <= 1e-5f) {
            const float dx = px - ax;
            const float dy = py - ay;
            return std::sqrt(dx * dx + dy * dy);
        }
        const float t = std::clamp(((px - ax) * vx + (py - ay) * vy) / lenSq, 0.0f, 1.0f);
        const float cx = ax + t * vx;
        const float cy = ay + t * vy;
        const float dx = px - cx;
        const float dy = py - cy;
        return std::sqrt(dx * dx + dy * dy);
    };

    GizmoAxis bestAxis = GizmoAxis::None;
    float bestDist = hitRadiusPx;

    if (mode == TransformGizmoMode::Rotate) {
        constexpr int kRingSegs = 16;
        constexpr float kTwoPi = 6.28318530718f;
        const float ringRadius = gizmoLen * 0.85f;
        auto testRing = [&](GizmoAxis ax) {
            for (int s = 0; s < kRingSegs; ++s) {
                const float a0 = kTwoPi * static_cast<float>(s) / static_cast<float>(kRingSegs);
                const float a1 = kTwoPi * static_cast<float>(s + 1) / static_cast<float>(kRingSegs);
                const float c0 = std::cos(a0) * ringRadius, s0 = std::sin(a0) * ringRadius;
                const float c1 = std::cos(a1) * ringRadius, s1 = std::sin(a1) * ringRadius;
                FloatVec3 p0{}, p1{};
                if (ax == GizmoAxis::X) {
                    p0 = {entityWorldPos.x, entityWorldPos.y + c0, entityWorldPos.z + s0};
                    p1 = {entityWorldPos.x, entityWorldPos.y + c1, entityWorldPos.z + s1};
                } else if (ax == GizmoAxis::Y) {
                    p0 = {entityWorldPos.x + c0, entityWorldPos.y, entityWorldPos.z + s0};
                    p1 = {entityWorldPos.x + c1, entityWorldPos.y, entityWorldPos.z + s1};
                } else {
                    p0 = {entityWorldPos.x + c0, entityWorldPos.y + s0, entityWorldPos.z};
                    p1 = {entityWorldPos.x + c1, entityWorldPos.y + s1, entityWorldPos.z};
                }
                float sx0 = 0.0f, sy0 = 0.0f, sx1 = 0.0f, sy1 = 0.0f;
                if (ProjectWorldToScreen(p0, camera, viewportWidth, viewportHeight, sx0, sy0) &&
                    ProjectWorldToScreen(p1, camera, viewportWidth, viewportHeight, sx1, sy1)) {
                    const float d = distPointToSeg(mx, my, sx0, sy0, sx1, sy1);
                    if (d <= bestDist) {
                        bestDist = d;
                        bestAxis = ax;
                    }
                }
            }
        };
        if (!is2D) {
            testRing(GizmoAxis::X);
            testRing(GizmoAxis::Y);
        }
        testRing(GizmoAxis::Z);
        return bestAxis;
    }

    float ox = 0.0f, oy = 0.0f;
    if (!ProjectWorldToScreen(entityWorldPos, camera, viewportWidth, viewportHeight, ox, oy)) {
        return GizmoAxis::None;
    }
    auto testAxis = [&](GizmoAxis ax, float dx, float dy, float dz) {
        const FloatVec3 tip{
            entityWorldPos.x + dx * gizmoLen,
            entityWorldPos.y + dy * gizmoLen,
            entityWorldPos.z + dz * gizmoLen};
        float tx = 0.0f, ty = 0.0f;
        if (!ProjectWorldToScreen(tip, camera, viewportWidth, viewportHeight, tx, ty)) {
            return;
        }
        const float d = distPointToSeg(mx, my, ox, oy, tx, ty);
        if (d <= bestDist) {
            bestDist = d;
            bestAxis = ax;
        }
    };
    testAxis(GizmoAxis::X, 1.0f, 0.0f, 0.0f);
    testAxis(GizmoAxis::Y, 0.0f, 1.0f, 0.0f);
    if (!is2D) {
        testAxis(GizmoAxis::Z, 0.0f, 0.0f, 1.0f);
    }
    return bestAxis;
}

} // namespace aero_engine
