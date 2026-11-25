#pragma once

#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aero_studio {

enum class TilemapToolMode : std::uint8_t {
    Brush = 0,
    Eraser = 1,
    RectFill = 2,
    FloodFill = 3,
    Eyedropper = 4,
};

class TilemapBrushController {
public:
    TilemapBrushController(
        aero_engine::SceneDocument& doc,
        EditorTransactionBus& transactionBus);

    // Active tool & brush configuration
    void SetTargetEntity(std::uint64_t entityId) noexcept { targetEntityId_ = entityId; }
    [[nodiscard]] std::uint64_t TargetEntity() const noexcept { return targetEntityId_; }

    void SetMode(TilemapToolMode mode) noexcept { mode_ = mode; }
    [[nodiscard]] TilemapToolMode Mode() const noexcept { return mode_; }

    void SetActiveTileId(int tileId) noexcept { activeTileId_ = tileId > 0 ? tileId : 1; }
    [[nodiscard]] int ActiveTileId() const noexcept { return activeTileId_; }

    void SetBrushRadius(int radiusCells) noexcept { brushRadius_ = radiusCells >= 0 ? radiusCells : 0; }
    [[nodiscard]] int BrushRadius() const noexcept { return brushRadius_; }

    // World-space -> Tilemap grid cell conversion matching WorldRenderer tile coordinates
    [[nodiscard]] static bool WorldToTileCell(
        const aero_engine::EntityRecord& entity,
        float worldX,
        float worldY,
        int& outTx,
        int& outTy) noexcept;

    [[nodiscard]] bool WorldToTileCell(
        std::uint64_t entityId,
        float worldX,
        float worldY,
        int& outTx,
        int& outTy) const noexcept;

    // Interactive paint stroke: live preview mutations committed as ONE TilemapPaintCommand on EndStroke()
    bool BeginStroke(std::uint64_t entityId = 0u);
    bool PaintAt(int tx, int ty);
    bool PaintAtWorld(float worldX, float worldY);
    bool EndStroke();
    void CancelStroke();
    [[nodiscard]] bool IsStrokeActive() const noexcept { return strokeActive_; }
    [[nodiscard]] std::size_t PendingStrokeCellCount() const noexcept { return strokeDeltas_.size(); }

    // Single-transaction region fill tools
    bool RectFill(std::uint64_t entityId, int x0, int y0, int x1, int y1, int tileId);
    bool RectFill(int x0, int y0, int x1, int y1, int tileId) {
        return RectFill(targetEntityId_, x0, y0, x1, y1, tileId);
    }

    bool FloodFill(
        std::uint64_t entityId,
        int startX,
        int startY,
        int tileId,
        std::size_t maxVisitedCells = 65536u);
    bool FloodFill(
        int startX,
        int startY,
        int tileId,
        std::size_t maxVisitedCells = 65536u) {
        return FloodFill(targetEntityId_, startX, startY, tileId, maxVisitedCells);
    }

    // Eyedropper tile picker
    [[nodiscard]] std::optional<int> PickTile(std::uint64_t entityId, int tx, int ty) const noexcept;
    [[nodiscard]] std::optional<int> PickTile(int tx, int ty) const noexcept {
        return PickTile(targetEntityId_, tx, ty);
    }
    bool PickTileAndSelect(std::uint64_t entityId, int tx, int ty) noexcept;

private:
    aero_engine::SceneDocument& doc_;
    EditorTransactionBus& transactionBus_;

    std::uint64_t targetEntityId_ = 0u;
    TilemapToolMode mode_ = TilemapToolMode::Brush;
    int activeTileId_ = 1;
    int brushRadius_ = 0;

    bool strokeActive_ = false;
    std::uint64_t strokeEntityId_ = 0u;
    std::vector<TileCellDelta> strokeDeltas_;
    std::unordered_map<std::uint64_t, std::size_t> strokeCellToDeltaIdx_;
};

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

class SpriteSheetSlicer {
public:
    // Deterministic uniform grid slicing (row-major: "<prefix><row>_<col>")
    [[nodiscard]] static std::vector<SpriteSliceRect> SliceGrid(
        int texW,
        int texH,
        int cols,
        int rows,
        int padding = 0,
        int margin = 0,
        std::string_view namePrefix = "sprite_");

    // Deterministic 9-slice border decomposition (top_left .. bottom_right)
    [[nodiscard]] static std::vector<SpriteSliceRect> SliceNinePatch(
        int texW,
        int texH,
        int left,
        int right,
        int top,
        int bottom,
        std::string_view namePrefix = "slice9_");

    // Deterministic .import sidecar text serialization & parsing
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
};

} // namespace aero_studio
