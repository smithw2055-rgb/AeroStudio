#include "aero_studio/editors/TilemapAndSpriteTool.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <queue>
#include <sstream>

namespace aero_studio {

namespace {

constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

[[nodiscard]] std::uint64_t PackCellKey(int tx, int ty) noexcept {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(tx)) << 32u) |
           static_cast<std::uint64_t>(static_cast<std::uint32_t>(ty));
}

void EnsureTilemapCellsSized(aero_engine::Tilemap2D& tm) {
    if (tm.width <= 0 || tm.height <= 0) return;
    const std::size_t req = static_cast<std::size_t>(tm.width) * static_cast<std::size_t>(tm.height);
    if (tm.cells.size() < req) {
        tm.cells.resize(req, 0);
    }
}

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1u);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1u);
    }
    return s;
}

[[nodiscard]] std::string ExtractQuoted(std::string_view line, std::string_view key) {
    const std::string pat = std::string(key) + "=\"";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return {};
    const std::size_t s = p + pat.size();
    const std::size_t e = line.find('"', s);
    return e == std::string_view::npos ? std::string{} : std::string(line.substr(s, e - s));
}

[[nodiscard]] bool ExtractTuple4Floats(std::string_view line, std::string_view key, float (&out)[4]) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return false;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);

    int idx = 0;
    std::size_t pos = 0u;
    while (pos <= rest.size() && idx < 4) {
        const std::size_t cm = rest.find(',', pos);
        const std::string part(cm == std::string_view::npos ? rest.substr(pos) : rest.substr(pos, cm - pos));
        char* endPtr = nullptr;
        const float v = std::strtof(part.c_str(), &endPtr);
        if (endPtr == part.c_str()) return false;
        out[idx++] = v;
        if (cm == std::string_view::npos) break;
        pos = cm + 1u;
    }
    return idx == 4;
}

[[nodiscard]] bool ExtractTuple4Ints(std::string_view line, std::string_view key, int (&out)[4]) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return false;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);

    int idx = 0;
    std::size_t pos = 0u;
    while (pos <= rest.size() && idx < 4) {
        const std::size_t cm = rest.find(',', pos);
        const std::string part(cm == std::string_view::npos ? rest.substr(pos) : rest.substr(pos, cm - pos));
        char* endPtr = nullptr;
        const long v = std::strtol(part.c_str(), &endPtr, 10);
        if (endPtr == part.c_str()) return false;
        out[idx++] = static_cast<int>(v);
        if (cm == std::string_view::npos) break;
        pos = cm + 1u;
    }
    return idx == 4;
}

[[nodiscard]] int ExtractInt(std::string_view line, std::string_view key, int defVal = 0) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return defVal;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);
    const std::string tmp(rest);
    return std::atoi(tmp.c_str());
}

} // namespace

// ============================================================================
// TilemapBrushController
// ============================================================================

TilemapBrushController::TilemapBrushController(
    aero_engine::SceneDocument& doc,
    EditorTransactionBus& transactionBus)
    : doc_(doc), transactionBus_(transactionBus) {}

bool TilemapBrushController::WorldToTileCell(
    const aero_engine::EntityRecord& entity,
    float worldX,
    float worldY,
    int& outTx,
    int& outTy) noexcept {
    outTx = -1;
    outTy = -1;
    if (!entity.tilemap2D.has_value()) return false;
    const auto& tm = *entity.tilemap2D;
    if (tm.width <= 0 || tm.height <= 0 || tm.tileSize <= 1e-6f) return false;

    const float dx = worldX - entity.localTransform.position.x;
    const float dy = worldY - entity.localTransform.position.y;

    const float rad = -entity.localTransform.rotationEulerDeg.z * kDegToRad;
    const float cs = std::cos(rad);
    const float sn = std::sin(rad);
    float localX = dx * cs - dy * sn;
    float localY = dx * sn + dy * cs;

    const float sx = std::fabs(entity.localTransform.scale.x) > 1e-6f ? entity.localTransform.scale.x : 1.0f;
    const float sy = std::fabs(entity.localTransform.scale.y) > 1e-6f ? entity.localTransform.scale.y : 1.0f;
    localX /= sx;
    localY /= sy;

    outTx = static_cast<int>(std::floor(localX / tm.tileSize));
    outTy = static_cast<int>(std::floor(localY / tm.tileSize));
    return outTx >= 0 && outTy >= 0 && outTx < tm.width && outTy < tm.height;
}

