#include "aero_studio/editors/SpriteSheetSlicer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace aero_studio {

namespace {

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

[[nodiscard]] int ExtractInt(std::string_view line, std::string_view key, int defVal) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return defVal;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);
    const std::string tmp(rest);
    char* endPtr = nullptr;
    const long v = std::strtol(tmp.c_str(), &endPtr, 10);
    return endPtr != tmp.c_str() ? static_cast<int>(v) : defVal;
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

[[nodiscard]] bool ExtractTuple2Floats(std::string_view line, std::string_view key, float (&out)[2]) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return false;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);

    const std::size_t cm = rest.find(',');
    if (cm == std::string_view::npos) return false;
    const std::string p0(rest.substr(0u, cm));
    const std::string p1(rest.substr(cm + 1u));
    char* ep0 = nullptr;
    char* ep1 = nullptr;
    const float v0 = std::strtof(p0.c_str(), &ep0);
    const float v1 = std::strtof(p1.c_str(), &ep1);
    if (ep0 == p0.c_str() || ep1 == p1.c_str() || !std::isfinite(v0) || !std::isfinite(v1)) return false;
    out[0] = std::clamp(v0, 0.0f, 1.0f);
    out[1] = std::clamp(v1, 0.0f, 1.0f);
    return true;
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

[[nodiscard]] std::string_view ExtractToken(std::string_view line, std::string_view key) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return {};
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    return sp == std::string_view::npos ? rest : rest.substr(0u, sp);
}

[[nodiscard]] float ExtractFloat(std::string_view line, std::string_view key, float defVal) noexcept {
    const std::string_view tok = ExtractToken(line, key);
    if (tok.empty()) return defVal;
    const std::string tmp(tok);
    char* ep = nullptr;
    const float v = std::strtof(tmp.c_str(), &ep);
    return (ep != tmp.c_str() && std::isfinite(v)) ? v : defVal;
}

[[nodiscard]] bool ExtractBool(std::string_view line, std::string_view key, bool defVal) noexcept {
    const std::string_view tok = ExtractToken(line, key);
    if (tok.empty()) return defVal;
    return (tok == "1" || tok == "true" || tok == "True");
}

[[nodiscard]] std::string SanitizeQuote(std::string s) {
    for (char& c : s) {
        if (c == '"' || c == '\n' || c == '\r') c = ' ';
    }
    return s;
}

[[nodiscard]] const char* CollisionKindToToken(TileCollisionShapeKind k) noexcept {
    switch (k) {
        case TileCollisionShapeKind::None: return "none";
        case TileCollisionShapeKind::FullRect: return "full";
        case TileCollisionShapeKind::CustomRect: return "custom";
        case TileCollisionShapeKind::SlopeLeft: return "slope_l";
        case TileCollisionShapeKind::SlopeRight: return "slope_r";
        case TileCollisionShapeKind::Polygon: return "poly";
        case TileCollisionShapeKind::Inherit:
        default: return "inherit";
    }
}

[[nodiscard]] TileCollisionShapeKind CollisionTokenToKind(std::string_view tok) noexcept {
    if (tok == "none") return TileCollisionShapeKind::None;
    if (tok == "full") return TileCollisionShapeKind::FullRect;
    if (tok == "custom") return TileCollisionShapeKind::CustomRect;
    if (tok == "slope_l") return TileCollisionShapeKind::SlopeLeft;
    if (tok == "slope_r") return TileCollisionShapeKind::SlopeRight;
    if (tok == "poly") return TileCollisionShapeKind::Polygon;
    return TileCollisionShapeKind::Inherit;
}

} // namespace

