#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::bridge {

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
