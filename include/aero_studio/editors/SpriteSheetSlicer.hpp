#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

struct SpriteSliceRect {
    std::string name;
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 1.0f;
    float v1 = 1.0f;
    int pxX = 0;
    int pxY = 0;
    int pxW = 0;
    int pxH = 0;
};

struct TextureImportSettings {
    std::string guid;
    std::string importer = "texture2d";
    std::string filter = "linear"; // "linear" | "nearest"
    std::string wrap = "repeat";   // "repeat" | "clamp"
    bool srgb = true;
    float pixelsPerUnit = 100.0f;
    int texW = 0;
    int texH = 0;
    std::vector<SpriteSliceRect> slices;
};

// Pure engine-free UI/Sprite atlas & 9-slice decomposition tool + .import sidecar serializer.
class SpriteSheetSlicer {
public:
    [[nodiscard]] static std::vector<SpriteSliceRect> SliceGrid(
        int texW,
        int texH,
        int cols,
        int rows,
        int padding = 0,
        int margin = 0,
        std::string_view namePrefix = "sprite_");

    [[nodiscard]] static std::vector<SpriteSliceRect> SliceNinePatch(
        int texW,
        int texH,
        int left,
        int right,
        int top,
        int bottom,
        std::string_view namePrefix = "slice9_");

    [[nodiscard]] static std::string SerializeSlicesToText(
        const std::vector<SpriteSliceRect>& slices,
        int texW = 0,
        int texH = 0);

    [[nodiscard]] static bool ParseSlicesFromText(
        std::string_view text,
        std::vector<SpriteSliceRect>& outSlices,
        int* outTexW = nullptr,
        int* outTexH = nullptr);

    [[nodiscard]] static bool SaveImportSidecar(
        const std::filesystem::path& importFilePath,
        const std::vector<SpriteSliceRect>& slices,
        int texW = 0,
        int texH = 0,
        std::string* outError = nullptr);

    [[nodiscard]] static bool LoadImportSidecar(
        const std::filesystem::path& importFilePath,
        std::vector<SpriteSliceRect>& outSlices,
        int* outTexW = nullptr,
        int* outTexH = nullptr,
        std::string* outError = nullptr);

    [[nodiscard]] static std::string SerializeTextureImportToText(const TextureImportSettings& settings);

    [[nodiscard]] static bool ParseTextureImportFromText(
        std::string_view text,
        TextureImportSettings& outSettings);

    [[nodiscard]] static bool SaveTextureImportSidecar(
        const std::filesystem::path& importFilePath,
        const TextureImportSettings& settings,
        std::string* outError = nullptr);

    [[nodiscard]] static bool LoadTextureImportSidecar(
        const std::filesystem::path& importFilePath,
        TextureImportSettings& outSettings,
        std::string* outError = nullptr);
};

} // namespace aero_studio