bool TilemapBrushController::WorldToTileCell(
    std::uint64_t entityId,
    float worldX,
    float worldY,
    int& outTx,
    int& outTy) const noexcept {
    outTx = -1;
    outTy = -1;
    const aero_engine::EntityRecord* ent = doc_.FindEntity(entityId);
    if (!ent || !ent->tilemap2D.has_value()) return false;
    const auto& tm = *ent->tilemap2D;
    if (tm.width <= 0 || tm.height <= 0 || tm.tileSize <= 1e-6f) return false;

    const aero_engine::FloatMat4 worldMat = doc_.ComputeWorldMatrix(entityId);
    const aero_engine::Float4 origin = worldMat.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
    const aero_engine::Float4 exPos = worldMat.TransformVec4(1.0f, 0.0f, 0.0f, 1.0f);
    const aero_engine::Float4 eyPos = worldMat.TransformVec4(0.0f, 1.0f, 0.0f, 1.0f);

    const float exX = exPos.x - origin.x;
    const float exY = exPos.y - origin.y;
    const float eyX = eyPos.x - origin.x;
    const float eyY = eyPos.y - origin.y;
    const float det = exX * eyY - eyX * exY;
    if (std::fabs(det) <= 1e-8f) {
        return WorldToTileCell(*ent, worldX, worldY, outTx, outTy);
    }

    const float rx = worldX - origin.x;
    const float ry = worldY - origin.y;
    const float localX = (rx * eyY - eyX * ry) / det;
    const float localY = (exX * ry - rx * exY) / det;

    outTx = static_cast<int>(std::floor(localX / tm.tileSize));
    outTy = static_cast<int>(std::floor(localY / tm.tileSize));
    return outTx >= 0 && outTy >= 0 && outTx < tm.width && outTy < tm.height;
}

bool TilemapBrushController::BeginStroke(std::uint64_t entityId) {
    if (strokeActive_) {
        CancelStroke();
    }
    const std::uint64_t effectiveId = (entityId != 0u) ? entityId : targetEntityId_;
    aero_engine::EntityRecord* ent = doc_.FindEntity(effectiveId);
    if (!ent || !ent->tilemap2D.has_value()) return false;

    auto& tm = *ent->tilemap2D;
    if (tm.width <= 0 || tm.height <= 0) return false;
    EnsureTilemapCellsSized(tm);

    targetEntityId_ = effectiveId;
    strokeEntityId_ = effectiveId;
    strokeActive_ = true;
    strokeDeltas_.clear();
    strokeCellToDeltaIdx_.clear();
    return true;
}