bool TileMetadataEntry::IsDefault() const noexcept {
    const bool boxDefault = (std::fabs(colBoxX) < 1e-4f && std::fabs(colBoxY) < 1e-4f &&
                             std::fabs(colBoxW - 1.0f) < 1e-4f && std::fabs(colBoxH - 1.0f) < 1e-4f);
    return name.empty() &&
           collisionShape == TileCollisionShapeKind::Inherit &&
           boxDefault &&
           colPolygon.empty() &&
           !oneWay &&
           collisionLayer == 0u &&
           walkable &&
           buildable &&
           !blocksVision &&
           !hazard &&
           !liquid &&
           !ramp &&
           std::fabs(moveCost - 1.0f) < 1e-4f &&
           terrainTag.empty() &&
           terrainSet == 0 &&
           bitmask == 0;
}

std::uint32_t TileMetadataEntry::PackFlagsMask() const noexcept {
    std::uint32_t m = 0u;
    if (walkable) m |= (1u << 0u);
    if (buildable) m |= (1u << 1u);
    if (blocksVision) m |= (1u << 2u);
    if (hazard) m |= (1u << 3u);
    if (liquid) m |= (1u << 4u);
    if (ramp) m |= (1u << 5u);
    if (oneWay) m |= (1u << 6u);
    return m;
}

const TileMetadataEntry* TextureImportSettings::FindTile(int tileId) const noexcept {
    if (tileId <= 0) return nullptr;
    for (const auto& t : tiles) {
        if (t.tileId == tileId) return &t;
    }
    return nullptr;
}

TileMetadataEntry* TextureImportSettings::FindTileMutable(int tileId) noexcept {
    if (tileId <= 0) return nullptr;
    for (auto& t : tiles) {
        if (t.tileId == tileId) return &t;
    }
    return nullptr;
}

TileMetadataEntry& TextureImportSettings::GetOrCreateTile(int tileId) {
    if (auto* ex = FindTileMutable(tileId)) return *ex;
    TileMetadataEntry e{};
    e.tileId = tileId;
    tiles.push_back(std::move(e));
    return tiles.back();
}

void TextureImportSettings::UpsertTile(const TileMetadataEntry& entry) {
    if (entry.tileId <= 0) return;
    if (auto* ex = FindTileMutable(entry.tileId)) {
        *ex = entry;
    } else {
        tiles.push_back(entry);
    }
    std::sort(tiles.begin(), tiles.end(), [](const TileMetadataEntry& a, const TileMetadataEntry& b) {
        return a.tileId < b.tileId;
    });
}

void TextureImportSettings::PruneDefaultTiles() {
    tiles.erase(
        std::remove_if(tiles.begin(), tiles.end(), [](const TileMetadataEntry& t) {
            return t.tileId <= 0 || t.IsDefault();
        }),
        tiles.end());
}

