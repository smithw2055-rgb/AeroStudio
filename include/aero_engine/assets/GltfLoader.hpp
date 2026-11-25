#pragma once

#include "aero_engine/assets/TextureLoader.hpp"
#include "aero_engine/rhi/LightRhi.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aero_engine {

struct GltfTextureImage {
    std::string name;
    std::string uri;
    TextureImageData image{};
};

struct GltfTextureRef {
    int sourceImageIndex = -1;
    int samplerIndex = -1;
};

struct MeshData {
    std::string name;
    std::vector<RhiVertex> vertices;
    std::vector<std::uint32_t> indices;
    RhiMaterial defaultMaterial{};
    int baseColorTextureIndex = -1;
    int normalTextureIndex = -1;
    int metallicRoughnessTextureIndex = -1;
    int emissiveTextureIndex = -1;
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
    bool hasLocalMatrix = false;
    FloatMat4 localMatrix = FloatMat4::Identity();

    [[nodiscard]] FloatMat4 LocalTransformMatrix() const noexcept;
};

struct GltfSceneAsset {
    std::vector<MeshData> meshes;
    std::vector<GltfNodeData> nodes;
    std::vector<GltfTextureImage> images;
    std::vector<GltfTextureRef> textures;

    [[nodiscard]] bool Empty() const noexcept { return meshes.empty(); }
    [[nodiscard]] FloatMat4 ComputeNodeWorldMatrix(std::size_t nodeIndex) const noexcept;
    [[nodiscard]] const GltfTextureImage* ResolveTextureImage(int textureIndex) const noexcept;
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