bool TilemapBrushController::PaintAt(int tx, int ty) {
    if (mode_ == TilemapToolMode::Eyedropper) {
        const std::uint64_t id = strokeActive_ ? strokeEntityId_ : targetEntityId_;
        return PickTileAndSelect(id, tx, ty);
    }

    if (!strokeActive_) return false;
    aero_engine::EntityRecord* ent = doc_.FindEntity(strokeEntityId_);
    if (!ent || !ent->tilemap2D.has_value()) return false;

    auto& tm = *ent->tilemap2D;
    if (tm.width <= 0 || tm.height <= 0) return false;
    EnsureTilemapCellsSized(tm);

    const int paintTile = (mode_ == TilemapToolMode::Eraser) ? 0 : activeTileId_;
    bool paintedAny = false;

    for (int dy = -brushRadius_; dy <= brushRadius_; ++dy) {
        for (int dx = -brushRadius_; dx <= brushRadius_; ++dx) {
            const int cx = tx + dx;
            const int cy = ty + dy;
            if (cx < 0 || cy < 0 || cx >= tm.width || cy >= tm.height) continue;

            const std::size_t cellIdx = static_cast<std::size_t>(cy) * static_cast<std::size_t>(tm.width) +
                                        static_cast<std::size_t>(cx);
            const int curTile = tm.cells[cellIdx];
            if (curTile == paintTile) continue;

            const std::uint64_t key = PackCellKey(cx, cy);
            const auto it = strokeCellToDeltaIdx_.find(key);
            if (it == strokeCellToDeltaIdx_.end()) {
                strokeCellToDeltaIdx_[key] = strokeDeltas_.size();
                strokeDeltas_.push_back(TileCellDelta{cx, cy, curTile, paintTile});
            } else {
                // Keep original pre-stroke oldTile; update final newTile
                strokeDeltas_[it->second].newTile = paintTile;
            }
            // Live immediate preview in SceneDocument during drag
            tm.cells[cellIdx] = paintTile;
            paintedAny = true;
        }
    }
    return paintedAny;
}

bool TilemapBrushController::PaintAtWorld(float worldX, float worldY) {
    const std::uint64_t id = strokeActive_ ? strokeEntityId_ : targetEntityId_;
    int tx = -1;
    int ty = -1;
    if (!WorldToTileCell(id, worldX, worldY, tx, ty)) {
        return false;
    }
    return PaintAt(tx, ty);
}

bool TilemapBrushController::EndStroke() {
    if (!strokeActive_) return false;
    strokeActive_ = false;

    const std::uint64_t entityId = strokeEntityId_;
    std::vector<TileCellDelta> deltas = std::move(strokeDeltas_);
    strokeDeltas_.clear();
    strokeCellToDeltaIdx_.clear();

    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId);
    if (!ent || !ent->tilemap2D.has_value() || deltas.empty()) {
        return false;
    }
    auto& tm = *ent->tilemap2D;
    EnsureTilemapCellsSized(tm);

    // Restore pre-stroke cells so TilemapPaintCommand::Execute() captures the true oldTile values
    // and commits the entire stroke as ONE atomic Undoable transaction!
    std::vector<TileCellDelta> effectiveDeltas;
    effectiveDeltas.reserve(deltas.size());
    for (const auto& d : deltas) {
        if (d.x < 0 || d.y < 0 || d.x >= tm.width || d.y >= tm.height) continue;
        const std::size_t idx = static_cast<std::size_t>(d.y) * static_cast<std::size_t>(tm.width) +
                                static_cast<std::size_t>(d.x);
        tm.cells[idx] = d.oldTile;
        if (d.oldTile != d.newTile) {
            effectiveDeltas.push_back(d);
        }
    }

    if (effectiveDeltas.empty()) {
        return false;
    }

    transactionBus_.BreakCoalesceChain();
    return transactionBus_.Commit(std::make_unique<TilemapPaintCommand>(
        doc_,
        entityId,
        std::move(effectiveDeltas)));
}

void TilemapBrushController::CancelStroke() {
    if (!strokeActive_) return;
    strokeActive_ = false;

    if (aero_engine::EntityRecord* ent = doc_.FindEntity(strokeEntityId_);
        ent && ent->tilemap2D.has_value()) {
        auto& tm = *ent->tilemap2D;
        EnsureTilemapCellsSized(tm);
        for (const auto& d : strokeDeltas_) {
            if (d.x < 0 || d.y < 0 || d.x >= tm.width || d.y >= tm.height) continue;
            const std::size_t idx = static_cast<std::size_t>(d.y) * static_cast<std::size_t>(tm.width) +
                                    static_cast<std::size_t>(d.x);
            tm.cells[idx] = d.oldTile;
        }
    }

    strokeDeltas_.clear();
    strokeCellToDeltaIdx_.clear();
}