std::vector<SpriteSliceRect> SpriteSheetSlicer::SliceGrid(
    int texW,
    int texH,
    int cols,
    int rows,
    int padding,
    int margin,
    std::string_view namePrefix) {
    std::vector<SpriteSliceRect> slices;
    if (texW <= 0 || texH <= 0 || cols <= 0 || rows <= 0 || padding < 0 || margin < 0) return slices;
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

void SpriteSheetSlicer::RecomputeSliceUvs(SpriteSliceRect& rect, int texW, int texH) noexcept {
    if (texW <= 0 || texH <= 0) return;
    rect.pxX = std::clamp(rect.pxX, 0, texW - 1);
    rect.pxY = std::clamp(rect.pxY, 0, texH - 1);
    rect.pxW = std::clamp(rect.pxW, 1, texW - rect.pxX);
    rect.pxH = std::clamp(rect.pxH, 1, texH - rect.pxY);
    rect.pivotX = std::isfinite(rect.pivotX) ? std::clamp(rect.pivotX, 0.0f, 1.0f) : 0.5f;
    rect.pivotY = std::isfinite(rect.pivotY) ? std::clamp(rect.pivotY, 0.0f, 1.0f) : 0.5f;
    const float invW = 1.0f / static_cast<float>(texW);
    const float invH = 1.0f / static_cast<float>(texH);
    rect.u0 = static_cast<float>(rect.pxX) * invW;
    rect.v0 = static_cast<float>(rect.pxY) * invH;
    rect.u1 = static_cast<float>(rect.pxX + rect.pxW) * invW;
    rect.v1 = static_cast<float>(rect.pxY + rect.pxH) * invH;
}

std::vector<SpriteSliceRect> SpriteSheetSlicer::SliceByCellSize(
    int texW,
    int texH,
    int cellW,
    int cellH,
    int padding,
    int margin,
    int offsetX,
    int offsetY,
    bool skipEmpty,
    const std::uint8_t* rgbaData,
    std::uint8_t alphaThreshold,
    std::string_view namePrefix) {
    std::vector<SpriteSliceRect> slices;
    if (texW <= 0 || texH <= 0 || cellW <= 0 || cellH <= 0 || padding < 0 || margin < 0) return slices;
    const int startX = std::max(0, margin + offsetX);
    const int startY = std::max(0, margin + offsetY);
    const int availW = texW - margin - startX;
    const int availH = texH - margin - startY;
    if (availW < cellW || availH < cellH) return slices;

    const int strideX = cellW + padding;
    const int strideY = cellH + padding;
    const int cols = 1 + (availW - cellW) / std::max(1, strideX);
    const int rows = 1 + (availH - cellH) / std::max(1, strideY);
    if (cols <= 0 || rows <= 0 || cols * rows > 4096) return slices;

    const std::string pfx = namePrefix.empty() ? std::string("sprite_") : std::string(namePrefix);
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const int px = startX + c * strideX;
            const int py = startY + r * strideY;
            if (px + cellW > texW || py + cellH > texH) continue;
            if (skipEmpty && rgbaData != nullptr) {
                bool hasOpaque = false;
                for (int y = py; y < py + cellH && !hasOpaque; ++y) {
                    const std::uint8_t* rowPtr = rgbaData + static_cast<std::size_t>(y) * static_cast<std::size_t>(texW) * 4u;
                    for (int x = px; x < px + cellW; ++x) {
                        if (rowPtr[static_cast<std::size_t>(x) * 4u + 3u] > alphaThreshold) {
                            hasOpaque = true;
                            break;
                        }
                    }
                }
                if (!hasOpaque) continue;
            }
            SpriteSliceRect rect{};
            rect.name = pfx + std::to_string(r) + "_" + std::to_string(c);
            rect.pxX = px;
            rect.pxY = py;
            rect.pxW = cellW;
            rect.pxH = cellH;
            rect.pivotX = 0.5f;
            rect.pivotY = 0.5f;
            RecomputeSliceUvs(rect, texW, texH);
            slices.push_back(std::move(rect));
        }
    }
    return slices;
}

