#pragma once

#include "realscript/text/AssetGuid.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aero_studio {

enum class TileSetCollisionKind : std::uint8_t {
    Inherit = 0,
    None = 1,
    FullRect = 2,
    CustomRect = 3,
    SlopeLeft = 4,
    SlopeRight = 5,
    Polygon = 6,
};

enum class TileSetTerrainMode : std::uint8_t {
    Blob47 = 0,
    WangCorner = 1,
    WangEdge = 2,
    ElevationCliff = 3,
    RuleList = 4,
};

struct TileSetSource {
    int id = 0;
    std::string path;
    int cols = 4;
    int rows = 4;
    int tileW = 64;
    int tileH = 64;
    int margin = 0;
    int spacing = 0;
    bool nearestFilter = false;
};

struct TileSetTerrainEntry {
    int id = 0;
    std::string name = "Terrain";
    std::string colorHex = "#6CA0FFFF";
    int baseTileId = 1;
    int elevation = 0;
    int cliffTileId = 0;
    int rampTileId = 0;
};

struct TileSetTerrainSet {
    int id = 1;
    std::string name = "DefaultTerrainSet";
    TileSetTerrainMode mode = TileSetTerrainMode::Blob47;
    std::vector<TileSetTerrainEntry> terrains;

    [[nodiscard]] const TileSetTerrainEntry* FindTerrain(int terrainId) const noexcept;
    [[nodiscard]] TileSetTerrainEntry* FindTerrainMutable(int terrainId) noexcept;
};

struct TileSetRuleEntry {
    int id = 0;
    int terrainSetId = 1;
    int terrainId = 0;
    int priority = 0;
    int outputTileId = 1;
    float weight = 1.0f;
    bool allowFlipH = false;
    bool allowFlipV = false;
    bool allowRotate90 = false;
    int minElevation = -128;
    int maxElevation = 127;
    // Order: NW, N, NE, W, C, E, SW, S, SE (0=DontCare, 1=Same, -1=NotSame)
    std::array<std::int8_t, 9> match3x3{0, 0, 0, 0, 1, 0, 0, 0, 0};
};

struct TileSetTileDef {
    int id = 1;
    int sourceId = 0;
    int atlasCol = 0;
    int atlasRow = 0;
    std::string name;
    TileSetCollisionKind collisionKind = TileSetCollisionKind::Inherit;
    float colBox[4]{0.0f, 0.0f, 1.0f, 1.0f};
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
    int elevation = 0;
    float yOffset = 0.0f;
    float weight = 1.0f;
    std::string terrainTag;
    int terrainSetId = 0;
    int terrainId = -1;
    std::uint16_t bitmask = 0u;
    std::array<int, 9> peering{-1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::vector<std::pair<std::string, std::string>> customData;

    [[nodiscard]] std::uint32_t PackFlagsMask() const noexcept;
};

struct TileSetAnimDef {
    int tileId = 1;
    int sourceId = 0;
    float fps = 6.0f;
    std::vector<int> frames;
};

struct TileSetDoodadDef {
    int id = 1000;
    std::string name = "Doodad";
    std::string prefabPath;
    int iconSourceId = 0;
    int iconTileId = 1;
    int footprintW = 1;
    int footprintH = 1;
    float yOffset = 0.0f;
    float weight = 1.0f;
    bool requiresWalkable = true;
    bool blocksBuild = true;
};

struct TileSetDocument {
    realscript::text::AssetGuid guid{};
    std::string name = "DefaultTileSet";
    int tilePxW = 64;
    int tilePxH = 64;
    std::vector<TileSetSource> sources;
    std::vector<TileSetTerrainSet> terrainSets;
    std::vector<TileSetRuleEntry> rules;
    std::vector<TileSetTileDef> tiles;
    std::vector<TileSetAnimDef> animations;
    std::vector<TileSetDoodadDef> doodads;

    TileSetDocument();

    [[nodiscard]] const TileSetSource* FindSource(int sourceId) const noexcept;
    [[nodiscard]] TileSetSource* FindSourceMutable(int sourceId) noexcept;
    [[nodiscard]] const TileSetTileDef* FindTile(int tileId) const noexcept;
    [[nodiscard]] TileSetTileDef* FindTileMutable(int tileId) noexcept;
    [[nodiscard]] TileSetTileDef& EnsureTile(int tileId, int preferredSourceId = -1);
    [[nodiscard]] const TileSetTerrainSet* FindTerrainSet(int terrainSetId) const noexcept;
    [[nodiscard]] TileSetTerrainSet* FindTerrainSetMutable(int terrainSetId) noexcept;
    [[nodiscard]] const TileSetAnimDef* FindAnimation(int tileId) const noexcept;
    [[nodiscard]] TileSetAnimDef* FindAnimationMutable(int tileId) noexcept;
    [[nodiscard]] const TileSetDoodadDef* FindDoodad(int doodadId) const noexcept;
    [[nodiscard]] TileSetDoodadDef* FindDoodadMutable(int doodadId) noexcept;

    [[nodiscard]] int ResolveAnimatedTileId(int tileId, double elapsedSeconds) const noexcept;
    [[nodiscard]] bool ResolveTileUv(
        int tileId,
        int sourceOverride,
        int texW,
        int texH,
        int& outSourceId,
        float outUv[4]) const noexcept;

    struct TerrainSolveResult {
        int tileId = 0;
        bool flipH = false;
        bool flipV = false;
        std::uint8_t rot90 = 0u;
    };
    [[nodiscard]] TerrainSolveResult SolveTerrainCell(
        int terrainSetId,
        int centerTerrainId,
        const std::array<int, 9>& neighborTerrains,
        const std::array<int, 9>& neighborElevations,
        std::uint32_t seedHash = 0u) const noexcept;

    [[nodiscard]] std::string SerializeToText() const;
    [[nodiscard]] bool ParseFromText(std::string_view text, std::string* outError = nullptr);
    [[nodiscard]] bool SaveToFile(const std::filesystem::path& path, std::string* outError = nullptr) const;
    [[nodiscard]] bool LoadFromFile(const std::filesystem::path& path, std::string* outError = nullptr);

private:
    mutable std::unordered_map<int, std::size_t> tileIndexCache_;
    mutable bool tileIndexDirty_ = true;
    void RebuildIndexIfNeeded() const;
};

} // namespace aero_studio