bool TilemapBrushController::RectFill(
    std::uint64_t entityId,
    int x0,
    int y0,
    int x1,
    int y1,
    int tileId) {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId);
    if (!ent || !ent->tilemap2D.has_value()) return false;
    auto& tm = *ent->tilemap2D;
    if (tm.width <= 0 || tm.height <= 0) return false;
    EnsureTilemapCellsSized(tm);

    const int minX = std::max(0, std::min(x0, x1));
    const int maxX = std::min(tm.width - 1, std::max(x0, x1));
    const int minY = std::max(0, std::min(y0, y1));
    const int maxY = std::min(tm.height - 1, std::max(y0, y1));
    if (minX > maxX || minY > maxY) return false;

    std::vector<TileCellDelta> deltas;
    deltas.reserve(static_cast<std::size_t>((maxX - minX + 1) * (maxY - minY + 1)));
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(tm.width) +
                                    static_cast<std::size_t>(x);
            const int cur = tm.cells[idx];
            if (cur != tileId) {
                deltas.push_back(TileCellDelta{x, y, cur, tileId});
            }
        }
    }
    if (deltas.empty()) return false;

    transactionBus_.BreakCoalesceChain();
    return transactionBus_.Commit(std::make_unique<TilemapPaintCommand>(
        doc_,
        entityId,
        std::move(deltas)));
}

bool TilemapBrushController::FloodFill(
    std::uint64_t entityId,
    int startX,
    int startY,
    int tileId,
    std::size_t maxVisitedCells) {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId);
    if (!ent || !ent->tilemap2D.has_value()) return false;
    auto& tm = *ent->tilemap2D;
    if (tm.width <= 0 || tm.height <= 0) return false;
    if (startX < 0 || startY < 0 || startX >= tm.width || startY >= tm.height) return false;
    EnsureTilemapCellsSized(tm);

    const std::size_t totalCells = static_cast<std::size_t>(tm.width) * static_cast<std::size_t>(tm.height);
    const std::size_t startIdx = static_cast<std::size_t>(startY) * static_cast<std::size_t>(tm.width) +
                                 static_cast<std::size_t>(startX);
    const int targetOldTile = tm.cells[startIdx];
    if (targetOldTile == tileId) return false;

    const std::size_t cap = std::min(totalCells, maxVisitedCells > 0u ? maxVisitedCells : totalCells);
    std::vector<std::uint8_t> visited(totalCells, 0u);
    std::queue<std::pair<int, int>> q;
    std::vector<TileCellDelta> deltas;

    visited[startIdx] = 1u;
    q.emplace(startX, startY);

    static constexpr int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (!q.empty() && deltas.size() < cap) {
        const auto [cx, cy] = q.front();
        q.pop();
        deltas.push_back(TileCellDelta{cx, cy, targetOldTile, tileId});

        for (const auto& d : kDirs) {
            const int nx = cx + d[0];
            const int ny = cy + d[1];
            if (nx < 0 || ny < 0 || nx >= tm.width || ny >= tm.height) continue;
            const std::size_t nIdx = static_cast<std::size_t>(ny) * static_cast<std::size_t>(tm.width) +
                                     static_cast<std::size_t>(nx);
            if (visited[nIdx] != 0u) continue;
            if (tm.cells[nIdx] != targetOldTile) continue;
            visited[nIdx] = 1u;
            q.emplace(nx, ny);
        }
    }

    if (deltas.empty()) return false;
    transactionBus_.BreakCoalesceChain();
    return transactionBus_.Commit(std::make_unique<TilemapPaintCommand>(
        doc_,
        entityId,
        std::move(deltas)));
}

