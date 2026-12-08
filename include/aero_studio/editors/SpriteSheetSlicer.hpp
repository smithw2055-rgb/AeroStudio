#pragma once

#include <cstdint>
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
    float pivotX = 0.5f;
    float pivotY = 0.5f;
};

enum class TileCollisionShapeKind : int {
    Inherit = 0,
    None = 1,
    FullRect = 2,
    CustomRect = 3,
    SlopeLeft = 4,
    SlopeRight = 5,
    Polygon = 6,
};

struct TileMetadataEntry {
    int tileId = 0;
    std::string name;
    TileCollisionShapeKind collisionShape = TileCollisionShapeKind::Inherit;
    float colBoxX = 0.0f;
    float colBoxY = 0.0f;
    float colBoxW = 1.0f;
    float colBoxH = 1.0f;
    std::vector<float> colPolygon;
    bool oneWay = false;
    std::uint32_t collisionLayer = 0u;
    bool walkable = true;
    bool buildable = true;
    bool blocksVision = false;
    bool hazard = false;
    bool liquid = false;
    bool ramp = false;
    float moveCost = 1.0f;
    std::string terrainTag;
    int terrainSet = 0;
    int bitmask = 0;

    [[nodiscard]] bool IsDefault() const noexcept;
    [[nodiscard]] std::uint32_t PackFlagsMask() const noexcept;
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
    int gridCols = 0;
    int gridRows = 0;
    std::vector<SpriteSliceRect> slices;
    std::vector<TileMetadataEntry> tiles;

    [[nodiscard]] const TileMetadataEntry* FindTile(int tileId) const noexcept;
    [[nodiscard]] TileMetadataEntry* FindTileMutable(int tileId) noexcept;
    TileMetadataEntry& GetOrCreateTile(int tileId);
    void UpsertTile(const TileMetadataEntry& entry);
    void PruneDefaultTiles();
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

    [[nodiscard]] static std::vector<SpriteSliceRect> SliceByCellSize(
        int texW,
        int texH,
        int cellW,
        int cellH,
        int padding = 0,
        int margin = 0,
        int offsetX = 0,
        int offsetY = 0,
        bool skipEmpty = false,
        const std::uint8_t* rgbaData = nullptr,
        std::uint8_t alphaThreshold = 8u,
        std::string_view namePrefix = "sprite_");

    [[nodiscard]] static std::vector<SpriteSliceRect> AutoSliceByAlpha(
        const std::uint8_t* rgbaData,
        int texW,
        int texH,
        std::uint8_t alphaThreshold = 10u,
        int minSizePx = 4,
        int mergeGapPx = 0,
        std::string_view namePrefix = "sprite_");

    static void RecomputeSliceUvs(SpriteSliceRect& rect, int texW, int texH) noexcept;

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