std::vector<SpriteSliceRect> SpriteSheetSlicer::AutoSliceByAlpha(
    const std::uint8_t* rgbaData,
    int texW,
    int texH,
    std::uint8_t alphaThreshold,
    int minSizePx,
    int mergeGapPx,
    std::string_view namePrefix) {
    std::vector<SpriteSliceRect> slices;
    if (!rgbaData || texW <= 0 || texH <= 0) return slices;
    const int minSz = std::max(1, minSizePx);
    const int gap = std::clamp(mergeGapPx, 0, 16);
    const std::size_t totalPx = static_cast<std::size_t>(texW) * static_cast<std::size_t>(texH);
    std::vector<std::uint8_t> visited(totalPx, 0u);
    std::vector<int> queue;
    queue.reserve(4096u);

    struct Box { int x0, y0, x1, y1; };
    std::vector<Box> boxes;

    for (int y = 0; y < texH; ++y) {
        for (int x = 0; x < texW; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(texW) + static_cast<std::size_t>(x);
            if (visited[idx] || rgbaData[idx * 4u + 3u] <= alphaThreshold) continue;

            visited[idx] = 1u;
            queue.clear();
            queue.push_back(static_cast<int>(idx));
            int minX = x, maxX = x, minY = y, maxY = y;

            for (std::size_t qi = 0u; qi < queue.size(); ++qi) {
                const int cur = queue[qi];
                const int cx = cur % texW;
                const int cy = cur / texW;
                if (cx < minX) minX = cx;
                if (cx > maxX) maxX = cx;
                if (cy < minY) minY = cy;
                if (cy > maxY) maxY = cy;

                const int ny0 = std::max(0, cy - 1);
                const int ny1 = std::min(texH - 1, cy + 1);
                const int nx0 = std::max(0, cx - 1);
                const int nx1 = std::min(texW - 1, cx + 1);
                for (int ny = ny0; ny <= ny1; ++ny) {
                    const std::size_t rowBase = static_cast<std::size_t>(ny) * static_cast<std::size_t>(texW);
                    for (int nx = nx0; nx <= nx1; ++nx) {
                        const std::size_t nIdx = rowBase + static_cast<std::size_t>(nx);
                        if (!visited[nIdx] && rgbaData[nIdx * 4u + 3u] > alphaThreshold) {
                            visited[nIdx] = 1u;
                            queue.push_back(static_cast<int>(nIdx));
                        }
                    }
                }
            }

            const int bw = maxX - minX + 1;
            const int bh = maxY - minY + 1;
            if (bw >= minSz && bh >= minSz) {
                boxes.push_back({minX, minY, maxX + 1, maxY + 1});
            }
        }
    }

    if (gap > 0 && boxes.size() > 1u) {
        bool mergedAny = true;
        while (mergedAny && boxes.size() > 1u) {
            mergedAny = false;
            const std::size_t n = boxes.size();
            std::vector<std::size_t> parent(n);
            for (std::size_t i = 0u; i < n; ++i) parent[i] = i;
            auto findRoot = [&](std::size_t x) {
                while (parent[x] != x) {
                    parent[x] = parent[parent[x]];
                    x = parent[x];
                }
                return x;
            };
            std::vector<std::size_t> order(n);
            for (std::size_t i = 0u; i < n; ++i) order[i] = i;
            std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                return boxes[a].x0 < boxes[b].x0;
            });
            for (std::size_t oi = 0u; oi < n; ++oi) {
                const std::size_t i = order[oi];
                const Box& a = boxes[i];
                for (std::size_t oj = oi + 1u; oj < n; ++oj) {
                    const std::size_t j = order[oj];
                    const Box& b = boxes[j];
                    if (b.x0 > a.x1 + gap) break;
                    if (!(a.y1 + gap < b.y0 || b.y1 + gap < a.y0)) {
                        const std::size_t ri = findRoot(i);
                        const std::size_t rj = findRoot(j);
                        if (ri != rj) {
                            parent[rj] = ri;
                            mergedAny = true;
                        }
                    }
                }
            }
            if (mergedAny) {
                std::vector<Box> nextBoxes;
                nextBoxes.reserve(n);
                std::vector<std::size_t> rootToOut(n, n);
                for (std::size_t i = 0u; i < n; ++i) {
                    const std::size_t r = findRoot(i);
                    if (rootToOut[r] == n) {
                        rootToOut[r] = nextBoxes.size();
                        nextBoxes.push_back(boxes[i]);
                    } else {
                        Box& dst = nextBoxes[rootToOut[r]];
                        dst.x0 = std::min(dst.x0, boxes[i].x0);
                        dst.y0 = std::min(dst.y0, boxes[i].y0);
                        dst.x1 = std::max(dst.x1, boxes[i].x1);
                        dst.y1 = std::max(dst.y1, boxes[i].y1);
                    }
                }
                boxes = std::move(nextBoxes);
            }
        }
    }

    std::sort(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) {
        const int aCy = (a.y0 + a.y1) / 2;
        const int bCy = (b.y0 + b.y1) / 2;
        const int rowTol = std::max(8, std::min(a.y1 - a.y0, b.y1 - b.y0) / 2);
        if (std::abs(aCy - bCy) > rowTol) return a.y0 < b.y0;
        if (a.x0 != b.x0) return a.x0 < b.x0;
        return a.y0 < b.y0;
    });

    const std::string pfx = namePrefix.empty() ? std::string("sprite_") : std::string(namePrefix);
    slices.reserve(boxes.size());
    for (std::size_t i = 0u; i < boxes.size(); ++i) {
        SpriteSliceRect rect{};
        rect.name = pfx + std::to_string(i);
        rect.pxX = boxes[i].x0;
        rect.pxY = boxes[i].y0;
        rect.pxW = boxes[i].x1 - boxes[i].x0;
        rect.pxH = boxes[i].y1 - boxes[i].y0;
        rect.pivotX = 0.5f;
        rect.pivotY = 0.5f;
        RecomputeSliceUvs(rect, texW, texH);
        slices.push_back(std::move(rect));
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
    if (texW <= 0 || texH <= 0 || left < 0 || right < 0 || top < 0 || bottom < 0) return slices;
    if (left + right > texW || top + bottom > texH) return slices;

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
        std::snprintf(buf, sizeof(buf), "px=%d,%d,%d,%d uv=%.6f,%.6f,%.6f,%.6f pivot=%.4f,%.4f\n",
                      s.pxX, s.pxY, s.pxW, s.pxH, s.u0, s.v0, s.u1, s.v1, s.pivotX, s.pivotY);
        out += "slice name=\"" + SanitizeQuote(s.name) + "\" " + buf;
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
    int parsedW = 0, parsedH = 0;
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
        } else if (line.rfind("slice ", 0) == 0) {
            SpriteSliceRect rect{};
            rect.name = ExtractQuoted(line, "name");
            int px[4]{};
            float uv[4]{};
            if (!ExtractTuple4Ints(line, "px", px) || !ExtractTuple4Floats(line, "uv", uv)) return false;
            rect.pxX = px[0]; rect.pxY = px[1]; rect.pxW = px[2]; rect.pxH = px[3];
            rect.u0 = uv[0]; rect.v0 = uv[1]; rect.u1 = uv[2]; rect.v1 = uv[3];
            float piv[2]{0.5f, 0.5f};
            if (ExtractTuple2Floats(line, "pivot", piv)) {
                rect.pivotX = piv[0];
                rect.pivotY = piv[1];
            }
            if (!rect.name.empty()) outSlices.push_back(std::move(rect));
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
    TextureImportSettings existing{};
    bool hasExisting = false;
    {
        std::ifstream ifs(importFilePath, std::ios::binary);
        if (ifs.is_open()) {
            std::ostringstream ss;
            ss << ifs.rdbuf();
            if (ParseTextureImportFromText(ss.str(), existing)) {
                hasExisting = !existing.guid.empty() || !existing.importer.empty();
            }
        }
    }
    if (hasExisting) {
        existing.slices = slices;
        if (texW > 0) existing.texW = texW;
        if (texH > 0) existing.texH = texH;
        return SaveTextureImportSidecar(importFilePath, existing, outError);
    }
    std::error_code ec;
    if (importFilePath.has_parent_path()) std::filesystem::create_directories(importFilePath.parent_path(), ec);
    std::ofstream ofs(importFilePath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) *outError = "Failed to open import sidecar for writing";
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
        if (outError) *outError = "Failed to open import sidecar";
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

std::string SpriteSheetSlicer::SerializeTextureImportToText(const TextureImportSettings& settings) {
    std::string out = "@aero-import version=1\n";
    if (!settings.guid.empty()) out += "guid=" + settings.guid + "\n";
    out += "importer=" + (settings.importer.empty() ? std::string("texture2d") : settings.importer) + "\n";
    out += "filter=" + std::string((settings.filter == "nearest" || settings.filter == "Nearest") ? "nearest" : "linear") + "\n";
    out += "wrap=" + std::string((settings.wrap == "clamp" || settings.wrap == "Clamp") ? "clamp" : "repeat") + "\n";
    out += std::string("srgb=") + (settings.srgb ? "true" : "false") + "\n";
    char ppuBuf[64];
    const float ppu = (settings.pixelsPerUnit > 0.0f && std::isfinite(settings.pixelsPerUnit)) ? settings.pixelsPerUnit : 100.0f;
    std::snprintf(ppuBuf, sizeof(ppuBuf), "ppu=%.4f\n", ppu);
    out += ppuBuf;
    if (settings.gridCols > 0) out += "gridCols=" + std::to_string(settings.gridCols) + "\n";
    if (settings.gridRows > 0) out += "gridRows=" + std::to_string(settings.gridRows) + "\n";
    if (!settings.slices.empty() || settings.texW > 0 || settings.texH > 0) {
        out += SerializeSlicesToText(settings.slices, settings.texW, settings.texH);
    }
    bool anyCustomTile = false;
    for (const auto& tm : settings.tiles) {
        if (tm.tileId > 0 && !tm.IsDefault()) {
            anyCustomTile = true;
            break;
        }
    }
    if (anyCustomTile) {
        out += "@aero-tileset version=1 cols=" + std::to_string(std::max(0, settings.gridCols)) +
               " rows=" + std::to_string(std::max(0, settings.gridRows)) + "\n";
        std::vector<TileMetadataEntry> sorted = settings.tiles;
        std::sort(sorted.begin(), sorted.end(), [](const TileMetadataEntry& a, const TileMetadataEntry& b) {
            return a.tileId < b.tileId;
        });
        for (const auto& tm : sorted) {
            if (tm.tileId <= 0 || tm.IsDefault()) continue;
            char buf[256]{};
            out += "tile id=" + std::to_string(tm.tileId);
            if (!tm.name.empty()) {
                out += " name=\"" + SanitizeQuote(tm.name) + "\"";
            }
            out += std::string(" col=") + CollisionKindToToken(tm.collisionShape);
            if (tm.collisionShape == TileCollisionShapeKind::CustomRect) {
                std::snprintf(buf, sizeof(buf), " box=%.3f,%.3f,%.3f,%.3f",
                    tm.colBoxX, tm.colBoxY, tm.colBoxW, tm.colBoxH);
                out += buf;
            }
            if (!tm.colPolygon.empty()) {
                out += " poly=";
                for (std::size_t pi = 0u; pi < tm.colPolygon.size(); ++pi) {
                    if (pi > 0u) out.push_back(',');
                    std::snprintf(buf, sizeof(buf), "%.3f", tm.colPolygon[pi]);
                    out += buf;
                }
            }
            out += std::string(" oneway=") + (tm.oneWay ? "1" : "0");
            if (tm.collisionLayer != 0u) out += " clayer=" + std::to_string(tm.collisionLayer);
            out += std::string(" walk=") + (tm.walkable ? "1" : "0");
            out += std::string(" build=") + (tm.buildable ? "1" : "0");
            out += std::string(" vis=") + (tm.blocksVision ? "1" : "0");
            out += std::string(" haz=") + (tm.hazard ? "1" : "0");
            out += std::string(" liq=") + (tm.liquid ? "1" : "0");
            out += std::string(" ramp=") + (tm.ramp ? "1" : "0");
            std::snprintf(buf, sizeof(buf), " cost=%.2f", tm.moveCost);
            out += buf;
            if (!tm.terrainTag.empty()) {
                out += " tag=\"" + SanitizeQuote(tm.terrainTag) + "\"";
            }
            if (tm.terrainSet > 0) out += " tset=" + std::to_string(tm.terrainSet);
            if (tm.bitmask > 0) out += " bits=" + std::to_string(tm.bitmask);
            out.push_back('\n');
        }
    }
    return out;
}

bool SpriteSheetSlicer::ParseTextureImportFromText(std::string_view text, TextureImportSettings& outSettings) {
    outSettings = TextureImportSettings{};
    bool sawImport = false, sawSprite = false;
    std::size_t pos = 0u;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;
        if (line.rfind("@aero-import", 0) == 0) sawImport = true;
        else if (line.rfind("@aero-spritesheet", 0) == 0) {
            sawSprite = true;
            outSettings.texW = ExtractInt(line, "tex_w", 0);
            outSettings.texH = ExtractInt(line, "tex_h", 0);
        } else if (line.rfind("guid=", 0) == 0) outSettings.guid = std::string(TrimSv(line.substr(5u)));
        else if (line.rfind("importer=", 0) == 0) outSettings.importer = std::string(TrimSv(line.substr(9u)));
        else if (line.rfind("filter=", 0) == 0) {
            sawImport = true;
            const auto v = TrimSv(line.substr(7u));
            outSettings.filter = (v == "nearest" || v == "Nearest") ? "nearest" : "linear";
        } else if (line.rfind("wrap=", 0) == 0) {
            sawImport = true;
            const auto v = TrimSv(line.substr(5u));
            outSettings.wrap = (v == "clamp" || v == "Clamp") ? "clamp" : "repeat";
        } else if (line.rfind("srgb=", 0) == 0) {
            const auto v = TrimSv(line.substr(5u));
            outSettings.srgb = (v == "true" || v == "1");
        } else if (line.rfind("ppu=", 0) == 0) {
            sawImport = true;
            const std::string tmp(TrimSv(line.substr(4u)));
            char* ep = nullptr;
            const float f = std::strtof(tmp.c_str(), &ep);
            if (ep != tmp.c_str() && f > 0.0f && std::isfinite(f)) outSettings.pixelsPerUnit = f;
        } else if (line.rfind("texW=", 0) == 0) {
            sawImport = true;
            const int v = std::atoi(std::string(TrimSv(line.substr(5u))).c_str());
            if (v > 0) outSettings.texW = v;
        } else if (line.rfind("texH=", 0) == 0) {
            sawImport = true;
            const int v = std::atoi(std::string(TrimSv(line.substr(5u))).c_str());
            if (v > 0) outSettings.texH = v;
        } else if (line.rfind("gridCols=", 0) == 0) {
            sawImport = true;
            const int v = std::atoi(std::string(TrimSv(line.substr(9u))).c_str());
            if (v > 0) outSettings.gridCols = std::clamp(v, 1, 256);
        } else if (line.rfind("gridRows=", 0) == 0) {
            sawImport = true;
            const int v = std::atoi(std::string(TrimSv(line.substr(9u))).c_str());
            if (v > 0) outSettings.gridRows = std::clamp(v, 1, 256);
        } else if (line.rfind("@aero-tileset", 0) == 0) {
            sawImport = true;
            const int gc = ExtractInt(line, "cols", 0);
            const int gr = ExtractInt(line, "rows", 0);
            if (gc > 0 && outSettings.gridCols <= 0) outSettings.gridCols = std::clamp(gc, 1, 256);
            if (gr > 0 && outSettings.gridRows <= 0) outSettings.gridRows = std::clamp(gr, 1, 256);
        } else if (line.rfind("tile ", 0) == 0 || line.rfind("@tile ", 0) == 0) {
            sawImport = true;
            TileMetadataEntry tm{};
            tm.tileId = ExtractInt(line, "id", 0);
            if (tm.tileId > 0) {
                tm.name = ExtractQuoted(line, "name");
                tm.collisionShape = CollisionTokenToKind(ExtractToken(line, "col"));
                float bx[4]{0.0f, 0.0f, 1.0f, 1.0f};
                if (ExtractTuple4Floats(line, "box", bx)) {
                    tm.colBoxX = std::clamp(bx[0], 0.0f, 1.0f);
                    tm.colBoxY = std::clamp(bx[1], 0.0f, 1.0f);
                    tm.colBoxW = std::clamp(bx[2], 0.05f, 1.0f - tm.colBoxX);
                    tm.colBoxH = std::clamp(bx[3], 0.05f, 1.0f - tm.colBoxY);
                }
                const std::string_view pTok = ExtractToken(line, "poly");
                if (!pTok.empty()) {
                    std::size_t pp = 0u;
                    while (pp <= pTok.size()) {
                        const std::size_t cm = pTok.find(',', pp);
                        const std::string part(cm == std::string_view::npos ? pTok.substr(pp) : pTok.substr(pp, cm - pp));
                        char* ep = nullptr;
                        const float v = std::strtof(part.c_str(), &ep);
                        if (ep != part.c_str() && std::isfinite(v)) tm.colPolygon.push_back(std::clamp(v, 0.0f, 1.0f));
                        if (cm == std::string_view::npos) break;
                        pp = cm + 1u;
                    }
                }
                tm.oneWay = ExtractBool(line, "oneway", false);
                tm.collisionLayer = static_cast<std::uint32_t>(std::max(0, ExtractInt(line, "clayer", 0)));
                tm.walkable = ExtractBool(line, "walk", true);
                tm.buildable = ExtractBool(line, "build", true);
                tm.blocksVision = ExtractBool(line, "vis", false);
                tm.hazard = ExtractBool(line, "haz", false);
                tm.liquid = ExtractBool(line, "liq", false);
                tm.ramp = ExtractBool(line, "ramp", false);
                tm.moveCost = std::max(0.0f, ExtractFloat(line, "cost", 1.0f));
                tm.terrainTag = ExtractQuoted(line, "tag");
                tm.terrainSet = std::max(0, ExtractInt(line, "tset", 0));
                tm.bitmask = std::max(0, ExtractInt(line, "bits", 0));
                outSettings.UpsertTile(tm);
            }
        } else if (line.rfind("slice ", 0) == 0) {
            SpriteSliceRect rect{};
            rect.name = ExtractQuoted(line, "name");
            int px[4]{};
            float uv[4]{};
            if (!ExtractTuple4Ints(line, "px", px) || !ExtractTuple4Floats(line, "uv", uv)) return false;
            rect.pxX = px[0]; rect.pxY = px[1]; rect.pxW = px[2]; rect.pxH = px[3];
            rect.u0 = uv[0]; rect.v0 = uv[1]; rect.u1 = uv[2]; rect.v1 = uv[3];
            float piv[2]{0.5f, 0.5f};
            if (ExtractTuple2Floats(line, "pivot", piv)) {
                rect.pivotX = piv[0];
                rect.pivotY = piv[1];
            }
            if (!rect.name.empty()) outSettings.slices.push_back(std::move(rect));
        }
    }
    return sawImport || sawSprite || !outSettings.guid.empty();
}