std::optional<int> TilemapBrushController::PickTile(
    std::uint64_t entityId,
    int tx,
    int ty) const noexcept {
    const aero_engine::EntityRecord* ent = doc_.FindEntity(entityId);
    if (!ent || !ent->tilemap2D.has_value()) return std::nullopt;
    const auto& tm = *ent->tilemap2D;
    if (tx < 0 || ty < 0 || tx >= tm.width || ty >= tm.height) return std::nullopt;
    const std::size_t idx = static_cast<std::size_t>(ty) * static_cast<std::size_t>(tm.width) +
                            static_cast<std::size_t>(tx);
    return idx < tm.cells.size() ? tm.cells[idx] : 0;
}

bool TilemapBrushController::PickTileAndSelect(
    std::uint64_t entityId,
    int tx,
    int ty) noexcept {
    const auto picked = PickTile(entityId, tx, ty);
    if (!picked.has_value()) return false;
    if (*picked > 0) {
        activeTileId_ = *picked;
    }
    return true;
}

// ============================================================================
// SpriteSheetSlicer
// ============================================================================

std::vector<SpriteSliceRect> SpriteSheetSlicer::SliceGrid(
    int texW,
    int texH,
    int cols,
    int rows,
    int padding,
    int margin,
    std::string_view namePrefix) {
    std::vector<SpriteSliceRect> slices;
    if (texW <= 0 || texH <= 0 || cols <= 0 || rows <= 0 || padding < 0 || margin < 0) {
        return slices;
    }

    const int usableW = texW - 2 * margin - (cols - 1) * padding;
    const int usableH = texH - 2 * margin - (rows - 1) * padding;
    if (usableW <= 0 || usableH <= 0) return slices;

    const int cellW = usableW / cols;
    const int cellH = usableH / rows;
    if (cellW <= 0 || cellH <= 0) return slices;

    const float invW = 1.0f / static_cast<float>(texW);
    const float invH = 1.0f / static_cast<float>(texH);

    slices.reserve(static_cast<std::size_t>(cols * rows));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            SpriteSliceRect rect{};
            rect.name = std::string(namePrefix) + std::to_string(r) + "_" + std::to_string(c);
            rect.pxX = margin + c * (cellW + padding);
            rect.pxY = margin + r * (cellH + padding);
            rect.pxW = cellW;
            rect.pxH = cellH;
            rect.u0 = static_cast<float>(rect.pxX) * invW;
            rect.v0 = static_cast<float>(rect.pxY) * invH;
            rect.u1 = static_cast<float>(rect.pxX + rect.pxW) * invW;
            rect.v1 = static_cast<float>(rect.pxY + rect.pxH) * invH;
            slices.push_back(std::move(rect));
        }
    }
    return slices;
}

std::vector<SpriteSliceRect> SpriteSheetSlicer::SliceNinePatch(
    int texW,
    int texH,
    int left,
    int right,
    int top,
    int bottom,
    std::string_view namePrefix) {
    std::vector<SpriteSliceRect> slices;
    if (texW <= 0 || texH <= 0 || left < 0 || right < 0 || top < 0 || bottom < 0) {
        return slices;
    }
    if (left + right > texW || top + bottom > texH) {
        return slices;
    }

    const int xs[4] = {0, left, texW - right, texW};
    const int ys[4] = {0, top, texH - bottom, texH};
    static constexpr const char* kRegionNames[3][3] = {
        {"top_left", "top_center", "top_right"},
        {"middle_left", "center", "middle_right"},
        {"bottom_left", "bottom_center", "bottom_right"},
    };

    const float invW = 1.0f / static_cast<float>(texW);
    const float invH = 1.0f / static_cast<float>(texH);

    slices.reserve(9u);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            SpriteSliceRect rect{};
            rect.name = std::string(namePrefix) + kRegionNames[r][c];
            rect.pxX = xs[c];
            rect.pxY = ys[r];
            rect.pxW = xs[c + 1] - xs[c];
            rect.pxH = ys[r + 1] - ys[r];
            rect.u0 = static_cast<float>(rect.pxX) * invW;
            rect.v0 = static_cast<float>(rect.pxY) * invH;
            rect.u1 = static_cast<float>(rect.pxX + rect.pxW) * invW;
            rect.v1 = static_cast<float>(rect.pxY + rect.pxH) * invH;
            slices.push_back(std::move(rect));
        }
    }
    return slices;
}

