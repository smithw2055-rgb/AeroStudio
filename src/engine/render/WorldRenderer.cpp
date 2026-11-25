#include "aero_engine/render/WorldRenderer.hpp"

#include "aero_engine/assets/TextureLoader.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>

namespace aero_engine {

namespace {

constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
constexpr float kTwoPi = 6.28318530717958647692f;

[[nodiscard]] FloatVec3 NormalizeVec3(float x, float y, float z, FloatVec3 fallback) noexcept {
    const float len = std::sqrt(x * x + y * y + z * z);
    if (len > 1e-5f) {
        return {x / len, y / len, z / len};
    }
    return fallback;
}

void ExtractOrthonormalBasis(
    const FloatMat4* matrix,
    FloatVec3& outX,
    FloatVec3& outY,
    FloatVec3& outZ) noexcept {
    if (!matrix) {
        outX = {1.0f, 0.0f, 0.0f};
        outY = {0.0f, 1.0f, 0.0f};
        outZ = {0.0f, 0.0f, 1.0f};
        return;
    }
    outX = NormalizeVec3(matrix->m[0], matrix->m[4], matrix->m[8], {1.0f, 0.0f, 0.0f});
    outY = NormalizeVec3(matrix->m[1], matrix->m[5], matrix->m[9], {0.0f, 1.0f, 0.0f});
    outZ = NormalizeVec3(matrix->m[2], matrix->m[6], matrix->m[10], {0.0f, 0.0f, 1.0f});
}

[[nodiscard]] bool PointInQuad2D(
    float px, float py,
    float x0, float y0,
    float x1, float y1,
    float x2, float y2,
    float x3, float y3) noexcept {
    auto cross2 = [](float ax, float ay, float bx, float by, float cx, float cy) noexcept {
        return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    };
    const float c0 = cross2(x0, y0, x1, y1, px, py);
    const float c1 = cross2(x1, y1, x2, y2, px, py);
    const float c2 = cross2(x2, y2, x3, y3, px, py);
    const float c3 = cross2(x3, y3, x0, y0, px, py);
    const bool allPos = (c0 >= -1.0f && c1 >= -1.0f && c2 >= -1.0f && c3 >= -1.0f);
    const bool allNeg = (c0 <= 1.0f && c1 <= 1.0f && c2 <= 1.0f && c3 <= 1.0f);
    return allPos || allNeg;
}

[[nodiscard]] std::string MakeTargetCachePrefix(const LightRhiTarget& target) {
    return std::to_string(reinterpret_cast<std::uintptr_t>(&target)) + "#" +
           std::to_string(target.TargetGeneration()) + ":";
}

[[nodiscard]] std::filesystem::path ResolveAssetPath(
    const std::filesystem::path& assetRoot,
    const std::string& relOrAbs) {
    const std::filesystem::path p(relOrAbs);
    if (assetRoot.empty() || p.is_absolute()) {
        return p;
    }
    return assetRoot / p;
}

void DrawWireBox(
    LightRhiTarget& target,
    const FloatMat4& worldMat,
    const FloatMat4& viewProj,
    const FloatVec3& center,
    const FloatVec3& halfExtents,
    float r, float g, float b, float a,
    bool depthTest) {
    const float cx = center.x, cy = center.y, cz = center.z;
    const float hx = halfExtents.x, hy = halfExtents.y, hz = halfExtents.z;
    const FloatVec3 corners[8] = {
        {cx - hx, cy - hy, cz - hz}, {cx + hx, cy - hy, cz - hz},
        {cx + hx, cy + hy, cz - hz}, {cx - hx, cy + hy, cz - hz},
        {cx - hx, cy - hy, cz + hz}, {cx + hx, cy - hy, cz + hz},
        {cx + hx, cy + hy, cz + hz}, {cx - hx, cy + hy, cz + hz}};
    Float4 wc[8];
    for (int k = 0; k < 8; ++k) {
        wc[k] = worldMat.TransformVec4(corners[k].x, corners[k].y, corners[k].z, 1.0f);
    }
    static constexpr int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7}};
    for (const auto& ed : edges) {
        target.DrawLine3D(
            wc[ed[0]].x, wc[ed[0]].y, wc[ed[0]].z,
            wc[ed[1]].x, wc[ed[1]].y, wc[ed[1]].z,
            viewProj, r, g, b, a, depthTest);
    }
}

void DrawCircle3D(
    LightRhiTarget& target,
    const FloatMat4& viewProj,
    const FloatVec3& center,
    const FloatVec3& axisU,
    const FloatVec3& axisV,
    float radius,
    int segments,
    float r, float g, float b, float a,
    bool depthTest) {
    for (int s = 0; s < segments; ++s) {
        const float a0 = kTwoPi * static_cast<float>(s) / static_cast<float>(segments);
        const float a1 = kTwoPi * static_cast<float>(s + 1) / static_cast<float>(segments);
        const float c0 = std::cos(a0) * radius, s0 = std::sin(a0) * radius;
        const float c1 = std::cos(a1) * radius, s1 = std::sin(a1) * radius;
        target.DrawLine3D(
            center.x + axisU.x * c0 + axisV.x * s0,
            center.y + axisU.y * c0 + axisV.y * s0,
            center.z + axisU.z * c0 + axisV.z * s0,
            center.x + axisU.x * c1 + axisV.x * s1,
            center.y + axisU.y * c1 + axisV.y * s1,
            center.z + axisU.z * c1 + axisV.z * s1,
            viewProj, r, g, b, a, depthTest);
    }
}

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
    float rx = -fz;
    float ry = 0.0f;
    float rz = fx;
    const float rlen = std::sqrt(rx * rx + rz * rz);
    if (rlen > 1e-4f) {
        rx /= rlen; rz /= rlen;
    } else {
        rx = 1.0f; rz = 0.0f;
    }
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

const MaterialAsset* WorldRenderer::GetOrLoadMaterial(const std::filesystem::path& fullPath) {
    const std::string key = fullPath.generic_string();
    const auto it = materialCache_.find(key);
    if (it != materialCache_.end()) {
        return it->second.valid ? &it->second.asset : nullptr;
    }
    CachedMaterialEntry entry{};
    entry.valid = entry.asset.LoadFromFile(fullPath, nullptr);
    auto [insertedIt, _] = materialCache_.emplace(key, std::move(entry));
    return insertedIt->second.valid ? &insertedIt->second.asset : nullptr;
}

RhiTextureHandle WorldRenderer::GetOrUploadTextureFromFile(
    LightRhiTarget& target,
    const std::filesystem::path& fullPath) {
    const std::string key = MakeTargetCachePrefix(target) + fullPath.generic_string();
    const auto it = textureHandleCache_.find(key);
    if (it != textureHandleCache_.end()) {
        if (it->second == kInvalidRhiTexture || target.HasTexture(it->second)) {
            return it->second;
        }
    }
    TextureImageData img;
    RhiTextureHandle h = kInvalidRhiTexture;
    if (TextureLoader::LoadFromFile(fullPath, img, nullptr) && img.Valid()) {
        h = target.UploadTexture2D(img.width, img.height, img.rgba.data(), true, true);
    }
    textureHandleCache_[key] = h;
    return h;
}