bool SpriteSheetSlicer::SaveTextureImportSidecar(
    const std::filesystem::path& importFilePath,
    const TextureImportSettings& settings,
    std::string* outError) {
    if (importFilePath.empty()) {
        if (outError) *outError = "Import sidecar path cannot be empty";
        return false;
    }
    TextureImportSettings merged = settings;
    {
        std::ifstream ifs(importFilePath, std::ios::binary);
        if (ifs.is_open()) {
            std::ostringstream ss;
            ss << ifs.rdbuf();
            TextureImportSettings existing{};
            if (ParseTextureImportFromText(ss.str(), existing)) {
                if (merged.guid.empty() && !existing.guid.empty()) merged.guid = existing.guid;
                if (merged.importer.empty() && !existing.importer.empty()) merged.importer = existing.importer;
            }
        }
    }
    std::error_code ec;
    if (importFilePath.has_parent_path()) std::filesystem::create_directories(importFilePath.parent_path(), ec);
    std::ofstream ofs(importFilePath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) *outError = "Failed to open import sidecar for writing";
        return false;
    }
    const std::string text = SerializeTextureImportToText(merged);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    return ofs.good();
}

bool SpriteSheetSlicer::LoadTextureImportSidecar(
    const std::filesystem::path& importFilePath,
    TextureImportSettings& outSettings,
    std::string* outError) {
    std::ifstream ifs(importFilePath, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Failed to open import sidecar";
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    if (!ParseTextureImportFromText(ss.str(), outSettings)) {
        if (outError) *outError = "Invalid texture import sidecar format";
        return false;
    }
    return true;
}

} // namespace aero_studio