std::string SpriteSheetSlicer::SerializeSlicesToText(
    const std::vector<SpriteSliceRect>& slices,
    int texW,
    int texH) {
    std::string out = "@aero-spritesheet version=1 tex_w=" + std::to_string(texW) +
                      " tex_h=" + std::to_string(texH) + "\n";
    for (const auto& s : slices) {
        char buf[256];
        std::snprintf(
            buf,
            sizeof(buf),
            "px=%d,%d,%d,%d uv=%.6f,%.6f,%.6f,%.6f\n",
            s.pxX, s.pxY, s.pxW, s.pxH,
            s.u0, s.v0, s.u1, s.v1);
        out += "slice name=\"" + s.name + "\" " + buf;
    }
    return out;
}

bool SpriteSheetSlicer::ParseSlicesFromText(
    std::string_view text,
    std::vector<SpriteSliceRect>& outSlices,
    int* outTexW,
    int* outTexH) {
    outSlices.clear();
    bool sawHeader = false;
    int parsedW = 0;
    int parsedH = 0;

    std::size_t pos = 0u;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;

        if (line.rfind("@aero-spritesheet", 0) == 0) {
            sawHeader = true;
            parsedW = ExtractInt(line, "tex_w", 0);
            parsedH = ExtractInt(line, "tex_h", 0);
            continue;
        }
        if (line.rfind("slice ", 0) == 0) {
            SpriteSliceRect rect{};
            rect.name = ExtractQuoted(line, "name");
            int px[4] = {0, 0, 0, 0};
            float uv[4] = {0.0f, 0.0f, 1.0f, 1.0f};
            if (!ExtractTuple4Ints(line, "px", px) || !ExtractTuple4Floats(line, "uv", uv)) {
                return false;
            }
            rect.pxX = px[0];
            rect.pxY = px[1];
            rect.pxW = px[2];
            rect.pxH = px[3];
            rect.u0 = uv[0];
            rect.v0 = uv[1];
            rect.u1 = uv[2];
            rect.v1 = uv[3];
            if (!rect.name.empty()) {
                outSlices.push_back(std::move(rect));
            }
        }
    }

    if (!sawHeader) return false;
    if (outTexW) *outTexW = parsedW;
    if (outTexH) *outTexH = parsedH;
    return true;
}

bool SpriteSheetSlicer::SaveImportSidecar(
    const std::filesystem::path& importFilePath,
    const std::vector<SpriteSliceRect>& slices,
    int texW,
    int texH,
    std::string* outError) {
    if (importFilePath.empty()) {
        if (outError) *outError = "Import sidecar path cannot be empty";
        return false;
    }
    std::error_code ec;
    if (importFilePath.has_parent_path()) {
        std::filesystem::create_directories(importFilePath.parent_path(), ec);
    }
    std::ofstream ofs(importFilePath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) *outError = "Failed to open import sidecar for writing: " + importFilePath.string();
        return false;
    }
    const std::string text = SerializeSlicesToText(slices, texW, texH);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    return ofs.good();
}

bool SpriteSheetSlicer::LoadImportSidecar(
    const std::filesystem::path& importFilePath,
    std::vector<SpriteSliceRect>& outSlices,
    int* outTexW,
    int* outTexH,
    std::string* outError) {
    std::ifstream ifs(importFilePath, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Failed to open import sidecar: " + importFilePath.string();
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    if (!ParseSlicesFromText(ss.str(), outSlices, outTexW, outTexH)) {
        if (outError) *outError = "Invalid spritesheet import sidecar format";
        return false;
    }
    return true;
}

} // namespace aero_studio