RhiTextureHandle WorldRenderer::GetOrUploadTextureImage(
    LightRhiTarget& target,
    const std::string& cacheKey,
    const TextureImageData& img) {
    if (!img.Valid()) return kInvalidRhiTexture;
    const std::string key = MakeTargetCachePrefix(target) + cacheKey;
    const auto it = textureHandleCache_.find(key);
    if (it != textureHandleCache_.end()) {
        if (it->second == kInvalidRhiTexture || target.HasTexture(it->second)) {
            return it->second;
        }
    }
    const RhiTextureHandle h = target.UploadTexture2D(img.width, img.height, img.rgba.data(), true, true);
    textureHandleCache_[key] = h;
    return h;
}

std::string WorldRenderer::GetOrCompileMaterialShader(
    LightRhiTarget& target,
    const std::filesystem::path& fullPath) {
    const std::string key = MakeTargetCachePrefix(target) + fullPath.generic_string();
    const auto it = shaderKeyCache_.find(key);
    if (it != shaderKeyCache_.end()) {
        return it->second;
    }
    std::string compiledKey;
    std::ifstream in(fullPath, std::ios::binary);
    if (in.is_open()) {
        std::ostringstream ss;
        ss << in.rdbuf();
        const std::string src = ss.str();
        const std::string shaderId = fullPath.generic_string();
        if (target.CompileCustomMaterialShader(shaderId, src, nullptr)) {
            compiledKey = shaderId;
        }
    }
    shaderKeyCache_[key] = compiledKey;
    return compiledKey;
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

    target.SetShadingMode(options.shadingMode);
    target.SetElapsedTime(options.elapsedTimeSec);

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

    // Extract active WorldEnvironment, DirectionalLight3D, PointLight3D (up to 8), SpotLight3D (up to 4)
    RhiEnvironmentSettings envSettings{};
    envSettings.useProceduralSky = false;
    envSettings.enableTonemapping = true;
    bool hasWorldEnv = false;

    RhiDirectionalLight sun{};
    bool hasDirLight = false;
    std::vector<RhiPointLight> pointLights;
    std::vector<RhiSpotLight> spotLights;

    for (std::size_t i = 0; i < entities.size(); ++i) {
        if (!isActiveHierarchy(i)) continue;
        const EntityRecord& e = entities[i].resolved;

        if (!hasWorldEnv && e.worldEnvironment.has_value()) {
            const auto& we = *e.worldEnvironment;
            envSettings.skyTop[0] = we.skyTop.r;
            envSettings.skyTop[1] = we.skyTop.g;
            envSettings.skyTop[2] = we.skyTop.b;
            envSettings.skyHorizon[0] = we.skyHorizon.r;
            envSettings.skyHorizon[1] = we.skyHorizon.g;
            envSettings.skyHorizon[2] = we.skyHorizon.b;
            envSettings.groundColor[0] = we.groundColor.r;
            envSettings.groundColor[1] = we.groundColor.g;
            envSettings.groundColor[2] = we.groundColor.b;
            envSettings.fogColor[0] = we.fogColor.r;
            envSettings.fogColor[1] = we.fogColor.g;
            envSettings.fogColor[2] = we.fogColor.b;
            envSettings.fogDensity = we.fogDensity;
            envSettings.exposure = we.exposure;
            envSettings.enableTonemapping = true;
            envSettings.useProceduralSky = true;
            hasWorldEnv = true;
        }
        if (!hasDirLight && e.dirLight3D.has_value()) {
            const FloatMat4 wm = worldMatrixOf(i);
            const Float4 fwd = wm.TransformVec4(0.0f, -0.7f, -0.7f, 0.0f);
            sun.dirX = fwd.x;
            sun.dirY = fwd.y;
            sun.dirZ = fwd.z;
            sun.colorR = e.dirLight3D->color.r;
            sun.colorG = e.dirLight3D->color.g;
            sun.colorB = e.dirLight3D->color.b;
            sun.intensity = e.dirLight3D->intensity;
            sun.castShadows = e.dirLight3D->castShadows;
            hasDirLight = true;
        }
        if (e.pointLight3D.has_value() && pointLights.size() < kMaxRhiPointLights) {
            const FloatMat4 wm = worldMatrixOf(i);
            const Float4 wp = wm.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
            RhiPointLight pl{};
            pl.posX = wp.x; pl.posY = wp.y; pl.posZ = wp.z;
            pl.colorR = e.pointLight3D->color.r;
            pl.colorG = e.pointLight3D->color.g;
            pl.colorB = e.pointLight3D->color.b;
            pl.intensity = e.pointLight3D->intensity;
            pl.range = e.pointLight3D->range;
            pl.castShadows = e.pointLight3D->castShadows;
            pointLights.push_back(pl);
        }
        if (e.spotLight3D.has_value() && spotLights.size() < kMaxRhiSpotLights) {
            const FloatMat4 wm = worldMatrixOf(i);
            const Float4 wp = wm.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
            const Float4 dir = wm.TransformVec4(0.0f, -1.0f, 0.0f, 0.0f);
            const FloatVec3 nd = NormalizeVec3(dir.x, dir.y, dir.z, {0.0f, -1.0f, 0.0f});
            RhiSpotLight sl{};
            sl.posX = wp.x; sl.posY = wp.y; sl.posZ = wp.z;
            sl.dirX = nd.x; sl.dirY = nd.y; sl.dirZ = nd.z;
            sl.colorR = e.spotLight3D->color.r;
            sl.colorG = e.spotLight3D->color.g;
            sl.colorB = e.spotLight3D->color.b;
            sl.intensity = e.spotLight3D->intensity;
            sl.range = e.spotLight3D->range;
            sl.innerConeDeg = e.spotLight3D->innerConeDeg;
            sl.outerConeDeg = e.spotLight3D->outerConeDeg;
            spotLights.push_back(sl);
        }
    }

    target.SetEnvironment(envSettings);
    target.SetPointLights(pointLights.data(), pointLights.size());
    target.SetSpotLights(spotLights.data(), spotLights.size());

    // Helper to iterate a mesh entity's sub-draws (including glTF multi-node hierarchy!)
    auto forEachMeshSubDraw = [&](std::size_t entIdx, const FloatMat4& entityWorldMat, auto&& fn) {
        const EntityRecord& e = entities[entIdx].resolved;
        if (e.mesh3D->primitive == MeshPrimitiveKind::Sphere) {
            fn(&sphereMesh_, entityWorldMat, nullptr, std::string{});
        } else if (e.mesh3D->primitive == MeshPrimitiveKind::Plane) {
            fn(&planeMesh_, entityWorldMat, nullptr, std::string{});
        } else if (e.mesh3D->primitive == MeshPrimitiveKind::ExternalGltf && !e.mesh3D->meshPath.empty()) {
            const std::filesystem::path fullPath = ResolveAssetPath(options.assetRootDir, e.mesh3D->meshPath);
            if (const GltfSceneAsset* gltf = GetOrLoadGltf(fullPath); gltf && !gltf->meshes.empty()) {
                const std::string gltfKey = fullPath.generic_string();
                bool drewNode = false;
                for (std::size_t ni = 0; ni < gltf->nodes.size(); ++ni) {
                    const int mi = gltf->nodes[ni].meshIndex;
                    if (mi < 0 || static_cast<std::size_t>(mi) >= gltf->meshes.size()) continue;
                    const FloatMat4 nodeWorld = entityWorldMat.Multiply(gltf->ComputeNodeWorldMatrix(ni));
                    fn(&gltf->meshes[static_cast<std::size_t>(mi)], nodeWorld, gltf, gltfKey);
                    drewNode = true;
                }
                if (!drewNode) {
                    for (const auto& gm : gltf->meshes) {
                        fn(&gm, entityWorldMat, gltf, gltfKey);
                    }
                }
                return;
            }
            fn(&cubeMesh_, entityWorldMat, nullptr, std::string{});
        } else {
            fn(&cubeMesh_, entityWorldMat, nullptr, std::string{});
        }
    };

    // 0. Directional Shadow Map Pass (before main color pass)
    if (options.enableShadows && sun.castShadows &&
        camera.projection == CameraProjectionKind::Perspective3D &&
        options.shadingMode == RhiShadingMode::Lit) {
        target.BeginShadowPass(sun, camera.target.x, camera.target.y, camera.target.z);
        for (std::size_t i = 0; i < entities.size(); ++i) {
            const EntityRecord& e = entities[i].resolved;
            if (!e.mesh3D.has_value() || !isActiveHierarchy(i) || e.mesh3D->unlit) continue;
            const FloatMat4 worldMat = worldMatrixOf(i);
            forEachMeshSubDraw(i, worldMat, [&](const MeshData* meshPtr, const FloatMat4& drawMat, const GltfSceneAsset*, const std::string&) {
                if (meshPtr && !meshPtr->vertices.empty() && !meshPtr->indices.empty()) {
                    target.DrawShadowCaster(
                        meshPtr->vertices.data(), meshPtr->vertices.size(),
                        meshPtr->indices.data(), meshPtr->indices.size(),
                        drawMat);
                }
            });
        }
        target.EndShadowPass();
    }

    if (camera.projection == CameraProjectionKind::Orthographic2D) {
        target.BeginFrame(0.06f, 0.09f, 0.16f, 0.09f, 0.14f, 0.23f);
    } else {
        target.BeginFrame(0.08f, 0.12f, 0.21f, 0.15f, 0.20f, 0.28f);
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

    // 1. 3D Meshes (Primitives, glTF Multi-Node + Textures, and .amat Materials)
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const EntityRecord& e = entities[i].resolved;
        if (!e.mesh3D.has_value() || !isActiveHierarchy(i)) continue;

        const FloatMat4 worldMat = worldMatrixOf(i);
        const std::uint64_t pickId = entities[i].documentEntityId != 0 ? entities[i].documentEntityId : e.id;

        RhiMaterial baseMat{};
        baseMat.baseColor[0] = e.mesh3D->albedo.r;
        baseMat.baseColor[1] = e.mesh3D->albedo.g;
        baseMat.baseColor[2] = e.mesh3D->albedo.b;
        baseMat.baseColor[3] = e.mesh3D->albedo.a;
        baseMat.metallic = e.mesh3D->metallic;
        baseMat.roughness = e.mesh3D->roughness;
        baseMat.unlit = e.mesh3D->unlit;

        bool hasCustomAmat = false;
        if (!e.mesh3D->materialPath.empty()) {
            const std::filesystem::path matFullPath = ResolveAssetPath(options.assetRootDir, e.mesh3D->materialPath);
            if (const MaterialAsset* amat = GetOrLoadMaterial(matFullPath)) {
                hasCustomAmat = true;
                baseMat.baseColor[0] = amat->albedo.r;
                baseMat.baseColor[1] = amat->albedo.g;
                baseMat.baseColor[2] = amat->albedo.b;
                baseMat.baseColor[3] = amat->albedo.a;
                baseMat.metallic = amat->metallic;
                baseMat.roughness = amat->roughness;
                baseMat.emissiveColor[0] = amat->emissive.r;
                baseMat.emissiveColor[1] = amat->emissive.g;
                baseMat.emissiveColor[2] = amat->emissive.b;
                baseMat.doubleSided = amat->doubleSided;
                baseMat.alphaBlend = amat->alphaBlend;
                baseMat.unlit = amat->unlit;
                if (!amat->baseColorTexPath.empty()) {
                    baseMat.baseColorTex = GetOrUploadTextureFromFile(target, ResolveAssetPath(options.assetRootDir, amat->baseColorTexPath));
                }
                if (!amat->normalTexPath.empty()) {
                    baseMat.normalTex = GetOrUploadTextureFromFile(target, ResolveAssetPath(options.assetRootDir, amat->normalTexPath));
                }
                if (!amat->metallicRoughnessTexPath.empty()) {
                    baseMat.metallicRoughnessTex = GetOrUploadTextureFromFile(target, ResolveAssetPath(options.assetRootDir, amat->metallicRoughnessTexPath));
                }
                if (!amat->emissiveTexPath.empty()) {
                    baseMat.emissiveTex = GetOrUploadTextureFromFile(target, ResolveAssetPath(options.assetRootDir, amat->emissiveTexPath));
                }
                if (!amat->customShaderGraphPath.empty()) {
                    baseMat.customShaderKey = GetOrCompileMaterialShader(target, ResolveAssetPath(options.assetRootDir, amat->customShaderGraphPath));
                }
            }
        }

        forEachMeshSubDraw(i, worldMat, [&](const MeshData* meshPtr, const FloatMat4& drawMat, const GltfSceneAsset* gltf, const std::string& gltfKey) {
            if (!meshPtr || meshPtr->vertices.empty() || meshPtr->indices.empty()) return;

            RhiMaterial drawMatState = baseMat;
            if (gltf && !hasCustomAmat) {
                drawMatState.baseColor[0] *= meshPtr->defaultMaterial.baseColor[0];
                drawMatState.baseColor[1] *= meshPtr->defaultMaterial.baseColor[1];
                drawMatState.baseColor[2] *= meshPtr->defaultMaterial.baseColor[2];
                drawMatState.baseColor[3] *= meshPtr->defaultMaterial.baseColor[3];
                drawMatState.emissiveColor[0] = meshPtr->defaultMaterial.emissiveColor[0];
                drawMatState.emissiveColor[1] = meshPtr->defaultMaterial.emissiveColor[1];
                drawMatState.emissiveColor[2] = meshPtr->defaultMaterial.emissiveColor[2];
                drawMatState.doubleSided = meshPtr->defaultMaterial.doubleSided;
                drawMatState.alphaBlend = meshPtr->defaultMaterial.alphaBlend;

                auto bindGltfTex = [&](int texIdx) -> RhiTextureHandle {
                    const GltfTextureImage* gImg = gltf->ResolveTextureImage(texIdx);
                    if (!gImg || !gImg->image.Valid()) return kInvalidRhiTexture;
                    const int imgIdx = gltf->textures[static_cast<std::size_t>(texIdx)].sourceImageIndex;
                    return GetOrUploadTextureImage(target, gltfKey + "#img" + std::to_string(imgIdx), gImg->image);
                };
                drawMatState.baseColorTex = bindGltfTex(meshPtr->baseColorTextureIndex);
                drawMatState.normalTex = bindGltfTex(meshPtr->normalTextureIndex);
                drawMatState.metallicRoughnessTex = bindGltfTex(meshPtr->metallicRoughnessTextureIndex);
                drawMatState.emissiveTex = bindGltfTex(meshPtr->emissiveTextureIndex);
            }

            target.DrawIndexedTriangles(
                meshPtr->vertices.data(), meshPtr->vertices.size(),
                meshPtr->indices.data(), meshPtr->indices.size(),
                drawMat, viewProj, drawMatState, sun,
                camera.position.x, camera.position.y, camera.position.z,
                pickId);
        });
    }

    // 2. 2D Tilemaps & Z-Sorted Sprites (with Texture2D support)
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
        if (!sp.texturePath.empty()) {
            spMat.baseColorTex = GetOrUploadTextureFromFile(target, ResolveAssetPath(options.assetRootDir, sp.texturePath));
            if (spMat.baseColorTex != kInvalidRhiTexture) {
                spMat.alphaBlend = true;
            }
        }

        target.DrawIndexedTriangles(
            spriteQuadMesh_.vertices.data(), spriteQuadMesh_.vertices.size(),
            spriteQuadMesh_.indices.data(), spriteQuadMesh_.indices.size(),
            worldMat, viewProj, spMat, sun,
            camera.position.x, camera.position.y, camera.position.z,
            pickId);
    }

    // 3. Editor Debug Gizmos (Colliders, Camera Frustums, Lights)
    const bool draw2DColliders = options.drawColliderGizmos || options.draw2DColliderGizmos;
    if (draw2DColliders || options.drawCameraGizmos || options.drawLightGizmos) {
        for (std::size_t i = 0; i < entities.size(); ++i) {
            if (!isActiveHierarchy(i)) continue;
            const EntityRecord& e = entities[i].resolved;
            const FloatMat4 wm = worldMatrixOf(i);

            if (draw2DColliders && e.collider2D.has_value()) {
                const auto& c = *e.collider2D;
                const float r = c.isTrigger ? 0.18f : 0.22f;
                const float g = c.isTrigger ? 0.85f : 0.94f;
                const float b = c.isTrigger ? 0.96f : 0.42f;
                const FloatVec3 pts[4] = {
                    {c.offset.x - c.halfExtents.x, c.offset.y - c.halfExtents.y, 0.02f},
                    {c.offset.x + c.halfExtents.x, c.offset.y - c.halfExtents.y, 0.02f},
                    {c.offset.x + c.halfExtents.x, c.offset.y + c.halfExtents.y, 0.02f},
                    {c.offset.x - c.halfExtents.x, c.offset.y + c.halfExtents.y, 0.02f}};
                Float4 wpts[4];
                for (int k = 0; k < 4; ++k) {
                    wpts[k] = wm.TransformVec4(pts[k].x, pts[k].y, pts[k].z, 1.0f);
                }
                for (int k = 0; k < 4; ++k) {
                    const int nk = (k + 1) % 4;
                    target.DrawLine3D(wpts[k].x, wpts[k].y, wpts[k].z, wpts[nk].x, wpts[nk].y, wpts[nk].z, viewProj, r, g, b, 0.95f, false);
                }
            }

            if (options.drawColliderGizmos && e.collider3D.has_value()) {
                const auto& c = *e.collider3D;
                const float r = c.isTrigger ? 0.18f : 0.22f;
                const float g = c.isTrigger ? 0.85f : 0.94f;
                const float b = c.isTrigger ? 0.96f : 0.42f;
                DrawWireBox(target, wm, viewProj, c.offset, c.halfExtents, r, g, b, 0.90f, true);
            }

            if (options.drawCameraGizmos && e.camera.has_value()) {
                const auto& camC = *e.camera;
                const float nearD = std::clamp(camC.nearPlane, 0.2f, 1.0f);
                const float farD = std::clamp(camC.farPlane, 2.0f, 6.0f);
                float nearH = 0.25f, farH = 1.5f;
                if (camC.projection == CameraProjectionKind::Orthographic2D) {
                    nearH = farH = std::clamp(camC.orthoHalfHeight * 0.25f, 0.3f, 2.5f);
                } else {
                    const float tanHalf = std::tan(std::clamp(camC.fovDegrees, 15.0f, 130.0f) * 0.5f * kDegToRad);
                    nearH = nearD * tanHalf;
                    farH = farD * tanHalf;
                }
                const float nearW = nearH * 1.5f;
                const float farW = farH * 1.5f;
                const FloatVec3 fPts[8] = {
                    {-nearW, -nearH, -nearD}, {nearW, -nearH, -nearD}, {nearW, nearH, -nearD}, {-nearW, nearH, -nearD},
                    {-farW, -farH, -farD}, {farW, -farH, -farD}, {farW, farH, -farD}, {-farW, farH, -farD}};
                Float4 wf[8];
                for (int k = 0; k < 8; ++k) wf[k] = wm.TransformVec4(fPts[k].x, fPts[k].y, fPts[k].z, 1.0f);
                static constexpr int fEdges[12][2] = {
                    {0,1},{1,2},{2,3},{3,0},
                    {4,5},{5,6},{6,7},{7,4},
                    {0,4},{1,5},{2,6},{3,7}};
                for (const auto& ed : fEdges) {
                    target.DrawLine3D(
                        wf[ed[0]].x, wf[ed[0]].y, wf[ed[0]].z,
                        wf[ed[1]].x, wf[ed[1]].y, wf[ed[1]].z,
                        viewProj, 0.72f, 0.90f, 1.0f, 0.90f, true);
                }
                // Up-arrow triangle above near top edge
                const Float4 upTip = wm.TransformVec4(0.0f, nearH * 1.55f, -nearD, 1.0f);
                target.DrawLine3D(wf[2].x, wf[2].y, wf[2].z, upTip.x, upTip.y, upTip.z, viewProj, 0.72f, 0.90f, 1.0f, 0.95f, true);
                target.DrawLine3D(wf[3].x, wf[3].y, wf[3].z, upTip.x, upTip.y, upTip.z, viewProj, 0.72f, 0.90f, 1.0f, 0.95f, true);
            }

            if (options.drawLightGizmos) {
                const Float4 origin = wm.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
                const FloatVec3 oPos{origin.x, origin.y, origin.z};
                if (e.dirLight3D.has_value()) {
                    const Float4 fwd = wm.TransformVec4(0.0f, -0.7f, -0.7f, 0.0f);
                    const FloatVec3 d = NormalizeVec3(fwd.x, fwd.y, fwd.z, {0.0f, -0.7f, -0.7f});
                    const float cr = e.dirLight3D->color.r, cg = e.dirLight3D->color.g, cb = e.dirLight3D->color.b;
                    DrawCircle3D(target, viewProj, oPos, {1, 0, 0}, {0, 0, 1}, 0.35f, 12, cr, cg, cb, 0.95f, true);
                    for (int r = 0; r < 4; ++r) {
                        const float ang = kTwoPi * static_cast<float>(r) * 0.25f;
                        const float ox = std::cos(ang) * 0.28f;
                        const float oz = std::sin(ang) * 0.28f;
                        target.DrawLine3D(
                            oPos.x + ox, oPos.y, oPos.z + oz,
                            oPos.x + ox + d.x * 1.8f, oPos.y + d.y * 1.8f, oPos.z + oz + d.z * 1.8f,
                            viewProj, cr, cg, cb, 0.90f, true);
                    }
                }
                if (e.pointLight3D.has_value()) {
                    const float cr = e.pointLight3D->color.r, cg = e.pointLight3D->color.g, cb = e.pointLight3D->color.b;
                    const float rad = std::clamp(e.pointLight3D->range * 0.35f, 0.4f, 4.0f);
                    DrawCircle3D(target, viewProj, oPos, {1, 0, 0}, {0, 1, 0}, rad, 16, cr, cg, cb, 0.85f, true);
                    DrawCircle3D(target, viewProj, oPos, {1, 0, 0}, {0, 0, 1}, rad, 16, cr, cg, cb, 0.85f, true);
                    DrawCircle3D(target, viewProj, oPos, {0, 1, 0}, {0, 0, 1}, rad, 16, cr, cg, cb, 0.85f, true);
                }
                if (e.spotLight3D.has_value()) {
                    const float cr = e.spotLight3D->color.r, cg = e.spotLight3D->color.g, cb = e.spotLight3D->color.b;
                    const Float4 dir = wm.TransformVec4(0.0f, -1.0f, 0.0f, 0.0f);
                    const FloatVec3 d = NormalizeVec3(dir.x, dir.y, dir.z, {0.0f, -1.0f, 0.0f});
                    FloatVec3 refUp = std::fabs(d.y) > 0.92f ? FloatVec3{1.0f, 0.0f, 0.0f} : FloatVec3{0.0f, 1.0f, 0.0f};
                    const FloatVec3 u = NormalizeVec3(
                        refUp.y * d.z - refUp.z * d.y,
                        refUp.z * d.x - refUp.x * d.z,
                        refUp.x * d.y - refUp.y * d.x,
                        {1.0f, 0.0f, 0.0f});
                    const FloatVec3 v = NormalizeVec3(
                        d.y * u.z - d.z * u.y,
                        d.z * u.x - d.x * u.z,
                        d.x * u.y - d.y * u.x,
                        {0.0f, 0.0f, 1.0f});
                    const float len = std::clamp(e.spotLight3D->range * 0.45f, 0.8f, 6.0f);
                    const float coneR = len * std::tan(std::clamp(e.spotLight3D->outerConeDeg, 2.0f, 80.0f) * kDegToRad);
                    const FloatVec3 baseCenter{oPos.x + d.x * len, oPos.y + d.y * len, oPos.z + d.z * len};
                    DrawCircle3D(target, viewProj, baseCenter, u, v, coneR, 16, cr, cg, cb, 0.90f, true);
                    for (int k = 0; k < 4; ++k) {
                        const float ang = kTwoPi * static_cast<float>(k) * 0.25f;
                        const float cx = baseCenter.x + (u.x * std::cos(ang) + v.x * std::sin(ang)) * coneR;
                        const float cy = baseCenter.y + (u.y * std::cos(ang) + v.y * std::sin(ang)) * coneR;
                        const float cz = baseCenter.z + (u.z * std::cos(ang) + v.z * std::sin(ang)) * coneR;
                        target.DrawLine3D(oPos.x, oPos.y, oPos.z, cx, cy, cz, viewProj, cr, cg, cb, 0.90f, true);
                    }
                }
            }
        }
    }

    // 4. Multi-Selection Outlines + World/Local Transform Gizmos + Plane/Center/2D Corner Handles
    if (options.drawSelectionOutline) {
        std::set<std::uint64_t> selectedSet;
        if (options.selectedEntityId != 0) selectedSet.insert(options.selectedEntityId);
        for (std::uint64_t sid : options.selectedEntityIds) {
            if (sid != 0) selectedSet.insert(sid);
        }
        const std::uint64_t primarySelectedId = options.selectedEntityId != 0
            ? options.selectedEntityId
            : (options.selectedEntityIds.empty() ? 0u : options.selectedEntityIds.front());

        if (!selectedSet.empty()) {
            bool drewPrimaryGizmo = false;
            std::set<std::uint64_t> outlinedDocs;
            for (std::size_t i = 0; i < entities.size(); ++i) {
                const std::uint64_t docId = entities[i].documentEntityId != 0
                    ? entities[i].documentEntityId
                    : entities[i].resolved.id;
                if (selectedSet.count(docId) == 0u) continue;
                if (outlinedDocs.count(docId) > 0u) continue;
                outlinedDocs.insert(docId);

                const FloatMat4 wm = worldMatrixOf(i);
                const bool isPrimary = (docId == primarySelectedId);

                // Selection bounding box (bright amber for primary, soft gold for secondary)
                DrawWireBox(
                    target, wm, viewProj,
                    {0.0f, 0.0f, 0.0f}, {0.54f, 0.54f, 0.54f},
                    1.0f, isPrimary ? 0.72f : 0.84f, isPrimary ? 0.16f : 0.42f, 0.95f, false);

                if (!isPrimary || drewPrimaryGizmo) continue;
                drewPrimaryGizmo = true;

                const Float4 origin = wm.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
                const FloatVec3 originPos{origin.x, origin.y, origin.z};
                const float gizmoLen = ComputeGizmoWorldLength(originPos, camera);
                const bool is2D = (camera.projection == CameraProjectionKind::Orthographic2D);

                FloatVec3 bx{}, by{}, bz{};
                ExtractOrthonormalBasis(options.gizmoLocalSpace ? &wm : nullptr, bx, by, bz);

                auto axisColor = [&](GizmoAxis ax, float& r, float& g, float& b) {
                    if (options.activeGizmoAxis == ax || options.hoveredGizmoAxis == ax) {
                        r = 1.0f; g = 0.92f; b = 0.22f;
                        return;
                    }
                    if (ax == GizmoAxis::X || ax == GizmoAxis::YZ) { r = 0.96f; g = 0.26f; b = 0.28f; }
                    else if (ax == GizmoAxis::Y || ax == GizmoAxis::XZ) { r = 0.24f; g = 0.88f; b = 0.42f; }
                    else if (ax == GizmoAxis::Z || ax == GizmoAxis::XY) { r = 0.24f; g = 0.58f; b = 0.98f; }
                    else { r = 0.92f; g = 0.94f; b = 0.98f; }
                };

                if (options.gizmoMode == TransformGizmoMode::Rotate) {
                    constexpr int kRingSegs = 20;
                    const float ringRadius = gizmoLen * 0.85f;
                    auto drawRing = [&](GizmoAxis ax, const FloatVec3& u, const FloatVec3& v) {
                        float cr = 1.0f, cg = 1.0f, cb = 1.0f;
                        axisColor(ax, cr, cg, cb);
                        DrawCircle3D(target, viewProj, originPos, u, v, ringRadius, kRingSegs, cr, cg, cb, 1.0f, false);
                    };
                    if (!is2D) {
                        drawRing(GizmoAxis::X, by, bz);
                        drawRing(GizmoAxis::Y, bx, bz);
                    }
                    drawRing(GizmoAxis::Z, bx, by);
                } else {
                    const float tipSize = gizmoLen * 0.14f;
                    auto drawAxisHandle = [&](GizmoAxis ax, const FloatVec3& dir, const FloatVec3& p1, const FloatVec3& p2) {
                        float cr = 1.0f, cg = 1.0f, cb = 1.0f;
                        axisColor(ax, cr, cg, cb);
                        const float tx = origin.x + dir.x * gizmoLen;
                        const float ty = origin.y + dir.y * gizmoLen;
                        const float tz = origin.z + dir.z * gizmoLen;
                        target.DrawLine3D(origin.x, origin.y, origin.z, tx, ty, tz, viewProj, cr, cg, cb, 1.0f, false);
                        if (options.gizmoMode == TransformGizmoMode::Translate) {
                            const float bLen = tipSize * 1.4f;
                            const float bx0 = tx - dir.x * bLen;
                            const float by0 = ty - dir.y * bLen;
                            const float bz0 = tz - dir.z * bLen;
                            const float w = tipSize * 0.7f;
                            target.DrawLine3D(tx, ty, tz, bx0 + p1.x * w, by0 + p1.y * w, bz0 + p1.z * w, viewProj, cr, cg, cb, 1.0f, false);
                            target.DrawLine3D(tx, ty, tz, bx0 - p1.x * w, by0 - p1.y * w, bz0 - p1.z * w, viewProj, cr, cg, cb, 1.0f, false);
                            target.DrawLine3D(tx, ty, tz, bx0 + p2.x * w, by0 + p2.y * w, bz0 + p2.z * w, viewProj, cr, cg, cb, 1.0f, false);
                            target.DrawLine3D(tx, ty, tz, bx0 - p2.x * w, by0 - p2.y * w, bz0 - p2.z * w, viewProj, cr, cg, cb, 1.0f, false);
                        } else {
                            target.DrawLine3D(tx - p1.x * tipSize, ty - p1.y * tipSize, tz - p1.z * tipSize,
                                              tx + p1.x * tipSize, ty + p1.y * tipSize, tz + p1.z * tipSize, viewProj, cr, cg, cb, 1.0f, false);
                            target.DrawLine3D(tx - p2.x * tipSize, ty - p2.y * tipSize, tz - p2.z * tipSize,
                                              tx + p2.x * tipSize, ty + p2.y * tipSize, tz + p2.z * tipSize, viewProj, cr, cg, cb, 1.0f, false);
                        }
                    };
                    drawAxisHandle(GizmoAxis::X, bx, by, bz);
                    drawAxisHandle(GizmoAxis::Y, by, bx, bz);
                    if (!is2D) {
                        drawAxisHandle(GizmoAxis::Z, bz, bx, by);
                    }

                    // Plane handles (XY, XZ, YZ)
                    const float pMin = gizmoLen * 0.24f;
                    const float pMax = gizmoLen * 0.44f;
                    auto drawPlaneHandle = [&](GizmoAxis pax, const FloatVec3& u, const FloatVec3& v) {
                        float cr = 1.0f, cg = 1.0f, cb = 1.0f;
                        axisColor(pax, cr, cg, cb);
                        auto pt = [&](float a, float b) -> FloatVec3 {
                            return {origin.x + u.x * a + v.x * b, origin.y + u.y * a + v.y * b, origin.z + u.z * a + v.z * b};
                        };
                        const FloatVec3 q0 = pt(pMin, pMin);
                        const FloatVec3 q1 = pt(pMax, pMin);
                        const FloatVec3 q2 = pt(pMax, pMax);
                        const FloatVec3 q3 = pt(pMin, pMax);
                        target.DrawLine3D(q0.x, q0.y, q0.z, q1.x, q1.y, q1.z, viewProj, cr, cg, cb, 0.92f, false);
                        target.DrawLine3D(q1.x, q1.y, q1.z, q2.x, q2.y, q2.z, viewProj, cr, cg, cb, 0.92f, false);
                        target.DrawLine3D(q2.x, q2.y, q2.z, q3.x, q3.y, q3.z, viewProj, cr, cg, cb, 0.92f, false);
                        target.DrawLine3D(q3.x, q3.y, q3.z, q0.x, q0.y, q0.z, viewProj, cr, cg, cb, 0.92f, false);
                    };
                    drawPlaneHandle(GizmoAxis::XY, bx, by);
                    if (!is2D) {
                        drawPlaneHandle(GizmoAxis::XZ, bx, bz);
                        drawPlaneHandle(GizmoAxis::YZ, by, bz);
                    }

                    // Uniform Center Scale / Pivot Handle
                    float cR = 0.95f, cG = 0.95f, cB = 0.98f;
                    axisColor(GizmoAxis::Center, cR, cG, cB);
                    const float cHalf = gizmoLen * 0.09f;
                    DrawCircle3D(target, viewProj, originPos, bx, by, cHalf, 8, cR, cG, cB, 0.95f, false);
                }

                // 2D Sprite Corner Handles when editing a SpriteRenderer2D in 2D mode
                if (is2D && entities[i].resolved.sprite2D.has_value()) {
                    const auto& sp = *entities[i].resolved.sprite2D;
                    const float hw = sp.size.x * 0.5f;
                    const float hh = sp.size.y * 0.5f;
                    const float cs = gizmoLen * 0.08f;
                    const std::pair<GizmoAxis, FloatVec2> corners[4] = {
                        {GizmoAxis::CornerTL, {-hw,  hh}},
                        {GizmoAxis::CornerTR, { hw,  hh}},
                        {GizmoAxis::CornerBL, {-hw, -hh}},
                        {GizmoAxis::CornerBR, { hw, -hh}},
                    };
                    for (const auto& [cAx, localC] : corners) {
                        const Float4 wc = wm.TransformVec4(localC.x, localC.y, 0.05f, 1.0f);
                        const bool hi = (options.activeGizmoAxis == cAx || options.hoveredGizmoAxis == cAx);
                        const float cr = hi ? 1.0f : 0.95f;
                        const float cg = hi ? 0.92f : 0.95f;
                        const float cb = hi ? 0.22f : 1.0f;
                        target.DrawLine3D(wc.x - cs, wc.y - cs, wc.z, wc.x + cs, wc.y - cs, wc.z, viewProj, cr, cg, cb, 1.0f, false);
                        target.DrawLine3D(wc.x + cs, wc.y - cs, wc.z, wc.x + cs, wc.y + cs, wc.z, viewProj, cr, cg, cb, 1.0f, false);
                        target.DrawLine3D(wc.x + cs, wc.y + cs, wc.z, wc.x - cs, wc.y + cs, wc.z, viewProj, cr, cg, cb, 1.0f, false);
                        target.DrawLine3D(wc.x - cs, wc.y + cs, wc.z, wc.x - cs, wc.y - cs, wc.z, viewProj, cr, cg, cb, 1.0f, false);
                    }
                }
            }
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
    float hitRadiusPx,
    const FloatMat4* localBasisMatrix,
    bool includePlaneAndCenterHandles) const noexcept {
    if (viewportWidth == 0 || viewportHeight == 0) {
        return GizmoAxis::None;
    }
    const float mx = std::clamp(normX, 0.0f, 1.0f) * static_cast<float>(viewportWidth);
    const float my = std::clamp(normY, 0.0f, 1.0f) * static_cast<float>(viewportHeight);
    const float gizmoLen = ComputeGizmoWorldLength(entityWorldPos, camera);
    const bool is2D = (camera.projection == CameraProjectionKind::Orthographic2D);

    FloatVec3 bx{}, by{}, bz{};
    ExtractOrthonormalBasis(localBasisMatrix, bx, by, bz);

    auto distPointToSeg = [](float px, float py, float ax, float ay, float bx0, float by0) noexcept -> float {
        const float vx = bx0 - ax;
        const float vy = by0 - ay;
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
        constexpr int kRingSegs = 20;
        const float ringRadius = gizmoLen * 0.85f;
        auto testRing = [&](GizmoAxis ax, const FloatVec3& u, const FloatVec3& v) {
            for (int s = 0; s < kRingSegs; ++s) {
                const float a0 = kTwoPi * static_cast<float>(s) / static_cast<float>(kRingSegs);
                const float a1 = kTwoPi * static_cast<float>(s + 1) / static_cast<float>(kRingSegs);
                const float c0 = std::cos(a0) * ringRadius, s0 = std::sin(a0) * ringRadius;
                const float c1 = std::cos(a1) * ringRadius, s1 = std::sin(a1) * ringRadius;
                const FloatVec3 p0{
                    entityWorldPos.x + u.x * c0 + v.x * s0,
                    entityWorldPos.y + u.y * c0 + v.y * s0,
                    entityWorldPos.z + u.z * c0 + v.z * s0};
                const FloatVec3 p1{
                    entityWorldPos.x + u.x * c1 + v.x * s1,
                    entityWorldPos.y + u.y * c1 + v.y * s1,
                    entityWorldPos.z + u.z * c1 + v.z * s1};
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
            testRing(GizmoAxis::X, by, bz);
            testRing(GizmoAxis::Y, bx, bz);
        }
        testRing(GizmoAxis::Z, bx, by);
        return bestAxis;
    }

    float ox = 0.0f, oy = 0.0f;
    if (!ProjectWorldToScreen(entityWorldPos, camera, viewportWidth, viewportHeight, ox, oy)) {
        return GizmoAxis::None;
    }

    // 1. Center handle check (right at the origin)
    if (includePlaneAndCenterHandles) {
        const float centerDx = mx - ox;
        const float centerDy = my - oy;
        const float centerDist = std::sqrt(centerDx * centerDx + centerDy * centerDy);
        const float centerRadius = std::min(hitRadiusPx * 0.55f, 8.0f);
        if (centerDist <= centerRadius) {
            return GizmoAxis::Center;
        }
    }

    // 2. Primary X / Y / Z axis shafts (direct hits take priority over overlapping plane quads)
    auto testAxis = [&](GizmoAxis ax, const FloatVec3& dir) {
        const FloatVec3 start{
            entityWorldPos.x + dir.x * (gizmoLen * 0.14f),
            entityWorldPos.y + dir.y * (gizmoLen * 0.14f),
            entityWorldPos.z + dir.z * (gizmoLen * 0.14f)};
        const FloatVec3 tip{
            entityWorldPos.x + dir.x * gizmoLen,
            entityWorldPos.y + dir.y * gizmoLen,
            entityWorldPos.z + dir.z * gizmoLen};
        float sx = 0.0f, sy = 0.0f, tx = 0.0f, ty = 0.0f;
        if (!ProjectWorldToScreen(start, camera, viewportWidth, viewportHeight, sx, sy) ||
            !ProjectWorldToScreen(tip, camera, viewportWidth, viewportHeight, tx, ty)) {
            return;
        }
        const float d = distPointToSeg(mx, my, sx, sy, tx, ty);
        if (d <= bestDist) {
            bestDist = d;
            bestAxis = ax;
        }
    };
    testAxis(GizmoAxis::X, bx);
    testAxis(GizmoAxis::Y, by);
    if (!is2D) {
        testAxis(GizmoAxis::Z, bz);
    }
    const float directAxisThreshold = std::min(hitRadiusPx * 0.55f, 8.0f);
    if (bestAxis != GizmoAxis::None && bestDist <= directAxisThreshold) {
        return bestAxis;
    }

    // 3. Plane handles (XY, XZ, YZ) inside [0.24 .. 0.44] quad
    if (includePlaneAndCenterHandles) {
        const float pMin = gizmoLen * 0.24f;
        const float pMax = gizmoLen * 0.44f;
        auto testPlane = [&](GizmoAxis pax, const FloatVec3& u, const FloatVec3& v) -> bool {
            auto pt = [&](float a, float b) -> FloatVec3 {
                return {entityWorldPos.x + u.x * a + v.x * b,
                        entityWorldPos.y + u.y * a + v.y * b,
                        entityWorldPos.z + u.z * a + v.z * b};
            };
            float x0, y0, x1, y1, x2, y2, x3, y3;
            if (!ProjectWorldToScreen(pt(pMin, pMin), camera, viewportWidth, viewportHeight, x0, y0) ||
                !ProjectWorldToScreen(pt(pMax, pMin), camera, viewportWidth, viewportHeight, x1, y1) ||
                !ProjectWorldToScreen(pt(pMax, pMax), camera, viewportWidth, viewportHeight, x2, y2) ||
                !ProjectWorldToScreen(pt(pMin, pMax), camera, viewportWidth, viewportHeight, x3, y3)) {
                return false;
            }
            const float area2 = std::fabs((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0));
            if (area2 < 8.0f) return false;
            if (PointInQuad2D(mx, my, x0, y0, x1, y1, x2, y2, x3, y3)) {
                bestAxis = pax;
                return true;
            }
            return false;
        };
        if (testPlane(GizmoAxis::XY, bx, by)) return bestAxis;
        if (!is2D) {
            if (testPlane(GizmoAxis::XZ, bx, bz)) return bestAxis;
            if (testPlane(GizmoAxis::YZ, by, bz)) return bestAxis;
        }
    }

    return bestAxis;
}

GizmoAxis WorldRenderer::HitTestSpriteCornerHandles(
    const FloatMat4& entityWorldMatrix,
    const FloatVec2& spriteSize,
    const ViewportCamera& camera,
    std::uint32_t viewportWidth,
    std::uint32_t viewportHeight,
    float normX,
    float normY,
    float hitRadiusPx) const noexcept {
    if (viewportWidth == 0 || viewportHeight == 0) return GizmoAxis::None;
    const float mx = std::clamp(normX, 0.0f, 1.0f) * static_cast<float>(viewportWidth);
    const float my = std::clamp(normY, 0.0f, 1.0f) * static_cast<float>(viewportHeight);
    const float hw = spriteSize.x * 0.5f;
    const float hh = spriteSize.y * 0.5f;

    const std::pair<GizmoAxis, FloatVec2> corners[4] = {
        {GizmoAxis::CornerTL, {-hw,  hh}},
        {GizmoAxis::CornerTR, { hw,  hh}},
        {GizmoAxis::CornerBL, {-hw, -hh}},
        {GizmoAxis::CornerBR, { hw, -hh}},
    };
    GizmoAxis best = GizmoAxis::None;
    float bestDist = hitRadiusPx;
    for (const auto& [ax, localPos] : corners) {
        const Float4 wp = entityWorldMatrix.TransformVec4(localPos.x, localPos.y, 0.0f, 1.0f);
        float sx = 0.0f, sy = 0.0f;
        if (ProjectWorldToScreen({wp.x, wp.y, wp.z}, camera, viewportWidth, viewportHeight, sx, sy)) {
            const float dx = mx - sx;
            const float dy = my - sy;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (dist <= bestDist) {
                bestDist = dist;
                best = ax;
            }
        }
    }
    return best;
}

OrientationCubeFace WorldRenderer::HitTestOrientationCube(
    const ViewportCamera& camera,
    std::uint32_t viewportWidth,
    std::uint32_t viewportHeight,
    float normX,
    float normY,
    float widgetSizePx,
    float marginPx) const noexcept {
    if (viewportWidth == 0 || viewportHeight == 0 || widgetSizePx <= 4.0f) {
        return OrientationCubeFace::None;
    }
    const float mx = std::clamp(normX, 0.0f, 1.0f) * static_cast<float>(viewportWidth);
    const float my = std::clamp(normY, 0.0f, 1.0f) * static_cast<float>(viewportHeight);

    const float left = static_cast<float>(viewportWidth) - marginPx - widgetSizePx;
    const float top = marginPx;
    if (mx < left || mx > left + widgetSizePx || my < top || my > top + widgetSizePx) {
        return OrientationCubeFace::None;
    }

    const float cx = left + widgetSizePx * 0.5f;
    const float cy = top + widgetSizePx * 0.5f;
    const float halfScale = widgetSizePx * 0.34f;
    const FloatMat4 view = camera.ViewMatrix();

    auto rotView = [&](const FloatVec3& v) noexcept -> FloatVec3 {
        return {
            view.m[0] * v.x + view.m[1] * v.y + view.m[2] * v.z,
            view.m[4] * v.x + view.m[5] * v.y + view.m[6] * v.z,
            view.m[8] * v.x + view.m[9] * v.y + view.m[10] * v.z};
    };

    struct CubeFaceSpec {
        OrientationCubeFace face;
        FloatVec3 normal;
        FloatVec3 u;
        FloatVec3 v;
    };
    static constexpr CubeFaceSpec kFaces[6] = {
        {OrientationCubeFace::PosX, { 1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
        {OrientationCubeFace::NegX, {-1, 0, 0}, {0, 0,  1}, {0, 1, 0}},
        {OrientationCubeFace::PosY, { 0, 1, 0}, {1, 0,  0}, {0, 0,-1}},
        {OrientationCubeFace::NegY, { 0,-1, 0}, {1, 0,  0}, {0, 0, 1}},
        {OrientationCubeFace::PosZ, { 0, 0, 1}, {1, 0,  0}, {0, 1, 0}},
        {OrientationCubeFace::NegZ, { 0, 0,-1}, {-1,0,  0}, {0, 1, 0}},
    };

    OrientationCubeFace bestFace = OrientationCubeFace::None;
    float bestDepth = -1e9f;

    for (const auto& f : kFaces) {
        const FloatVec3 vn = rotView(f.normal);
        if (vn.z <= 0.05f) continue; // Back-facing in camera view space

        auto projectCorner = [&](float su, float sv, float& sx, float& sy) noexcept {
            const FloatVec3 p{
                f.normal.x + f.u.x * su + f.v.x * sv,
                f.normal.y + f.u.y * su + f.v.y * sv,
                f.normal.z + f.u.z * su + f.v.z * sv};
            const FloatVec3 vp = rotView(p);
            sx = cx + vp.x * halfScale;
            sy = cy - vp.y * halfScale;
        };

        float x0, y0, x1, y1, x2, y2, x3, y3;
        projectCorner(-1.0f, -1.0f, x0, y0);
        projectCorner( 1.0f, -1.0f, x1, y1);
        projectCorner( 1.0f,  1.0f, x2, y2);
        projectCorner(-1.0f,  1.0f, x3, y3);

        if (PointInQuad2D(mx, my, x0, y0, x1, y1, x2, y2, x3, y3) && vn.z > bestDepth) {
            bestDepth = vn.z;
            bestFace = f.face;
        }
    }

    if (bestFace != OrientationCubeFace::None) {
        return bestFace;
    }

    // Fallback: if click is in widget corner slightly outside projected cube face, pick closest visible face center
    float bestDist = widgetSizePx * 0.55f;
    for (const auto& f : kFaces) {
        const FloatVec3 vn = rotView(f.normal);
        if (vn.z <= 0.05f) continue;
        const float fx = cx + vn.x * halfScale;
        const float fy = cy - vn.y * halfScale;
        const float d = std::sqrt((mx - fx) * (mx - fx) + (my - fy) * (my - fy));
        if (d < bestDist) {
            bestDist = d;
            bestFace = f.face;
        }
    }
    return bestFace;
}

} // namespace aero_engine
