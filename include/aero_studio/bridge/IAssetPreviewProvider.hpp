#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::bridge {

struct GltfPreviewVertex {
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float nx = 0.0f, ny = 1.0f, nz = 0.0f;
    std::uint16_t joints[4]{0u, 0u, 0u, 0u};
    float weights[4]{1.0f, 0.0f, 0.0f, 0.0f};
    bool skinned = false;
};

struct GltfPreviewSubmesh {
    std::string name;
    int ownerNodeIndex = -1;
    int skinIndex = -1;
    float baseColor[4]{0.78f, 0.84f, 0.92f, 1.0f};
    float emissive[3]{0.0f, 0.0f, 0.0f};
    std::vector<GltfPreviewVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct GltfPreviewNode {
    std::string name;
    int parentIndex = -1;
    int meshIndex = -1;
    int skinIndex = -1;
    float translation[3]{0.0f, 0.0f, 0.0f};
    float rotationQuat[4]{0.0f, 0.0f, 0.0f, 1.0f};
    float scale[3]{1.0f, 1.0f, 1.0f};
    bool hasMatrix = false;
    std::array<float, 16> matrix{1.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, 1.0f, 0.0f, 0.0f,
                                 0.0f, 0.0f, 1.0f, 0.0f,
                                 0.0f, 0.0f, 0.0f, 1.0f};
};

struct GltfPreviewSkin {
    std::vector<int> jointNodeIndices;
    std::vector<std::array<float, 16>> inverseBindMatrices;
};

struct GltfPreviewAnimSampler {
    std::vector<float> times;
    std::vector<std::array<float, 4>> values;
    bool step = false;
};

struct GltfPreviewAnimChannel {
    int samplerIndex = -1;
    int targetNodeIndex = -1;
    int pathKind = 0; // 0=translation, 1=rotation, 2=scale
};

struct GltfPreviewAnimClip {
    std::string name;
    float durationSec = 0.0f;
    std::vector<GltfPreviewAnimSampler> samplers;
    std::vector<GltfPreviewAnimChannel> channels;
};

struct GltfPreviewDocument {
    std::size_t meshCount = 0u;
    std::size_t nodeCount = 0u;
    std::size_t materialCount = 0u;
    std::size_t textureCount = 0u;
    std::size_t vertexCount = 0u;
    std::size_t triangleCount = 0u;
    float rawBoundsMin[3]{-0.5f, -0.5f, -0.5f};
    float rawBoundsMax[3]{0.5f, 0.5f, 0.5f};
    float importScale = 1.0f;
    std::vector<std::string> meshNames;
    std::vector<std::string> animNames;
    std::vector<std::string> jointNames;
    std::vector<GltfPreviewNode> nodes;
    std::vector<GltfPreviewSkin> skins;
    std::vector<GltfPreviewSubmesh> submeshes;
    std::vector<GltfPreviewAnimClip> clips;

    [[nodiscard]] static float LoadImportScale(const std::filesystem::path& gltfAbsPath) noexcept;
    [[nodiscard]] static bool SaveImportScale(const std::filesystem::path& gltfAbsPath, float scale);
    [[nodiscard]] static bool LoadFromFile(
        const std::filesystem::path& gltfAbsPath,
        GltfPreviewDocument& outDoc,
        std::string* outError = nullptr);
    void RenderOrbitPreviewRgba(
        std::uint32_t width,
        std::uint32_t height,
        float yawDeg,
        float pitchDeg,
        std::string_view clipName,
        float clipTimeSec,
        std::vector<std::uint8_t>& outRgba) const;
};

struct StudioImageData {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;

    [[nodiscard]] bool Valid() const noexcept {
        return width > 0u && height > 0u && rgba.size() == static_cast<std::size_t>(width) * height * 4u;
    }
};

// Lightweight engine-free image decoder (PNG via AeroGUI2 ImageDecoders + BMP/TGA/PPM) for UI backdrops & asset previews.
class StudioImageLoader {
public:
    [[nodiscard]] static bool LoadRgbaFromFile(
        const std::filesystem::path& filePath,
        StudioImageData& outImage,
        std::string* outError = nullptr);
};

struct AssetPreviewOutput {
    std::string summaryTitle;
    std::string formatLabel;
    std::uint32_t pixelWidth = 0;
    std::uint32_t pixelHeight = 0;
    std::vector<std::pair<std::string, std::string>> metadataRows;
    std::vector<std::uint8_t> previewRgba;
    std::optional<GltfPreviewDocument> gltfDocument;
};

class IAssetPreviewProvider {
public:
    virtual ~IAssetPreviewProvider() = default;

    [[nodiscard]] virtual std::string_view ProviderId() const noexcept = 0;
    [[nodiscard]] virtual bool CanHandleExtension(std::string_view lowercaseExtWithDot) const noexcept = 0;
    [[nodiscard]] virtual bool InspectAndRenderPreview(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError = nullptr) = 0;
};

class AssetPreviewRegistry {
public:
    AssetPreviewRegistry();

    void RegisterBuiltInProviders();
    void RegisterProvider(std::unique_ptr<IAssetPreviewProvider> provider);
    [[nodiscard]] IAssetPreviewProvider* FindProviderForExtension(std::string_view ext) const noexcept;
    [[nodiscard]] bool InspectAsset(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError = nullptr) const;

private:
    std::vector<std::unique_ptr<IAssetPreviewProvider>> providers_;
};

} // namespace aero_studio::bridge
