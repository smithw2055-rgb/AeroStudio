#pragma once

#include "aero_engine/rhi/LightRhi.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aero_engine {

struct MeshData {
    std::string name;
    std::vector<RhiVertex> vertices;
    std::vector<std::uint32_t> indices;
    RhiMaterial defaultMaterial{};
    float boundsMin[3] = {-0.5f, -0.5f, -0.5f};
    float boundsMax[3] = {0.5f, 0.5f, 0.5f};

    void RecomputeBounds() noexcept;
};

struct GltfNodeData {
    std::string name;
    int meshIndex = -1;
    int parentIndex = -1;
    float translation[3] = {0.0f, 0.0f, 0.0f};
    float rotationQuat[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};
};

struct GltfSceneAsset {
    std::vector<MeshData> meshes;
    std::vector<GltfNodeData> nodes;

    [[nodiscard]] bool Empty() const noexcept { return meshes.empty(); }
};

class GltfLoader {
public:
    [[nodiscard]] static bool LoadFromFile(
        const std::filesystem::path& path,
        GltfSceneAsset& outAsset,
        std::string* outError = nullptr);

    [[nodiscard]] static bool LoadFromMemory(
        const std::uint8_t* bytes,
        std::size_t size,
        const std::filesystem::path& baseDir,
        GltfSceneAsset& outAsset,
        std::string* outError = nullptr);

    // Built-in zero-allocation procedural primitives
    [[nodiscard]] static MeshData MakeCubeMesh(float extent = 1.0f);
    [[nodiscard]] static MeshData MakeSphereMesh(float radius = 0.5f, int rings = 12, int sectors = 20);
    [[nodiscard]] static MeshData MakePlaneMesh(float size = 10.0f);
    [[nodiscard]] static MeshData MakeSpriteQuadMesh(float width = 1.0f, float height = 1.0f);
};

} // namespace aero_engine
