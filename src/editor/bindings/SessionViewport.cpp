#include "SessionInternal.hpp"
#include "TilemapReplayUiScope.hpp"
#include "NativeGameCursor.hpp"
#include "aero_engine/navigation/MinitilePath2D.hpp"
#include <charconv>
#include <map>
#include <cstring>

#include "aero/render/PagedRenderTree.hpp"
#include "aero/render/SoftwareRasterizer.hpp"
#include "aero/render/UIResourceStore.hpp"
#include "aero/render/ImageAtlas.hpp"
#include "aero/motion/MotionVisualExtension.hpp"
#include "aero_studio/motion/MotionLiveEditSession.hpp"
#include "aero/visual/VisualRenderAdapter.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace aero_studio {

using namespace detail;

namespace {

using TerrainNavMasks = std::map<std::pair<int, int>, std::uint16_t>;

TerrainNavMasks ReadTerrainNavMasks(const bridge::SchemaDocumentModel& doc, std::uint64_t layer) {
    TerrainNavMasks masks;
    const std::string text = doc.GetPropertyValue(layer, "TilemapLayer", "NavigationMasks");
    auto readInt = [](std::string_view s, int& n) {
        const auto result = std::from_chars(s.data(), s.data() + s.size(), n);
        return result.ec == std::errc{} && result.ptr == s.data() + s.size();
    };
    for (std::string_view tail(text); !tail.empty();) {
        const auto semi = tail.find(';');
        const auto token = tail.substr(0, semi);
        const auto comma = token.find(',');
        const auto bar = token.find('|');
        int x = 0, y = 0, bits = 0;
        if (comma != std::string_view::npos && bar != std::string_view::npos && comma < bar &&
            readInt(token.substr(0, comma), x) && readInt(token.substr(comma + 1, bar - comma - 1), y) &&
            readInt(token.substr(bar + 1), bits) && bits >= 0 && bits <= 65535) {
            masks[{x, y}] = static_cast<std::uint16_t>(bits);
        }
        if (semi == std::string_view::npos) break;
        tail.remove_prefix(semi + 1);
    }
    return masks;
}

std::string FormatTerrainNavMasks(const TerrainNavMasks& masks) {
    std::string text;
    for (const auto& entry : masks) {
        if (!text.empty()) text += ';';
        text += std::to_string(entry.first.first) + "," + std::to_string(entry.first.second)
            + "|" + std::to_string(entry.second);
    }
    return text;
}

std::uint16_t TerrainNavMaskAt(const bridge::SchemaDocumentModel& doc, std::uint64_t layer,
                              const TilemapDocInfo& info, const TerrainNavMasks& masks, int x, int y) {
    const auto found = masks.find({x, y});
    if (found != masks.end()) return found->second;
    int id = 0;
    std::uint32_t flags = 0u;
    ReadTilemapLayerCellAndFlags(doc, layer, 0, info.width, info.height, x, y, id, flags);
    if (!aero_engine::IsTerrainPermissionCell(id)) return 0;
    bool invert = false;
    const auto poly = ReadCellEffectiveNavPolygon(doc, layer, x, y, flags, invert);
    unsigned mask = 0;
    for (int sy = 0; sy < 4; ++sy) for (int sx = 0; sx < 4; ++sx) {
        const float u = (static_cast<float>(sx) + 0.5f) * 0.25f;
        const float v = (static_cast<float>(sy) + 0.5f) * 0.25f;
        bool inside = false;
        for (std::size_t i = 0, j = poly.size() - (poly.empty() ? 0u : 1u); i < poly.size(); j = i++) {
            const auto& a = poly[i]; const auto& b = poly[j];
            if ((a.y > v) != (b.y > v) && u < (b.x - a.x) * (v - a.y) / (b.y - a.y) + a.x) inside = !inside;
        }
        if (inside != invert) mask |= 1u << (sy * 4 + sx);
    }
    return static_cast<std::uint16_t>(mask);
}

bool IsTilemapCellOnlyDelta(const std::vector<StudioWorkbenchSession::TilemapPropDeltaEntry>& items) {
    return !items.empty() && std::all_of(items.begin(), items.end(), [](const auto& item) {
        const auto key = std::string_view(item.propKey);
        return (item.cardId == "TilemapLayer" || item.cardId == "Tilemap2D") &&
            (key == "Cells" || key == "CellFlags" || key == "CellElevations" ||
             key.compare(0, 6, "Chunk.") == 0);
    });
}

class TilemapChunkDeltaCommand final : public IEditorCommand {
public:
    using ApplyFn = std::function<void(const std::vector<StudioWorkbenchSession::TilemapPropDeltaEntry>&, bool forward)>;

    TilemapChunkDeltaCommand(
        std::string description,
        std::vector<StudioWorkbenchSession::TilemapPropDeltaEntry> deltas,
        ApplyFn applyFn)
        : description_(std::move(description))
        , deltas_(std::move(deltas))
        , applyFn_(std::move(applyFn)) {}

    bool Execute() override {
        if (firstExecute_) {
            firstExecute_ = false;
            return true;
        }
        if (applyFn_) applyFn_(deltas_, true);
        return true;
    }

    void Undo() override {
        if (applyFn_) applyFn_(deltas_, false);
    }

    [[nodiscard]] std::string Description() const override { return description_; }

private:
    std::string description_;
    std::vector<StudioWorkbenchSession::TilemapPropDeltaEntry> deltas_;
    ApplyFn applyFn_;
    bool firstExecute_ = true;
};

void SyncTilemapCellsToExternalBridge(
    bridge::ExternalProcessRuntimeBridge* extBridge,
    bool runtimeRunning,
    std::uint64_t targetId,
    int effLayer,
    const std::string& compName,
    const std::string& propName,
    const std::string& encodedCells,
    const TilemapDocInfo& info,
    const std::vector<int>& grid,
    int minModX,
    int minModY,
    int maxModX,
    int maxModY) {
    if (!extBridge || !extBridge->IsConnected() || runtimeRunning) return;
    const int chunkSz = std::max(info.width, info.height);
    if (chunkSz > 0 && chunkSz <= 64) {
        std::vector<int> chunk(static_cast<std::size_t>(chunkSz * chunkSz), 0);
        for (int y = 0; y < info.height; ++y) {
            for (int x = 0; x < info.width; ++x) {
                chunk[static_cast<std::size_t>(y * chunkSz + x)] = grid[static_cast<std::size_t>(y * info.width + x)];
            }
        }
        (void)extBridge->SyncPaintTileChunk(targetId, effLayer, 0, 0, chunkSz, chunk.data(), chunk.size());
    } else if (info.width > 0 && info.height > 0) {
        constexpr int kSubChunk = 16;
        const int sc0 = std::clamp(minModX, 0, info.width - 1) / kSubChunk;
        const int sc1 = std::clamp(maxModX, 0, info.width - 1) / kSubChunk;
        const int sr0 = std::clamp(minModY, 0, info.height - 1) / kSubChunk;
        const int sr1 = std::clamp(maxModY, 0, info.height - 1) / kSubChunk;
        std::vector<int> sub(static_cast<std::size_t>(kSubChunk * kSubChunk), 0);
        for (int sr = sr0; sr <= sr1; ++sr) {
            for (int sc = sc0; sc <= sc1; ++sc) {
                std::fill(sub.begin(), sub.end(), 0);
                for (int ly = 0; ly < kSubChunk; ++ly) {
                    const int gy = sr * kSubChunk + ly;
                    if (gy < 0 || gy >= info.height) continue;
                    for (int lx = 0; lx < kSubChunk; ++lx) {
                        const int gx = sc * kSubChunk + lx;
                        if (gx < 0 || gx >= info.width) continue;
                        sub[static_cast<std::size_t>(ly * kSubChunk + lx)] = grid[static_cast<std::size_t>(gy * info.width + gx)];
                    }
                }
                (void)extBridge->SyncPaintTileChunk(targetId, effLayer, sc, sr, kSubChunk, sub.data(), sub.size());
            }
        }
    }
    (void)extBridge->SyncPatchProperty(targetId, compName + "/" + propName, encodedCells);
}

[[nodiscard]] bool IsNavTilemapLayerName(std::string_view name) noexcept {
    if (name.empty()) return false;
    std::string low;
    low.reserve(name.size());
    for (unsigned char ch : name) {
        low.push_back(static_cast<char>(std::tolower(ch)));
    }
    return low.find("nav") != std::string::npos ||
           low.find("walk") != std::string::npos ||
           low.find("path") != std::string::npos ||
           low.find("block") != std::string::npos ||
           low.find("collision") != std::string::npos ||
           name.find("\xE5\xAF\xBC\xE8\x88\xAA") != std::string::npos ||
           name.find("\xE7\xA2\xB0\xE6\x92\x9E") != std::string::npos;
}

void ReadNodeScaleXY(
    const bridge::SchemaDocumentModel& doc,
    std::uint64_t nodeId,
    float& outSx,
    float& outSy) {
    const std::string sxS = doc.GetPropertyValue(nodeId, "Transform", "Scale.X");
    const std::string syS = doc.GetPropertyValue(nodeId, "Transform", "Scale.Y");
    outSx = sxS.empty() ? 1.0f : std::max(0.05f, std::fabs(std::strtof(sxS.c_str(), nullptr)));
    outSy = syS.empty() ? 1.0f : std::max(0.05f, std::fabs(std::strtof(syS.c_str(), nullptr)));
}

const char* GamePresetLabel(GameViewportPreset preset) noexcept {
    switch (preset) {
        case GameViewportPreset::FreeAspect: return "Free Aspect";
        case GameViewportPreset::Res1920x1080: return "16:9 (1920x1080)";
        case GameViewportPreset::Res1280x720: return "1280x720";
        case GameViewportPreset::Aspect16x10: return "16:10";
        case GameViewportPreset::Aspect4x3: return "4:3";
        case GameViewportPreset::Aspect9x16: return "9:16";
    }
    return "Free Aspect";
}

float GamePresetTargetAspect(GameViewportPreset preset) noexcept {
    switch (preset) {
        case GameViewportPreset::Res1920x1080: return 16.0f / 9.0f;
        case GameViewportPreset::Res1280x720: return 16.0f / 9.0f;
        case GameViewportPreset::Aspect16x10: return 16.0f / 10.0f;
        case GameViewportPreset::Aspect4x3: return 4.0f / 3.0f;
        case GameViewportPreset::Aspect9x16: return 9.0f / 16.0f;
        case GameViewportPreset::FreeAspect: default: return 0.0f;
    }
}

void FitAspectInside(float stageW, float stageH, float aspect, float& outW, float& outH) noexcept {
    if (aspect <= 0.0f || stageW <= 1.0f || stageH <= 1.0f) {
        outW = stageW;
        outH = stageH;
        return;
    }
    if (stageW / stageH > aspect) {
        outH = stageH;
        outW = stageH * aspect;
    } else {
        outW = stageW;
        outH = stageW / aspect;
    }
}

[[nodiscard]] inline float Vec3Dot(const StudioVec3& a, const StudioVec3& b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] inline StudioVec3 Vec3Cross(const StudioVec3& a, const StudioVec3& b) noexcept {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x};
}

[[nodiscard]] inline StudioVec3 Vec3Normalize(const StudioVec3& v, const StudioVec3& fallback) noexcept {
    const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len <= 1e-5f) return fallback;
    return {v.x / len, v.y / len, v.z / len};
}

void ComputeEntityOrthonormalBasis(
    float rxDeg,
    float ryDeg,
    float rzDeg,
    StudioVec3& outBx,
    StudioVec3& outBy,
    StudioVec3& outBz) noexcept {
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const float rx = rxDeg * kDegToRad;
    const float ry = ryDeg * kDegToRad;
    const float rz = rzDeg * kDegToRad;
    const float cx = std::cos(rx), sx = std::sin(rx);
    const float cy = std::cos(ry), sy = std::sin(ry);
    const float cz = std::cos(rz), sz = std::sin(rz);

    auto rotVec = [&](float vx, float vy, float vz) noexcept -> StudioVec3 {
        // R_y(-ry/yaw) * R_x(rx) * R_z(rz) — matches existing YZ convention when rx == 0
        const float x1 = vx * cz - vy * sz;
        const float y1 = vx * sz + vy * cz;
        const float z1 = vz;
        const float x2 = x1;
        const float y2 = y1 * cx - z1 * sx;
        const float z2 = y1 * sx + z1 * cx;
        return {
            x2 * cy + z2 * sy,
            y2,
            -x2 * sy + z2 * cy};
    };
    outBx = Vec3Normalize(rotVec(1.0f, 0.0f, 0.0f), {1.0f, 0.0f, 0.0f});
    outBy = Vec3Normalize(rotVec(0.0f, 1.0f, 0.0f), {0.0f, 1.0f, 0.0f});
    outBz = Vec3Normalize(rotVec(0.0f, 0.0f, 1.0f), {0.0f, 0.0f, 1.0f});
}

void ComputeViewportCameraRay(
    float normX,
    float normY,
    bool ortho2D,
    const StudioVec3& camPos,
    const StudioVec3& camTarget,
    float camFovDeg,
    float camOrthoHalfH,
    std::uint32_t vpW,
    std::uint32_t vpH,
    StudioVec3& outOrig,
    StudioVec3& outDir,
    StudioVec3& outCamFwd,
    StudioVec3& outCamRight,
    StudioVec3& outCamUp) noexcept {
    const float safeW = static_cast<float>(std::max<std::uint32_t>(vpW, 64u));
    const float safeH = static_cast<float>(std::max<std::uint32_t>(vpH, 64u));
    const float aspect = safeW / safeH;

    if (ortho2D) {
        const float halfH = std::clamp(camOrthoHalfH, 0.25f, 150.0f);
        outCamFwd = {0.0f, 0.0f, -1.0f};
        outCamRight = {1.0f, 0.0f, 0.0f};
        outCamUp = {0.0f, 1.0f, 0.0f};
        outOrig = {
            camTarget.x + (normX - 0.5f) * 2.0f * halfH * aspect,
            camTarget.y + (0.5f - normY) * 2.0f * halfH,
            camPos.z};
        outDir = {0.0f, 0.0f, -1.0f};
        return;
    }

    outCamFwd = Vec3Normalize(
        {camTarget.x - camPos.x, camTarget.y - camPos.y, camTarget.z - camPos.z},
        {0.0f, -0.35f, -0.93f});
    outCamRight = Vec3Normalize({-outCamFwd.z, 0.0f, outCamFwd.x}, {1.0f, 0.0f, 0.0f});
    outCamUp = Vec3Normalize(Vec3Cross(outCamRight, outCamFwd), {0.0f, 1.0f, 0.0f});

    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const float halfTan = std::tan(std::clamp(camFovDeg, 20.0f, 110.0f) * 0.5f * kDegToRad);
    const float ndcX = (normX - 0.5f) * 2.0f;
    const float ndcY = (0.5f - normY) * 2.0f;
    outOrig = camPos;
    outDir = Vec3Normalize(
        {outCamFwd.x + outCamRight.x * (ndcX * halfTan * aspect) + outCamUp.x * (ndcY * halfTan),
         outCamFwd.y + outCamRight.y * (ndcX * halfTan * aspect) + outCamUp.y * (ndcY * halfTan),
         outCamFwd.z + outCamRight.z * (ndcX * halfTan * aspect) + outCamUp.z * (ndcY * halfTan)},
        outCamFwd);
}

[[nodiscard]] StudioVec3 RayPlaneIntersectPoint(
    const StudioVec3& rayOrig,
    const StudioVec3& rayDir,
    const StudioVec3& planeOrigin,
    const StudioVec3& planeNormal,
    const StudioVec3& fallbackNormal) noexcept {
    StudioVec3 n = planeNormal;
    float denom = Vec3Dot(rayDir, n);
    if (std::fabs(denom) < 0.04f) {
        n = fallbackNormal;
        denom = Vec3Dot(rayDir, n);
        if (std::fabs(denom) < 1e-5f) {
            return planeOrigin;
        }
    }
    const StudioVec3 diff{
        planeOrigin.x - rayOrig.x,
        planeOrigin.y - rayOrig.y,
        planeOrigin.z - rayOrig.z};
    const float s = std::clamp(Vec3Dot(diff, n) / denom, -1000.0f, 1000.0f);
    return {
        rayOrig.x + rayDir.x * s,
        rayOrig.y + rayDir.y * s,
        rayOrig.z + rayDir.z * s};
}

[[nodiscard]] float RayClosestAxisParam(
    const StudioVec3& rayOrig,
    const StudioVec3& rayDir,
    const StudioVec3& axisOrigin,
    const StudioVec3& axisDir,
    const StudioVec3& camFwd) noexcept {
    const StudioVec3 w0{
        axisOrigin.x - rayOrig.x,
        axisOrigin.y - rayOrig.y,
        axisOrigin.z - rayOrig.z};
    const float b = Vec3Dot(axisDir, rayDir);
    const float d = Vec3Dot(axisDir, w0);
    const float e = Vec3Dot(rayDir, w0);
    const float denom = 1.0f - b * b;
    if (denom > 1e-3f) {
        return std::clamp((b * e - d) / denom, -500.0f, 500.0f);
    }
    const StudioVec3 hit = RayPlaneIntersectPoint(rayOrig, rayDir, axisOrigin, camFwd, camFwd);
    return Vec3Dot(
        {hit.x - axisOrigin.x, hit.y - axisOrigin.y, hit.z - axisOrigin.z},
        axisDir);
}

struct MotionViewportFit {
    float originX = 0.0f;
    float originY = 0.0f;
    float scale = 1.0f;
    float abW = 500.0f;
    float abH = 500.0f;
};

[[nodiscard]] MotionViewportFit ComputeMotionViewportFit(
    std::uint32_t vpW,
    std::uint32_t vpH,
    float abW,
    float abH,
    float zoom = 1.0f,
    float panX = 0.0f,
    float panY = 0.0f) noexcept {
    MotionViewportFit fit{};
    fit.abW = std::max(1.0f, abW);
    fit.abH = std::max(1.0f, abH);
    const float w = static_cast<float>(std::max<std::uint32_t>(vpW, 64u));
    const float h = static_cast<float>(std::max<std::uint32_t>(vpH, 64u));
    const float availW = w * 0.84f;
    const float availH = h * 0.84f;
    fit.scale = std::min(availW / fit.abW, availH / fit.abH) * std::clamp(zoom, 0.25f, 4.0f);
    if (fit.scale <= 1e-4f) fit.scale = 1.0f;
    fit.originX = (w - fit.abW * fit.scale) * 0.5f + panX;
    fit.originY = (h - fit.abH * fit.scale) * 0.5f + panY;
    return fit;
}

void DrawRgbaLine(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    float x0f,
    float y0f,
    float x1f,
    float y1f,
    const StudioColor& col,
    int thickness = 1) noexcept {
    if (w == 0u || h == 0u || rgba.size() < static_cast<std::size_t>(w) * h * 4u) return;
    const std::uint8_t cr = static_cast<std::uint8_t>(std::clamp(col.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    const std::uint8_t cg = static_cast<std::uint8_t>(std::clamp(col.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    const std::uint8_t cb = static_cast<std::uint8_t>(std::clamp(col.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    const float alpha = std::clamp(col.a, 0.0f, 1.0f);
    if (alpha <= 0.01f) return;

    auto blendPx = [&](int px, int py) noexcept {
        if (px < 0 || py < 0 || px >= static_cast<int>(w) || py >= static_cast<int>(h)) return;
        const std::size_t off = (static_cast<std::size_t>(py) * w + static_cast<std::size_t>(px)) * 4u;
        const float inv = 1.0f - alpha;
        rgba[off + 0u] = static_cast<std::uint8_t>(std::clamp(cr * alpha + rgba[off + 0u] * inv, 0.0f, 255.0f));
        rgba[off + 1u] = static_cast<std::uint8_t>(std::clamp(cg * alpha + rgba[off + 1u] * inv, 0.0f, 255.0f));
        rgba[off + 2u] = static_cast<std::uint8_t>(std::clamp(cb * alpha + rgba[off + 2u] * inv, 0.0f, 255.0f));
        rgba[off + 3u] = 255u;
    };

    int x0 = static_cast<int>(std::lround(x0f));
    int y0 = static_cast<int>(std::lround(y0f));
    const int x1 = static_cast<int>(std::lround(x1f));
    const int y1 = static_cast<int>(std::lround(y1f));
    const int dx = std::abs(x1 - x0);
    const int dy = std::abs(y1 - y0);
    const int sx = (x0 < x1) ? 1 : -1;
    const int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    const int r = std::max(0, thickness / 2);
    for (int guard = 0; guard < 8192; ++guard) {
        for (int oy = -r; oy <= r; ++oy) {
            for (int ox = -r; ox <= r; ++ox) {
                blendPx(x0 + ox, y0 + oy);
            }
        }
        if (x0 == x1 && y0 == y1) break;
        const int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

[[nodiscard]] float WrapAngleDelta(float a) noexcept {
    constexpr float kPi = 3.14159265f;
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

void BlendPixelRgba(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    int px,
    int py,
    std::uint8_t sr,
    std::uint8_t sg,
    std::uint8_t sb,
    float alpha) noexcept {
    if (px < 0 || py < 0 || px >= static_cast<int>(w) || py >= static_cast<int>(h)) return;
    if (alpha <= 0.005f) return;
    const std::size_t off = (static_cast<std::size_t>(py) * w + static_cast<std::size_t>(px)) * 4u;
    const float a = std::clamp(alpha, 0.0f, 1.0f);
    const float inv = 1.0f - a;
    rgba[off + 0u] = static_cast<std::uint8_t>(std::clamp(sr * a + rgba[off + 0u] * inv, 0.0f, 255.0f));
    rgba[off + 1u] = static_cast<std::uint8_t>(std::clamp(sg * a + rgba[off + 1u] * inv, 0.0f, 255.0f));
    rgba[off + 2u] = static_cast<std::uint8_t>(std::clamp(sb * a + rgba[off + 2u] * inv, 0.0f, 255.0f));
    rgba[off + 3u] = 255u;
}

void BlendPixelRgbaMode(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    int x,
    int y,
    std::uint8_t sr,
    std::uint8_t sg,
    std::uint8_t sb,
    float a,
    aero_engine::anim2d::Anim2DBlendMode mode) noexcept {
    if (x < 0 || y < 0 || x >= static_cast<int>(w) || y >= static_cast<int>(h) || a <= 0.001f) return;
    if (mode == aero_engine::anim2d::Anim2DBlendMode::Alpha) {
        BlendPixelRgba(rgba, w, h, x, y, sr, sg, sb, a);
        return;
    }
    const std::size_t off = (static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)) * 4u;
    if (mode == aero_engine::anim2d::Anim2DBlendMode::Additive) {
        rgba[off + 0u] = static_cast<std::uint8_t>(std::clamp(static_cast<float>(rgba[off + 0u]) + static_cast<float>(sr) * a, 0.0f, 255.0f));
        rgba[off + 1u] = static_cast<std::uint8_t>(std::clamp(static_cast<float>(rgba[off + 1u]) + static_cast<float>(sg) * a, 0.0f, 255.0f));
        rgba[off + 2u] = static_cast<std::uint8_t>(std::clamp(static_cast<float>(rgba[off + 2u]) + static_cast<float>(sb) * a, 0.0f, 255.0f));
        rgba[off + 3u] = 255u;
    } else if (mode == aero_engine::anim2d::Anim2DBlendMode::Multiply) {
        const float mr = (static_cast<float>(rgba[off + 0u]) * static_cast<float>(sr)) / 255.0f;
        const float mg = (static_cast<float>(rgba[off + 1u]) * static_cast<float>(sg)) / 255.0f;
        const float mb = (static_cast<float>(rgba[off + 2u]) * static_cast<float>(sb)) / 255.0f;
        const float inv = 1.0f - a;
        rgba[off + 0u] = static_cast<std::uint8_t>(std::clamp(mr * a + rgba[off + 0u] * inv, 0.0f, 255.0f));
        rgba[off + 1u] = static_cast<std::uint8_t>(std::clamp(mg * a + rgba[off + 1u] * inv, 0.0f, 255.0f));
        rgba[off + 2u] = static_cast<std::uint8_t>(std::clamp(mb * a + rgba[off + 2u] * inv, 0.0f, 255.0f));
        rgba[off + 3u] = 255u;
    }
}

float ComputeAnim2dStageSpanPx(const aero_engine::anim2d::Anim2DControllerAsset* asset, std::uint32_t activeClipIdx) noexcept {
    if (!asset) return 320.0f;
    const float ppu = std::max(1.0f, asset->pixelsPerUnit);
    float maxWorld = 1.6f;
    if (asset->hasBodyBox) {
        maxWorld = std::max(maxWorld, std::max(asset->bodyHalfW, asset->bodyHalfH) * 2.4f);
    }
    auto scanClip = [&](const aero_engine::anim2d::Anim2DClipDef& c) {
        for (const auto& vt : c.visualTracks) {
            for (const auto& vf : vt.frames) {
                if (vf.worldWidth > 1e-4f) maxWorld = std::max(maxWorld, vf.worldWidth);
                if (vf.worldHeight > 1e-4f) maxWorld = std::max(maxWorld, vf.worldHeight);
            }
        }
        for (const auto& m : c.mounts) {
            maxWorld = std::max(maxWorld, (std::fabs(m.x) + m.halfW) * 2.0f);
            maxWorld = std::max(maxWorld, (std::fabs(m.y) + m.halfH) * 2.0f);
            for (const auto& dk : m.dirKeys) {
                maxWorld = std::max(maxWorld, (std::fabs(dk.x) + (dk.halfW > 1e-4f ? dk.halfW : m.halfW)) * 2.0f);
                maxWorld = std::max(maxWorld, (std::fabs(dk.y) + (dk.halfH > 1e-4f ? dk.halfH : m.halfH)) * 2.0f);
            }
        }
    };
    if (activeClipIdx < asset->clips.size()) {
        scanClip(asset->clips[activeClipIdx]);
    } else {
        for (const auto& c : asset->clips) scanClip(c);
    }
    return std::clamp(maxWorld * ppu * 1.65f, 180.0f, 1024.0f);
}

struct StageResolvedMount2D {
    float x = 0.0f;
    float y = 0.0f;
    float rotDeg = 0.0f;
    float halfW = 0.35f;
    float halfH = 0.35f;
    bool visible = true;
    // Parent socket transform in stage-world space (for inverting attached mount drags)
    bool hasParentSocket = false;
    float parentX = 0.0f;
    float parentY = 0.0f;
    float parentRotDeg = 0.0f;
    float parentScaleX = 1.0f;
    float parentScaleY = 1.0f;
};

StageResolvedMount2D ResolveAnim2dMountForStage(
    const aero_engine::anim2d::Anim2DEvaluatedPose* pose,
    const aero_engine::anim2d::Anim2DClipDef& clip,
    const aero_engine::anim2d::Anim2DMountDef& m,
    float sampleT,
    bool previewFlipX) noexcept {
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    StageResolvedMount2D out{};
    out.x = m.x;
    out.y = m.y;
    out.rotDeg = m.rotationDeg;
    out.halfW = m.halfW;
    out.halfH = m.halfH;
    out.visible = m.visible;

    const std::uint32_t dirSlot = pose ? pose->dirSlotIndex : 0u;
    const bool poseMirrorX = pose ? pose->mirrorX : false;
    const bool effFlip = (poseMirrorX != previewFlipX) && m.inheritFlipX;

    // Helper to look up evaluated parent socket in stage coordinates (with previewFlipX applied)
    auto findParentSocket = [&](const std::string& parentName) -> const aero_engine::anim2d::Anim2DEvaluatedSocket* {
        if (!pose || parentName.empty()) return nullptr;
        for (const auto& sk : pose->sockets) {
            if (sk.name == parentName) return &sk;
        }
        return nullptr;
    };

    if (!m.attachMountName.empty()) {
        if (const auto* psk = findParentSocket(m.attachMountName)) {
            out.hasParentSocket = true;
            out.parentX = previewFlipX ? -psk->localX : psk->localX;
            out.parentY = psk->localY;
            out.parentRotDeg = previewFlipX ? -psk->rotationDeg : psk->rotationDeg;
            out.parentScaleX = psk->scaleX;
            out.parentScaleY = psk->scaleY;
            if (!psk->visible) out.visible = false;
        }
    }

    // AnchorPoint mounts are already fully evaluated (byDir + keyframes + parent) inside pose->sockets
    if (m.kind == aero_engine::anim2d::Anim2DMountKind::AnchorPoint && pose) {
        for (const auto& sk : pose->sockets) {
            if (sk.name == m.name) {
                out.x = previewFlipX ? -sk.localX : sk.localX;
                out.y = sk.localY;
                out.rotDeg = previewFlipX ? -sk.rotationDeg : sk.rotationDeg;
                out.visible = sk.visible;
                return out;
            }
        }
    }

    // 1. Evaluate byDir dirKeys (matching Anim2DRuntime::EvaluateMountLocal)
    if (m.byDir && !m.dirKeys.empty()) {
        const std::int32_t q = static_cast<std::int32_t>(dirSlot);
        const auto& keys = m.dirKeys;
        bool exact = false;
        for (const auto& dk : keys) {
            if (dk.dirIndex == q) {
                out.x = dk.x; out.y = dk.y; out.rotDeg = dk.rotationDeg;
                if (dk.halfW > 1e-4f) out.halfW = dk.halfW;
                if (dk.halfH > 1e-4f) out.halfH = dk.halfH;
                out.visible = out.visible && dk.visible;
                exact = true;
                break;
            }
        }
        if (!exact) {
            if (keys.size() == 1u || q <= keys.front().dirIndex) {
                const auto& k = keys.front();
                out.x = k.x; out.y = k.y; out.rotDeg = k.rotationDeg;
                if (k.halfW > 1e-4f) out.halfW = k.halfW;
                if (k.halfH > 1e-4f) out.halfH = k.halfH;
                out.visible = out.visible && k.visible;
            } else if (q >= keys.back().dirIndex) {
                const auto& k = keys.back();
                out.x = k.x; out.y = k.y; out.rotDeg = k.rotationDeg;
                if (k.halfW > 1e-4f) out.halfW = k.halfW;
                if (k.halfH > 1e-4f) out.halfH = k.halfH;
                out.visible = out.visible && k.visible;
            } else {
                for (std::size_t i = 0u; i + 1u < keys.size(); ++i) {
                    const auto& a = keys[i];
                    const auto& b = keys[i + 1u];
                    if (q >= a.dirIndex && q <= b.dirIndex) {
                        const float spanD = static_cast<float>(std::max(1, b.dirIndex - a.dirIndex));
                        const float t = static_cast<float>(q - a.dirIndex) / spanD;
                        out.x = a.x + (b.x - a.x) * t;
                        out.y = a.y + (b.y - a.y) * t;
                        const float diff = std::fmod(b.rotationDeg - a.rotationDeg + 540.0f, 360.0f) - 180.0f;
                        out.rotDeg = a.rotationDeg + diff * t;
                        const float hwA = (a.halfW > 1e-4f) ? a.halfW : m.halfW;
                        const float hwB = (b.halfW > 1e-4f) ? b.halfW : m.halfW;
                        const float hhA = (a.halfH > 1e-4f) ? a.halfH : m.halfH;
                        const float hhB = (b.halfH > 1e-4f) ? b.halfH : m.halfH;
                        out.halfW = hwA + (hwB - hwA) * t;
                        out.halfH = hhA + (hhB - hhA) * t;
                        out.visible = out.visible && ((t < 0.5f) ? a.visible : b.visible);
                        break;
                    }
                }
            }
        }
    }

    // 2. Evaluate track keyframes (additive on byDir, absolute otherwise)
    float scaleX = 1.0f, scaleY = 1.0f;
    if (!m.keyframes.empty()) {
        const bool hasDirBase = (m.byDir && !m.dirKeys.empty());
        aero_engine::anim2d::Anim2DTrackKeyframe fallback{};
        fallback.x = hasDirBase ? 0.0f : out.x;
        fallback.y = hasDirBase ? 0.0f : out.y;
        fallback.rotationDeg = hasDirBase ? 0.0f : out.rotDeg;
        const auto mkf = aero_engine::anim2d::EvaluateTrackKeyframes(m.keyframes, sampleT, fallback);
        if (hasDirBase) {
            out.x += mkf.x;
            out.y += mkf.y;
            out.rotDeg += mkf.rotationDeg;
        } else {
            out.x = mkf.x;
            out.y = mkf.y;
            out.rotDeg = mkf.rotationDeg;
        }
        scaleX = mkf.scaleX;
        scaleY = mkf.scaleY;
    }

    // 3. Apply mirror & compose with parent attachMountName socket (matching Anim2DRuntime::CollectWorldColliders)
    float lx = effFlip ? -out.x : out.x;
    float ly = out.y;
    float lrot = effFlip ? -out.rotDeg : out.rotDeg;
    if (out.hasParentSocket) {
        const float pr = out.parentRotDeg * kDegToRad;
        const float pc = std::cos(pr);
        const float ps = std::sin(pr);
        const float ox = lx * out.parentScaleX;
        const float oy = ly * out.parentScaleY;
        lx = out.parentX + (ox * pc - oy * ps);
        ly = out.parentY + (ox * ps + oy * pc);
        lrot = out.parentRotDeg + lrot;
        scaleX *= out.parentScaleX;
        scaleY *= out.parentScaleY;
    }
    out.x = lx;
    out.y = ly;
    out.rotDeg = lrot;
    out.halfW = std::max(0.01f, out.halfW * std::fabs(scaleX));
    out.halfH = std::max(0.01f, out.halfH * std::fabs(scaleY));
    return out;
}

void FillRgbaRect(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    float x0f,
    float y0f,
    float x1f,
    float y1f,
    const StudioColor& col) noexcept {
    const int x0 = std::max(0, static_cast<int>(std::floor(std::min(x0f, x1f))));
    const int y0 = std::max(0, static_cast<int>(std::floor(std::min(y0f, y1f))));
    const int x1 = std::min(static_cast<int>(w) - 1, static_cast<int>(std::ceil(std::max(x0f, x1f))));
    const int y1 = std::min(static_cast<int>(h) - 1, static_cast<int>(std::ceil(std::max(y0f, y1f))));
    const auto sr = static_cast<std::uint8_t>(std::clamp(col.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    const auto sg = static_cast<std::uint8_t>(std::clamp(col.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    const auto sb = static_cast<std::uint8_t>(std::clamp(col.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            BlendPixelRgba(rgba, w, h, x, y, sr, sg, sb, col.a);
        }
    }
}

struct Pt2D { float x = 0.0f; float y = 0.0f; };

void FillRgbaConvexQuad(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    const Pt2D* pts,
    int count,
    const StudioColor& col) noexcept {
    if (count < 3) return;
    float minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
    for (int i = 1; i < count; ++i) {
        minX = std::min(minX, pts[i].x);
        maxX = std::max(maxX, pts[i].x);
        minY = std::min(minY, pts[i].y);
        maxY = std::max(maxY, pts[i].y);
    }
    const int ix0 = std::max(0, static_cast<int>(std::floor(minX)));
    const int iy0 = std::max(0, static_cast<int>(std::floor(minY)));
    const int ix1 = std::min(static_cast<int>(w) - 1, static_cast<int>(std::ceil(maxX)));
    const int iy1 = std::min(static_cast<int>(h) - 1, static_cast<int>(std::ceil(maxY)));
    const auto sr = static_cast<std::uint8_t>(std::clamp(col.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    const auto sg = static_cast<std::uint8_t>(std::clamp(col.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    const auto sb = static_cast<std::uint8_t>(std::clamp(col.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    for (int y = iy0; y <= iy1; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = ix0; x <= ix1; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            bool inside = false;
            for (int i = 0, j = count - 1; i < count; j = i++) {
                const float yi = pts[i].y, yj = pts[j].y;
                const float xi = pts[i].x, xj = pts[j].x;
                if (((yi > py) != (yj > py)) &&
                    (px < (xj - xi) * (py - yi) / ((yj - yi) + 1e-6f) + xi)) {
                    inside = !inside;
                }
            }
            if (inside) {
                BlendPixelRgba(rgba, w, h, x, y, sr, sg, sb, col.a);
            }
        }
    }
}

void FillRgbaDisc(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    float cx,
    float cy,
    float radius,
    const StudioColor& col,
    bool radialFade = false) noexcept {
    if (radius <= 0.5f) return;
    const int ix0 = std::max(0, static_cast<int>(std::floor(cx - radius)));
    const int iy0 = std::max(0, static_cast<int>(std::floor(cy - radius)));
    const int ix1 = std::min(static_cast<int>(w) - 1, static_cast<int>(std::ceil(cx + radius)));
    const int iy1 = std::min(static_cast<int>(h) - 1, static_cast<int>(std::ceil(cy + radius)));
    const auto sr = static_cast<std::uint8_t>(std::clamp(col.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    const auto sg = static_cast<std::uint8_t>(std::clamp(col.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    const auto sb = static_cast<std::uint8_t>(std::clamp(col.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    const float r2 = radius * radius;
    for (int y = iy0; y <= iy1; ++y) {
        const float dy = (static_cast<float>(y) + 0.5f) - cy;
        for (int x = ix0; x <= ix1; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - cx;
            const float d2 = dx * dx + dy * dy;
            if (d2 <= r2) {
                float a = col.a;
                if (radialFade) {
                    const float t = 1.0f - std::sqrt(d2) / radius;
                    a *= t * t;
                }
                BlendPixelRgba(rgba, w, h, x, y, sr, sg, sb, a);
            }
        }
    }
}

void StrokeRgbaCircle(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    float cx,
    float cy,
    float radius,
    const StudioColor& col,
    int thickness = 2) noexcept {
    constexpr int kSegs = 28;
    constexpr float kTwoPi = 6.28318530f;
    for (int i = 0; i < kSegs; ++i) {
        const float a0 = (static_cast<float>(i) / kSegs) * kTwoPi;
        const float a1 = (static_cast<float>(i + 1) / kSegs) * kTwoPi;
        DrawRgbaLine(rgba, w, h,
            cx + std::cos(a0) * radius, cy + std::sin(a0) * radius,
            cx + std::cos(a1) * radius, cy + std::sin(a1) * radius,
            col, thickness);
    }
}

bool ProjectWorldToViewport(
    float wx, float wy, float wz,
    const StudioVec3& camPos,
    const StudioVec3& camTarget,
    float fovDeg,
    std::uint32_t vpW,
    std::uint32_t vpH,
    float& outX,
    float& outY,
    float& outDepth) noexcept {
    float fx = camTarget.x - camPos.x;
    float fy = camTarget.y - camPos.y;
    float fz = camTarget.z - camPos.z;
    const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (fl < 1e-4f) { fx = 0.0f; fy = -0.35f; fz = -0.93f; }
    else { fx /= fl; fy /= fl; fz /= fl; }

    // right = normalize(cross(forward, up(0,1,0))) = (-fz, 0, fx)
    float rx = -fz;
    float ry = 0.0f;
    float rz = fx;
    const float rl = std::sqrt(rx * rx + rz * rz);
    if (rl < 1e-4f) { rx = 1.0f; rz = 0.0f; }
    else { rx /= rl; rz /= rl; }

    // up = cross(right, forward)
    const float ux = ry * fz - rz * fy;
    const float uy = rz * fx - rx * fz;
    const float uz = rx * fy - ry * fx;

    const float dx = wx - camPos.x;
    const float dy = wy - camPos.y;
    const float dz = wz - camPos.z;
    const float cx = dx * rx + dy * ry + dz * rz;
    const float cy = dx * ux + dy * uy + dz * uz;
    const float cz = dx * fx + dy * fy + dz * fz;
    if (cz <= 0.15f) return false;

    const float halfTan = std::tan(std::clamp(fovDeg, 20.0f, 110.0f) * 0.5f * 3.14159265f / 180.0f);
    const float aspect = static_cast<float>(std::max<std::uint32_t>(vpW, 1u)) /
                         static_cast<float>(std::max<std::uint32_t>(vpH, 1u));
    const float ndcX = cx / (cz * halfTan * aspect);
    const float ndcY = cy / (cz * halfTan);
    outX = (ndcX * 0.5f + 0.5f) * static_cast<float>(vpW);
    outY = (0.5f - ndcY * 0.5f) * static_cast<float>(vpH);
    outDepth = cz;
    return true;
}

void Draw3DBox(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t vpW,
    std::uint32_t vpH,
    const StudioVec3& camPos,
    const StudioVec3& camTarget,
    float fovDeg,
    float cx, float cy, float cz,
    float hx, float hy, float hz,
    const StudioColor& topCol,
    const StudioColor& frontCol,
    const StudioColor& edgeCol,
    bool wireframeOnly) {
    Pt2D p[8]{};
    float d[8]{};
    const float xs[2] = {cx - hx, cx + hx};
    const float ys[2] = {cy - hy, cy + hy};
    const float zs[2] = {cz - hz, cz + hz};
    for (int i = 0; i < 8; ++i) {
        if (!ProjectWorldToViewport(
                xs[(i & 1)], ys[(i >> 1) & 1], zs[(i >> 2) & 1],
                camPos, camTarget, fovDeg, vpW, vpH, p[i].x, p[i].y, d[i])) {
            return;
        }
    }
    if (!wireframeOnly) {
        const Pt2D front[4] = {p[4], p[5], p[7], p[6]};
        const Pt2D top[4] = {p[2], p[3], p[7], p[6]};
        const Pt2D sideR[4] = {p[5], p[1], p[3], p[7]};
        StudioColor sideCol{frontCol.r * 0.78f, frontCol.g * 0.78f, frontCol.b * 0.78f, frontCol.a};
        FillRgbaConvexQuad(rgba, vpW, vpH, sideR, 4, sideCol);
        FillRgbaConvexQuad(rgba, vpW, vpH, front, 4, frontCol);
        FillRgbaConvexQuad(rgba, vpW, vpH, top, 4, topCol);
    }
    const int edges[12][2] = {
        {0,1},{1,3},{3,2},{2,0},
        {4,5},{5,7},{7,6},{6,4},
        {0,4},{1,5},{2,6},{3,7}
    };
    for (const auto& e : edges) {
        DrawRgbaLine(rgba, vpW, vpH, p[e[0]].x, p[e[0]].y, p[e[1]].x, p[e[1]].y, edgeCol, 1);
    }
}

void DrawRgbaArrow(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t vpW,
    std::uint32_t vpH,
    float x0, float y0,
    float x1, float y1,
    const StudioColor& col,
    int thickness = 2) noexcept {
    DrawRgbaLine(rgba, vpW, vpH, x0, y0, x1, y1, col, thickness);
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 4.0f) return;
    const float ux = dx / len;
    const float uy = dy / len;
    const float px = -uy;
    const float py = ux;
    const float head = 7.0f;
    DrawRgbaLine(rgba, vpW, vpH, x1, y1, x1 - ux * head + px * 4.0f, y1 - uy * head + py * 4.0f, col, thickness);
    DrawRgbaLine(rgba, vpW, vpH, x1, y1, x1 - ux * head - px * 4.0f, y1 - uy * head - py * 4.0f, col, thickness);
}

#include "MotionPenOverlay.inl"
#include "MotionViewportRaster.inl"

} // namespace

#include "MotionPenViewport.inl"
#include "MotionVectorPointViewport.inl"

bool StudioWorkbenchSession::MotionViewportNormToArtboard(
    float normX,
    float normY,
    float& outArtX,
    float& outArtY) const {
    float abW = 500.0f, abH = 500.0f;
    if (!motionEditor_.IsLoaded() || !motionEditor_.GetArtboardSize(abW, abH)) {
        return false;
    }
    if (motionEditor_.IsAnim2d()) {
        const float span = ComputeAnim2dStageSpanPx(motionEditor_.GetAnim2DAsset(), motionEditor_.ActiveClipIndex());
        abW = span;
        abH = span;
    }
    const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
    const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
    const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
    outArtX = (normX * static_cast<float>(vpW) - fit.originX) / fit.scale;
    outArtY = (normY * static_cast<float>(vpH) - fit.originY) / fit.scale;
    return true;
}

bool StudioWorkbenchSession::MotionViewportArtboardToNorm(
    float artX,
    float artY,
    float& outNormX,
    float& outNormY) const {
    float abW = 500.0f, abH = 500.0f;
    if (!motionEditor_.IsLoaded() || !motionEditor_.GetArtboardSize(abW, abH)) {
        return false;
    }
    if (motionEditor_.IsAnim2d()) {
        const float span = ComputeAnim2dStageSpanPx(motionEditor_.GetAnim2DAsset(), motionEditor_.ActiveClipIndex());
        abW = span;
        abH = span;
    }
    const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
    const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
    const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
    outNormX = (fit.originX + artX * fit.scale) / static_cast<float>(vpW);
    outNormY = (fit.originY + artY * fit.scale) / static_cast<float>(vpH);
    return true;
}

namespace {

std::string NormalizeRelAssetPathLower(std::string s) {
    if (s.size() >= 2u && s.front() == '"' && s.back() == '"') {
        s = s.substr(1u, s.size() - 2u);
    }
    for (char& ch : s) {
        if (ch == '\\') ch = '/';
        else ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    while (s.size() >= 2u && s[0] == '.' && s[1] == '/') {
        s.erase(0u, 2u);
    }
    return s;
}

std::string StripOptionalQuotes(std::string s) {
    if (s.size() >= 2u && s.front() == '"' && s.back() == '"') {
        return s.substr(1u, s.size() - 2u);
    }
    return s;
}

bool ParseBoolPropValue(std::string s, bool fallback) {
    s = StripOptionalQuotes(std::move(s));
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (s == "true" || s == "1") return true;
    if (s == "false" || s == "0") return false;
    return fallback;
}

void ParseVec2Csv(std::string_view raw, float minClamp, float& outX, float& outY) {
    const std::string s = StripOptionalQuotes(std::string(raw));
    const auto cm = s.find(',');
    if (cm == std::string::npos) return;
    outX = std::max(minClamp, std::strtof(s.substr(0u, cm).c_str(), nullptr));
    outY = std::max(minClamp, std::strtof(s.substr(cm + 1u).c_str(), nullptr));
}

StudioColor ParseColorRgbaCsv(std::string_view raw, const StudioColor& fallback) {
    const std::string s = StripOptionalQuotes(std::string(raw));
    if (s.empty() || s.front() == '#') return fallback;
    float cv[4] = {fallback.r, fallback.g, fallback.b, fallback.a};
    std::size_t ci = 0u, cp = 0u;
    while (cp <= s.size() && ci < 4u) {
        const std::size_t cm = s.find(',', cp);
        const std::string tok = (cm == std::string::npos) ? s.substr(cp) : s.substr(cp, cm - cp);
        if (!tok.empty()) cv[ci++] = std::strtof(tok.c_str(), nullptr);
        if (cm == std::string::npos) break;
        cp = cm + 1u;
    }
    if (ci >= 3u) return {cv[0], cv[1], cv[2], ci >= 4u ? cv[3] : fallback.a};
    return fallback;
}

void BlitUvSubrectToRgba(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t vpW,
    std::uint32_t vpH,
    const bridge::StudioImageData& img,
    float u0,
    float v0,
    float u1,
    float v1,
    float x0f,
    float y0f,
    float x1f,
    float y1f,
    const StudioColor& tint) {
    if (!img.Valid() || tint.a <= 0.005f) return;
    const int px0 = std::max(0, static_cast<int>(std::floor(std::min(x0f, x1f))));
    const int py0 = std::max(0, static_cast<int>(std::floor(std::min(y0f, y1f))));
    const int px1 = std::min(static_cast<int>(vpW) - 1, static_cast<int>(std::ceil(std::max(x0f, x1f))));
    const int py1 = std::min(static_cast<int>(vpH) - 1, static_cast<int>(std::ceil(std::max(y0f, y1f))));
    const float spanX = std::max(1.0f, std::fabs(x1f - x0f));
    const float spanY = std::max(1.0f, std::fabs(y1f - y0f));
    const float minX = std::min(x0f, x1f);
    const float minY = std::min(y0f, y1f);
    for (int py = py0; py <= py1; ++py) {
        const float ty = std::clamp((static_cast<float>(py) + 0.5f - minY) / spanY, 0.0f, 1.0f);
        const float v = v0 + (v1 - v0) * ty;
        const int sy = std::clamp(static_cast<int>(v * static_cast<float>(img.height)), 0, static_cast<int>(img.height) - 1);
        for (int px = px0; px <= px1; ++px) {
            const float tx = std::clamp((static_cast<float>(px) + 0.5f - minX) / spanX, 0.0f, 1.0f);
            const float u = u0 + (u1 - u0) * tx;
            const int sxp = std::clamp(static_cast<int>(u * static_cast<float>(img.width)), 0, static_cast<int>(img.width) - 1);
            const std::size_t sOff = (static_cast<std::size_t>(sy) * img.width + static_cast<std::size_t>(sxp)) * 4u;
            const float sa = (static_cast<float>(img.rgba[sOff + 3u]) / 255.0f) * tint.a;
            if (sa <= 0.01f) continue;
            const auto sr = static_cast<std::uint8_t>(std::clamp(img.rgba[sOff + 0u] * tint.r, 0.0f, 255.0f));
            const auto sg = static_cast<std::uint8_t>(std::clamp(img.rgba[sOff + 1u] * tint.g, 0.0f, 255.0f));
            const auto sb = static_cast<std::uint8_t>(std::clamp(img.rgba[sOff + 2u] * tint.b, 0.0f, 255.0f));
            BlendPixelRgba(rgba, vpW, vpH, px, py, sr, sg, sb, sa);
        }
    }
}

void BlitAffineQuadSubrectToRgba(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t vpW,
    std::uint32_t vpH,
    const bridge::StudioImageData& img,
    float u0,
    float v0,
    float u1,
    float v1,
    float cx,
    float cy,
    float axX,
    float axY,
    float ayX,
    float ayY,
    const StudioColor& tint,
    aero_engine::anim2d::Anim2DBlendMode blendMode = aero_engine::anim2d::Anim2DBlendMode::Alpha,
    const bridge::StudioImageData* normalImg = nullptr,
    const bridge::StudioImageData* emissiveImg = nullptr,
    float emissiveIntensity = 1.0f,
    bool lit2D = false,
    float spriteRotRad = 0.0f,
    bool flipX = false,
    bool flipY = false,
    bool previewLighting = false) {
    if (!img.Valid() || tint.a <= 0.005f) return;
    const float det = axX * ayY - axY * ayX;
    if (std::fabs(det) < 1e-4f) return;
    const bool hasNormalShade = previewLighting && lit2D && normalImg && normalImg->Valid();
    const bool hasEmissiveMap = emissiveImg && emissiveImg->Valid();
    if (!hasNormalShade && !hasEmissiveMap &&
        blendMode == aero_engine::anim2d::Anim2DBlendMode::Alpha &&
        std::fabs(axY) < 1e-3f && std::fabs(ayX) < 1e-3f && axX > 0.0f && ayY > 0.0f) {
        BlitUvSubrectToRgba(rgba, vpW, vpH, img, u0, v0, u1, v1, cx - axX, cy - ayY, cx + axX, cy + ayY, tint);
        return;
    }
    const float extX = std::fabs(axX) + std::fabs(ayX);
    const float extY = std::fabs(axY) + std::fabs(ayY);
    const int px0 = std::max(0, static_cast<int>(std::floor(cx - extX)));
    const int py0 = std::max(0, static_cast<int>(std::floor(cy - extY)));
    const int px1 = std::min(static_cast<int>(vpW) - 1, static_cast<int>(std::ceil(cx + extX)));
    const int py1 = std::min(static_cast<int>(vpH) - 1, static_cast<int>(std::ceil(cy + extY)));
    const float invDet = 1.0f / det;
    const float du = u1 - u0;
    const float dv = v1 - v0;
    const float rotCos = std::cos(spriteRotRad);
    const float rotSin = std::sin(spriteRotRad);
    constexpr float kLightX = 0.421f;
    constexpr float kLightY = 0.551f;
    constexpr float kLightZ = 0.720f;
    const float effEmissiveGain = std::max(0.0f, emissiveIntensity);
    for (int py = py0; py <= py1; ++py) {
        const float dy = static_cast<float>(py) + 0.5f - cy;
        for (int px = px0; px <= px1; ++px) {
            const float dx = static_cast<float>(px) + 0.5f - cx;
            const float lx = (dx * ayY - dy * ayX) * invDet;
            const float ly = (axX * dy - axY * dx) * invDet;
            if (lx < -1.0f || lx > 1.0f || ly < -1.0f || ly > 1.0f) continue;
            const float tx = 0.5f * (lx + 1.0f);
            const float ty = 0.5f * (ly + 1.0f);
            const float u = u0 + du * tx;
            const float v = v0 + dv * ty;
            const int sxp = std::clamp(static_cast<int>(u * static_cast<float>(img.width)), 0, static_cast<int>(img.width) - 1);
            const int syp = std::clamp(static_cast<int>(v * static_cast<float>(img.height)), 0, static_cast<int>(img.height) - 1);
            const std::size_t sOff = (static_cast<std::size_t>(syp) * img.width + static_cast<std::size_t>(sxp)) * 4u;
            const float sa = (static_cast<float>(img.rgba[sOff + 3u]) / 255.0f) * tint.a;
            if (sa <= 0.01f) continue;
            float rF = static_cast<float>(img.rgba[sOff + 0u]) * tint.r;
            float gF = static_cast<float>(img.rgba[sOff + 1u]) * tint.g;
            float bF = static_cast<float>(img.rgba[sOff + 2u]) * tint.b;
            if (hasNormalShade) {
                const int nxp = std::clamp(static_cast<int>(u * static_cast<float>(normalImg->width)), 0, static_cast<int>(normalImg->width) - 1);
                const int nyp = std::clamp(static_cast<int>(v * static_cast<float>(normalImg->height)), 0, static_cast<int>(normalImg->height) - 1);
                const std::size_t nOff = (static_cast<std::size_t>(nyp) * normalImg->width + static_cast<std::size_t>(nxp)) * 4u;
                float nx = (static_cast<float>(normalImg->rgba[nOff + 0u]) / 127.5f) - 1.0f;
                float ny = (static_cast<float>(normalImg->rgba[nOff + 1u]) / 127.5f) - 1.0f;
                const float nz = std::max(0.05f, (static_cast<float>(normalImg->rgba[nOff + 2u]) / 127.5f) - 1.0f);
                if (flipX) nx = -nx;
                if (flipY) ny = -ny;
                const float rnx = nx * rotCos - ny * rotSin;
                const float rny = nx * rotSin + ny * rotCos;
                const float nLen = std::max(1e-4f, std::sqrt(rnx * rnx + rny * rny + nz * nz));
                const float ndotl = std::max(0.0f, (rnx * kLightX + rny * kLightY + nz * kLightZ) / nLen);
                const float shade = 0.38f + 0.72f * ndotl;
                rF *= shade;
                gF *= shade;
                bF *= shade;
            }
            if (hasEmissiveMap) {
                const int exp = std::clamp(static_cast<int>(u * static_cast<float>(emissiveImg->width)), 0, static_cast<int>(emissiveImg->width) - 1);
                const int eyp = std::clamp(static_cast<int>(v * static_cast<float>(emissiveImg->height)), 0, static_cast<int>(emissiveImg->height) - 1);
                const std::size_t eOff = (static_cast<std::size_t>(eyp) * emissiveImg->width + static_cast<std::size_t>(exp)) * 4u;
                rF += static_cast<float>(emissiveImg->rgba[eOff + 0u]) * effEmissiveGain;
                gF += static_cast<float>(emissiveImg->rgba[eOff + 1u]) * effEmissiveGain;
                bF += static_cast<float>(emissiveImg->rgba[eOff + 2u]) * effEmissiveGain;
            }
            const auto sr = static_cast<std::uint8_t>(std::clamp(rF, 0.0f, 255.0f));
            const auto sg = static_cast<std::uint8_t>(std::clamp(gF, 0.0f, 255.0f));
            const auto sb = static_cast<std::uint8_t>(std::clamp(bF, 0.0f, 255.0f));
            BlendPixelRgbaMode(rgba, vpW, vpH, px, py, sr, sg, sb, sa, blendMode);
        }
    }
}

std::string ReplaceSliceFrameIndex(std::string_view baseSlice, int frameIdx) {
    if (baseSlice.empty() || frameIdx < 0) return std::string(baseSlice);
    const std::string s(baseSlice);
    const auto pos = s.find("_s");
    if (pos == std::string::npos || pos + 2u >= s.size() || !std::isdigit(static_cast<unsigned char>(s[pos + 2u]))) {
        return s;
    }
    std::size_t endDigits = pos + 2u;
    while (endDigits < s.size() && std::isdigit(static_cast<unsigned char>(s[endDigits]))) {
        ++endDigits;
    }
    return s.substr(0u, pos + 2u) + std::to_string(frameIdx) + s.substr(endDigits);
}

bool EndsWithCaseInsensitive(std::string_view str, std::string_view suffix) {
    if (str.size() < suffix.size()) return false;
    const std::size_t off = str.size() - suffix.size();
    for (std::size_t i = 0u; i < suffix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(str[off + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

const StudioWorkbenchSession::SoftwareViewportTexCacheEntry* StudioWorkbenchSession::LoadCachedViewportTexture(
    const std::string& relPath) {
    const std::string cleanPath = StripOptionalQuotes(relPath);
    if (cleanPath.empty()) return nullptr;
    std::filesystem::path absP;
    if (const AssetRecord* rec = assetDb_.FindByRelativePath(cleanPath)) {
        absP = rec->absolutePath;
    } else if (!assetDb_.ProjectRoot().empty()) {
        absP = assetDb_.ProjectRoot() / U8Path(cleanPath);
    }
    std::error_code ec;
    std::int64_t mtimeTicks = 0;
    const bool exists = !absP.empty() && std::filesystem::exists(absP, ec);
    if (exists) {
        const auto ftime = std::filesystem::last_write_time(absP, ec);
        if (!ec) {
            mtimeTicks = static_cast<std::int64_t>(ftime.time_since_epoch().count());
        }
    }
    auto it = swViewportTexCache_.find(cleanPath);
    if (it != swViewportTexCache_.end() && it->second.mtimeTicks == mtimeTicks) {
        return it->second.valid ? &it->second : nullptr;
    }
    if (swViewportTexCache_.size() >= 64u) {
        swViewportTexCache_.clear();
    }
    SoftwareViewportTexCacheEntry entry{};
    entry.mtimeTicks = mtimeTicks;
    if (exists &&
        bridge::StudioImageLoader::LoadRgbaFromFile(absP, entry.img, nullptr) && entry.img.Valid()) {
        entry.valid = true;
        std::filesystem::path impP = absP;
        impP += ".import";
        (void)SpriteSheetSlicer::LoadTextureImportSidecar(impP, entry.imp, nullptr);
    }
    auto [insIt, inserted] = swViewportTexCache_.insert_or_assign(cleanPath, std::move(entry));
    (void)inserted;
    return insIt->second.valid ? &insIt->second : nullptr;
}

void StudioWorkbenchSession::ResolveMotionCompanionSpriteIfNeeded() {
    std::string amobRelPath;
    std::filesystem::path activePath = motionEditor_.ActiveFilePath();
    if (activePath.empty()) {
        activePath = activeMotionPath_;
    }
    if (!activePath.empty()) {
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activePath, assetDb_.ProjectRoot(), ec);
            if (!ec && !rel.empty()) {
                const auto u8 = rel.generic_u8string();
                amobRelPath.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
            }
        }
        if (amobRelPath.empty()) {
            const auto u8 = activePath.filename().generic_u8string();
            amobRelPath.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
        }
    }
    const std::string normAmob = NormalizeRelAssetPathLower(amobRelPath);
    if (normAmob.empty()) {
        motionCompanionCacheKey_.clear();
        motionCompanionSprite_ = {};
        return;
    }
    if (motionCompanionCacheKey_ == normAmob) {
        return;
    }
    motionCompanionCacheKey_ = normAmob;
    motionCompanionSprite_ = {};

    std::string amobFileName = normAmob;
    if (const auto slash = normAmob.rfind('/'); slash != std::string::npos) {
        amobFileName = normAmob.substr(slash + 1u);
    }
    std::string amobStem = amobFileName;
    if (const auto dot = amobStem.rfind('.'); dot != std::string::npos) {
        amobStem = amobStem.substr(0u, dot);
    }

    auto tryExtractFromSchema = [&](const bridge::SchemaDocumentModel& doc, std::string_view srcRelPath, bool allowFilenameMatch) -> bool {
        std::vector<bridge::SchemaTreeNode> nodes;
        doc.EnumerateTreeNodes(nodes);
        auto hasCard = [](const bridge::SchemaTreeNode& nd, std::string_view cid) {
            return std::find(nd.attachedCardIds.begin(), nd.attachedCardIds.end(), cid) != nd.attachedCardIds.end();
        };
        auto isDescendantOf = [&](std::uint64_t id, std::uint64_t ancId) -> bool {
            std::uint64_t cur = id;
            for (int depth = 0; depth < 32 && cur != 0u; ++depth) {
                if (cur == ancId) return true;
                const auto* tn = doc.FindTreeNode(cur);
                if (!tn) break;
                cur = tn->parentId;
            }
            return false;
        };

        for (const auto& nd : nodes) {
            const bool hasSpr = hasCard(nd, "Sprite2D") || hasCard(nd, "SpriteRenderer2D");
            if (!hasCard(nd, "MotionScene") || !hasSpr) continue;
            const std::string spCard = hasCard(nd, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
            const std::string srcNorm = NormalizeRelAssetPathLower(doc.GetPropertyValue(nd.nodeId, "MotionScene", "Source"));
            if (srcNorm.empty()) continue;
            bool matches = (srcNorm == normAmob);
            if (!matches && allowFilenameMatch) {
                std::string srcBase = srcNorm;
                if (const auto sl = srcNorm.rfind('/'); sl != std::string::npos) srcBase = srcNorm.substr(sl + 1u);
                matches = (!amobFileName.empty() && srcBase == amobFileName);
            }
            if (!matches) continue;

            std::string texPath = StripOptionalQuotes(doc.GetPropertyValue(nd.nodeId, spCard, "TexturePath"));
            if (texPath.empty()) texPath = StripOptionalQuotes(doc.GetPropertyValue(nd.nodeId, spCard, "tex_path"));
            if (texPath.empty()) continue;

            MotionCompanionSpriteInfo info{};
            info.valid = true;
            info.sourceAscenePath = std::string(srcRelPath);
            info.texturePath = std::move(texPath);
            info.sliceName = StripOptionalQuotes(doc.GetPropertyValue(nd.nodeId, spCard, "SliceName"));
            std::string szStr = doc.GetPropertyValue(nd.nodeId, spCard, "Size");
            if (szStr.empty()) szStr = doc.GetPropertyValue(nd.nodeId, spCard, "size");
            if (!szStr.empty()) ParseVec2Csv(szStr, 0.05f, info.sizeW, info.sizeH);
            std::string colStr = doc.GetPropertyValue(nd.nodeId, spCard, "Color");
            if (colStr.empty()) colStr = doc.GetPropertyValue(nd.nodeId, spCard, "color");
            if (!colStr.empty()) info.color = ParseColorRgbaCsv(colStr, info.color);
            const std::string sortStr = StripOptionalQuotes(doc.GetPropertyValue(nd.nodeId, spCard, "SortingOrder"));
            if (!sortStr.empty()) info.sortingOrder = std::atoi(sortStr.c_str());
            const std::string ppuStr = StripOptionalQuotes(doc.GetPropertyValue(nd.nodeId, "MotionScene", "PixelsPerUnit"));
            if (!ppuStr.empty()) info.pixelsPerUnit = std::max(1.0f, std::strtof(ppuStr.c_str(), nullptr));

            for (const auto& cnd : nodes) {
                if (cnd.nodeId == nd.nodeId || !isDescendantOf(cnd.nodeId, nd.nodeId)) continue;
                const bool hasChildSock = hasCard(cnd, "Socket2D") || hasCard(cnd, "SocketMount");
                const bool hasChildSpr = hasCard(cnd, "Sprite2D") || hasCard(cnd, "SpriteRenderer2D");
                if (!hasChildSock || !hasChildSpr) continue;
                const std::string sockCard = hasCard(cnd, "Socket2D") ? "Socket2D" : "SocketMount";
                const std::string childSpCard = hasCard(cnd, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                MotionCompanionSocketSprite sock{};
                sock.socketName = StripOptionalQuotes(doc.GetPropertyValue(cnd.nodeId, sockCard, "SocketName"));
                sock.texturePath = StripOptionalQuotes(doc.GetPropertyValue(cnd.nodeId, childSpCard, "TexturePath"));
                if (sock.texturePath.empty()) sock.texturePath = StripOptionalQuotes(doc.GetPropertyValue(cnd.nodeId, childSpCard, "tex_path"));
                if (sock.socketName.empty() || sock.texturePath.empty()) continue;
                sock.sliceName = StripOptionalQuotes(doc.GetPropertyValue(cnd.nodeId, childSpCard, "SliceName"));
                std::string csz = doc.GetPropertyValue(cnd.nodeId, childSpCard, "Size");
                if (csz.empty()) csz = doc.GetPropertyValue(cnd.nodeId, childSpCard, "size");
                if (!csz.empty()) ParseVec2Csv(csz, 0.02f, sock.sizeW, sock.sizeH);
                std::string ccol = doc.GetPropertyValue(cnd.nodeId, childSpCard, "Color");
                if (ccol.empty()) ccol = doc.GetPropertyValue(cnd.nodeId, childSpCard, "color");
                if (!ccol.empty()) sock.color = ParseColorRgbaCsv(ccol, sock.color);
                const std::string csStr = StripOptionalQuotes(doc.GetPropertyValue(cnd.nodeId, childSpCard, "SortingOrder"));
                sock.sortingOrder = !csStr.empty() ? std::atoi(csStr.c_str()) : info.sortingOrder + 1;
                sock.syncRotation = ParseBoolPropValue(doc.GetPropertyValue(cnd.nodeId, sockCard, "SyncRotation"), true);
                sock.syncFlip = ParseBoolPropValue(doc.GetPropertyValue(cnd.nodeId, sockCard, "SyncFlip"), true);
                sock.inheritVisibility = ParseBoolPropValue(doc.GetPropertyValue(cnd.nodeId, sockCard, "InheritVisibility"), true);
                const std::string cpos = doc.GetPropertyValue(cnd.nodeId, "Transform", "Position");
                if (!cpos.empty()) {
                    const std::string ps = StripOptionalQuotes(cpos);
                    const auto c1 = ps.find(',');
                    if (c1 != std::string::npos) {
                        sock.localPosX = std::strtof(ps.substr(0u, c1).c_str(), nullptr);
                        const auto c2 = ps.find(',', c1 + 1u);
                        sock.localPosY = std::strtof(ps.substr(c1 + 1u, c2 == std::string::npos ? c2 : c2 - (c1 + 1u)).c_str(), nullptr);
                    }
                }
                info.socketSprites.push_back(std::move(sock));
            }
            motionCompanionSprite_ = std::move(info);
            return true;
        }
        return false;
    };

    if (schemaDoc_.NodeCount() > 0u) {
        if (tryExtractFromSchema(schemaDoc_, "<active_scene>", false)) {
            return;
        }
    }

    std::vector<AssetRecord> asceneAssets = assetDb_.AssetsOfKind(AssetKind::Scene);
    auto scoreCandidate = [&](const AssetRecord& rec) -> int {
        const std::string rl = NormalizeRelAssetPathLower(rec.relativePath);
        int score = 0;
        if (!amobStem.empty() && rl.find(amobStem) != std::string::npos) score += 100;
        if (rl.find("prefabs/") != std::string::npos) score += 50;
        return score;
    };
    std::stable_sort(asceneAssets.begin(), asceneAssets.end(), [&](const AssetRecord& a, const AssetRecord& b) {
        return scoreCandidate(a) > scoreCandidate(b);
    });

    for (const AssetRecord& rec : asceneAssets) {
        std::ifstream ifs(rec.absolutePath, std::ios::binary);
        if (!ifs.is_open()) continue;
        std::string txt((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        if (!amobFileName.empty()) {
            const std::string txtLower = [&txt]() {
                std::string out = txt;
                for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                return out;
            }();
            if (txtLower.find(amobFileName) == std::string::npos) continue;
        }
        EditorTransactionBus candidateTxBus;
        bridge::SchemaDocumentModel candidate(candidateTxBus, schemaRegistry_);
        if (!candidate.ParseFromText(txt, nullptr)) continue;
        if (tryExtractFromSchema(candidate, rec.relativePath, true)) {
            return;
        }
    }
}

void StudioWorkbenchSession::SyncMotionStructureEditorsToUi(int mode, std::uint32_t nodeIndex, bool open) {
    const auto root = appHost_.RootScriptObject();
    if (!root.valid() || !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return;
    const auto line = [&](std::string_view label) {
        (void)appHost_.InvokeScriptMethod(root, "HostAddMotionStructureEditorText",
            {aero::UnifiedValue{aero::StringValue{label}}});
    };
    const auto action = [&](std::string_view label, std::string_view cmd, std::string_view payload) {
        (void)appHost_.InvokeScriptMethod(root, "HostAddMotionStructureEditorAction",
            {aero::UnifiedValue{aero::StringValue{label}}, aero::UnifiedValue{aero::StringValue{cmd}},
             aero::UnifiedValue{aero::StringValue{payload}}});
    };
    const auto field = [](std::string_view key, auto value) {
        return "extra." + std::string(key) + "=" + std::to_string(value) + "\n";
    };
    const auto typeName = [](std::uint8_t t) -> std::string_view {
        return t == 0 ? "Number" : (t == 1 ? "Boolean" : "Trigger");
    };
    (void)appHost_.InvokeScriptMethod(root, "HostBeginMotionStructureEditor",
        {aero::UnifiedValue{static_cast<std::int64_t>(mode)}});
    if (mode == 1) {
        const auto inputs = motionEditor_.GetInputs();
        if (inputs.empty()) line("No inputs in the selected state machine.");
        for (const auto& i : inputs) {
            if (i.kind > 2) continue;
            action("Map to " + i.name + " (" + std::string(typeName(i.kind)) + ")",
                "motion_set_host_binding", field("inputIndex", i.index));
        }
        const auto bindings = motionEditor_.GetHostBindings();
        if (!bindings.empty()) line("Saved aliases (click to remove)");
        for (const auto& b : bindings) {
            action(b.name + " -> " + b.input + " (" + std::string(typeName(b.kind)) + ")",
                "motion_remove_host_binding", "extra.name=" + b.name + "\n");
        }
    } else {
        MotionAuthoringController::MotionNestedArtboardView nested{};
        const bool editing = motionEditor_.GetNestedArtboard(nodeIndex, nested);
        const auto boards = motionEditor_.GetArtboards();
        if (!editing) {
            line("Select a source artboard to create a component instance.");
            for (const auto& a : boards) {
                if (a.index == motionEditor_.ActiveArtboardIndex()) continue;
                action(a.name.empty() ? "[Unnamed Artboard]" : a.name, "motion_add_nested_component", field("artboardIndex", a.index));
            }
            if (boards.size() <= 1) line("This document needs another artboard before you can add an instance.");
        } else {
            const auto it = std::find_if(boards.begin(), boards.end(), [&](const auto& a) { return a.index == nested.artboardIndex; });
            if (it != boards.end()) line("Source: " + it->name);
            const auto target = field("nodeIndex", nodeIndex);
            if (nested.driverKind > 2u) {
                line("This imported time-remap driver is read-only. Choose a supported driver to replace it.");
            } else {
                action(nested.playing ? "Pause Component" : "Play Component", "motion_set_nested_component",
                    target + field("playing", nested.playing ? 0 : 1));
                for (const float rate : {0.5f, 1.0f, 2.0f}) {
                    if (std::fabs(nested.speed - rate) < 1e-4f) continue;
                    action(rate == 0.5f ? "Speed: 0.5x" : (rate == 1.0f ? "Speed: 1x" : "Speed: 2x"),
                        "motion_set_nested_component", target + field("speed", rate));
                }
            }
            for (const auto& a : boards) {
                if (a.index == nested.artboardIndex || a.index == motionEditor_.ActiveArtboardIndex()) continue;
                action("Change source to " + (a.name.empty() ? std::string("[Unnamed]") : a.name),
                    "motion_set_nested_component", target + field("artboardIndex", a.index));
            }
            line("Playback driver");
            action(nested.driverKind == 0u ? "[Current] Source default" : "Source default",
                "motion_set_nested_component", target + field("driverKind", 0));
            const aero::motion::MotionDocumentView* doc = nullptr;
            if (motionPreviewWorld_) {
                auto* rt = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_);
                const auto h = aero::motion::ResolveMotionEditorInstance(*motionPreviewWorld_, motionPreviewNodeId_);
                if (rt && h.IsValid()) doc = rt->GetDocumentView(h);
            }
            if (doc && nested.artboardIndex < doc->artboards.size()) {
                const auto& a = doc->artboards[nested.artboardIndex];
                const auto addDrivers = [&](const auto& entries, auto range, std::uint8_t kind, std::string_view type) {
                    for (std::uint32_t j = 0; j < range.count && range.offset + j < entries.size(); ++j) {
                        std::string label = nested.driverKind == kind && nested.driverIndex == j ? "[Current] " : "";
                        label += type;
                        label += ": ";
                        label += doc->ResolveString(entries[range.offset + j].name);
                        action(label, "motion_set_nested_component", target + field("driverKind", kind) + field("driverIndex", j));
                    }
                };
                addDrivers(doc->stateMachines, a.stateMachinesRange, 1, "State Machine");
                addDrivers(doc->clips, a.clipsRange, 2, "Clip");
            }
        }
    }
    (void)appHost_.InvokeScriptMethod(root, "HostShowMotionStructureEditor", {aero::UnifiedValue{open}});
}

void StudioWorkbenchSession::SyncMotionScopeSelectorsToUi() {
    const auto root = appHost_.RootScriptObject();
    if (!root.valid()) return;
    std::string board, machine;
    if (motionEditor_.IsLoaded() && !motionEditor_.IsAnim2d()) {
        for (const auto& a : motionEditor_.GetArtboards())
            if (a.index == motionEditor_.ActiveArtboardIndex()) board = a.name.empty() ? "[Unnamed]" : a.name;
        for (const auto& m : motionEditor_.GetStateMachines())
            if (m.index == motionEditor_.ActiveStateMachineIndex()) machine = m.name.empty() ? "[Unnamed]" : m.name;
    }
    (void)appHost_.InvokeScriptMethod(root, "HostSetMotionScopeSelectors",
        {aero::UnifiedValue{aero::StringValue{std::string_view{board}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{machine}}}});
}

bool StudioWorkbenchSession::SetMotionScopeDocument(aero::VisualNodeId node,
    const std::shared_ptr<aero::motion::MotionDocumentOwner>& doc) {
    if (!motionPreviewWorld_ || !doc) return false;
    return aero::motion::SetMotionDocumentByIndex(*motionPreviewWorld_, node, doc,
        motionEditor_.ActiveArtboardIndex(), motionEditor_.ActiveStateMachineIndex());
}

void StudioWorkbenchSession::AttachMotionPreviewWorld() {
    SyncMotionScopeSelectorsToUi();
    if (motionInteractivePreview_) (void)SetMotionInteractivePreview(false);
    motionPenDraft_.Clear();
    motionPenEditing_ = false;
    motionPointPointer_ = {};
    motionPointCursor_ = StudioCursorShape::Arrow;
    if (!motionEditor_.IsLoaded()) return;
    motionEditor_.DetachLive();
    if (motionEditor_.IsAnim2d()) {
        motionCompanionCacheKey_.clear();
        motionCompanionSprite_ = {};
        return;
    }

    std::vector<std::uint8_t> amobBytes;
    if (!motionEditor_.ExportAmobBytes(amobBytes, nullptr) || amobBytes.empty()) {
        return;
    }
    auto doc = std::make_shared<aero::motion::MotionDocumentOwner>();
    if (!aero::motion::DecodeAmobOwned(amobBytes.data(), amobBytes.size(), *doc, nullptr)) {
        return;
    }
    if (!motionPreviewWorld_) {
        motionPreviewWorld_ = std::make_unique<aero::VisualWorld>();
        motionPreviewRootId_ = motionPreviewWorld_->CreateNode(aero::VisualKind::Box);
        motionPreviewWorld_->SetRoot(motionPreviewRootId_);
        motionPreviewNodeId_ = aero::motion::CreateMotionSceneNode(*motionPreviewWorld_);
        motionPreviewWorld_->AddChild(motionPreviewRootId_, motionPreviewNodeId_);
        motionScrubNodeId_ = aero::motion::CreateMotionSceneNode(*motionPreviewWorld_);
        motionPreviewWorld_->AddChild(motionPreviewRootId_, motionScrubNodeId_);
    } else if (!motionScrubNodeId_.IsValid()) {
        motionScrubNodeId_ = aero::motion::CreateMotionSceneNode(*motionPreviewWorld_);
        motionPreviewWorld_->AddChild(motionPreviewRootId_, motionScrubNodeId_);
    }
    // The fit already supplies exact size plus top/left offsets. Stretch
    // alignment would centre that explicit size again, shifting the rendered
    // path away from the pointer, draft overlay, artboard guide and gizmos.
    if (SetMotionScopeDocument(motionPreviewNodeId_, doc)) {
        (void)motionPreviewWorld_->SetAlignment(
            motionPreviewNodeId_, aero::HorizontalAlignment::Left, aero::VerticalAlignment::Top);
        (void)aero::motion::SetMotionStretch(*motionPreviewWorld_,
            motionPreviewNodeId_, aero::Stretch::Uniform, aero::StretchDirection::Both);
        (void)motionEditor_.AttachToVisualNode(motionPreviewWorld_.get(), motionPreviewNodeId_);
    }
    if (motionScrubNodeId_.IsValid() && SetMotionScopeDocument(motionScrubNodeId_, doc)) {
        (void)motionPreviewWorld_->SetAlignment(
            motionScrubNodeId_, aero::HorizontalAlignment::Left, aero::VerticalAlignment::Top);
        (void)aero::motion::SetMotionStretch(*motionPreviewWorld_,
            motionScrubNodeId_, aero::Stretch::Uniform, aero::StretchDirection::Both);
        motionPreviewWorld_->SetVisibility(motionScrubNodeId_, aero::Visibility::Collapsed);
        (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionScrubNodeId_, true);
    }
    lastMotionScrubDocPatchRev_ = motionEditor_.GetSummary().patchRevision;
    lastMotionScrubClipIdx_ = 0xFFFFFFFFu;
    lastMotionScrubTimeSec_ = -1.0f;
    motionScrubForceSeek_ = true;
    lastMotionScrubWasPlaying_ = false;
    ResolveMotionCompanionSpriteIfNeeded();
}

bool StudioWorkbenchSession::SetMotionInteractivePreview(bool enabled) {
    using namespace aero::motion;
    if (!enabled) {
        motionInteractivePreview_ = false;
        motionInteractiveHover_ = motionInteractiveDown_ = MOTION_EDITOR_INVALID_INDEX;
        motionInteractiveStatus_.clear();
        lastMotionScrubDocPatchRev_ = UINT64_MAX;
        motionScrubForceSeek_ = true;
        if (const auto root = appHost_.RootScriptObject(); root.valid())
            (void)appHost_.InvokeScriptMethod(root, "HostSetMotionInteractivePreview",
                {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{}}}});
        return true;
    }
    if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
    if (!motionPreviewWorld_ || !motionScrubNodeId_.IsValid()) AttachMotionPreviewWorld();
    if (!motionPreviewWorld_ || !motionScrubNodeId_.IsValid()) return false;
    if (motionPointPointer_.pressed) EndMotionPointPointer(true);
    motionEditor_.Pause();
    std::vector<std::uint8_t> bytes;
    auto doc = std::make_shared<MotionDocumentOwner>();
    if (!motionEditor_.ExportAmobBytes(bytes, nullptr) ||
        !DecodeAmobOwned(bytes.data(), bytes.size(), *doc, nullptr) ||
        !SetMotionScopeDocument(motionScrubNodeId_, doc)) return false;
    if (auto* rt = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_)) rt->FlushDeferredDestroys();
    (void)aero::motion::SetMotionStretch(*motionPreviewWorld_, motionScrubNodeId_, aero::Stretch::Uniform, aero::StretchDirection::Both);
    motionPreviewWorld_->SetVisibility(motionPreviewNodeId_, aero::Visibility::Collapsed);
    motionPreviewWorld_->SetVisibility(motionScrubNodeId_, aero::Visibility::Visible);
    (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionPreviewNodeId_, true);
    (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionScrubNodeId_, false);
    motionInteractiveHover_ = motionInteractiveDown_ = MOTION_EDITOR_INVALID_INDEX;
    motionInteractiveStatus_.clear();
    motionInteractiveTraceLayers_.clear();
    motionInteractiveTrace_.clear();
    motionInteractivePreview_ = true;
    TickMotionInteractivePreview(0.0f);
    return true;
}

void StudioWorkbenchSession::TickMotionInteractivePreview(float dt) {
    using namespace aero::motion;
    if (!motionPreviewWorld_ || !motionInteractivePreview_) return;
    auto* rt = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_);
    const auto h = ResolveMotionEditorInstance(*motionPreviewWorld_, motionScrubNodeId_);
    if (!rt || !h.IsValid()) return;
    (void)rt->StepDeterministic(dt);
    rt->ClearEvents();
    std::string status = "Interactive";
    const auto* doc = rt->GetDocumentView(h);
    if (doc && !doc->smLayers.empty()) {
        std::vector<MotionLayerRuntimeState> states(doc->smLayers.size());
        const auto count = std::min(states.size(), rt->QueryLayerStates(h, states.data(), states.size()));
        for (std::size_t i = 0; i < count; ++i) {
            const auto& state = states[i];
            if (state.layerIdx >= doc->smLayers.size()) continue;
            const auto& layer = doc->smLayers[state.layerIdx];
            const auto range = layer.statesRange;
            const auto name = [&](std::uint32_t id) -> std::string_view {
                return (id < range.count && range.offset + id < doc->smStates.size())
                    ? doc->ResolveString(doc->smStates[range.offset + id].name) : std::string_view{};
            };
            if (i == 0 && !name(state.currentStateIdx).empty()) {
                status += ": ";
                status += name(state.currentStateIdx);
            }
            auto found = std::find_if(motionInteractiveTraceLayers_.begin(), motionInteractiveTraceLayers_.end(),
                [&](const auto& prev) { return prev.layer == state.layerIdx; });
            if (found != motionInteractiveTraceLayers_.end() &&
                found->state == state.currentStateIdx && found->transition == state.activeTransitionIdx) continue;
            std::string line = std::string(doc->ResolveString(layer.name));
            if (line.empty()) line = "Layer " + std::to_string(state.layerIdx + 1u);
            line += ": ";
            const bool transitionStarted = state.activeTransitionIdx != kMotionInvalidIndex &&
                (found == motionInteractiveTraceLayers_.end() || found->transition != state.activeTransitionIdx ||
                    found->state != state.currentStateIdx);
            if (transitionStarted && !name(state.previousStateIdx).empty()) {
                line += name(state.previousStateIdx);
                line += " -> ";
            }
            line += name(state.currentStateIdx);
            if (transitionStarted) line += " (transition " + std::to_string(state.activeTransitionIdx) + ")";
            if (found == motionInteractiveTraceLayers_.end()) {
                motionInteractiveTraceLayers_.push_back({state.layerIdx, state.currentStateIdx, state.activeTransitionIdx});
            } else {
                *found = {state.layerIdx, state.currentStateIdx, state.activeTransitionIdx};
            }
            if (motionInteractiveTrace_.size() >= 32u) motionInteractiveTrace_.erase(motionInteractiveTrace_.begin());
            motionInteractiveTrace_.push_back(std::move(line));
        }
    }
    if (status != motionInteractiveStatus_) {
        motionInteractiveStatus_ = std::move(status);
        if (const auto root = appHost_.RootScriptObject(); root.valid())
            (void)appHost_.InvokeScriptMethod(root, "HostSetMotionInteractivePreview",
                {aero::UnifiedValue{true}, aero::UnifiedValue{aero::StringValue{std::string_view{motionInteractiveStatus_}}}});
    }
    (void)RenderMotionViewportAndPublishTexture();
}

void StudioWorkbenchSession::RouteMotionInteractivePointer(float x, float y, int phase) {
    using namespace aero::motion;
    if (!motionInteractivePreview_ || !motionPreviewWorld_) return;
    auto* rt = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_);
    const auto h = ResolveMotionEditorInstance(*motionPreviewWorld_, motionScrubNodeId_);
    const auto* surface = motionPreviewWorld_->GetNode(motionPreviewRootId_);
    if (!rt || !h.IsValid() || !surface) return;
    std::uint32_t hit=MOTION_EDITOR_INVALID_INDEX;
    if (phase!=3 && x>=0.0f && x<=1.0f && y>=0.0f && y<=1.0f) {
        // The preview surface is laid out at actual raster dimensions, including
        // supersampling. Convert normalized input through that same surface.
        const auto& rect=surface->layout.layoutRect;
        if (rect.width>0.0f && rect.height>0.0f) {
            const auto pt=surface->layout.worldTransform.TransformPoint(
                {rect.x+x*rect.width,rect.y+y*rect.height});
            hit=aero::motion::PickMotionListenerTarget(*motionPreviewWorld_, motionScrubNodeId_,pt);
        }
    }
    bool applied=false;
    const auto dispatch=[&](std::uint32_t target,std::uint8_t event) {
        if (target!=MOTION_EDITOR_INVALID_INDEX)
            applied |= rt->DispatchPointerTarget(h,target,event)!=0u;
    };
    if (hit!=motionInteractiveHover_) {
        dispatch(motionInteractiveHover_,1u);
        motionInteractiveHover_=hit;
        dispatch(hit,0u);
    }
    if (phase==0) dispatch(hit,4u);
    if (phase==1) {
        dispatch(motionInteractiveDown_,3u);
        motionInteractiveDown_=hit;
        dispatch(hit,2u);
    }
    if (phase==2 || phase==3) {
        const auto pressed=motionInteractiveDown_;
        motionInteractiveDown_=MOTION_EDITOR_INVALID_INDEX;
        dispatch(pressed,3u);
        if (phase==2 && pressed==hit) dispatch(pressed,5u);
    }
    if (applied) TickMotionInteractivePreview(0.0f);
}

void StudioWorkbenchSession::SyncMotionScrubNodePlayback(bool forceSeek) {
    if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return;
    if (!motionPreviewWorld_ || !motionEditor_.GetSummary().isAttachedLive) {
        AttachMotionPreviewWorld();
    }
    if (!motionPreviewWorld_ || !motionPreviewRootId_.IsValid() || !motionPreviewNodeId_.IsValid() || !motionScrubNodeId_.IsValid()) {
        return;
    }

    if (motionInteractivePreview_) return;
    const std::uint64_t patchRev = motionEditor_.GetSummary().patchRevision;
    const bool useScrubNode = motionEditor_.IsScrubPoseActive();
    motionPreviewWorld_->SetVisibility(
        motionPreviewNodeId_,
        useScrubNode ? aero::Visibility::Collapsed : aero::Visibility::Visible);
    motionPreviewWorld_->SetVisibility(
        motionScrubNodeId_,
        useScrubNode ? aero::Visibility::Visible : aero::Visibility::Collapsed);

    if (!useScrubNode) {
        (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionScrubNodeId_, true);
        (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionPreviewNodeId_, !motionEditor_.IsPlaying());
        lastMotionScrubWasPlaying_ = motionEditor_.IsPlaying();
        return;
    }

    bool docUpdated = false;
    if (lastMotionScrubDocPatchRev_ != patchRev) {
        std::vector<std::uint8_t> amobBytes;
        if (motionEditor_.ExportAmobBytes(amobBytes, nullptr) && !amobBytes.empty()) {
            auto doc = std::make_shared<aero::motion::MotionDocumentOwner>();
            if (aero::motion::DecodeAmobOwned(amobBytes.data(), amobBytes.size(), *doc, nullptr) &&
                SetMotionScopeDocument(motionScrubNodeId_, doc)) {
                (void)aero::motion::SetMotionStretch(*motionPreviewWorld_,
                    motionScrubNodeId_, aero::Stretch::Uniform, aero::StretchDirection::Both);
                lastMotionScrubDocPatchRev_ = patchRev;
                docUpdated = true;
            }
        }
    }

    const std::uint32_t scrubClip = motionEditor_.ScrubClipIndex();
    const float scrubT = motionEditor_.ScrubTimeSec();
    const bool isPlaying = motionEditor_.IsPlaying();
    const bool needSeek = docUpdated ||
                          forceSeek ||
                          motionScrubForceSeek_ ||
                          (scrubClip != lastMotionScrubClipIdx_) ||
                          (!isPlaying && std::fabs(scrubT - lastMotionScrubTimeSec_) > 1e-4f);

    (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionPreviewNodeId_, true);
    if (needSeek) {
        std::uint32_t globalClip = aero::motion::kMotionInvalidIndex;
        auto* rt = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_);
        const auto h = aero::motion::ResolveMotionEditorInstance(*motionPreviewWorld_, motionScrubNodeId_);
        if (rt && h.IsValid()) {
            if (const auto* doc = rt->GetDocumentView(h)) {
                const auto board = rt->GetArtboardIndex(h);
                if (board < doc->artboards.size() && scrubClip < doc->artboards[board].clipsRange.count)
                    globalClip = doc->artboards[board].clipsRange.offset + scrubClip;
            }
        }
        if (globalClip != aero::motion::kMotionInvalidIndex &&
            aero::motion::PlayMotionClip(*motionPreviewWorld_, motionScrubNodeId_, globalClip, scrubT)) {
            (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionScrubNodeId_, false);
            if (rt) {
                (void)rt->StepDeterministic(0.0f);
                rt->ClearEvents();
            }
        }
    }
    (void)aero::motion::SetMotionSpeed(*motionPreviewWorld_, motionScrubNodeId_, motionEditor_.PlaybackSpeed());
    (void)aero::motion::SetMotionPaused(*motionPreviewWorld_, motionScrubNodeId_, !isPlaying);
    lastMotionScrubClipIdx_ = scrubClip;
    lastMotionScrubTimeSec_ = scrubT;
    lastMotionScrubWasPlaying_ = isPlaying;
    motionScrubForceSeek_ = false;
}

bool StudioWorkbenchSession::RenderMotionViewportAndPublishTexture() {
    if (!motionEditor_.IsLoaded()) return false;
    const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
    const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
    float abW = 500.0f, abH = 500.0f;
    (void)motionEditor_.GetArtboardSize(abW, abH);
    if (motionEditor_.IsAnim2d()) {
        const float span = ComputeAnim2dStageSpanPx(motionEditor_.GetAnim2DAsset(), motionEditor_.ActiveClipIndex());
        abW = span;
        abH = span;
    }
    const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);

    // Ensure live MotionPreviewWorld & Scrub node are attached and synced before reading poses/gizmos
    SyncMotionScrubNodePlayback(false);
    ResolveMotionCompanionSpriteIfNeeded();

    const std::uint64_t patchRev = motionEditor_.GetSummary().patchRevision;
    const bool useScrubNode = (motionInteractivePreview_ || motionEditor_.IsScrubPoseActive()) && motionScrubNodeId_.IsValid();

    // Evaluate live MotionScene OR Engine-Native .anim2d pose
    std::vector<aero::motion::MotionMat2D> activeWorldMats;
    std::vector<aero::motion::MotionEvaluatedNodePose> activeEvalNodes;
    const aero::motion::MotionDocumentView* activeDocView = nullptr;
    if (!motionEditor_.IsAnim2d() && motionPreviewWorld_) {
        if (const auto* rt = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_)) {
            const aero::VisualNodeId activeVisualNodeId = useScrubNode ? motionScrubNodeId_ : motionPreviewNodeId_;
            const auto h = aero::motion::ResolveMotionEditorInstance(*motionPreviewWorld_, activeVisualNodeId);
            if (h.IsValid()) {
                activeDocView = rt->GetDocumentView(h);
                rt->ComputeArtboardNodeWorldMatrices(h, activeWorldMats);
                const auto evalSpan = rt->GetEvaluatedNodes(h);
                activeEvalNodes.assign(evalSpan.begin(), evalSpan.end());
            }
        }
    }

    // Populate dedicated Motion gizmo list (only for .amob; .anim2d renders its own single-coordinate gizmos)
    lastMotionGizmos_.Clear();
    const float handleLenArt = std::max(20.0f, 56.0f / fit.scale);
    const bool showColliders = motionShowHitboxes_ || draw2DColliderGizmos_ || drawColliderGizmos_;
    if (!motionEditor_.IsAnim2d()) {
        motionEditor_.BuildViewportGizmos(
            gizmoMode_,
            hoveredGizmoAxis_,
            activeGizmoAxis_,
            showColliders,
            lastMotionGizmos_,
            handleLenArt,
            activeWorldMats.empty() ? nullptr : &activeWorldMats);
    }

    const bool hasCompanionSprites = !motionEditor_.IsAnim2d() && motionCompanionSprite_.valid && !motionCompanionSprite_.texturePath.empty();
    const bool hasEmbeddedSprites = activeDocView && !activeDocView->spriteFrames.empty();
    const bool hasBitmapOverlay = hasCompanionSprites || hasEmbeddedSprites;

    // Rasterize live MotionScene OR .anim2d Flipbook + Sockets
    std::vector<std::uint8_t> rgba;
    const bool useLiveBackdrop = motionLiveBackdrop_;
    if (motionEditor_.IsAnim2d()) {
        rgba.resize(static_cast<std::size_t>(vpW) * vpH * 4u);
        for (std::size_t i = 0u; i < rgba.size(); i += 4u) {
            rgba[i + 0u] = 24u;
            rgba[i + 1u] = 27u;
            rgba[i + 2u] = 33u;
            rgba[i + 3u] = 255u;
        }
        const float cxArt = fit.originX + fit.abW * 0.5f * fit.scale;
        const float cyArt = fit.originY + fit.abH * 0.5f * fit.scale;

        const auto& stageGuides = motionEditor_.GetAnim2dStageGuides();
        if (useLiveBackdrop) {
            auto blendScaledBackdropA2 = [&](const std::vector<std::uint8_t>& src, std::uint32_t sw, std::uint32_t sh, unsigned weight255, bool useSrcAlpha) {
                if (src.empty() || sw == 0u || sh == 0u || src.size() < static_cast<std::size_t>(sw) * sh * 4u) return;
                for (std::uint32_t y = 0u; y < vpH; ++y) {
                    const std::uint32_t sy = std::min(sh - 1u, (y * sh) / vpH);
                    for (std::uint32_t x = 0u; x < vpW; ++x) {
                        const std::uint32_t sx = std::min(sw - 1u, (x * sw) / vpW);
                        const std::size_t sOff = (static_cast<std::size_t>(sy) * sw + sx) * 4u;
                        const std::size_t dOff = (static_cast<std::size_t>(y) * vpW + x) * 4u;
                        const unsigned sr = (static_cast<unsigned>(src[sOff + 0u]) * weight255) / 255u;
                        const unsigned sg = (static_cast<unsigned>(src[sOff + 1u]) * weight255) / 255u;
                        const unsigned sb = (static_cast<unsigned>(src[sOff + 2u]) * weight255) / 255u;
                        if (useSrcAlpha) {
                            const unsigned sa = (static_cast<unsigned>(src[sOff + 3u]) * weight255) / 255u;
                            const unsigned invA = 255u - std::min(255u, sa);
                            rgba[dOff + 0u] = static_cast<std::uint8_t>(std::min(255u, sr + (rgba[dOff + 0u] * invA) / 255u));
                            rgba[dOff + 1u] = static_cast<std::uint8_t>(std::min(255u, sg + (rgba[dOff + 1u] * invA) / 255u));
                            rgba[dOff + 2u] = static_cast<std::uint8_t>(std::min(255u, sb + (rgba[dOff + 2u] * invA) / 255u));
                        } else {
                            rgba[dOff + 0u] = static_cast<std::uint8_t>(std::min(255u, sr));
                            rgba[dOff + 1u] = static_cast<std::uint8_t>(std::min(255u, sg));
                            rgba[dOff + 2u] = static_cast<std::uint8_t>(std::min(255u, sb));
                        }
                        rgba[dOff + 3u] = 255u;
                    }
                }
            };
            if (HasExternalRuntimeConnected() && stageGuides.useGpuPreviewHost) {
                PollExternalViewportFrame();
            }
            if (!HasExternalRuntimeConnected() && lastSceneTearOffRgba_.empty() && schemaDoc_.NodeCount() > 0u) {
                RenderSceneViewportIfNeeded(true);
            }
            if (HasExternalRuntimeConnected() && !lastExternalFrameCache_.cpuFallback.empty() &&
                lastExternalFrameCache_.gpuTexture.width > 0u && lastExternalFrameCache_.gpuTexture.height > 0u) {
                blendScaledBackdropA2(
                    lastExternalFrameCache_.cpuFallback,
                    lastExternalFrameCache_.gpuTexture.width,
                    lastExternalFrameCache_.gpuTexture.height,
                    155u,
                    false);
            } else if (!lastSceneTearOffRgba_.empty() && lastSceneTearOffW_ > 0u && lastSceneTearOffH_ > 0u) {
                blendScaledBackdropA2(lastSceneTearOffRgba_, lastSceneTearOffW_, lastSceneTearOffH_, 155u, false);
            } else {
                backdropSurface_.OnViewportResized({vpW, vpH, vpW, vpH, 1.0f});
                backdropSurface_.OnViewportVisibilityChanged(true);
                bridge::ViewportFrameOutput bdFrame{};
                if (backdropSurface_.PollFrameOutput(bdFrame) && !bdFrame.cpuFallback.empty()) {
                    blendScaledBackdropA2(bdFrame.cpuFallback, bdFrame.gpuTexture.width, bdFrame.gpuTexture.height, 150u, false);
                }
            }
            if (!capturedHudBackdropRgba_.empty() && capturedHudBackdropW_ > 0u && capturedHudBackdropH_ > 0u) {
                blendScaledBackdropA2(capturedHudBackdropRgba_, capturedHudBackdropW_, capturedHudBackdropH_, 160u, true);
            }
        } else if (stageGuides.showCheckerboard) {
            // Subtle Aseprite/Spine checkerboard inside the artboard stage
            const int abX0 = std::clamp(static_cast<int>(std::floor(fit.originX)), 0, static_cast<int>(vpW));
            const int abY0 = std::clamp(static_cast<int>(std::floor(fit.originY)), 0, static_cast<int>(vpH));
            const int abX1 = std::clamp(static_cast<int>(std::ceil(fit.originX + fit.abW * fit.scale)), 0, static_cast<int>(vpW));
            const int abY1 = std::clamp(static_cast<int>(std::ceil(fit.originY + fit.abH * fit.scale)), 0, static_cast<int>(vpH));
            for (int y = abY0; y < abY1; ++y) {
                const int ty = (y - abY0) >> 4;
                for (int x = abX0; x < abX1; ++x) {
                    const bool odd = (((x - abX0) >> 4) ^ ty) & 1;
                    const std::size_t off = (static_cast<std::size_t>(y) * vpW + static_cast<std::size_t>(x)) * 4u;
                    rgba[off + 0u] = odd ? 31u : 27u;
                    rgba[off + 1u] = odd ? 35u : 30u;
                    rgba[off + 2u] = odd ? 42u : 36u;
                    rgba[off + 3u] = 255u;
                }
            }
        }

        const auto* a2Asset = motionEditor_.GetAnim2DAsset();
        const aero_engine::anim2d::Anim2DEvaluatedPose* a2Pose = motionEditor_.GetAnim2DEvaluatedPose();
        // World 1-unit grid lines + emerald ground baseline (y = 0) + origin reticle (respecting StageGuideConfig)
        if (a2Asset && stageGuides.showPixelGrid) {
            const float unitStepPx = std::max(1.0f, a2Asset->pixelsPerUnit) * fit.scale;
            if (unitStepPx >= 14.0f) {
                const StudioColor gridCol{0.24f, 0.30f, 0.40f, 0.32f};
                const float gxMin = std::max(0.0f, fit.originX);
                const float gxMax = std::min(static_cast<float>(vpW), fit.originX + fit.abW * fit.scale);
                const float gyMin = std::max(0.0f, fit.originY);
                const float gyMax = std::min(static_cast<float>(vpH), fit.originY + fit.abH * fit.scale);
                for (int k = -16; k <= 16; ++k) {
                    if (k == 0) continue;
                    const float gx = cxArt + static_cast<float>(k) * unitStepPx;
                    if (gx >= gxMin && gx <= gxMax) {
                        DrawRgbaLine(rgba, vpW, vpH, gx, gyMin, gx, gyMax, gridCol, 1);
                    }
                    const float gy = cyArt + static_cast<float>(k) * unitStepPx;
                    if (gy >= gyMin && gy <= gyMax) {
                        DrawRgbaLine(rgba, vpW, vpH, gxMin, gy, gxMax, gy, gridCol, 1);
                    }
                }
            }
        }
        // Emerald ground baseline (y = 0) and subtle vertical center guide
        if (stageGuides.showGroundLine) {
            DrawRgbaLine(rgba, vpW, vpH, fit.originX, cyArt, fit.originX + fit.abW * fit.scale, cyArt, StudioColor{0.22f, 0.72f, 0.54f, 0.48f}, 1);
            DrawRgbaLine(rgba, vpW, vpH, cxArt, fit.originY, cxArt, fit.originY + fit.abH * fit.scale, StudioColor{0.30f, 0.42f, 0.58f, 0.36f}, 1);
        }
        if (stageGuides.showPivotCrosshair) {
            DrawRgbaLine(rgba, vpW, vpH, cxArt - 14.0f, cyArt, cxArt + 14.0f, cyArt, StudioColor{0.34f, 0.85f, 0.65f, 0.80f}, 1);
            DrawRgbaLine(rgba, vpW, vpH, cxArt, cyArt - 14.0f, cxArt, cyArt + 14.0f, StudioColor{0.34f, 0.85f, 0.65f, 0.80f}, 1);
        }

        if (a2Asset && a2Pose) {
            const float ppu = std::max(1.0f, a2Asset->pixelsPerUnit);
            auto loadCachedSubAnim = [&](const std::string& relPath) -> const aero_engine::anim2d::Anim2DControllerAsset* {
                if (relPath.empty()) return nullptr;
                std::filesystem::path absP = U8Path(relPath);
                if (!absP.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                    absP = (assetDb_.ProjectRoot() / absP).lexically_normal();
                }
                static std::unordered_map<std::string, std::filesystem::file_time_type> sSubAnimMtimes;
                std::error_code ec;
                const auto curMtime = std::filesystem::last_write_time(absP, ec);
                auto it = anim2dSubAnimCache_.find(relPath);
                if (it != anim2dSubAnimCache_.end() && it->second != nullptr && !ec) {
                    const auto mtIt = sSubAnimMtimes.find(relPath);
                    if (mtIt != sSubAnimMtimes.end() && mtIt->second == curMtime) {
                        return it->second.get();
                    }
                }
                auto loaded = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>();
                if (!aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(absP, *loaded, nullptr)) {
                    anim2dSubAnimCache_.erase(relPath);
                    sSubAnimMtimes.erase(relPath);
                    return nullptr;
                }
                const auto* ptr = loaded.get();
                anim2dSubAnimCache_[relPath] = std::move(loaded);
                if (!ec) sSubAnimMtimes[relPath] = curMtime;
                return ptr;
            };

            auto blitLeafVisual = [&](
                const aero_engine::anim2d::Anim2DEvaluatedVisual& vis,
                const StudioColor& tint,
                float parentWorldX, float parentWorldY,
                float parentRotDeg, float parentScaleX, float parentScaleY,
                bool parentFlipX, bool parentFlipY) {
                std::string drawTexPath(vis.baseColorPath);
                if (drawTexPath.empty() && !a2Asset->slots.empty()) {
                    drawTexPath = a2Asset->slots[0].baseColorPath;
                }
                if (drawTexPath.empty()) return;
                const SoftwareViewportTexCacheEntry* tex = LoadCachedViewportTexture(drawTexPath);
                if (!tex || !tex->img.Valid()) return;

                float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                float slicePivotX = 0.5f, slicePivotY = 0.5f;
                bool hasSlicePivot = false;
                if (!vis.sliceName.empty()) {
                    for (const auto& sl : tex->imp.slices) {
                        if (sl.name == vis.sliceName) {
                            u0 = sl.u0; v0 = sl.v0; u1 = sl.u1; v1 = sl.v1;
                            if (std::fabs(sl.pivotX - 0.5f) > 1e-4f || std::fabs(sl.pivotY - 0.5f) > 1e-4f) {
                                slicePivotX = sl.pivotX;
                                slicePivotY = sl.pivotY;
                                hasSlicePivot = true;
                            }
                            break;
                        }
                    }
                }
                // Match WorldRenderer PPU & .import slice pivot parity!
                const float texPpu = (tex->imp.pixelsPerUnit > 0.5f) ? tex->imp.pixelsPerUnit : ppu;
                const float ppuScale = ppu / std::max(1.0f, texPpu);
                const float rawW = (vis.worldWidth > 1e-4f)
                    ? (vis.worldWidth * ppu)
                    : std::max(8.0f, std::fabs(u1 - u0) * static_cast<float>(tex->img.width) * ppuScale);
                const float rawH = (vis.worldHeight > 1e-4f)
                    ? (vis.worldHeight * ppu)
                    : std::max(8.0f, std::fabs(v1 - v0) * static_cast<float>(tex->img.height) * ppuScale);
                const bool effFlipX = ((vis.flipX != parentFlipX) != anim2dPreviewFlipX_);
                const bool effFlipY = (vis.flipY != parentFlipY);
                float basePivotX = vis.pivotX;
                float basePivotY = vis.pivotY;
                if (hasSlicePivot && std::fabs(basePivotX - 0.5f) < 1e-4f && std::fabs(basePivotY - 0.5f) < 1e-4f) {
                    basePivotX = slicePivotX;
                    basePivotY = slicePivotY;
                }
                const float effPivotX = (parentFlipX != anim2dPreviewFlipX_) ? (1.0f - basePivotX) : basePivotX;

                const float lx = parentFlipX ? -vis.localX : vis.localX;
                const float ly = parentFlipY ? -vis.localY : vis.localY;
                const float prRad = parentRotDeg * (3.14159265f / 180.0f);
                const float pc = std::cos(prRad), ps = std::sin(prRad);
                const float compX = parentWorldX + (lx * pc - ly * ps) * parentScaleX;
                const float compY = parentWorldY + (lx * ps + ly * pc) * parentScaleY;
                const float compRot = parentRotDeg + (parentFlipX ? -vis.rotationDeg : vis.rotationDeg);
                const float compScaleX = vis.scaleX * parentScaleX;
                const float compScaleY = vis.scaleY * parentScaleY;

                const float hwPx = 0.5f * rawW * std::fabs(compScaleX) * fit.scale;
                const float hhPx = 0.5f * rawH * std::fabs(compScaleY) * fit.scale;
                const float effLocalX = anim2dPreviewFlipX_ ? -compX : compX;
                const float effRotDeg = anim2dPreviewFlipX_ ? -compRot : compRot;
                const float rad = -effRotDeg * (3.14159265f / 180.0f);
                const float cs = std::cos(rad);
                const float sn = std::sin(rad);
                const float ox = (0.5f - effPivotX) * (2.0f * hwPx);
                const float oy = (basePivotY - 0.5f) * (2.0f * hhPx);
                const float drawCx = cxArt + effLocalX * ppu * fit.scale + (ox * cs - oy * sn);
                const float drawCy = cyArt - compY * ppu * fit.scale + (ox * sn + oy * cs);
                const float sx = effFlipX ? -hwPx : hwPx;
                const float sy = effFlipY ? -hhPx : hhPx;
                const bridge::StudioImageData* normImg = nullptr;
                const bridge::StudioImageData* emisImg = nullptr;
                if (stageGuides.useGpuPreviewHost) {
                    if (!vis.normalMapPath.empty()) {
                        if (const auto* nTex = LoadCachedViewportTexture(std::string(vis.normalMapPath)); nTex && nTex->img.Valid()) {
                            normImg = &nTex->img;
                        }
                    }
                    if (!vis.emissiveMapPath.empty()) {
                        if (const auto* eTex = LoadCachedViewportTexture(std::string(vis.emissiveMapPath)); eTex && eTex->img.Valid()) {
                            emisImg = &eTex->img;
                        }
                    }
                }
                const float emBoost = (!emisImg && vis.emissiveIntensity > 1.01f) ? vis.emissiveIntensity : 1.0f;
                const StudioColor effTint{
                    std::clamp(tint.r * vis.tintR * emBoost, 0.0f, 3.0f),
                    std::clamp(tint.g * vis.tintG * emBoost, 0.0f, 3.0f),
                    std::clamp(tint.b * vis.tintB * emBoost, 0.0f, 3.0f),
                    std::clamp(tint.a * vis.opacity, 0.0f, 1.0f)};
                BlitAffineQuadSubrectToRgba(
                    rgba, vpW, vpH, tex->img,
                    u0, v0, u1, v1,
                    drawCx, drawCy,
                    sx * cs, sx * sn,
                    -sy * sn, sy * cs,
                    effTint, vis.blendMode,
                    normImg, emisImg,
                    vis.emissiveIntensity, vis.lit2D,
                    effRotDeg * (3.14159265f / 180.0f),
                    effFlipX, effFlipY,
                    stageGuides.useGpuPreviewHost && stageGuides.previewLighting);
            };

            auto blitVisual = [&](const aero_engine::anim2d::Anim2DEvaluatedVisual& vis, const StudioColor& tint) {
                if (vis.baseColorPath.size() >= 7u &&
                    (vis.baseColorPath.compare(vis.baseColorPath.size() - 7u, 7u, ".anim2d") == 0 ||
                     vis.baseColorPath.compare(vis.baseColorPath.size() - 7u, 7u, ".ANIM2D") == 0)) {
                    const auto* subA2 = loadCachedSubAnim(std::string(vis.baseColorPath));
                    if (!subA2 || subA2->clips.empty()) return;
                    std::uint32_t scIdx = 0u;
                    if (!vis.sliceName.empty()) {
                        const auto found = subA2->FindClipIndex(vis.sliceName);
                        if (found < subA2->clips.size()) scIdx = found;
                    }
                    if (!aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(
                            *subA2, scIdx, vis.localTimeSec, a2Pose->dir32, subA2->clips[scIdx].name, anim2dStageSubPoseScratch_) ||
                        anim2dStageSubPoseScratch_.visuals.empty()) {
                        return;
                    }
                    for (const auto& sv : anim2dStageSubPoseScratch_.visuals) {
                        blitLeafVisual(
                            sv, tint,
                            vis.localX, vis.localY, vis.rotationDeg, vis.scaleX, vis.scaleY,
                            vis.flipX, vis.flipY);
                    }
                    return;
                }
                blitLeafVisual(vis, tint, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, false, false);
            };

            auto blitFullPose = [&](const aero_engine::anim2d::Anim2DEvaluatedPose& p, const StudioColor& tint) {
                for (const auto& vis : p.visuals) {
                    blitVisual(vis, tint);
                }
            };

            // Multi-frame configurable Onion Skinning across ALL visible visual tracks (respecting OnionSkinConfig)
            const auto& onionCfg = motionEditor_.GetAnim2dOnionSkinConfig();
            const bool drawOnion = (motionOnionSkinEnabled_ || onionCfg.enabled) && a2Pose->clipIndex < a2Asset->clips.size();
            auto renderOnionGhosts = [&]() {
                if (!drawOnion) return;
                const auto& clip = a2Asset->clips[a2Pose->clipIndex];
                const float dtStep = 1.0f / std::max(1.0f, clip.fps);
                const float dur = std::max(clip.cachedDurationSec, dtStep);
                const bool wraps = onionCfg.wrapLoop && (clip.loopMode == aero_engine::anim2d::Anim2DLoopMode::Loop);
                const int prevCount = std::clamp(onionCfg.prevFrames, 0, 5);
                const int nextCount = std::clamp(onionCfg.nextFrames, 0, 5);
                const float baseAlpha = std::clamp(onionCfg.baseOpacity, 0.05f, 0.85f);
                const std::string& skin = motionEditor_.Anim2DPreviewSkin();
                aero_engine::anim2d::Anim2DEvaluatedPose ghostPose{};
                for (int back = prevCount; back >= 1; --back) {
                    const float rawPrev = a2Pose->clipTimeSec - dtStep * static_cast<float>(back);
                    if (!wraps && rawPrev < -dtStep * 0.25f) continue;
                    float prevT = rawPrev;
                    if (prevT < 0.0f) {
                        prevT = wraps ? std::fmod(std::fmod(prevT, dur) + dur, dur) : 0.0f;
                    }
                    if (std::fabs(prevT - a2Pose->clipTimeSec) < 1e-4f) continue;
                    const float decay = static_cast<float>(prevCount - back + 1) / static_cast<float>(std::max(1, prevCount));
                    const float alpha = baseAlpha * (0.45f + 0.55f * decay);
                    if (aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(
                            *a2Asset, a2Pose->clipIndex, prevT,
                            a2Pose->dir32, a2Pose->currentStateName, ghostPose, skin)) {
                        blitFullPose(ghostPose, StudioColor{0.32f, 0.78f, 1.0f, alpha});
                    }
                }
                for (int fwd = 1; fwd <= nextCount; ++fwd) {
                    const float rawNext = a2Pose->clipTimeSec + dtStep * static_cast<float>(fwd);
                    if (!wraps && rawNext > dur + 1e-4f) continue;
                    float nextT = rawNext;
                    if (nextT >= dur) nextT = wraps ? std::fmod(nextT, dur) : dur;
                    if (std::fabs(nextT - a2Pose->clipTimeSec) < 1e-4f) continue;
                    const float decay = static_cast<float>(nextCount - fwd + 1) / static_cast<float>(std::max(1, nextCount));
                    const float alpha = baseAlpha * (0.40f + 0.50f * decay);
                    if (aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(
                            *a2Asset, a2Pose->clipIndex, nextT,
                            a2Pose->dir32, a2Pose->currentStateName, ghostPose, skin)) {
                        blitFullPose(ghostPose, StudioColor{1.0f, 0.44f, 0.68f, alpha});
                    }
                }
            };
            if (!onionCfg.drawInFront) renderOnionGhosts();

            // Render all unified pose.visuals (already sorted by sortingOrderOffset)
            blitFullPose(*a2Pose, StudioColor{1.0f, 1.0f, 1.0f, 1.0f});
            if (onionCfg.drawInFront) renderOnionGhosts();

            // Root Motion Trajectory Trail overlay (respecting StageGuideConfig::showRootMotionTrail)
            if (stageGuides.showRootMotionTrail && a2Pose->clipIndex < a2Asset->clips.size()) {
                const auto& curClip = a2Asset->clips[a2Pose->clipIndex];
                if (curClip.hasRootMotion && !curClip.rootMotionCurves.empty()) {
                    const float dur = std::max(0.05f, curClip.cachedDurationSec);
                    const float mirrorSign = (a2Pose->mirrorX != anim2dPreviewFlipX_) ? -1.0f : 1.0f;
                    auto evalRootAt = [&](float tSec, float& ox, float& oy) {
                        ox = 0.0f;
                        oy = 0.0f;
                        for (const auto& ct : curClip.rootMotionCurves) {
                            if (ct.keys.empty()) continue;
                            if (ct.channel == aero_engine::anim2d::Anim2DCurveChannel::RootX) {
                                ox = aero_engine::anim2d::EvaluateCurveTrack(ct, tSec, 0.0f) * mirrorSign;
                            } else if (ct.channel == aero_engine::anim2d::Anim2DCurveChannel::RootY) {
                                oy = aero_engine::anim2d::EvaluateCurveTrack(ct, tSec, 0.0f);
                            }
                        }
                    };
                    constexpr int kSamples = 24;
                    float prevPx = cxArt, prevPy = cyArt;
                    float lastPx = cxArt, lastPy = cyArt;
                    const StudioColor rmLineCol{0.18f, 0.90f, 0.62f, 0.85f};
                    for (int si = 0; si <= kSamples; ++si) {
                        const float ts = (static_cast<float>(si) / static_cast<float>(kSamples)) * dur;
                        float rx = 0.0f, ry = 0.0f;
                        evalRootAt(ts, rx, ry);
                        const float px = cxArt + rx * ppu * fit.scale;
                        const float py = cyArt - ry * ppu * fit.scale;
                        if (si > 0) {
                            DrawRgbaLine(rgba, vpW, vpH, prevPx, prevPy, px, py, rmLineCol, 2);
                        }
                        if (si == kSamples && std::hypot(px - prevPx, py - prevPy) > 2.0f) {
                            DrawRgbaArrow(rgba, vpW, vpH, prevPx, prevPy, px, py, rmLineCol, 2);
                        }
                        prevPx = px; prevPy = py;
                        lastPx = px; lastPy = py;
                    }
                    (void)lastPx; (void)lastPy;
                    float curRx = 0.0f, curRy = 0.0f;
                    evalRootAt(a2Pose->clipTimeSec, curRx, curRy);
                    const float cpx = cxArt + curRx * ppu * fit.scale;
                    const float cpy = cyArt - curRy * ppu * fit.scale;
                    FillRgbaRect(rgba, vpW, vpH, cpx - 4.0f, cpy - 4.0f, cpx + 4.0f, cpy + 4.0f, StudioColor{0.45f, 1.0f, 0.78f, 1.0f});
                }

                // Selected visual track transform + pivot gizmo (bounding box, 4 corner scale handles, top rotation knob, draggable pivot)
                if (anim2dSelectedFocusKind_ == "visual_track" &&
                    anim2dSelectedVisualTrackIdx_ >= 0 &&
                    static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < curClip.visualTracks.size()) {
                    const auto& selVt = curClip.visualTracks[static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_)];
                    for (const auto& vis : a2Pose->visuals) {
                        if (vis.isEquip || vis.name != selVt.name) continue;
                        float rawW = vis.worldWidth * ppu;
                        float rawH = vis.worldHeight * ppu;
                        float basePivotX = vis.pivotX;
                        float basePivotY = vis.pivotY;
                        std::string drawTexPath(vis.baseColorPath);
                        if (drawTexPath.empty() && !a2Asset->slots.empty()) drawTexPath = a2Asset->slots[0].baseColorPath;
                        if (!drawTexPath.empty()) {
                            if (const auto* tex = LoadCachedViewportTexture(drawTexPath); tex && tex->img.Valid()) {
                                float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                                float spX = 0.5f, spY = 0.5f;
                                bool hasSp = false;
                                if (!vis.sliceName.empty()) {
                                    for (const auto& sl : tex->imp.slices) {
                                        if (sl.name == vis.sliceName) {
                                            u0 = sl.u0; v0 = sl.v0; u1 = sl.u1; v1 = sl.v1;
                                            if (std::fabs(sl.pivotX - 0.5f) > 1e-4f || std::fabs(sl.pivotY - 0.5f) > 1e-4f) {
                                                spX = sl.pivotX; spY = sl.pivotY; hasSp = true;
                                            }
                                            break;
                                        }
                                    }
                                }
                                const float texPpu = (tex->imp.pixelsPerUnit > 0.5f) ? tex->imp.pixelsPerUnit : ppu;
                                const float ppuScale = ppu / std::max(1.0f, texPpu);
                                if (rawW <= 1e-4f) rawW = std::max(8.0f, std::fabs(u1 - u0) * static_cast<float>(tex->img.width) * ppuScale);
                                if (rawH <= 1e-4f) rawH = std::max(8.0f, std::fabs(v1 - v0) * static_cast<float>(tex->img.height) * ppuScale);
                                if (hasSp && std::fabs(basePivotX - 0.5f) < 1e-4f && std::fabs(basePivotY - 0.5f) < 1e-4f) {
                                    basePivotX = spX; basePivotY = spY;
                                }
                            }
                        }
                        if (rawW <= 1e-4f) rawW = ppu;
                        if (rawH <= 1e-4f) rawH = ppu;
                        const float effPivotX = anim2dPreviewFlipX_ ? (1.0f - basePivotX) : basePivotX;
                        const float effLocalX = anim2dPreviewFlipX_ ? -vis.localX : vis.localX;
                        const float effRotDeg = anim2dPreviewFlipX_ ? -vis.rotationDeg : vis.rotationDeg;
                        const float rad = -effRotDeg * (3.14159265f / 180.0f);
                        const float cs = std::cos(rad);
                        const float sn = std::sin(rad);
                        const float hwPx = 0.5f * rawW * std::max(0.05f, std::fabs(vis.scaleX)) * fit.scale;
                        const float hhPx = 0.5f * rawH * std::max(0.05f, std::fabs(vis.scaleY)) * fit.scale;
                        const float pivPx = cxArt + effLocalX * ppu * fit.scale;
                        const float pivPy = cyArt - vis.localY * ppu * fit.scale;
                        const float ox = (0.5f - effPivotX) * (2.0f * hwPx);
                        const float oy = (basePivotY - 0.5f) * (2.0f * hhPx);
                        const float boxCx = pivPx + (ox * cs - oy * sn);
                        const float boxCy = pivPy + (ox * sn + oy * cs);
                        const float ax = cs * hwPx, ay = sn * hwPx;
                        const float bx = -sn * hhPx, by = cs * hhPx;
                        const Pt2D vCorners[4] = {
                            {boxCx - ax - bx, boxCy - ay - by},
                            {boxCx + ax - bx, boxCy + ay - by},
                            {boxCx + ax + bx, boxCy + ay + by},
                            {boxCx - ax + bx, boxCy - ay + by},
                        };
                        const StudioColor boxCol{0.34f, 0.78f, 1.0f, 0.78f};
                        DrawRgbaLine(rgba, vpW, vpH, vCorners[0].x, vCorners[0].y, vCorners[1].x, vCorners[1].y, boxCol, 1);
                        DrawRgbaLine(rgba, vpW, vpH, vCorners[1].x, vCorners[1].y, vCorners[2].x, vCorners[2].y, boxCol, 1);
                        DrawRgbaLine(rgba, vpW, vpH, vCorners[2].x, vCorners[2].y, vCorners[3].x, vCorners[3].y, boxCol, 1);
                        DrawRgbaLine(rgba, vpW, vpH, vCorners[3].x, vCorners[3].y, vCorners[0].x, vCorners[0].y, boxCol, 1);
                        if (!selVt.locked) {
                            for (const auto& c : vCorners) {
                                FillRgbaRect(rgba, vpW, vpH, c.x - 4.0f, c.y - 4.0f, c.x + 4.0f, c.y + 4.0f, StudioColor{0.20f, 0.65f, 0.96f, 0.95f});
                                FillRgbaRect(rgba, vpW, vpH, c.x - 2.5f, c.y - 2.5f, c.x + 2.5f, c.y + 2.5f, StudioColor{1.0f, 1.0f, 1.0f, 1.0f});
                            }
                            const float topMidX = boxCx - bx;
                            const float topMidY = boxCy - by;
                            const float knobScale = (hhPx + 22.0f) / std::max(1.0f, hhPx);
                            const float knobX = boxCx - bx * knobScale;
                            const float knobY = boxCy - by * knobScale;
                            DrawRgbaLine(rgba, vpW, vpH, topMidX, topMidY, knobX, knobY, boxCol, 2);
                            FillRgbaRect(rgba, vpW, vpH, knobX - 4.5f, knobY - 4.5f, knobX + 4.5f, knobY + 4.5f, StudioColor{0.24f, 0.56f, 0.98f, 1.0f});
                            FillRgbaRect(rgba, vpW, vpH, knobX - 2.0f, knobY - 2.0f, knobX + 2.0f, knobY + 2.0f, StudioColor{1.0f, 1.0f, 1.0f, 0.95f});
                        }
                        const StudioColor pivCol{0.22f, 0.92f, 0.78f, 0.96f};
                        DrawRgbaLine(rgba, vpW, vpH, pivPx - 10.0f, pivPy, pivPx + 10.0f, pivPy, pivCol, 2);
                        DrawRgbaLine(rgba, vpW, vpH, pivPx, pivPy - 10.0f, pivPx, pivPy + 10.0f, pivCol, 2);
                        FillRgbaRect(rgba, vpW, vpH, pivPx - 3.0f, pivPy - 3.0f, pivPx + 3.0f, pivPy + 3.0f, StudioColor{1.0f, 1.0f, 1.0f, 1.0f});
                        break;
                    }
                }
            }

            // Optional Actor-level BodyBox gizmo (cyan)
            if (showColliders && a2Asset->hasBodyBox) {
                const float bcx = cxArt + (anim2dPreviewFlipX_ ? -a2Asset->bodyOffsetX : a2Asset->bodyOffsetX) * ppu * fit.scale;
                const float bcy = cyArt - a2Asset->bodyOffsetY * ppu * fit.scale;
                const float bhw = a2Asset->bodyHalfW * ppu * fit.scale;
                const float bhh = a2Asset->bodyHalfH * ppu * fit.scale;
                const StudioColor bodyCol{0.30f, 0.78f, 0.96f, 0.55f};
                DrawRgbaLine(rgba, vpW, vpH, bcx - bhw, bcy - bhh, bcx + bhw, bcy - bhh, bodyCol, 1);
                DrawRgbaLine(rgba, vpW, vpH, bcx + bhw, bcy - bhh, bcx + bhw, bcy + bhh, bodyCol, 1);
                DrawRgbaLine(rgba, vpW, vpH, bcx + bhw, bcy + bhh, bcx - bhw, bcy + bhh, bodyCol, 1);
                DrawRgbaLine(rgba, vpW, vpH, bcx - bhw, bcy + bhh, bcx - bhw, bcy - bhh, bodyCol, 1);
            }

            // Event spawnAsset trajectory arrow preview (shown near event time or when selected)
            if (a2Pose->clipIndex < a2Asset->clips.size()) {
                const auto& curClip = a2Asset->clips[a2Pose->clipIndex];
                for (std::size_t ei = 0u; ei < curClip.events.size(); ++ei) {
                    const auto& ev = curClip.events[ei];
                    if (!ev.visible || ev.spawnAsset.empty()) continue;
                    const bool isSelEv = (anim2dSelectedFocusKind_ == "event" && anim2dSelectedEventIdx_ == static_cast<std::int32_t>(ei));
                    if (!isSelEv && std::fabs(a2Pose->clipTimeSec - ev.timeSec) > 0.12f) continue;
                    float sockX = 0.0f, sockY = 0.0f;
                    for (const auto& evSk : a2Pose->sockets) {
                        if (evSk.name == ev.spawnMount) { sockX = evSk.localX; sockY = evSk.localY; break; }
                    }
                    const float effSockX = anim2dPreviewFlipX_ ? -sockX : sockX;
                    const float dirSign = (a2Pose->mirrorX != anim2dPreviewFlipX_) ? -1.0f : 1.0f;
                    const float mx = cxArt + effSockX * ppu * fit.scale;
                    const float my = cyArt - sockY * ppu * fit.scale;
                    const float ax = mx + dirSign * 34.0f;
                    const StudioColor spawnCol{0.25f, 0.85f, 1.0f, 0.85f};
                    DrawRgbaLine(rgba, vpW, vpH, mx, my, ax, my, spawnCol, 2);
                    DrawRgbaLine(rgba, vpW, vpH, ax, my, ax - dirSign * 6.0f, my - 4.0f, spawnCol, 2);
                    DrawRgbaLine(rgba, vpW, vpH, ax, my, ax - dirSign * 6.0f, my + 4.0f, spawnCol, 2);
                }
            }

            // Mount Gizmos (Hitbox=red, Hurtbox=green, Trigger=yellow, AnchorPoint=amber crosshair) via unified resolver
            if (showColliders && a2Pose->clipIndex < a2Asset->clips.size()) {
                const auto& curClip = a2Asset->clips[a2Pose->clipIndex];
                for (std::int32_t mi = 0; mi < static_cast<std::int32_t>(curClip.mounts.size()); ++mi) {
                    const auto& m = curClip.mounts[static_cast<std::size_t>(mi)];
                    if (!m.visible) continue;
                    const float sampleT = a2Pose->clipTimeSec;
                    if (sampleT + 1e-5f < m.startTimeSec) continue;
                    if (m.endTimeSec >= 0.0f && sampleT > m.endTimeSec + 1e-5f) continue;

                    const StageResolvedMount2D rm = ResolveAnim2dMountForStage(a2Pose, curClip, m, sampleT, anim2dPreviewFlipX_);
                    if (!rm.visible) continue;
                    const float evalHw = rm.halfW;
                    const float evalHh = rm.halfH;
                    const float mx = cxArt + rm.x * ppu * fit.scale;
                    const float my = cyArt - rm.y * ppu * fit.scale;
                    const float mRot = rm.rotDeg;
                    const bool isSelMount = (anim2dSelectedFocusKind_ == "mount" && anim2dSelectedMountIdx_ == mi);

                    if (m.kind == aero_engine::anim2d::Anim2DMountKind::AnchorPoint) {
                        const StudioColor ancCol = isSelMount
                            ? StudioColor{1.0f, 0.86f, 0.30f, 1.0f}
                            : StudioColor{0.92f, 0.68f, 0.22f, 0.90f};
                        const float rad = -mRot * (3.14159265f / 180.0f);
                        const float cs = std::cos(rad) * (isSelMount ? 9.0f : 7.0f);
                        const float sn = std::sin(rad) * (isSelMount ? 9.0f : 7.0f);
                        DrawRgbaLine(rgba, vpW, vpH, mx - cs, my - sn, mx + cs, my + sn, ancCol, isSelMount ? 3 : 2);
                        DrawRgbaLine(rgba, vpW, vpH, mx + sn, my - cs, mx - sn, my + cs, ancCol, isSelMount ? 3 : 2);
                        // Directional facing arrow for AnchorPoint (matching v4 concept render)
                        const float axTip = mx + std::cos(rad) * 20.0f;
                        const float ayTip = my + std::sin(rad) * 20.0f;
                        DrawRgbaArrow(rgba, vpW, vpH, mx, my, axTip, ayTip, ancCol, isSelMount ? 2 : 1);
                        if (isSelMount) {
                            FillRgbaRect(rgba, vpW, vpH, mx - 3.5f, my - 3.5f, mx + 3.5f, my + 3.5f, StudioColor{1.0f, 1.0f, 1.0f, 0.95f});
                        }
                    } else {
                        const StudioColor boxC = (m.kind == aero_engine::anim2d::Anim2DMountKind::Hurtbox)
                            ? StudioColor{0.24f, 0.90f, 0.44f, isSelMount ? 1.0f : 0.85f}
                            : ((m.kind == aero_engine::anim2d::Anim2DMountKind::Trigger)
                                ? StudioColor{0.96f, 0.78f, 0.22f, isSelMount ? 1.0f : 0.85f}
                                : StudioColor{0.96f, 0.30f, 0.32f, isSelMount ? 1.0f : 0.88f});
                        const float mhw = evalHw * ppu * fit.scale;
                        const float mhh = evalHh * ppu * fit.scale;
                        const float rad = (m.shape == aero_engine::anim2d::Anim2DColliderShape::Aabb)
                            ? 0.0f
                            : (-mRot * (3.14159265f / 180.0f));
                        const float cs = std::cos(rad);
                        const float sn = std::sin(rad);
                        const float ax = cs * mhw, ay = sn * mhw;
                        const float bx = -sn * mhh, by = cs * mhh;
                        const Pt2D corners[4] = {
                            {mx - ax - bx, my - ay - by},
                            {mx + ax - bx, my + ay - by},
                            {mx + ax + bx, my + ay + by},
                            {mx - ax + bx, my - ay + by},
                        };
                        if (isSelMount) {
                            FillRgbaConvexQuad(rgba, vpW, vpH, corners, 4, StudioColor{boxC.r, boxC.g, boxC.b, 0.14f});
                        }
                        const int lineW = isSelMount ? 2 : 1;
                        if (m.shape == aero_engine::anim2d::Anim2DColliderShape::Circle) {
                            constexpr int kSegs = 28;
                            for (int si = 0; si < kSegs; ++si) {
                                const float a0 = (static_cast<float>(si) / static_cast<float>(kSegs)) * 6.2831853f;
                                const float a1 = (static_cast<float>(si + 1) / static_cast<float>(kSegs)) * 6.2831853f;
                                DrawRgbaLine(rgba, vpW, vpH,
                                    mx + std::cos(a0) * mhw, my + std::sin(a0) * mhh,
                                    mx + std::cos(a1) * mhw, my + std::sin(a1) * mhh,
                                    boxC, lineW);
                            }
                        } else if (m.kind == aero_engine::anim2d::Anim2DMountKind::Hurtbox && !isSelMount) {
                            // Dashed green AABB for Hurtbox (matching v4 concept render)
                            for (int ei = 0; ei < 4; ++ei) {
                                const Pt2D p0 = corners[ei];
                                const Pt2D p1 = corners[(ei + 1) % 4];
                                const float dx = p1.x - p0.x;
                                const float dy = p1.y - p0.y;
                                const float segLen = std::hypot(dx, dy);
                                const int dashes = std::max(1, static_cast<int>(segLen / 9.0f));
                                for (int di = 0; di < dashes; di += 2) {
                                    const float t0 = static_cast<float>(di) / static_cast<float>(dashes);
                                    const float t1 = std::min(1.0f, static_cast<float>(di + 1) / static_cast<float>(dashes));
                                    DrawRgbaLine(rgba, vpW, vpH,
                                        p0.x + dx * t0, p0.y + dy * t0,
                                        p0.x + dx * t1, p0.y + dy * t1,
                                        boxC, lineW);
                                }
                            }
                            for (const auto& c : corners) {
                                FillRgbaRect(rgba, vpW, vpH, c.x - 2.5f, c.y - 2.5f, c.x + 2.5f, c.y + 2.5f, boxC);
                            }
                        } else {
                            DrawRgbaLine(rgba, vpW, vpH, corners[0].x, corners[0].y, corners[1].x, corners[1].y, boxC, lineW);
                            DrawRgbaLine(rgba, vpW, vpH, corners[1].x, corners[1].y, corners[2].x, corners[2].y, boxC, lineW);
                            DrawRgbaLine(rgba, vpW, vpH, corners[2].x, corners[2].y, corners[3].x, corners[3].y, boxC, lineW);
                            DrawRgbaLine(rgba, vpW, vpH, corners[3].x, corners[3].y, corners[0].x, corners[0].y, boxC, lineW);
                        }
                        if (isSelMount && !m.locked) {
                            for (const auto& c : corners) {
                                FillRgbaRect(rgba, vpW, vpH, c.x - 4.0f, c.y - 4.0f, c.x + 4.0f, c.y + 4.0f, StudioColor{1.0f, 1.0f, 1.0f, 0.95f});
                            }
                            const float topMidX = mx - bx;
                            const float topMidY = my - by;
                            const float knobX = mx - bx * ((mhh + 20.0f) / std::max(1.0f, mhh));
                            const float knobY = my - by * ((mhh + 20.0f) / std::max(1.0f, mhh));
                            DrawRgbaLine(rgba, vpW, vpH, topMidX, topMidY, knobX, knobY, boxC, 2);
                            FillRgbaRect(rgba, vpW, vpH, knobX - 4.5f, knobY - 4.5f, knobX + 4.5f, knobY + 4.5f, StudioColor{0.21f, 0.46f, 0.94f, 1.0f});
                        }
                    }
                }
            }
        }
    } else if (motionPreviewWorld_ && motionPreviewRootId_.IsValid() && motionPreviewNodeId_.IsValid()) {
        const std::uint32_t rasterScale = MotionViewportRasterScale(vpW, vpH);
        const float sampleFactor = static_cast<float>(rasterScale);
        const float sampleW = static_cast<float>(vpW * rasterScale);
        const float sampleH = static_cast<float>(vpH * rasterScale);
        motionPreviewWorld_->SetSize(motionPreviewRootId_, sampleW, sampleH);
        const auto placeArtboard = [&](aero::VisualNodeId node) {
            motionPreviewWorld_->SetMargin(node, fit.originX * sampleFactor, fit.originY * sampleFactor, 0.0f, 0.0f);
            motionPreviewWorld_->SetSize(node, fit.abW * fit.scale * sampleFactor, fit.abH * fit.scale * sampleFactor);
        };
        placeArtboard(motionPreviewNodeId_);
        if (motionScrubNodeId_.IsValid()) placeArtboard(motionScrubNodeId_);
        motionPreviewWorld_->UpdateLayout(sampleW, sampleH);
        aero::VisualRenderAdapter adapter;
        aero::PagedRenderTree tree;
        // Even without a mask, winding coverage draws joined strokes once
        // and preserves fill rules for artboards with compound shapes.
        tree.SetUseGpuVectorStencil(true);
        const auto& drag = motionPointPointer_;
        using namespace aero::motion;
        // Replace just the dragged vertex's sampled channels while building the
        // stage draw list. The runtime owns a mutable evaluated pose; this
        // exclusively owned preview world is not stepped during this call.
        struct ScopedVertexPreview {
            std::vector<MotionVertexDelta>* target = nullptr;
            std::vector<MotionVertexDelta> saved;
            ~ScopedVertexPreview() { if (target) target->swap(saved); }
        };
        {
            ScopedVertexPreview preview;
            if (!motionInteractivePreview_ && drag.animated && drag.pressed && drag.dragging && useScrubNode &&
                drag.keyClip == motionEditor_.ActiveClipIndex() &&
                std::fabs(motionEditor_.CurrentTime() - drag.keyTime) <= 1e-4f) {
                auto* rt = aero::motion::MotionRuntimeIfCreated(*motionPreviewWorld_);
                const auto handle = aero::motion::ResolveMotionEditorInstance(*motionPreviewWorld_, motionScrubNodeId_);
                if (rt && handle.IsValid()) {
                    const auto poses = rt->GetEvaluatedNodes(handle);
                    const auto* doc = rt->GetDocumentView(handle);
                    const auto artboard = rt->GetArtboardIndex(handle);
                    if (doc && artboard < doc->artboards.size() && drag.node < poses.size()) {
                        const auto range = doc->artboards[artboard].nodesRange;
                        const auto nodes = doc->nodes.subspan(range.offset, range.count);
                        if (drag.node < nodes.size()) {
                            const auto pathRange = nodes[drag.node].pathsRange;
                            const auto paths = doc->paths.subspan(pathRange.offset, pathRange.count);
                            if (drag.path < paths.size()) {
                                const auto verts = paths[drag.path].verticesRange;
                                const auto vertices = doc->pathVertices.subspan(verts.offset, verts.count);
                                if (drag.vertex < vertices.size()) {
                                    const auto& rest = vertices[drag.vertex];
                                    const bool restCubic = (rest.vertexFlags & 7u) != 0u;
                                    const auto& p = drag.pending;
                                    const bool cubic = (p.flags & 7u) != 0u;
                                    const float base[] = {rest.x, rest.y, restCubic ? rest.inX : 0.0f,
                                        restCubic ? rest.inY : 0.0f, restCubic ? rest.outX : 0.0f,
                                        restCubic ? rest.outY : 0.0f};
                                    const float next[] = {p.x, p.y, cubic ? p.in_x : 0.0f,
                                        cubic ? p.in_y : 0.0f, cubic ? p.out_x : 0.0f, cubic ? p.out_y : 0.0f};
                                    std::vector<MotionVertexDelta> pending;
                                    auto& channels = const_cast<MotionEvaluatedNodePose&>(poses[drag.node]).vertexDeltas;
                                    pending.reserve(channels.size() + 6u);
                                    for (const auto& delta : channels) {
                                        if (VertexAnimationPath(delta.address) != drag.path ||
                                            VertexAnimationPoint(delta.address) != drag.vertex)
                                            pending.push_back(delta);
                                    }
                                    for (unsigned i = 0; i < 6u; ++i) {
                                        if (next[i] == base[i]) continue;
                                        pending.push_back({PackVertexAnimationAddress(drag.path, drag.vertex, i/2u),
                                            (i & 1u) ? MotionPropTarget::VertexY : MotionPropTarget::VertexX, next[i]-base[i]});
                                    }
                                    preview.saved.swap(channels);
                                    pending.swap(channels);
                                    preview.target = &channels;
                                }
                            }
                        }
                    }
                }
            }
            aero::UIResourceStore* meshResources=nullptr;
            if (activeDocView) {
                const bool hasPaintedMask = std::any_of(activeDocView->clipRefs.begin(),activeDocView->clipRefs.end(),
                    [](const auto& ref) { return ref.enabled && ref.maskMode!=aero::motion::MotionMaskMode::Geometric; });
                if (!activeDocView->meshes.empty() || hasPaintedMask)
                    meshResources=MotionMeshPreviewResources(assetDb_.ProjectRoot());
            }
            (void)adapter.BuildPagedRenderTree(*motionPreviewWorld_, nullptr, tree,meshResources);
        }
        if (!useLiveBackdrop && !hasBitmapOverlay) {
            RasterizeMotionViewport(
                tree, vpW, vpH, rasterScale, rgba, aero::Color{0.11f, 0.12f, 0.145f, 1.0f});
        } else {
            std::vector<std::uint8_t> motionRgba;
            RasterizeMotionViewport(
                tree, vpW, vpH, rasterScale, motionRgba, aero::Color{0.0f, 0.0f, 0.0f, 0.0f});

            rgba.resize(static_cast<std::size_t>(vpW) * vpH * 4u);
            if (!useLiveBackdrop) {
                for (std::size_t i = 0u; i < rgba.size(); i += 4u) {
                    rgba[i + 0u] = 28u;
                    rgba[i + 1u] = 31u;
                    rgba[i + 2u] = 37u;
                    rgba[i + 3u] = 255u;
                }
            } else {
                // Prepare dimmed parent backdrop (Scene and/or captured parent HUD, fallback to blueprint grid)
                for (std::size_t i = 0u; i < rgba.size(); i += 4u) {
                    rgba[i + 0u] = 20u;
                    rgba[i + 1u] = 24u;
                    rgba[i + 2u] = 34u;
                    rgba[i + 3u] = 255u;
                }

                auto blendScaledBackdrop = [&](const std::vector<std::uint8_t>& src, std::uint32_t sw, std::uint32_t sh, unsigned weight255, bool useSrcAlpha) {
                    if (src.empty() || sw == 0u || sh == 0u || src.size() < static_cast<std::size_t>(sw) * sh * 4u) return;
                    for (std::uint32_t y = 0u; y < vpH; ++y) {
                        const std::uint32_t sy = std::min(sh - 1u, (y * sh) / vpH);
                        for (std::uint32_t x = 0u; x < vpW; ++x) {
                            const std::uint32_t sx = std::min(sw - 1u, (x * sw) / vpW);
                            const std::size_t sOff = (static_cast<std::size_t>(sy) * sw + sx) * 4u;
                            const std::size_t dOff = (static_cast<std::size_t>(y) * vpW + x) * 4u;
                            const unsigned sr = (static_cast<unsigned>(src[sOff + 0u]) * weight255) / 255u;
                            const unsigned sg = (static_cast<unsigned>(src[sOff + 1u]) * weight255) / 255u;
                            const unsigned sb = (static_cast<unsigned>(src[sOff + 2u]) * weight255) / 255u;
                            if (useSrcAlpha) {
                                const unsigned sa = (static_cast<unsigned>(src[sOff + 3u]) * weight255) / 255u;
                                const unsigned invA = 255u - std::min(255u, sa);
                                rgba[dOff + 0u] = static_cast<std::uint8_t>(std::min(255u, sr + (rgba[dOff + 0u] * invA) / 255u));
                                rgba[dOff + 1u] = static_cast<std::uint8_t>(std::min(255u, sg + (rgba[dOff + 1u] * invA) / 255u));
                                rgba[dOff + 2u] = static_cast<std::uint8_t>(std::min(255u, sb + (rgba[dOff + 2u] * invA) / 255u));
                            } else {
                                rgba[dOff + 0u] = static_cast<std::uint8_t>(std::min(255u, sr));
                                rgba[dOff + 1u] = static_cast<std::uint8_t>(std::min(255u, sg));
                                rgba[dOff + 2u] = static_cast<std::uint8_t>(std::min(255u, sb));
                            }
                            rgba[dOff + 3u] = 255u;
                        }
                    }
                };

                if (!HasExternalRuntimeConnected() && lastSceneTearOffRgba_.empty() && schemaDoc_.NodeCount() > 0u) {
                    RenderSceneViewportIfNeeded(true);
                }
                if (HasExternalRuntimeConnected() && !lastExternalFrameCache_.cpuFallback.empty() &&
                    lastExternalFrameCache_.gpuTexture.width > 0u && lastExternalFrameCache_.gpuTexture.height > 0u) {
                    blendScaledBackdrop(
                        lastExternalFrameCache_.cpuFallback,
                        lastExternalFrameCache_.gpuTexture.width,
                        lastExternalFrameCache_.gpuTexture.height,
                        140u,
                        false);
                } else if (!lastSceneTearOffRgba_.empty() && lastSceneTearOffW_ > 0u && lastSceneTearOffH_ > 0u) {
                    blendScaledBackdrop(lastSceneTearOffRgba_, lastSceneTearOffW_, lastSceneTearOffH_, 140u, false);
                } else {
                    backdropSurface_.OnViewportResized({vpW, vpH, vpW, vpH, 1.0f});
                    backdropSurface_.OnViewportVisibilityChanged(true);
                    bridge::ViewportFrameOutput bdFrame{};
                    if (backdropSurface_.PollFrameOutput(bdFrame) && !bdFrame.cpuFallback.empty()) {
                        blendScaledBackdrop(bdFrame.cpuFallback, bdFrame.gpuTexture.width, bdFrame.gpuTexture.height, 145u, false);
                    }
                }
                if (!capturedHudBackdropRgba_.empty() && capturedHudBackdropW_ > 0u && capturedHudBackdropH_ > 0u) {
                    blendScaledBackdrop(capturedHudBackdropRgba_, capturedHudBackdropW_, capturedHudBackdropH_, 160u, true);
                }
            }

            // Composite companion unit/socket bitmaps & embedded MotionSpriteFrameDef bitmaps underneath VFX overlay vectors
            if (hasBitmapOverlay) {
                const auto nodes = motionEditor_.GetNodes();
                auto findNodeByName = [&](std::string_view target, bool allowSuffix) -> std::uint32_t {
                    for (std::size_t ni = 0u; ni < nodes.size(); ++ni) {
                        if (nodes[ni].name == target) return static_cast<std::uint32_t>(ni);
                    }
                    if (allowSuffix) {
                        const std::string suffix = "/" + std::string(target);
                        for (std::size_t ni = 0u; ni < nodes.size(); ++ni) {
                            if (EndsWithCaseInsensitive(nodes[ni].name, suffix) ||
                                EndsWithCaseInsensitive(nodes[ni].name, target)) {
                                return static_cast<std::uint32_t>(ni);
                            }
                        }
                    }
                    return MOTION_EDITOR_INVALID_INDEX;
                };

                struct BitmapDrawCmd {
                    int sortingOrder = 0;
                    std::size_t orderSeq = 0u;
                    const SoftwareViewportTexCacheEntry* tex = nullptr;
                    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                    float cx = 0.0f, cy = 0.0f;
                    float axX = 0.0f, axY = 0.0f;
                    float ayX = 0.0f, ayY = 0.0f;
                    StudioColor tint{1.0f, 1.0f, 1.0f, 1.0f};
                };
                std::vector<BitmapDrawCmd> drawCmds;

                auto resolveSliceUvs = [&](const SoftwareViewportTexCacheEntry* tex, const std::string& sliceName, float& u0, float& v0, float& u1, float& v1) {
                    u0 = 0.0f; v0 = 0.0f; u1 = 1.0f; v1 = 1.0f;
                    if (!tex || sliceName.empty()) return false;
                    for (const auto& sl : tex->imp.slices) {
                        if (sl.name == sliceName) {
                            u0 = sl.u0; v0 = sl.v0; u1 = sl.u1; v1 = sl.v1;
                            return true;
                        }
                    }
                    return false;
                };

                if (hasEmbeddedSprites && activeDocView) {
                    const auto boardIndex = motionEditor_.ActiveArtboardIndex();
                    const auto abNodes = boardIndex < activeDocView->artboards.size()
                        ? activeDocView->artboards[boardIndex].nodesRange : aero::motion::Range32{};
                    const std::uint32_t abOff = abNodes.offset;
                    for (std::size_t si = 0u; si < activeDocView->spriteFrames.size(); ++si) {
                        const auto& sf = activeDocView->spriteFrames[si];
                        if (sf.ownerNodeIdx < abOff || sf.ownerNodeIdx - abOff >= abNodes.count) continue;
                        const std::uint32_t localIdx = (sf.ownerNodeIdx >= abOff) ? (sf.ownerNodeIdx - abOff) : sf.ownerNodeIdx;
                        if (localIdx < activeEvalNodes.size()) {
                            if (activeEvalNodes[localIdx].hidden) continue;
                            bool ownerHasSlot = activeEvalNodes[localIdx].hasSlotAttachmentOverride;
                            std::uint32_t activeSfIdx = activeEvalNodes[localIdx].slotAttachmentIdx;
                            if (!ownerHasSlot) {
                                for (const auto& sl : activeDocView->slots) {
                                    if (sl.anchorNodeIdx == sf.ownerNodeIdx) {
                                        ownerHasSlot = true;
                                        if (activeSfIdx == aero::motion::kMotionInvalidIndex) {
                                            activeSfIdx = sl.defaultAttachmentIdx;
                                        }
                                        break;
                                    }
                                }
                            }
                            if (ownerHasSlot && activeSfIdx != static_cast<std::uint32_t>(si)) {
                                continue;
                            }
                        }
                        const std::string texPath = std::string(activeDocView->ResolveString(sf.textureUri));
                        const SoftwareViewportTexCacheEntry* tex = LoadCachedViewportTexture(texPath);
                        if (!tex) continue;

                        const std::string sliceName = std::string(activeDocView->ResolveString(sf.sliceName));
                        float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                        (void)resolveSliceUvs(tex, sliceName, u0, v0, u1, v1);
                        if (sf.flipFlags & 1u) std::swap(u0, u1);
                        if (sf.flipFlags & 2u) std::swap(v0, v1);

                        const float rawW = std::max(1.0f, std::fabs(u1 - u0) * static_cast<float>(tex->img.width));
                        const float rawH = std::max(1.0f, std::fabs(v1 - v0) * static_cast<float>(tex->img.height));
                        const float hwArt = 0.5f * rawW * sf.scaleX;
                        const float hhArt = 0.5f * rawH * sf.scaleY;
                        aero::motion::MotionMat2D m{};
                        if (localIdx < activeWorldMats.size()) {
                            m = activeWorldMats[localIdx];
                        } else {
                            m.tx = fit.abW * 0.5f;
                            m.ty = fit.abH * 0.5f;
                        }
                        const float axX = m.m00 * hwArt * fit.scale;
                        const float axY = m.m10 * hwArt * fit.scale;
                        const float ayX = m.m01 * hhArt * fit.scale;
                        const float ayY = m.m11 * hhArt * fit.scale;
                        const float pivOffX = (0.5f - sf.pivotX) * 2.0f;
                        const float pivOffY = (0.5f - sf.pivotY) * 2.0f;
                        BitmapDrawCmd dc{};
                        dc.sortingOrder = (hasCompanionSprites ? (motionCompanionSprite_.sortingOrder + 1) : 0) + static_cast<int>(si);
                        dc.orderSeq = drawCmds.size();
                        dc.tex = tex;
                        dc.u0 = u0; dc.v0 = v0; dc.u1 = u1; dc.v1 = v1;
                        dc.cx = fit.originX + m.tx * fit.scale + axX * pivOffX + ayX * pivOffY;
                        dc.cy = fit.originY + m.ty * fit.scale + axY * pivOffX + ayY * pivOffY;
                        dc.axX = axX; dc.axY = axY; dc.ayX = ayX; dc.ayY = ayY;
                        dc.tint = {1.0f, 1.0f, 1.0f, (localIdx < activeEvalNodes.size()) ? std::clamp(activeEvalNodes[localIdx].opacity, 0.0f, 1.0f) : 1.0f};
                        drawCmds.push_back(dc);
                    }
                }

                if (hasCompanionSprites) {
                    const float ppu = std::max(1.0f, motionCompanionSprite_.pixelsPerUnit);
                    std::uint32_t rootNodeIdx = findNodeByName("SCVRoot", false);
                    if (rootNodeIdx == MOTION_EDITOR_INVALID_INDEX && nodes.size() > 1u && nodes[1].kind == 1u) {
                        rootNodeIdx = 1u;
                    }
                    aero::motion::MotionMat2D rootMat{};
                    if (rootNodeIdx < activeWorldMats.size()) {
                        rootMat = activeWorldMats[rootNodeIdx];
                    } else {
                        rootMat.tx = fit.abW * 0.5f;
                        rootMat.ty = fit.abH * 0.5f;
                    }

                    // Resolve dynamic FrameSet frame index (e.g. CustomScalar0 -> _s0_ / _s1_ / _s2_)
                    int frameSetIdxVal = -1;
                    const std::uint32_t frameSetNodeIdx = findNodeByName("FrameSet", true);
                    if (frameSetNodeIdx < activeEvalNodes.size()) {
                        frameSetIdxVal = std::max(0, static_cast<int>(std::lround(activeEvalNodes[frameSetNodeIdx].customScalar0)));
                    }

                    if (const SoftwareViewportTexCacheEntry* mainTex = LoadCachedViewportTexture(motionCompanionSprite_.texturePath)) {
                        float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                        bool foundSlice = false;
                        if (frameSetIdxVal >= 0 && !motionCompanionSprite_.sliceName.empty()) {
                            const std::string dynSlice = ReplaceSliceFrameIndex(motionCompanionSprite_.sliceName, frameSetIdxVal);
                            foundSlice = resolveSliceUvs(mainTex, dynSlice, u0, v0, u1, v1);
                        }
                        if (!foundSlice) {
                            (void)resolveSliceUvs(mainTex, motionCompanionSprite_.sliceName, u0, v0, u1, v1);
                        }
                        const float hwArt = 0.5f * motionCompanionSprite_.sizeW * ppu;
                        const float hhArt = 0.5f * motionCompanionSprite_.sizeH * ppu;
                        BitmapDrawCmd dc{};
                        dc.sortingOrder = motionCompanionSprite_.sortingOrder;
                        dc.orderSeq = drawCmds.size();
                        dc.tex = mainTex;
                        dc.u0 = u0; dc.v0 = v0; dc.u1 = u1; dc.v1 = v1;
                        dc.cx = fit.originX + rootMat.tx * fit.scale;
                        dc.cy = fit.originY + rootMat.ty * fit.scale;
                        dc.axX = rootMat.m00 * hwArt * fit.scale;
                        dc.axY = rootMat.m10 * hwArt * fit.scale;
                        dc.ayX = rootMat.m01 * hhArt * fit.scale;
                        dc.ayY = rootMat.m11 * hhArt * fit.scale;
                        dc.tint = motionCompanionSprite_.color;
                        if (rootNodeIdx < activeEvalNodes.size()) {
                            dc.tint.a *= std::clamp(activeEvalNodes[rootNodeIdx].opacity, 0.0f, 1.0f);
                        }
                        drawCmds.push_back(dc);
                    }

                    for (const auto& sock : motionCompanionSprite_.socketSprites) {
                        const std::uint32_t sockNodeIdx = findNodeByName(sock.socketName, false);
                        if (sock.inheritVisibility && sockNodeIdx < activeEvalNodes.size() && activeEvalNodes[sockNodeIdx].hidden) {
                            continue;
                        }
                        const SoftwareViewportTexCacheEntry* sTex = LoadCachedViewportTexture(sock.texturePath);
                        if (!sTex) continue;
                        float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                        (void)resolveSliceUvs(sTex, sock.sliceName, u0, v0, u1, v1);
                        aero::motion::MotionMat2D sm = rootMat;
                        if (sockNodeIdx < activeWorldMats.size()) {
                            sm = activeWorldMats[sockNodeIdx];
                        } else {
                            sm.tx += sock.localPosX * ppu;
                            sm.ty -= sock.localPosY * ppu;
                        }
                        const float hwArt = 0.5f * sock.sizeW * ppu;
                        const float hhArt = 0.5f * sock.sizeH * ppu;
                        BitmapDrawCmd dc{};
                        dc.sortingOrder = sock.sortingOrder;
                        dc.orderSeq = drawCmds.size();
                        dc.tex = sTex;
                        dc.u0 = u0; dc.v0 = v0; dc.u1 = u1; dc.v1 = v1;
                        dc.cx = fit.originX + sm.tx * fit.scale;
                        dc.cy = fit.originY + sm.ty * fit.scale;
                        if (sock.syncRotation) {
                            dc.axX = sm.m00 * hwArt * fit.scale;
                            dc.axY = sm.m10 * hwArt * fit.scale;
                            dc.ayX = sm.m01 * hhArt * fit.scale;
                            dc.ayY = sm.m11 * hhArt * fit.scale;
                        } else {
                            const float sxMag = sock.syncFlip
                                ? std::copysign(std::hypot(sm.m00, sm.m10), sm.m00)
                                : std::hypot(sm.m00, sm.m10);
                            const float syMag = sock.syncFlip
                                ? std::copysign(std::hypot(sm.m01, sm.m11), sm.m11)
                                : std::hypot(sm.m01, sm.m11);
                            dc.axX = sxMag * hwArt * fit.scale;
                            dc.ayY = syMag * hhArt * fit.scale;
                        }
                        dc.tint = sock.color;
                        if (sockNodeIdx < activeEvalNodes.size()) {
                            dc.tint.a *= std::clamp(activeEvalNodes[sockNodeIdx].opacity, 0.0f, 1.0f);
                        }
                        drawCmds.push_back(dc);
                    }
                }

                std::stable_sort(drawCmds.begin(), drawCmds.end(), [](const BitmapDrawCmd& a, const BitmapDrawCmd& b) {
                    if (a.sortingOrder != b.sortingOrder) return a.sortingOrder < b.sortingOrder;
                    return a.orderSeq < b.orderSeq;
                });
                for (const auto& dc : drawCmds) {
                    BlitAffineQuadSubrectToRgba(
                        rgba, vpW, vpH, dc.tex->img,
                        dc.u0, dc.v0, dc.u1, dc.v1,
                        dc.cx, dc.cy, dc.axX, dc.axY, dc.ayX, dc.ayY,
                        dc.tint);
                }
            }

            // Premultiplied srcOver composite of Motion artboard pixels
            if (motionRgba.size() >= rgba.size()) {
                for (std::size_t i = 0u; i < rgba.size(); i += 4u) {
                    const unsigned sa = motionRgba[i + 3u];
                    if (sa == 0u) continue;
                    const unsigned invA = 255u - sa;
                    rgba[i + 0u] = static_cast<std::uint8_t>(std::min<unsigned>(255u, motionRgba[i + 0u] + (rgba[i + 0u] * invA) / 255u));
                    rgba[i + 1u] = static_cast<std::uint8_t>(std::min<unsigned>(255u, motionRgba[i + 1u] + (rgba[i + 1u] * invA) / 255u));
                    rgba[i + 2u] = static_cast<std::uint8_t>(std::min<unsigned>(255u, motionRgba[i + 2u] + (rgba[i + 2u] * invA) / 255u));
                    rgba[i + 3u] = 255u;
                }
            }
        }
    } else {
        rgba.assign(static_cast<std::size_t>(vpW) * vpH * 4u, 28u);
        for (std::size_t i = 3u; i < rgba.size(); i += 4u) rgba[i] = 255u;
    }

    // Artboard bounds frame
    const StudioColor frameCol{0.34f, 0.42f, 0.56f, 0.85f};
    const float fx0 = fit.originX;
    const float fy0 = fit.originY;
    const float fx1 = fit.originX + fit.abW * fit.scale;
    const float fy1 = fit.originY + fit.abH * fit.scale;
    DrawRgbaLine(rgba, vpW, vpH, fx0, fy0, fx1, fy0, frameCol, 1);
    DrawRgbaLine(rgba, vpW, vpH, fx1, fy0, fx1, fy1, frameCol, 1);
    DrawRgbaLine(rgba, vpW, vpH, fx1, fy1, fx0, fy1, frameCol, 1);
    DrawRgbaLine(rgba, vpW, vpH, fx0, fy1, fx0, fy0, frameCol, 1);

    // Overlay Onion Skin ghost skeletons/shapes (previous & next clip time) when enabled
    if (!motionInteractivePreview_ && motionOnionSkinEnabled_ && !motionEditor_.IsAnim2d()) {
        const auto clips = motionEditor_.GetClips();
        const std::uint32_t cIdx = motionEditor_.ActiveClipIndex();
        const float dur = (cIdx < clips.size() && clips[cIdx].durationSec > 0.05f) ? clips[cIdx].durationSec : 1.0f;
        const float savedT = motionEditor_.CurrentTime();
        const float prevT = (savedT >= 0.06f) ? std::max(0.0f, savedT - 0.08f) : std::min(dur, savedT + 0.16f);
        const float nextT = (savedT + 0.06f <= dur) ? std::min(dur, savedT + 0.08f) : std::max(0.0f, savedT - 0.16f);

        auto drawGhostAtTime = [&](float ghostT, const StudioColor& ghostCol) {
            if (std::fabs(ghostT - savedT) < 1e-4f) return;
            if (!motionEditor_.ScrubActiveClip(ghostT, nullptr)) return;
            const auto nodes = motionEditor_.GetNodes();
            std::vector<aero::motion::MotionMat2D> mats;
            if (!motionEditor_.ComputeNodeWorldMatrices(mats) || mats.size() < nodes.size()) return;
            for (std::size_t ni = 0u; ni < nodes.size(); ++ni) {
                const auto& nd = nodes[ni];
                if (nd.hidden || nd.index == 0u) continue;
                const float gx = fit.originX + mats[ni].tx * fit.scale;
                const float gy = fit.originY + mats[ni].ty * fit.scale;
                if (nd.parentIndex < mats.size() && nd.parentIndex != 0u && nd.parentIndex != nd.index) {
                    const float px = fit.originX + mats[nd.parentIndex].tx * fit.scale;
                    const float py = fit.originY + mats[nd.parentIndex].ty * fit.scale;
                    DrawRgbaLine(rgba, vpW, vpH, px, py, gx, gy, ghostCol, 2);
                } else {
                    const float tipX = gx + mats[ni].m00 * 24.0f * fit.scale;
                    const float tipY = gy + mats[ni].m10 * 24.0f * fit.scale;
                    DrawRgbaLine(rgba, vpW, vpH, gx, gy, tipX, tipY, ghostCol, 2);
                }
                FillRgbaRect(rgba, vpW, vpH, gx - 3.0f, gy - 3.0f, gx + 3.0f, gy + 3.0f, ghostCol);
            }
        };
        drawGhostAtTime(prevT, StudioColor{0.22f, 0.78f, 0.98f, 0.45f});
        drawGhostAtTime(nextT, StudioColor{0.98f, 0.42f, 0.65f, 0.45f});
        (void)motionEditor_.ScrubActiveClip(savedT, nullptr);
    }

    // Vector bounds replace the pivot-only transform axes in the Design tools.
    MotionAuthoringController::MotionVectorCanvasBounds vectorBounds{};
    const bool vectorTransform = !motionInteractivePreview_ && IsMotionVectorTransformMode() &&
        motionEditor_.GetVectorCanvasBounds(motionEditor_.SelectedNodeIndex(),vectorBounds);
    // Overlay 2D Skeleton, Gizmo handles, and Collider wireframes
    if (!motionInteractivePreview_) for (const auto& cmd : lastMotionGizmos_.commands) {
        if (vectorTransform && cmd.pickId >= 0x1000u && cmd.pickId < 0x2000u) continue;
        if (cmd.kind != StudioGizmoCommandKind::Line2D) continue;
        const float sx0 = fit.originX + cmd.p0.x * fit.scale;
        const float sy0 = fit.originY + cmd.p0.y * fit.scale;
        const float sx1 = fit.originX + cmd.p1.x * fit.scale;
        const float sy1 = fit.originY + cmd.p1.y * fit.scale;
        const int thick = (cmd.pickId >= 0x1000u && cmd.pickId < 0x2000u) ? 2 : 1;
        DrawRgbaLine(rgba, vpW, vpH, sx0, sy0, sx1, sy1, cmd.color, thick);
    }

    if (vectorTransform) DrawMotionVectorTransformOverlay(rgba,vpW,vpH,fit.originX,fit.originY,fit.scale);
    if (!motionInteractivePreview_ && IsMotionPenMode()) DrawMotionPenDraft(rgba, vpW, vpH, fit, motionPenDraft_);
    if (!motionInteractivePreview_ && IsMotionPointEditMode()) {
        DrawMotionPointOverlay(rgba, vpW, vpH, fit.originX, fit.originY, fit.scale, activeWorldMats);
    }

    if (config_.headless ||
        tearOff_.IsPaneTornOff("motion") ||
        (activeEditorMode_ == EditorContextMode::Motion && tearOff_.IsPaneTornOff("document_stage"))) {
        lastMotionTearOffRgba_ = rgba;
    } else if (!lastMotionTearOffRgba_.empty()) {
        lastMotionTearOffRgba_.clear();
    }
    lastMotionRenderedFrame_ = frameCounter_;
    ++lastPublishedMotionRevision_;
    lastPublishedMotionPatchRevision_ = patchRev;
    return PublishCpuRgbaTexture(appHost_, "viewport://motion_main", vpW, vpH, std::move(rgba), false);
}

// ============================================================================
// Viewport & Runtime Bridge Forwarding (100% engine-free SPI)
// ============================================================================
void StudioWorkbenchSession::FrameOpened2DScene() {
    const auto centerOn = [this](float x, float y) {
        cameraTarget_.x = cameraPos_.x = x;
        cameraTarget_.y = cameraPos_.y = y;
    };
    cameraOrthoHalfHeight_ = 6.0f;
    std::uint64_t cameraId = 0u;
    for (const auto& node : schemaDoc_.Nodes()) {
        if (std::find(node.cardOrder.begin(), node.cardOrder.end(), "CameraComponent") == node.cardOrder.end() ||
            !IsNodeHierarchyActive(schemaDoc_, node.meta.nodeId)) continue;
        if (cameraId == 0u) cameraId = node.meta.nodeId;
        if (schemaDoc_.GetPropertyValue(node.meta.nodeId, "CameraComponent", "IsPrimary") == "true") {
            cameraId = node.meta.nodeId;
            break;
        }
    }
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (ComputeNodeWorldPos(schemaDoc_, cameraId, x, y, z) && std::isfinite(x) && std::isfinite(y)) {
        centerOn(x, y);
        const auto size = schemaDoc_.GetPropertyValue(cameraId, "CameraComponent", "OrthoHalfHeight");
        const float halfHeight = std::strtof(size.c_str(), nullptr);
        if (std::isfinite(halfHeight) && halfHeight >= 0.25f) {
            cameraOrthoHalfHeight_ = std::clamp(halfHeight, 0.25f, 150.0f);
        }
        return;
    }

    // A camera-less map still needs a useful editing view, not the previous scene's pan.
    for (const auto& node : schemaDoc_.Nodes()) {
        const bool hasTilemap = std::find(node.cardOrder.begin(), node.cardOrder.end(), "TilemapGrid") != node.cardOrder.end() ||
            std::find(node.cardOrder.begin(), node.cardOrder.end(), "Tilemap2D") != node.cardOrder.end();
        if (!hasTilemap || !IsNodeHierarchyActive(schemaDoc_, node.meta.nodeId)) continue;
        const auto grid = ReadTilemapDocInfo(schemaDoc_, node.meta.nodeId);
        if (!grid.present || grid.width <= 0 || grid.height <= 0 ||
            !ComputeNodeWorldPos(schemaDoc_, node.meta.nodeId, x, y, z)) continue;
        float sx = 1.0f, sy = 1.0f;
        ReadNodeWorldScaleXY(schemaDoc_, node.meta.nodeId, sx, sy);
        const float cw = grid.EffectiveCellW() * sx;
        const float ch = grid.EffectiveCellH() * sy;
        float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
        TileGridCellToLocalXY(grid.gridShape, cw, ch, 0, 0, ax, ay);
        TileGridCellToLocalXY(grid.gridShape, cw, ch, grid.width - 1, grid.height - 1, bx, by);
        const float cx = x + (ax + bx) * 0.5f;
        const float cy = y + (ay + by) * 0.5f;
        if (!std::isfinite(cx) || !std::isfinite(cy)) continue;
        centerOn(cx, cy);
        cameraOrthoHalfHeight_ = std::clamp(0.6f * std::max(grid.width * cw, grid.height * ch), 1.5f, 150.0f);
        return;
    }
    centerOn(0.0f, 0.0f);
}

void StudioWorkbenchSession::SyncEditorCameraToExternalHost() {
    if (!HasExternalRuntimeConnected() || ActiveRuntimeBridge().IsRunning()) {
        return;
    }
    char csv[224]{};
    std::snprintf(
        csv,
        sizeof(csv),
        "%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.2f,%d,%.4f",
        cameraPos_.x,
        cameraPos_.y,
        cameraPos_.z,
        cameraTarget_.x,
        cameraTarget_.y,
        cameraTarget_.z,
        cameraFovDeg_,
        cameraOrtho2D_ ? 1 : 0,
        cameraOrthoHalfHeight_);
    (void)externalRuntimeBridge_->SyncPatchProperty(0u, "__editor_camera", csv);
}

void StudioWorkbenchSession::SetGameInputAction(std::string_view action, bool pressed) {
    if (xamlInlinePreviewActive_ && uiPreviewRunner_) {
        uiPreviewRunner_->SendInputAction(action, pressed);
        return;
    }
    if (HasExternalRuntimeConnected() && externalRuntimeBridge_) {
        (void)externalRuntimeBridge_->SyncPatchProperty(
            0u, "__input_action", std::string(action) + "=" + (pressed ? "1" : "0"));
    }
    ActiveRuntimeBridge().SendInputAction(action, pressed);
}

void StudioWorkbenchSession::SetGameInputKey(std::uint16_t aeroKeyCode, bool pressed, std::uint8_t modifiers) {
    if (xamlInlinePreviewActive_ && uiPreviewRunner_) {
        uiPreviewRunner_->SendInputKey(aeroKeyCode, pressed, modifiers);
        return;
    }
    ActiveRuntimeBridge().SendInputKey(aeroKeyCode, pressed, modifiers);
}

void StudioWorkbenchSession::SetShadingMode(StudioShadingMode mode) {
    shadingMode_ = mode;
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SnapCameraToOrientationFace(StudioOrientationFace face) {
    lastSnappedOrientationFace_ = face;
    const float dist = 8.0f;
    switch (face) {
        case StudioOrientationFace::PosX: cameraPos_ = {cameraTarget_.x + dist, cameraTarget_.y, cameraTarget_.z}; break;
        case StudioOrientationFace::NegX: cameraPos_ = {cameraTarget_.x - dist, cameraTarget_.y, cameraTarget_.z}; break;
        case StudioOrientationFace::PosY: cameraPos_ = {cameraTarget_.x, cameraTarget_.y + dist, cameraTarget_.z + 0.01f}; break;
        case StudioOrientationFace::NegY: cameraPos_ = {cameraTarget_.x, cameraTarget_.y - dist, cameraTarget_.z + 0.01f}; break;
        case StudioOrientationFace::PosZ: cameraPos_ = {cameraTarget_.x, cameraTarget_.y, cameraTarget_.z + dist}; break;
        case StudioOrientationFace::NegZ: cameraPos_ = {cameraTarget_.x, cameraTarget_.y, cameraTarget_.z - dist}; break;
        case StudioOrientationFace::None: default: break;
    }
    SyncEditorCameraToExternalHost();
    SyncOrientationCubeToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetGizmoMode(StudioGizmoMode mode) {
    gizmoSelectToolOnly_ = false;
    rect2DGizmoMode_ = false;
    gizmoMode_ = mode;
    SyncGizmoToolbarToUi();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetGizmoSnapEnabled(bool enabled) {
    gizmoSnapEnabled_ = enabled;
    SyncGizmoToolbarToUi();
    SyncHardwareGizmosToUi();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetSelectToolOnly(bool selectOnly) {
    gizmoSelectToolOnly_ = selectOnly;
    if (selectOnly) {
        rect2DGizmoMode_ = false;
    }
    SyncGizmoToolbarToUi();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetRect2DGizmoMode(bool enabled) {
    rect2DGizmoMode_ = enabled;
    if (enabled) {
        gizmoSelectToolOnly_ = false;
        tilemapBrushEnabled_ = false;
    }
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::SetFlySpeed(float speed) noexcept {
    flySpeed_ = std::clamp(speed, 0.5f, 100.0f);
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
}

void StudioWorkbenchSession::SetSnapSteps(float translateStep, float rotateStepDeg, float scaleStep) {
    if (translateStep > 0.0f) snapTranslateStep_ = translateStep;
    if (rotateStepDeg > 0.0f) snapRotateStepDeg_ = rotateStepDeg;
    if (scaleStep > 0.0f) snapScaleStep_ = scaleStep;
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
}

void StudioWorkbenchSession::SetSurfaceSnapEnabled(bool enabled) {
    surfaceSnapEnabled_ = enabled;
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
}

void StudioWorkbenchSession::SetGizmoPivotMode(GizmoPivotMode mode) {
    gizmoPivotMode_ = mode;
    SyncGizmoToolbarToUi();
    SyncSceneViewportOverlaysToUi();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
}

bool StudioWorkbenchSession::SaveCameraBookmark(int slot1To9) {
    if (slot1To9 < 1 || slot1To9 > 9) return false;
    auto& bm = cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)];
    bm.occupied = true;
    bm.position = cameraPos_;
    bm.target = cameraTarget_;
    bm.fovDegrees = cameraFovDeg_;
    bm.orthoHalfHeight = cameraOrthoHalfHeight_;
    bm.orthographic2D = cameraOrtho2D_;
    return true;
}

bool StudioWorkbenchSession::RecallCameraBookmark(int slot1To9) {
    if (slot1To9 < 1 || slot1To9 > 9) return false;
    const auto& bm = cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)];
    if (!bm.occupied) return false;
    cameraPos_ = bm.position;
    cameraTarget_ = bm.target;
    cameraFovDeg_ = bm.fovDegrees;
    cameraOrthoHalfHeight_ = bm.orthoHalfHeight;
    cameraOrtho2D_ = bm.orthographic2D;
    SyncEditorCameraToExternalHost();
    SyncOrientationCubeToUi();
    RenderSceneViewportAndPublishTexture();
    return true;
}

bool StudioWorkbenchSession::HasCameraBookmark(int slot1To9) const noexcept {
    if (slot1To9 < 1 || slot1To9 > 9) return false;
    return cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)].occupied;
}

const CameraBookmark& StudioWorkbenchSession::GetCameraBookmark(int slot1To9) const noexcept {
    static const CameraBookmark kEmpty{};
    if (slot1To9 < 1 || slot1To9 > 9) return kEmpty;
    return cameraBookmarks_[static_cast<std::size_t>(slot1To9 - 1)];
}

bool StudioWorkbenchSession::SnapSelectedEntitiesToSurface() {
    if (selectedEntityIds_.empty()) return false;
    const std::string before = schemaDoc_.SerializeToText();

    auto parseVec3Prop = [](std::string_view sv, float defX, float defY, float defZ) -> StudioVec3 {
        StudioVec3 out{defX, defY, defZ};
        float vals[3]{defX, defY, defZ};
        std::size_t idx = 0u, pos = 0u;
        while (pos <= sv.size() && idx < 3u) {
            const std::size_t cm = sv.find(',', pos);
            const std::string tok(cm == std::string_view::npos ? sv.substr(pos) : sv.substr(pos, cm - pos));
            char* endp = nullptr;
            const float f = std::strtof(tok.c_str(), &endp);
            if (endp != tok.c_str() && std::isfinite(f)) vals[idx] = f;
            ++idx;
            if (cm == std::string_view::npos) break;
            pos = cm + 1u;
        }
        out.x = vals[0]; out.y = vals[1]; out.z = vals[2];
        return out;
    };

    auto hasCardOn = [&](const bridge::SchemaTreeNode& n, std::string_view cid) -> bool {
        return std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), cid) != n.attachedCardIds.end();
    };

    std::vector<bridge::SchemaTreeNode> allNodes;
    schemaDoc_.EnumerateTreeNodes(allNodes);

    struct SurfaceBox {
        std::uint64_t nodeId = 0u;
        float minX = 0.0f, maxX = 0.0f;
        float minZ = 0.0f, maxZ = 0.0f;
        float topY = 0.0f;
    };
    std::vector<SurfaceBox> surfaces;
    for (const auto& n : allNodes) {
        if (!n.active) continue;
        if (std::find(selectedEntityIds_.begin(), selectedEntityIds_.end(), n.nodeId) != selectedEntityIds_.end()) {
            continue;
        }
        const StudioVec3 pos = parseVec3Prop(schemaDoc_.GetPropertyValue(n.nodeId, "Transform", "Position"), 0.0f, 0.0f, 0.0f);
        const StudioVec3 scl = parseVec3Prop(schemaDoc_.GetPropertyValue(n.nodeId, "Transform", "Scale"), 1.0f, 1.0f, 1.0f);
        const float sx = std::max(0.01f, std::fabs(scl.x));
        const float sy = std::max(0.01f, std::fabs(scl.y));
        const float sz = std::max(0.01f, std::fabs(scl.z));

        if (hasCardOn(n, "Collider3D")) {
            const std::string trig = schemaDoc_.GetPropertyValue(n.nodeId, "Collider3D", "IsTrigger");
            if (trig == "true" || trig == "1") continue;
            // Skip dynamic characters/agents as floor surfaces
            if (hasCardOn(n, "CharacterBody3D") || hasCardOn(n, "NavAgent3D")) continue;
            const std::string bodyType = hasCardOn(n, "RigidBody3D")
                ? schemaDoc_.GetPropertyValue(n.nodeId, "RigidBody3D", "BodyType")
                : std::string{};
            if (bodyType == "Dynamic") continue;
            const StudioVec3 he = parseVec3Prop(schemaDoc_.GetPropertyValue(n.nodeId, "Collider3D", "HalfExtents"), 0.5f, 0.5f, 0.5f);
            const StudioVec3 ofs = parseVec3Prop(schemaDoc_.GetPropertyValue(n.nodeId, "Collider3D", "Offset"), 0.0f, 0.0f, 0.0f);
            const bool hasCubeMesh = hasCardOn(n, "MeshRenderer3D") &&
                (schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive") == "Cube" ||
                 schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive").empty());
            const float extX = hasCubeMesh ? std::max(std::fabs(he.x), 0.5f * sx) : std::fabs(he.x);
            const float extY = hasCubeMesh ? (0.5f * sy) : std::fabs(he.y);
            const float extZ = hasCubeMesh ? std::max(std::fabs(he.z), 0.5f * sz) : std::fabs(he.z);
            surfaces.push_back(SurfaceBox{
                n.nodeId,
                pos.x + ofs.x - extX, pos.x + ofs.x + extX,
                pos.z + ofs.z - extZ, pos.z + ofs.z + extZ,
                pos.y + ofs.y + extY});
        } else if (hasCardOn(n, "MeshRenderer3D") && !hasCardOn(n, "CharacterBody3D") && !hasCardOn(n, "NavAgent3D")) {
            const std::string prim = schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive");
            if (prim == "Plane") {
                surfaces.push_back(SurfaceBox{
                    n.nodeId,
                    pos.x - 0.5f * sx, pos.x + 0.5f * sx,
                    pos.z - 0.5f * sz, pos.z + 0.5f * sz,
                    pos.y});
            } else if (prim == "Cube" || prim.empty()) {
                surfaces.push_back(SurfaceBox{
                    n.nodeId,
                    pos.x - 0.5f * sx, pos.x + 0.5f * sx,
                    pos.z - 0.5f * sz, pos.z + 0.5f * sz,
                    pos.y + 0.5f * sy});
            }
        }
    }

    auto resolveBottomOffsetFromDoc = [&](const bridge::SchemaDocumentModel& doc,
                                          std::uint64_t nid,
                                          const std::vector<std::string>& cards,
                                          float scaleY) -> float {
        auto hasC = [&](std::string_view cid) {
            return std::find(cards.begin(), cards.end(), cid) != cards.end();
        };
        if (hasC("Collider3D")) {
            const StudioVec3 he = parseVec3Prop(doc.GetPropertyValue(nid, "Collider3D", "HalfExtents"), 0.5f, 0.5f, 0.5f);
            const StudioVec3 ofs = parseVec3Prop(doc.GetPropertyValue(nid, "Collider3D", "Offset"), 0.0f, 0.0f, 0.0f);
            return std::max(0.0f, std::fabs(he.y) * scaleY - ofs.y * scaleY);
        }
        if (hasC("MeshRenderer3D")) {
            const std::string prim = doc.GetPropertyValue(nid, "MeshRenderer3D", "Primitive");
            if (prim == "ExternalGltf") {
                const std::string mPath = doc.GetPropertyValue(nid, "MeshRenderer3D", "MeshPath");
                if (const AssetRecord* mRec = mPath.empty() ? nullptr : assetDb_.FindByRelativePath(mPath)) {
                    bridge::GltfPreviewDocument gDoc{};
                    if (bridge::GltfPreviewDocument::LoadFromFile(mRec->absolutePath, gDoc, nullptr)) {
                        return std::max(0.0f, -gDoc.rawBoundsMin[1] * gDoc.importScale * scaleY);
                    }
                }
            } else if (prim == "Cube" || prim == "Sphere" || prim.empty()) {
                return 0.5f * scaleY;
            }
        }
        return 0.0f;
    };

    bool any = false;
    for (const auto id : selectedEntityIds_) {
        const auto* tn = schemaDoc_.FindTreeNode(id);
        if (!tn || tn->locked) continue;

        const StudioVec3 pos = parseVec3Prop(schemaDoc_.GetPropertyValue(id, "Transform", "Position"), 0.0f, 0.0f, 0.0f);
        const StudioVec3 scl = parseVec3Prop(schemaDoc_.GetPropertyValue(id, "Transform", "Scale"), 1.0f, 1.0f, 1.0f);
        const float sy = std::max(0.01f, std::fabs(scl.y));

        float bottomOffset = resolveBottomOffsetFromDoc(schemaDoc_, id, tn->attachedCardIds, sy);
        if (bottomOffset <= 1e-4f && tn->isPrefabInstance && !tn->prefabPath.empty()) {
            if (const AssetRecord* pfRec = assetDb_.FindByRelativePath(tn->prefabPath)) {
                EditorTransactionBus pfTx;
                bridge::SchemaDocumentModel pfDoc(pfTx, schemaRegistry_);
                if (pfDoc.LoadFromFile(pfRec->absolutePath, nullptr) && !pfDoc.Nodes().empty()) {
                    const auto& pfRoot = pfDoc.Nodes().front();
                    bottomOffset = resolveBottomOffsetFromDoc(pfDoc, pfRoot.meta.nodeId, pfRoot.cardOrder, sy);
                }
            }
        }

        bool foundSurface = false;
        float bestSurfaceY = 0.0f;
        for (const auto& s : surfaces) {
            if (pos.x >= s.minX - 0.05f && pos.x <= s.maxX + 0.05f &&
                pos.z >= s.minZ - 0.05f && pos.z <= s.maxZ + 0.05f &&
                s.topY <= pos.y + 0.5f) {
                if (!foundSurface || s.topY > bestSurfaceY) {
                    bestSurfaceY = s.topY;
                    foundSurface = true;
                }
            }
        }

        const float targetY = bestSurfaceY + bottomOffset;
        char yBuf[48]{};
        std::snprintf(yBuf, sizeof(yBuf), "%.4f", targetY);
        if (schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", yBuf)) {
            any = true;
        }
    }
    if (!any) return false;
    const std::string after = schemaDoc_.SerializeToText();
    if (after == before) return false;
    (void)schemaDoc_.ParseFromText(before, nullptr);
    const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Snap Selected to Surface", before, after,
        [this](const std::string& txt) {
            (void)schemaDoc_.ParseFromText(txt, nullptr);
            if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
            }
        }));
    if (ok) {
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
    }
    return ok;
}

void StudioWorkbenchSession::SetGameViewportPreset(GameViewportPreset preset) {
    gameViewportPreset_ = preset;
    (void)SyncGameViewportSizeToLayout();
    RenderGameViewportAndPublishTexture();
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::SetGameAudioMuted(bool muted) {
    gameMuteAudio_ = muted;
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::SetGameStatsHudEnabled(bool enabled) {
    gameStatsHudEnabled_ = enabled;
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::SetGameMaximizeOnPlay(bool enabled) {
    gameMaximizeOnPlay_ = enabled;
    SyncGameViewportHudToUi();
}

void StudioWorkbenchSession::ClearViewportNavState() {
    isCameraDragging_ = false;
    cameraDragMode_ = 0;
    rightMouseHeld_ = false;
    rmbMovedBeyondDeadzone_ = false;
    rmbUsedFlyOrWheel_ = false;
    lmbHeldInViewport_ = false;
    motionStagePanning_ = false;
    motionPanButton_ = -1;
    flyInputMask_ = 0u;
    flyShiftHeld_ = false;
    heldViewportKeys_.clear();
    CancelViewportMarquee();
}

void StudioWorkbenchSession::CancelViewportMarquee() {
    if (marqueeActive_) {
        marqueeActive_ = false;
        SyncMarqueeOverlayToUi(false, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

void StudioWorkbenchSession::SyncMarqueeOverlayToUi(bool visible, float x0, float y0, float x1, float y1) {
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetViewportMarqueeRect",
            {aero::UnifiedValue{visible},
             aero::UnifiedValue{aero::FloatValue{x0}},
             aero::UnifiedValue{aero::FloatValue{y0}},
             aero::UnifiedValue{aero::FloatValue{x1}},
             aero::UnifiedValue{aero::FloatValue{y1}}});
    }
}

void StudioWorkbenchSession::SetViewportFlyInputState(std::uint32_t mask, bool shiftHeld) {
    flyInputMask_ = mask;
    flyShiftHeld_ = shiftHeld;
}

void StudioWorkbenchSession::StepViewportCamera(float dtSeconds) {
    if (!rightMouseHeld_ || (flyInputMask_ & 0x3Fu) == 0u) return;
    rmbUsedFlyOrWheel_ = true;
    const float spd = flySpeed_ * (flyShiftHeld_ ? 2.5f : 1.0f) * dtSeconds;
    if (cameraOrtho2D_) {
        if (flyInputMask_ & 1u) { cameraPos_.y += spd; cameraTarget_.y += spd; }
        if (flyInputMask_ & 2u) { cameraPos_.y -= spd; cameraTarget_.y -= spd; }
        if (flyInputMask_ & 4u) { cameraPos_.x -= spd; cameraTarget_.x -= spd; }
        if (flyInputMask_ & 8u) { cameraPos_.x += spd; cameraTarget_.x += spd; }
    } else {
        float fx = cameraTarget_.x - cameraPos_.x;
        float fy = cameraTarget_.y - cameraPos_.y;
        float fz = cameraTarget_.z - cameraPos_.z;
        const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
        if (fl > 1e-4f) { fx /= fl; fy /= fl; fz /= fl; }
        else { fx = 0.0f; fy = 0.0f; fz = -1.0f; }
        float rx = -fz;
        float rz = fx;
        const float rl = std::sqrt(rx * rx + rz * rz);
        if (rl > 1e-4f) { rx /= rl; rz /= rl; }
        else { rx = 1.0f; rz = 0.0f; }

        float mx = 0.0f, my = 0.0f, mz = 0.0f;
        if (flyInputMask_ & 1u) { mx += fx * spd; my += fy * spd; mz += fz * spd; }
        if (flyInputMask_ & 2u) { mx -= fx * spd; my -= fy * spd; mz -= fz * spd; }
        if (flyInputMask_ & 4u) { mx -= rx * spd; mz -= rz * spd; }
        if (flyInputMask_ & 8u) { mx += rx * spd; mz += rz * spd; }
        if (flyInputMask_ & 16u) { my += spd; }
        if (flyInputMask_ & 32u) { my -= spd; }
        cameraPos_.x += mx; cameraPos_.y += my; cameraPos_.z += mz;
        cameraTarget_.x += mx; cameraTarget_.y += my; cameraTarget_.z += mz;
    }
    SyncEditorCameraToExternalHost();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
}

bool StudioWorkbenchSession::FindNodeLocalPosition(std::uint64_t nodeId, StudioVec3& outPos) const {
    if (!schemaDoc_.NodeExists(nodeId)) return false;
    outPos.x = static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(nodeId, "Transform", "Position.X").c_str(), nullptr));
    outPos.y = static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(nodeId, "Transform", "Position.Y").c_str(), nullptr));
    outPos.z = static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(nodeId, "Transform", "Position.Z").c_str(), nullptr));
    return true;
}

void StudioWorkbenchSession::FocusCameraOnSelected() {
    std::vector<std::uint64_t> targets = selectedEntityIds_;
    if (targets.empty() && selectedEntityId_ != 0u) {
        targets.push_back(selectedEntityId_);
    }
    StudioVec3 minB{1e9f, 1e9f, 1e9f};
    StudioVec3 maxB{-1e9f, -1e9f, -1e9f};
    bool hasAny = false;
    for (const auto id : targets) {
        StudioVec3 p{};
        if (!FindNodeLocalPosition(id, p)) continue;
        hasAny = true;
        float rx = 0.6f, ry = 0.6f, rz = 0.6f;
        const float sx = std::fabs(static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Scale.X").c_str(), nullptr)));
        const float sy = std::fabs(static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Scale.Y").c_str(), nullptr)));
        const float sz = std::fabs(static_cast<float>(std::strtod(schemaDoc_.GetPropertyValue(id, "Transform", "Scale.Z").c_str(), nullptr)));
        if (sx > 0.01f) rx = std::max(rx, sx * 0.6f);
        if (sy > 0.01f) ry = std::max(ry, sy * 0.6f);
        if (sz > 0.01f) rz = std::max(rz, sz * 0.6f);
        std::string sprSz = schemaDoc_.GetPropertyValue(id, "Sprite2D", "Size");
        if (sprSz.empty()) sprSz = schemaDoc_.GetPropertyValue(id, "SpriteRenderer2D", "Size");
        if (!sprSz.empty()) {
            const auto cm = sprSz.find(',');
            if (cm != std::string::npos) {
                rx = std::max(rx, std::fabs(std::strtof(sprSz.substr(0u, cm).c_str(), nullptr)) * 0.5f);
                ry = std::max(ry, std::fabs(std::strtof(sprSz.substr(cm + 1u).c_str(), nullptr)) * 0.5f);
            }
        }
        const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, id);
        if (tm.present) {
            float wx = p.x, wy = p.y, wz = p.z;
            (void)ComputeNodeWorldPos(schemaDoc_, id, wx, wy, wz);
            float scX = 1.0f, scY = 1.0f;
            ReadNodeWorldScaleXY(schemaDoc_, id, scX, scY);
            const float tw = static_cast<float>(tm.width) * tm.tileSize * scX;
            const float th = static_cast<float>(tm.height) * tm.tileSize * scY;
            minB.x = std::min(minB.x, wx);
            minB.y = std::min(minB.y, wy);
            minB.z = std::min(minB.z, wz - 0.5f);
            maxB.x = std::max(maxB.x, wx + tw);
            maxB.y = std::max(maxB.y, wy + th);
            maxB.z = std::max(maxB.z, wz + 0.5f);
            continue;
        }
        minB.x = std::min(minB.x, p.x - rx);
        minB.y = std::min(minB.y, p.y - ry);
        minB.z = std::min(minB.z, p.z - rz);
        maxB.x = std::max(maxB.x, p.x + rx);
        maxB.y = std::max(maxB.y, p.y + ry);
        maxB.z = std::max(maxB.z, p.z + rz);
    }

    if (hasAny) {
        const StudioVec3 center{
            (minB.x + maxB.x) * 0.5f,
            (minB.y + maxB.y) * 0.5f,
            (minB.z + maxB.z) * 0.5f};
        const float ex = (maxB.x - minB.x) * 0.5f;
        const float ey = (maxB.y - minB.y) * 0.5f;
        const float ez = (maxB.z - minB.z) * 0.5f;
        const float radius = std::max(0.6f, std::sqrt(ex * ex + ey * ey + ez * ez));
        if (cameraOrtho2D_) {
            cameraTarget_.x = center.x;
            cameraTarget_.y = center.y;
            cameraPos_.x = center.x;
            cameraPos_.y = center.y;
            cameraOrthoHalfHeight_ = std::clamp(std::max(ey * 1.6f, radius * 1.25f), 1.5f, 80.0f);
        } else {
            float vx = cameraPos_.x - cameraTarget_.x;
            float vy = cameraPos_.y - cameraTarget_.y;
            float vz = cameraPos_.z - cameraTarget_.z;
            const float vl = std::sqrt(vx * vx + vy * vy + vz * vz);
            if (vl > 1e-4f) { vx /= vl; vy /= vl; vz /= vl; }
            else { vx = 0.0f; vy = 0.3714f; vz = 0.9285f; }
            const float dist = std::clamp(radius * 3.0f, 3.0f, 90.0f);
            cameraTarget_ = center;
            cameraPos_ = {center.x + vx * dist, center.y + vy * dist, center.z + vz * dist};
        }
    } else {
        cameraTarget_ = {0.0f, 0.5f, 0.0f};
        cameraPos_ = {0.0f, 3.5f, 8.5f};
        if (cameraOrtho2D_) cameraOrthoHalfHeight_ = 6.0f;
    }
    SyncEditorCameraToExternalHost();
    SyncOrientationCubeToUi();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
}

bool StudioWorkbenchSession::ViewportNormToWorld2D(float normX, float normY, float& outWorldX, float& outWorldY) const {
    const float fW = static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportW_));
    const float fH = static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportH_));
    const float* vm = latestViewportMeta_.viewMatrix;
    const float* pm = latestViewportMeta_.projMatrix;
    const bool useHostMatrices =
        HasExternalRuntimeConnected() &&
        (std::fabs(pm[0]) > 1e-5f || std::fabs(pm[5]) > 1e-5f);
    if (useHostMatrices) {
        // Compute 2D clip-space M = P * V restricted to world plane z = 0, w = 1
        float m00 = 0.0f, m01 = 0.0f, m03 = 0.0f;
        float m10 = 0.0f, m11 = 0.0f, m13 = 0.0f;
        for (int k = 0; k < 4; ++k) {
            m00 += pm[k] * vm[k * 4 + 0];
            m01 += pm[k] * vm[k * 4 + 1];
            m03 += pm[k] * vm[k * 4 + 3];
            m10 += pm[4 + k] * vm[k * 4 + 0];
            m11 += pm[4 + k] * vm[k * 4 + 1];
            m13 += pm[4 + k] * vm[k * 4 + 3];
        }
        const float det = m00 * m11 - m01 * m10;
        if (std::fabs(det) > 1e-6f) {
            const float cx = (normX - 0.5f) * 2.0f - m03;
            const float cy = (0.5f - normY) * 2.0f - m13;
            const float invDet = 1.0f / det;
            outWorldX = (cx * m11 - cy * m01) * invDet;
            outWorldY = (m00 * cy - m10 * cx) * invDet;
            return true;
        }
    }
    const float safeHalfH = std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f);
    const float pxPerUnit = fH / (2.0f * safeHalfH);
    outWorldX = cameraTarget_.x + ((normX - 0.5f) * fW) / pxPerUnit;
    outWorldY = cameraTarget_.y + ((0.5f - normY) * fH) / pxPerUnit;
    return true;
}

void StudioWorkbenchSession::BeginTilemapChunkStroke() {
    tilemapStrokeDeltas_.clear();
    tilemapStrokeDerivedTargets_.clear();
}

void StudioWorkbenchSession::CommitTilemapChunkStroke(std::string_view actionLabel, bool refreshInspector) {
    if (!tilemapStrokeDerivedTargets_.empty()) {
        // Record the derived rebuild as part of the same transaction, then send
        // its result once rather than rebuilding/rendering the host for every chunk.
        auto targets = std::move(tilemapStrokeDerivedTargets_);
        tilemapStrokeDerivedTargets_.clear();
        const auto before = tilemapStrokeDeltas_.size();
        const bool wasPainting = tilemapViewportPainting_;
        tilemapViewportPainting_ = true;
        for (const auto target : targets) ReevaluateDerivedTilemapLayers(target, false);
        tilemapViewportPainting_ = wasPainting;
        if (tilemapStrokeDeltas_.size() != before && HasExternalRuntimeConnected() &&
            !ActiveRuntimeBridge().IsRunning()) {
            (void)externalRuntimeBridge_->SyncLoadScene(schemaDoc_.SerializeToText(), true);
        }
    }
    if (tilemapStrokeDeltas_.empty()) return;
    bool anyDiff = false;
    for (const auto& d : tilemapStrokeDeltas_) {
        if (d.beforeVal != d.afterVal) {
            anyDiff = true;
            break;
        }
    }
    auto deltas = std::move(tilemapStrokeDeltas_);
    tilemapStrokeDeltas_.clear();
    if (!anyDiff) return;
    const bool cellsOnly = IsTilemapCellOnlyDelta(deltas);

    (void)transactionBus_.Commit(std::make_unique<TilemapChunkDeltaCommand>(
        std::string(actionLabel),
        std::move(deltas),
        [this](const std::vector<TilemapPropDeltaEntry>& items, bool forward) {
            if (forward) {
                for (const auto& it : items) {
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(it.entityId, it.cardId, it.propKey, it.afterVal);
                }
            } else {
                for (auto it = items.rbegin(); it != items.rend(); ++it) {
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(it->entityId, it->cardId, it->propKey, it->beforeVal);
                }
            }
            if (HasExternalRuntimeConnected() && !ActiveRuntimeBridge().IsRunning()) {
                if (items.size() == 1u) {
                    const auto& item = items.front();
                    (void)externalRuntimeBridge_->SyncPatchProperty(
                        item.entityId, item.cardId + "/" + item.propKey, forward ? item.afterVal : item.beforeVal);
                } else {
                    (void)externalRuntimeBridge_->SyncLoadScene(schemaDoc_.SerializeToText(), true);
                }
            }
            lastSoftwareSceneHash_ = 0u;
            RenderSceneViewportAndPublishTexture();
            if (IsTilemapCellOnlyDelta(items)) {
                detail::TilemapReplayUiScope::NoteCellsOnly(this);
            }
        }));
    transactionBus_.BreakCoalesceChain();
    // Packed cells and flags are not displayed as editable property rows.
    // Rebuilding the whole inspector on each mouse-up creates thousands of
    // temporary UI objects; method/schema changes still refresh the pane.
    if (refreshInspector && !cellsOnly) SyncInspectorToUi();
    SyncUndoHistoryToUi();
    SyncAutoSaveToUi();
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::ReevaluateDerivedTilemapLayers(std::uint64_t gridOrLayerEntityId, bool synchronizeRuntime) {
    if (gridOrLayerEntityId == 0u) return;
    std::uint64_t gridId = 0u;
    const auto* seedTn = schemaDoc_.FindTreeNode(gridOrLayerEntityId);
    if (!seedTn) return;
    if (NodeHasCardId(seedTn, "TilemapGrid")) gridId = gridOrLayerEntityId;
    else if (NodeHasCardId(seedTn, "TilemapLayer")) gridId = FindAncestorTilemapGridId(schemaDoc_, gridOrLayerEntityId);
    if (gridId == 0u) return;

    const auto childLayers = CollectGridTilemapLayerIds(schemaDoc_, gridId);
    if (childLayers.empty()) return;

    bool anyDerived = false;
    for (const auto lid : childLayers) {
        if (ReadTilemapDocInfo(schemaDoc_, lid).layerMode == 1) {
            anyDerived = true;
            break;
        }
    }
    if (!anyDerived) return;

    TileSetDocument tsDoc{};
    std::filesystem::path tsAbs;
    std::string tsRel;
    const TilemapDocInfo gridInfo = ReadTilemapDocInfo(schemaDoc_, gridId);
    const std::string tsPath = !gridInfo.tileSetPath.empty() ? gridInfo.tileSetPath : gridInfo.tilesetPath;
    bool hasTs = false;
    if (tsPath.size() > 9u && tsPath.rfind(".atileset") == tsPath.size() - 9u) {
        if (const auto* rec = assetDb_.FindByRelativePath(tsPath)) tsAbs = rec->absolutePath;
        else if (!assetDb_.ProjectRoot().empty()) tsAbs = assetDb_.ProjectRoot() / U8Path(tsPath);
        if (!tsAbs.empty()) hasTs = tsDoc.LoadFromFile(tsAbs, nullptr);
    }

    struct LayerMetaEntry {
        std::uint64_t lid = 0u;
        TilemapDocInfo info{};
    };
    std::vector<LayerMetaEntry> visualLayers;
    std::vector<LayerMetaEntry> overrideLayers;
    std::vector<LayerMetaEntry> derivedLayers;
    for (const auto lid : childLayers) {
        if (!IsNodeHierarchyActive(schemaDoc_, lid)) continue;
        const TilemapDocInfo li = ReadTilemapDocInfo(schemaDoc_, lid);
        if (li.layerKind == 0 && li.layerMode == 0) visualLayers.push_back({lid, li});
        else if (li.layerMode == 2) overrideLayers.push_back({lid, li});
        else if (li.layerMode == 1) derivedLayers.push_back({lid, li});
    }
    std::stable_sort(visualLayers.begin(), visualLayers.end(), [](const LayerMetaEntry& a, const LayerMetaEntry& b) {
        return a.info.sortingOrder < b.info.sortingOrder;
    });

    struct VisualCellCache {
        std::map<std::pair<int, int>, std::unique_ptr<TileChunk16Data>> chunks;
        std::optional<std::vector<int>> dense;
    };
    std::vector<VisualCellCache> visualCells(visualLayers.size());
    const auto readVisualCell = [&](std::size_t index, int tx, int ty, int& tileId, std::uint32_t& flags) {
        tileId = 0;
        flags = 0u;
        const auto& layer = visualLayers[index];
        auto& cache = visualCells[index];
        const int cx = FloorDiv16(tx), cy = FloorDiv16(ty);
        auto [chunk, inserted] = cache.chunks.try_emplace(std::pair{cx, cy});
        if (inserted) {
            const std::string key = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
            const std::string raw = schemaDoc_.GetPropertyValue(layer.lid, "TilemapLayer", key);
            TileChunk16Data decoded{};
            if (!raw.empty() && ParseTilemapChunkValue(raw, decoded)) {
                chunk->second = std::make_unique<TileChunk16Data>(std::move(decoded));
            }
        }
        if (chunk->second) {
            const auto cell = static_cast<std::size_t>(FloorMod16(ty) * 16 + FloorMod16(tx));
            tileId = chunk->second->tileIds[cell];
            flags = chunk->second->flags[cell];
            return;
        }
        const int width = layer.info.width, height = layer.info.height;
        if (tx < 0 || ty < 0 || tx >= width || ty >= height) return;
        if (!cache.dense) cache.dense = ReadTilemapLayerCells(schemaDoc_, layer.lid, 0, width * height);
        const auto cell = static_cast<std::size_t>(ty * width + tx);
        if (cell < cache.dense->size()) tileId = (*cache.dense)[cell];
    };

    // Collect all chunk keys present across visual layers
    std::vector<std::pair<int, int>> targetChunks;
    auto pushChunk = [&](int cx, int cy) {
        for (const auto& p : targetChunks) {
            if (p.first == cx && p.second == cy) return;
        }
        targetChunks.emplace_back(cx, cy);
    };
    for (const auto& vl : visualLayers) {
        std::vector<TileChunk16Data> chs;
        EnumerateTilemapLayerChunks(schemaDoc_, vl.lid, chs);
        if (!chs.empty()) {
            for (const auto& c : chs) pushChunk(c.cx, c.cy);
        } else if (vl.info.width > 0 && vl.info.height > 0) {
            const int maxCx = FloorDiv16(vl.info.width - 1);
            const int maxCy = FloorDiv16(vl.info.height - 1);
            for (int cy = 0; cy <= maxCy; ++cy) {
                for (int cx = 0; cx <= maxCx; ++cx) pushChunk(cx, cy);
            }
        }
    }

    auto* deltaVec = tilemapViewportPainting_ ? &tilemapStrokeDeltas_ : nullptr;
    const auto writeDerived = [&](std::uint64_t layerId, std::string_view key, std::string_view value) {
        if (schemaDoc_.GetPropertyValue(layerId, "TilemapLayer", key) == value) return;
        (void)RecordTilemapStrokeProp(
            schemaDoc_, synchronizeRuntime ? externalRuntimeBridge_.get() : nullptr, ActiveRuntimeBridge().IsRunning(),
            deltaVec, layerId, "TilemapLayer", key, value);
    };
    for (const auto& dl : derivedLayers) {
        const int ew = std::max(1, dl.info.width);
        const int eh = std::max(1, dl.info.height);
        const std::size_t total = static_cast<std::size_t>(ew) * static_cast<std::size_t>(eh);
        std::vector<int> denseOut(total <= 65536u ? total : 0u, 0);
        std::unordered_map<std::string, TileChunk16Data> outChunks;

        for (const auto& [cx, cy] : targetChunks) {
            TileChunk16Data ch{};
            ch.cx = cx;
            ch.cy = cy;
            const int bx = cx * 16;
            const int by = cy * 16;
            for (int ly = 0; ly < 16; ++ly) {
                for (int lx = 0; lx < 16; ++lx) {
                    const int tx = bx + lx;
                    const int ty = by + ly;
                    int outVal = 0;
                    bool decided = false;
                    for (std::size_t index = visualLayers.size(); index > 0;) {
                        --index;
                        const auto& visual = visualLayers[index];
                        int tid = 0;
                        std::uint32_t flg = 0u;
                        readVisualCell(index, tx, ty, tid, flg);
                        if (tid <= 0) continue;
                        int elev = TileCellFlagBits::Elevation(flg);
                        bool walkable = true, buildable = true, solidCol = false, oneWay = visual.info.oneWayPlatform, isRamp = false;
                        if (hasTs) {
                            if (const auto* td = tsDoc.FindTile(tid)) {
                                walkable = td->walkable;
                                buildable = td->buildable;
                                oneWay = td->oneWay || oneWay;
                                isRamp = td->ramp;
                                if (elev == 0) elev = td->elevation;
                                solidCol = (td->collisionKind == TileSetCollisionKind::FullRect ||
                                            td->collisionKind == TileSetCollisionKind::CustomRect ||
                                            td->collisionKind == TileSetCollisionKind::SlopeLeft ||
                                            td->collisionKind == TileSetCollisionKind::SlopeRight ||
                                            td->collisionKind == TileSetCollisionKind::Polygon ||
                                            (!td->walkable && td->collisionKind == TileSetCollisionKind::Inherit));
                            }
                        } else {
                            solidCol = true;
                        }
                        if (!isRamp && (dl.info.layerKind == 1 || dl.info.layerKind == 3)) {
                            static constexpr int kNb[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
                            for (const auto& nb : kNb) {
                                int nTid = 0;
                                std::uint32_t nFlg = 0u;
                                readVisualCell(index, tx + nb[0], ty + nb[1], nTid, nFlg);
                                if (nTid > 0) {
                                    int nElev = TileCellFlagBits::Elevation(nFlg);
                                    bool nIsRamp = false;
                                    if (hasTs) {
                                        if (const auto* ntd = tsDoc.FindTile(nTid)) {
                                            if (nElev == 0) nElev = ntd->elevation;
                                            nIsRamp = ntd->ramp;
                                        }
                                    }
                                    if (!nIsRamp && std::abs(elev - nElev) > 0) {
                                        walkable = false;
                                        solidCol = true;
                                        break;
                                    }
                                }
                            }
                        }
                        if (dl.info.layerKind == 1) outVal = solidCol ? 1 : 0;
                        else if (dl.info.layerKind == 2) outVal = oneWay ? 1 : 0;
                        else if (dl.info.layerKind == 3) outVal = walkable ? 1 : 0;
                        else if (dl.info.layerKind == 5) outVal = buildable ? 1 : 0;
                        decided = true;
                        break;
                    }
                    if (decided && outVal != 0) {
                        ch.tileIds[static_cast<std::size_t>(ly * 16 + lx)] = outVal;
                        if (!denseOut.empty() && tx >= 0 && tx < ew && ty >= 0 && ty < eh) {
                            denseOut[static_cast<std::size_t>(ty * ew + tx)] = outVal;
                        }
                    }
                }
            }
            if (!ch.IsEmpty()) {
                outChunks["Chunk." + std::to_string(cx) + "." + std::to_string(cy)] = std::move(ch);
            }
        }

        // Apply matching Override sibling layers (including NavShape, NavInvert, and NavPoly)
        std::unordered_map<std::string, std::string> outNavPolys;
        for (const auto& ov : overrideLayers) {
            if (ov.info.layerKind != dl.info.layerKind) continue;
            std::vector<TileChunk16Data> ovChunks;
            EnumerateTilemapLayerChunks(schemaDoc_, ov.lid, ovChunks);
            for (const auto& och : ovChunks) {
                const std::string ck = "Chunk." + std::to_string(och.cx) + "." + std::to_string(och.cy);
                TileChunk16Data& dst = outChunks[ck];
                dst.cx = och.cx;
                dst.cy = och.cy;
                for (int i = 0; i < 256; ++i) {
                    const int v = och.tileIds[static_cast<std::size_t>(i)];
                    if (v == 0) continue;
                    const std::uint32_t ovF = och.flags[static_cast<std::size_t>(i)];
                    const int ovShape = TileCellFlagBits::NavShape(ovF);
                    const int gx = och.cx * 16 + (i % 16);
                    const int gy = och.cy * 16 + (i / 16);
                    const std::string npKey = NavPolyPropKey(gx, gy);
                    const std::string ovPoly = schemaDoc_.GetPropertyValue(ov.lid, "TilemapLayer", npKey);
                    int nv = 0;
                    std::uint32_t nf = 0u;
                    if (v == 1) {
                        nv = 1;
                        nf = ovF;
                        if (!ovPoly.empty()) outNavPolys[npKey] = ovPoly;
                        else outNavPolys.erase(npKey);
                    } else {
                        // Force Blocked (v == 2 or < 0)
                        if (ovShape == 0 && ovPoly.empty()) {
                            nv = 0;
                            nf = 0u;
                            outNavPolys.erase(npKey);
                        } else {
                            nv = 1;
                            nf = ovF | TileCellFlagBits::kNavInvert;
                            if (!ovPoly.empty()) {
                                NavCellPolyData pd{};
                                if (ParseNavPolyValue(ovPoly, pd)) {
                                    pd.invert = true;
                                    outNavPolys[npKey] = FormatNavPolyValue(pd);
                                }
                            }
                        }
                    }
                    dst.tileIds[static_cast<std::size_t>(i)] = nv;
                    dst.flags[static_cast<std::size_t>(i)] = nf;
                    if (!denseOut.empty() && gx >= 0 && gx < ew && gy >= 0 && gy < eh) {
                        denseOut[static_cast<std::size_t>(gy * ew + gx)] = nv;
                    }
                }
            }
            if (const auto* ovNr = FindDocNodeRecord(schemaDoc_, ov.lid)) {
                if (const auto cit = ovNr->cardProps.find("TilemapLayer"); cit != ovNr->cardProps.end()) {
                    for (const auto& [pk, pv] : cit->second) {
                        if (pk.rfind("NavPoly.", 0) == 0 && !pv.empty() && outNavPolys.find(pk) == outNavPolys.end()) {
                            outNavPolys[pk] = pv;
                        }
                    }
                }
            }
        }

        if (!denseOut.empty()) {
            writeDerived(dl.lid, "Cells", EncodeTilemapRle64(denseOut));
        }
        // Clear stale chunks and NavPoly entries that became empty, write active ones
        std::vector<TileChunk16Data> oldChunks;
        EnumerateTilemapLayerChunks(schemaDoc_, dl.lid, oldChunks);
        for (const auto& oc : oldChunks) {
            const std::string ck = "Chunk." + std::to_string(oc.cx) + "." + std::to_string(oc.cy);
            if (outChunks.find(ck) == outChunks.end()) {
                writeDerived(dl.lid, ck, "");
            }
        }
        for (const auto& [ck, ch] : outChunks) {
            writeDerived(dl.lid, ck, FormatTilemapChunkValue(ch));
        }
        std::vector<std::string> staleNavPolyKeys;
        if (const auto* dlNr = FindDocNodeRecord(schemaDoc_, dl.lid)) {
            if (const auto cit = dlNr->cardProps.find("TilemapLayer"); cit != dlNr->cardProps.end()) {
                for (const auto& [pk, pv] : cit->second) {
                    if (pk.rfind("NavPoly.", 0) == 0 && !pv.empty() && outNavPolys.find(pk) == outNavPolys.end()) {
                        staleNavPolyKeys.push_back(pk);
                    }
                }
            }
        }
        for (const auto& sk : staleNavPolyKeys) {
            writeDerived(dl.lid, sk, "");
        }
        for (const auto& [nk, nv] : outNavPolys) {
            writeDerived(dl.lid, nk, nv);
        }
    }
}

bool StudioWorkbenchSession::PaintTilemapRectRegion(
    std::uint64_t entityId,
    int layerIdx,
    int x0,
    int y0,
    int x1,
    int y1,
    int tileId,
    bool recordUndo) {
    if (IsTilemapEditingLocked()) return false;
    const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, entityId);
    if (targetId == 0u) return false;
    const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, targetId);
    if (!info.present || info.isGridEntity || info.width <= 0 || info.height <= 0) return false;
    const int effLayer = info.isLayerEntity ? 0 : std::clamp(layerIdx, 0, std::max(0, info.layerCount - 1));
    const std::string compName = info.isLayerEntity ? "TilemapLayer" : "Tilemap2D";
    const int cx0 = info.isLayerEntity ? std::min(x0, x1) : std::clamp(std::min(x0, x1), 0, info.width - 1);
    const int cx1 = info.isLayerEntity ? std::max(x0, x1) : std::clamp(std::max(x0, x1), 0, info.width - 1);
    const int cy0 = info.isLayerEntity ? std::min(y0, y1) : std::clamp(std::min(y0, y1), 0, info.height - 1);
    const int cy1 = info.isLayerEntity ? std::max(y0, y1) : std::clamp(std::max(y0, y1), 0, info.height - 1);

    if (recordUndo) BeginTilemapChunkStroke();
    const bool isNavLayer = (info.layerKind == 1 || info.layerKind == 2 || info.layerKind == 3 || info.layerKind == 5 || info.layerMode == 2);
    const int effNavShape = isNavLayer ? std::clamp(tilemapNavShape_, 0, 4) : 0;
    const bool effNavInv = isNavLayer && (tilemapNavInvert_ || (info.layerMode == 0 && tilemapActiveTileId_ == 2 && effNavShape != 0));
    const int writeVal = (isNavLayer && info.layerMode == 0 && tilemapActiveTileId_ == 2 && effNavShape != 0)
        ? 1 : std::max(0, tileId);
    const std::uint32_t cellFlags = (writeVal > 0)
        ? TileCellFlagBits::PackWithNav(tilemapPlaceFlipH_, tilemapPlaceFlipV_, static_cast<std::uint8_t>(tilemapPlaceRot90_ & 3), tilemapPlaceElevation_, tilemapActiveSourceId_, effNavShape, effNavInv)
        : 0u;
    auto* deltas = &tilemapStrokeDeltas_;

    if (info.isLayerEntity) {
        const std::size_t denseTotal = static_cast<std::size_t>(info.width) * static_cast<std::size_t>(info.height);
        std::vector<int> grid = (denseTotal <= 65536u) ? ReadTilemapLayerCells(schemaDoc_, targetId, 0, static_cast<int>(denseTotal)) : std::vector<int>{};
        std::unordered_map<std::string, TileChunk16Data> dirtyChunks;
        auto loadChunk = [&](int ccx, int ccy) -> TileChunk16Data& {
            const std::string key = "Chunk." + std::to_string(ccx) + "." + std::to_string(ccy);
            auto it = dirtyChunks.find(key);
            if (it != dirtyChunks.end()) return it->second;
            TileChunk16Data ch{};
            ch.cx = ccx; ch.cy = ccy;
            const std::string raw = schemaDoc_.GetPropertyValue(targetId, "TilemapLayer", key);
            if (!raw.empty()) (void)ParseTilemapChunkValue(raw, ch);
            else if (!grid.empty()) {
                for (int ly = 0; ly < 16; ++ly) {
                    const int gy = ccy * 16 + ly;
                    if (gy < 0 || gy >= info.height) continue;
                    for (int lx = 0; lx < 16; ++lx) {
                        const int gx = ccx * 16 + lx;
                        if (gx < 0 || gx >= info.width) continue;
                        ch.tileIds[static_cast<std::size_t>(ly * 16 + lx)] = grid[static_cast<std::size_t>(gy * info.width + gx)];
                    }
                }
            }
            return dirtyChunks.emplace(key, std::move(ch)).first->second;
        };
        bool changed = false;
        for (int y = cy0; y <= cy1; ++y) {
            for (int x = cx0; x <= cx1; ++x) {
                TileChunk16Data& ch = loadChunk(FloorDiv16(x), FloorDiv16(y));
                const std::size_t ci = static_cast<std::size_t>(FloorMod16(y) * 16 + FloorMod16(x));
                if (ch.tileIds[ci] != writeVal || ch.flags[ci] != cellFlags) {
                    ch.tileIds[ci] = writeVal;
                    ch.flags[ci] = cellFlags;
                    changed = true;
                }
                if (!grid.empty() && x >= 0 && x < info.width && y >= 0 && y < info.height) {
                    grid[static_cast<std::size_t>(y * info.width + x)] = writeVal;
                }
            }
        }
        if (!changed) {
            if (recordUndo) tilemapStrokeDeltas_.clear();
            return false;
        }
        bool convertedToManual = false;
        if (info.layerMode == 1) {
            convertedToManual = RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, targetId, "TilemapLayer", "LayerMode", "Manual");
        }
        for (const auto& [ck, ch] : dirtyChunks) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, targetId, "TilemapLayer", ck, FormatTilemapChunkValue(ch));
        }
        if (!grid.empty()) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, targetId, "TilemapLayer", "Cells", EncodeTilemapRle64(grid));
        }
        TileSetDocument tsDoc{};
        std::filesystem::path tsAbs;
        std::string tsRel;
        if (ResolveActiveTileSetDocument(tsDoc, tsAbs, tsRel)) {
            if (info.autoTile || tilemapBrushMode_ == 6) {
                RecomputeTerrainInRectDoc(
                    schemaDoc_, targetId, 0, info.width, info.height,
                    cx0 - 1, cy0 - 1, cx1 + 1, cy1 + 1,
                    info.terrainSetId, tilemapActiveTerrainId_, &tsDoc,
                    [&](std::string_view c, std::string_view k, std::string_view v) {
                        (void)RecordTilemapStrokeProp(
                            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                            deltas, targetId, c, k, v);
                    });
            }
        }
        ReevaluateDerivedTilemapLayers(targetId);
        if (recordUndo) CommitTilemapChunkStroke("Paint Tilemap Rect");
        else if (convertedToManual) SyncInspectorToUi();
        lastSoftwareSceneHash_ = 0u;
        RenderSceneViewportAndPublishTexture();
        return true;
    }

    // Legacy Tilemap2D path (strictly preserved for T1/T2 tests)
    std::vector<int> grid = ReadTilemapLayerCells(schemaDoc_, targetId, effLayer, info.width * info.height);
    bool changed = false;
    for (int y = cy0; y <= cy1; ++y) {
        for (int x = cx0; x <= cx1; ++x) {
            const std::size_t idx = static_cast<std::size_t>(y * info.width + x);
            if (idx < grid.size() && grid[idx] != writeVal) {
                grid[idx] = writeVal;
                changed = true;
            }
        }
    }
    if (!changed) {
        if (recordUndo) tilemapStrokeDeltas_.clear();
        return false;
    }
    if (info.autoTile) {
        RecomputeTilemapAutoTilesRect(
            grid, info.width, info.height, cx0 - 1, cy0 - 1, cx1 + 1, cy1 + 1,
            writeVal > 0 ? writeVal : std::max(1, tilemapActiveTileId_));
    }
    const std::string encoded = EncodeTilemapRle64(grid);
    const std::string propName = (effLayer <= 0) ? "Cells" : ("Layer" + std::to_string(effLayer) + "Cells");
    (void)RecordTilemapStrokeProp(
        schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
        deltas, targetId, compName, propName, encoded);
    if (effLayer <= 0 && !schemaDoc_.GetPropertyValue(targetId, "Tilemap2D", "cells").empty()) {
        std::string csv;
        for (std::size_t i = 0u; i < grid.size(); ++i) {
            if (i > 0u) csv.push_back(',');
            csv += std::to_string(grid[i]);
        }
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, targetId, "Tilemap2D", "cells", csv);
    }
    if (recordUndo) CommitTilemapChunkStroke("Paint Tilemap Rect");
    SyncTilemapCellsToExternalBridge(
        externalRuntimeBridge_.get(),
        ActiveRuntimeBridge().IsRunning(),
        targetId, effLayer, compName, propName, encoded,
        info, grid, cx0, cy0, cx1, cy1);
    lastSoftwareSceneHash_ = 0u;
    RenderSceneViewportAndPublishTexture();
    return true;
}

bool StudioWorkbenchSession::PaintTilemapLineRegion(
    std::uint64_t entityId,
    int layerIdx,
    int x0,
    int y0,
    int x1,
    int y1,
    bool erase,
    bool recordUndo) {
    if (IsTilemapEditingLocked()) return false;
    if (recordUndo) BeginTilemapChunkStroke();
    const bool prevPainting = tilemapViewportPainting_;
    tilemapViewportPainting_ = true;

    const auto dx = std::abs(static_cast<std::int64_t>(x1) - x0);
    const int sx = (x0 < x1) ? 1 : -1;
    const auto dy = -std::abs(static_cast<std::int64_t>(y1) - y0);
    const int sy = (y0 < y1) ? 1 : -1;
    auto err = dx + dy;
    int cx = x0, cy = y0;
    std::vector<TilemapBrushSample> samples;
    samples.reserve(static_cast<std::size_t>(std::min<std::int64_t>(4096, std::max(dx, -dy) + 1)));
    const int useMode = erase ? 1 : ((tilemapBrushMode_ == 6 || tilemapBrushMode_ == 7 || tilemapBrushMode_ == 9) ? tilemapBrushMode_ : 0);
    while (samples.size() < 4096u) {
        samples.push_back({cx, cy, 0});
        if (cx == x1 && cy == y1) break;
        const auto e2 = 2 * err;
        if (e2 >= dy) { err += dy; cx += sx; }
        if (e2 <= dx) { err += dx; cy += sy; }
    }
    const bool anyPainted = PaintTilemapCellsAtGrid(entityId, layerIdx, x0, y0, useMode,
        false, samples.data(), samples.size());

    tilemapViewportPainting_ = prevPainting;
    if (recordUndo) {
        if (anyPainted) CommitTilemapChunkStroke(erase ? "Erase Tilemap Line" : "Paint Tilemap Line");
        else tilemapStrokeDeltas_.clear();
    }
    return anyPainted;
}

bool StudioWorkbenchSession::PaintTilemapScatterRegion(
    std::uint64_t entityId,
    int layerIdx,
    int tx,
    int ty,
    bool recordUndo) {
    if (IsTilemapEditingLocked()) return false;
    TileSetDocument tsDoc{};
    std::filesystem::path tsAbs;
    std::string tsRel;
    std::vector<std::pair<int, float>> candidates;
    if (ResolveActiveTileSetDocument(tsDoc, tsAbs, tsRel)) {
        for (const auto& td : tsDoc.tiles) {
            if (!tilemapTagFilter_.empty() && td.terrainTag != tilemapTagFilter_) continue;
            if (tilemapActiveTerrainSetId_ > 0 && td.terrainSetId > 0 && td.terrainSetId != tilemapActiveTerrainSetId_) continue;
            candidates.emplace_back(td.id, std::max(0.01f, td.weight));
        }
    }
    if (candidates.empty()) {
        candidates.emplace_back(std::max(1, tilemapActiveTileId_), 1.0f);
    }
    const int savedCols = tilemapStampCols_;
    const int savedRows = tilemapStampRows_;
    tilemapStampCols_ = 1;
    tilemapStampRows_ = 1;

    if (recordUndo) BeginTilemapChunkStroke();
    const bool prevPainting = tilemapViewportPainting_;
    tilemapViewportPainting_ = true;

    std::vector<TilemapBrushSample> samples;
    samples.reserve(9);
    const int radius = 1;
    for (int oy = -radius; oy <= radius; ++oy) {
        for (int ox = -radius; ox <= radius; ++ox) {
            const int gx = tx + ox;
            const int gy = ty + oy;
            const std::uint32_t h = static_cast<std::uint32_t>(gx) * 73856093u ^
                                    static_cast<std::uint32_t>(gy) * 19349663u ^
                                    static_cast<std::uint32_t>(transactionBus_.Revision() * 2654435761u);
            if ((ox != 0 || oy != 0) && (h % 100u) < 42u) continue;
            float totalW = 0.0f;
            for (const auto& c : candidates) totalW += c.second;
            const float pick = static_cast<float>(h % 10007u) / 10007.0f * totalW;
            float acc = 0.0f;
            int pickedTile = candidates.front().first;
            for (const auto& c : candidates) {
                acc += c.second;
                if (pick <= acc) { pickedTile = c.first; break; }
            }
            samples.push_back({gx, gy, pickedTile});
        }
    }

    const bool anyOk = PaintTilemapCellsAtGrid(entityId, layerIdx, tx, ty, 0,
        false, samples.data(), samples.size());
    tilemapStampCols_ = savedCols;
    tilemapStampRows_ = savedRows;
    tilemapViewportPainting_ = prevPainting;
    if (recordUndo) {
        if (anyOk) CommitTilemapChunkStroke("Scatter Tilemap Brush");
        else tilemapStrokeDeltas_.clear();
    }
    return anyOk;
}

bool StudioWorkbenchSession::PlaceTilemapDoodadAtGrid(
    std::uint64_t gridOrLayerId,
    int tx,
    int ty,
    int doodadId) {
    if (IsTilemapEditingLocked()) return false;
    TileSetDocument tsDoc{};
    std::filesystem::path tsAbs;
    std::string tsRel;
    if (!ResolveActiveTileSetDocument(tsDoc, tsAbs, tsRel)) return false;
    const TileSetDoodadDef* dd = tsDoc.FindDoodad(doodadId > 0 ? doodadId : tilemapActiveDoodadId_);
    if (!dd && !tsDoc.doodads.empty()) dd = &tsDoc.doodads.front();
    if (!dd) return false;

    const std::uint64_t effId = ResolveTilemapPaintTargetId(schemaDoc_, gridOrLayerId);
    const std::uint64_t targetId = effId != 0u ? effId : gridOrLayerId;
    const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, targetId);
    if (!info.present) return false;
    float tmWx = 0.0f, tmWy = 0.0f, tmWz = 0.0f;
    if (!ComputeNodeWorldPos(schemaDoc_, targetId, tmWx, tmWy, tmWz)) return false;
    float scX = 1.0f, scY = 1.0f;
    ReadNodeWorldScaleXY(schemaDoc_, targetId, scX, scY);
    float lx = 0.0f, ly = 0.0f;
    TileGridCellToLocalXY(info.gridShape, info.EffectiveCellW() * scX, info.EffectiveCellH() * scY, tx, ty, lx, ly);
    const float wx = tmWx + lx;
    const float wy = tmWy + ly + dd->yOffset;
    const std::uint64_t parentGrid = (info.gridEntityId != 0u) ? info.gridEntityId : targetId;

    const std::string beforeScene = schemaDoc_.SerializeToText();
    const std::uint64_t newId = schemaDoc_.CreateNode(dd->name + "_" + std::to_string(tx) + "_" + std::to_string(ty), parentGrid);
    if (newId == 0u) return false;
    char pbuf[48]{};
    std::snprintf(pbuf, sizeof(pbuf), "%.4f", wx);
    (void)schemaDoc_.SetPropertyDirectWithoutUndo(newId, "Transform", "Position.X", pbuf);
    std::snprintf(pbuf, sizeof(pbuf), "%.4f", wy);
    (void)schemaDoc_.SetPropertyDirectWithoutUndo(newId, "Transform", "Position.Y", pbuf);
    (void)schemaDoc_.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "YSort", "true");
    if (!dd->prefabPath.empty()) {
        (void)schemaDoc_.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "TexturePath", dd->prefabPath);
    }
    const std::string afterScene = schemaDoc_.SerializeToText();
    (void)schemaDoc_.ParseFromText(beforeScene, nullptr);
    if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            "Place Tilemap Doodad: " + dd->name,
            beforeScene,
            afterScene,
            [this](const std::string& txt) {
                (void)schemaDoc_.ParseFromText(txt, nullptr);
                if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                    (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                }
            }))) {
        return false;
    }
    transactionBus_.BreakCoalesceChain();
    SyncOutlinerToUi();
    SyncInspectorToUi();
    RenderSceneViewportAndPublishTexture();
    SyncUndoHistoryToUi();
    SyncStatusBarToUi();
    return true;
}

bool StudioWorkbenchSession::PaintTilemapCellsAtGrid(
    std::uint64_t entityId,
    int layerIdx,
    int tx,
    int ty,
    int mode,
    bool recordUndo,
    const TilemapBrushSample* samples,
    std::size_t sampleCount) {
    if (IsTilemapEditingLocked()) return false;
    const TilemapBrushSample single{tx, ty, 0};
    if (!samples) {
        samples = &single;
        sampleCount = 1;
    }
    if (sampleCount == 0u) return false;
    const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, entityId);
    if (targetId == 0u) return false;
    const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, targetId);
    if (!info.present || info.isGridEntity || info.width <= 0 || info.height <= 0) return false;

    // Mode 8: Doodad Placement
    if (mode == 8) {
        return PlaceTilemapDoodadAtGrid(targetId, tx, ty, tilemapActiveDoodadId_);
    }

    // Legacy Tilemap2D enforces strict bounded grid coordinates (preserved for T2-AUTH-011!)
    if (!info.isLayerEntity && samples == &single &&
        (tx < 0 || tx >= info.width || ty < 0 || ty >= info.height)) return false;

    const int effLayer = info.isLayerEntity ? 0 : std::clamp(layerIdx, 0, std::max(0, info.layerCount - 1));
    const std::string compName = info.isLayerEntity ? "TilemapLayer" : "Tilemap2D";

    // Mode 4: Eyedropper
    if (mode == 4) {
        int sampled = 0;
        std::uint32_t sampledFlags = 0u;
        ReadTilemapLayerCellAndFlags(schemaDoc_, targetId, effLayer, info.width, info.height, tx, ty, sampled, sampledFlags);
        if (sampled > 0) {
            tilemapActiveTileId_ = sampled;
            tilemapStampCols_ = 1;
            tilemapStampRows_ = 1;
            tilemapStampCsv_ = std::to_string(sampled);
            if (sampledFlags != 0u) {
                tilemapPlaceFlipH_ = TileCellFlagBits::FlipH(sampledFlags);
                tilemapPlaceFlipV_ = TileCellFlagBits::FlipV(sampledFlags);
                tilemapPlaceRot90_ = TileCellFlagBits::Rot90(sampledFlags);
                tilemapPlaceElevation_ = TileCellFlagBits::Elevation(sampledFlags);
            }
            tilemapBrushMode_ = 0;
            SyncSceneViewportOverlaysToUi();
            return true;
        }
        return false;
    }

    if (info.isLayerEntity) {
        if (recordUndo) BeginTilemapChunkStroke();
        auto* deltas = &tilemapStrokeDeltas_;
        const std::size_t denseTotal = static_cast<std::size_t>(info.width) * static_cast<std::size_t>(info.height);
        std::vector<int> denseGrid = (denseTotal <= 65536u) ? ReadTilemapLayerCells(schemaDoc_, targetId, 0, static_cast<int>(denseTotal)) : std::vector<int>{};
        std::unordered_map<std::string, TileChunk16Data> dirtyChunks;

        auto loadChunk = [&](int ccx, int ccy) -> TileChunk16Data& {
            const std::string key = "Chunk." + std::to_string(ccx) + "." + std::to_string(ccy);
            auto it = dirtyChunks.find(key);
            if (it != dirtyChunks.end()) return it->second;
            TileChunk16Data ch{};
            ch.cx = ccx; ch.cy = ccy;
            const std::string raw = schemaDoc_.GetPropertyValue(targetId, "TilemapLayer", key);
            if (!raw.empty()) (void)ParseTilemapChunkValue(raw, ch);
            else if (!denseGrid.empty()) {
                for (int ly = 0; ly < 16; ++ly) {
                    const int gy = ccy * 16 + ly;
                    if (gy < 0 || gy >= info.height) continue;
                    for (int lx = 0; lx < 16; ++lx) {
                        const int gx = ccx * 16 + lx;
                        if (gx < 0 || gx >= info.width) continue;
                        ch.tileIds[static_cast<std::size_t>(ly * 16 + lx)] = denseGrid[static_cast<std::size_t>(gy * info.width + gx)];
                    }
                }
            }
            return dirtyChunks.emplace(key, std::move(ch)).first->second;
        };
        auto readCell = [&](int gx, int gy, std::uint32_t& outF) -> int {
            const std::string key = "Chunk." + std::to_string(FloorDiv16(gx)) + "." + std::to_string(FloorDiv16(gy));
            if (auto it = dirtyChunks.find(key); it != dirtyChunks.end()) {
                const std::size_t ci = static_cast<std::size_t>(FloorMod16(gy) * 16 + FloorMod16(gx));
                outF = it->second.flags[ci];
                return it->second.tileIds[ci];
            }
            int tid = 0;
            ReadTilemapLayerCellAndFlags(schemaDoc_, targetId, 0, info.width, info.height, gx, gy, tid, outF);
            return tid;
        };

        bool changed = false;
        int minModX = tx, maxModX = tx, minModY = ty, maxModY = ty;
        auto writeCell = [&](int gx, int gy, int tid, std::uint32_t flg) {
            TileChunk16Data& ch = loadChunk(FloorDiv16(gx), FloorDiv16(gy));
            const std::size_t ci = static_cast<std::size_t>(FloorMod16(gy) * 16 + FloorMod16(gx));
            if (ch.tileIds[ci] != tid || ch.flags[ci] != flg) {
                ch.tileIds[ci] = tid;
                ch.flags[ci] = flg;
                changed = true;
            }
            if (!denseGrid.empty() && gx >= 0 && gx < info.width && gy >= 0 && gy < info.height) {
                denseGrid[static_cast<std::size_t>(gy * info.width + gx)] = tid;
            }
            minModX = std::min(minModX, gx); maxModX = std::max(maxModX, gx);
            minModY = std::min(minModY, gy); maxModY = std::max(maxModY, gy);
        };

        const bool treatAsManual = (info.layerMode == 0 || info.layerMode == 1);
        const bool isNavLayer = (info.layerKind == 1 || info.layerKind == 2 || info.layerKind == 3 || info.layerKind == 5 || info.layerMode == 2);
        const int effNavShape = isNavLayer ? std::clamp(tilemapNavShape_, 0, 4) : 0;
        const auto flagsFor = [&](int activeTile) {
            const bool inverse = isNavLayer && (tilemapNavInvert_ || (treatAsManual && activeTile == 2 && effNavShape != 0));
            return TileCellFlagBits::PackWithNav(
                tilemapPlaceFlipH_, tilemapPlaceFlipV_, static_cast<std::uint8_t>(tilemapPlaceRot90_ & 3),
                tilemapPlaceElevation_, tilemapActiveSourceId_, effNavShape, inverse);
        };
        const std::uint32_t activeFlags = flagsFor(tilemapActiveTileId_);

        if (mode == 3) {
            // Bounded Flood Fill (capped at 4096 cells so sparse unbounded maps cannot hang)
            std::uint32_t tf = 0u;
            const int targetVal = readCell(tx, ty, tf);
            const int fillVal = std::max(1, tilemapActiveTileId_);
            if (targetVal != fillVal) {
                std::vector<std::pair<int, int>> queue;
                std::set<std::pair<int, int>> visitedSet;
                queue.emplace_back(tx, ty);
                visitedSet.emplace(tx, ty);
                writeCell(tx, ty, fillVal, activeFlags);
                std::size_t qHead = 0u;
                while (qHead < queue.size() && queue.size() < 4096u) {
                    const auto [cx, cy] = queue[qHead++];
                    static constexpr int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (const auto& d : kDirs) {
                        const int nx = cx + d[0];
                        const int ny = cy + d[1];
                        if (nx < std::min(0, tx - 64) || nx >= std::max(info.width, tx + 64) ||
                            ny < std::min(0, ty - 64) || ny >= std::max(info.height, ty + 64)) {
                            continue;
                        }
                        if (visitedSet.count({nx, ny})) continue;
                        std::uint32_t nf = 0u;
                        if (readCell(nx, ny, nf) == targetVal) {
                            visitedSet.emplace(nx, ny);
                            writeCell(nx, ny, fillVal, activeFlags);
                            queue.emplace_back(nx, ny);
                        }
                    }
                }
            }
        } else if (mode == 1) {
            const int sCols = std::max(1, tilemapStampCols_);
            const int sRows = std::max(1, tilemapStampRows_);
            auto masks = info.layerKind == 3 ? ReadTerrainNavMasks(schemaDoc_, targetId) : TerrainNavMasks{};
            bool removedMask = false;
            for (std::size_t n = 0; n < sampleCount; ++n) {
                const auto& sample = samples[n];
                for (int ry = 0; ry < sRows; ++ry) {
                    for (int rx = 0; rx < sCols; ++rx) {
                        const int x = sample.tx + rx, y = sample.ty + ry;
                        writeCell(x, y, 0, 0u);
                        removedMask = masks.erase({x, y}) != 0u || removedMask;
                        const std::string npKey = NavPolyPropKey(x, y);
                        if (!schemaDoc_.GetPropertyValue(targetId, "TilemapLayer", npKey).empty()) {
                            (void)RecordTilemapStrokeProp(
                                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                                deltas, targetId, "TilemapLayer", npKey, "");
                            changed = true;
                        }
                    }
                }
            }
            if (removedMask) {
                (void)RecordTilemapStrokeProp(
                    schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                    deltas, targetId, "TilemapLayer", "NavigationMasks", FormatTerrainNavMasks(masks));
                changed = true;
            }
        } else if (mode == 9) {
            // Elevation Tier Brush (+1 or -1 if Shift)
            for (std::size_t n = 0; n < sampleCount; ++n) {
                const auto& sample = samples[n];
                std::uint32_t oldF = 0u;
                const int curId = readCell(sample.tx, sample.ty, oldF);
                if (curId <= 0) continue;
                const int curE = TileCellFlagBits::Elevation(oldF);
                const int nextE = std::clamp(curE + (tilemapPlaceElevation_ < 0 ? -1 : 1), -32, 32);
                const std::uint32_t nf = TileCellFlagBits::PackWithNav(
                    TileCellFlagBits::FlipH(oldF), TileCellFlagBits::FlipV(oldF),
                    TileCellFlagBits::Rot90(oldF), nextE, TileCellFlagBits::SourceId(oldF),
                    TileCellFlagBits::NavShape(oldF), TileCellFlagBits::NavInvert(oldF));
                writeCell(sample.tx, sample.ty, curId, nf);
            }
        } else {
            // Brush (0) or Terrain Brush (6)
            int paintTile = std::max(1, tilemapActiveTileId_);
            TileSetDocument tsDoc{};
            std::filesystem::path tsAbs;
            std::string tsRel;
            if (mode == 6 && ResolveActiveTileSetDocument(tsDoc, tsAbs, tsRel)) {
                if (const auto* tset = tsDoc.FindTerrainSet(info.terrainSetId > 0 ? info.terrainSetId : tilemapActiveTerrainSetId_)) {
                    if (const auto* te = tset->FindTerrain(tilemapActiveTerrainId_)) {
                        if (te->baseTileId > 0) paintTile = te->baseTileId;
                    }
                }
            }
            const int sCols = (mode == 6) ? 1 : std::max(1, tilemapStampCols_);
            const int sRows = (mode == 6) ? 1 : std::max(1, tilemapStampRows_);
            std::vector<int> stampIds;
            if (mode != 6) {
                (void)DecodeTilemapCells(tilemapStampCsv_, sCols * sRows, stampIds);
            }
            for (std::size_t n = 0; n < sampleCount; ++n) {
                const auto& sample = samples[n];
                const int fallbackTile = sample.tileId > 0 ? sample.tileId : paintTile;
                const auto sampleFlags = sample.tileId > 0 ? flagsFor(sample.tileId) : activeFlags;
                for (int ry = 0; ry < sRows; ++ry) {
                    for (int rx = 0; rx < sCols; ++rx) {
                        const std::size_t sIdx = static_cast<std::size_t>(ry * sCols + rx);
                        int tid = (mode != 6 && sIdx < stampIds.size() && stampIds[sIdx] > 0) ? stampIds[sIdx] : fallbackTile;
                        if (isNavLayer && treatAsManual && tid == 2) {
                            tid = (effNavShape != 0) ? 1 : 0;
                        }
                        writeCell(sample.tx + rx, (sRows == 1) ? sample.ty : (sample.ty - ry),
                            tid, tid > 0 ? sampleFlags : 0u);
                    }
                }
            }
        }

        if (!changed) {
            if (recordUndo) tilemapStrokeDeltas_.clear();
            return false;
        }
        bool convertedToManual = false;
        if (info.layerMode == 1) {
            convertedToManual = RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, targetId, "TilemapLayer", "LayerMode", "Manual");
        }
        for (const auto& [ck, ch] : dirtyChunks) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, targetId, "TilemapLayer", ck, FormatTilemapChunkValue(ch));
        }
        if (!denseGrid.empty()) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, targetId, "TilemapLayer", "Cells", EncodeTilemapRle64(denseGrid));
        }

        if (info.autoTile || mode == 6 || mode == 9) {
            TileSetDocument tsDoc{};
            std::filesystem::path tsAbs;
            std::string tsRel;
            if (ResolveActiveTileSetDocument(tsDoc, tsAbs, tsRel)) {
                RecomputeTerrainInRectDoc(
                    schemaDoc_, targetId, 0, info.width, info.height,
                    minModX - 1, minModY - 1, maxModX + 1, maxModY + 1,
                    info.terrainSetId > 0 ? info.terrainSetId : tilemapActiveTerrainSetId_,
                    tilemapActiveTerrainId_, &tsDoc,
                    [&](std::string_view c, std::string_view k, std::string_view v) {
                        (void)RecordTilemapStrokeProp(
                            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                            deltas, targetId, c, k, v);
                    });
            } else if (info.autoTile && !denseGrid.empty()) {
                RecomputeTilemapAutoTilesRect(denseGrid, info.width, info.height, minModX - 1, minModY - 1, maxModX + 1, maxModY + 1, 1);
                (void)RecordTilemapStrokeProp(
                    schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                    deltas, targetId, "TilemapLayer", "Cells", EncodeTilemapRle64(denseGrid));
            }
        }

        if (std::find(tilemapStrokeDerivedTargets_.begin(), tilemapStrokeDerivedTargets_.end(), targetId) ==
            tilemapStrokeDerivedTargets_.end()) {
            tilemapStrokeDerivedTargets_.push_back(targetId);
        }
        if (recordUndo) {
            CommitTilemapChunkStroke(mode == 1 ? "Erase Tilemap Cell" : (mode == 3 ? "Flood Fill Tilemap" : "Paint Tilemap Cell"));
        } else if (convertedToManual) {
            SyncInspectorToUi();
        }
        lastSoftwareSceneHash_ = 0u;
        RenderSceneViewportAndPublishTexture();
        return true;
    }

    // Legacy Tilemap2D stores one dense grid. Decode/encode it once per input event.
    std::vector<int> grid = ReadTilemapLayerCells(schemaDoc_, targetId, effLayer, info.width * info.height);
    if (recordUndo) BeginTilemapChunkStroke();
    bool changed = false;
    int minModX = info.width, maxModX = -1, minModY = info.height, maxModY = -1;
    const auto writeLegacy = [&](int x, int y, int tid, bool forceAutotile = false) {
        if (x < 0 || x >= info.width || y < 0 || y >= info.height) return false;
        int& cell = grid[static_cast<std::size_t>(y * info.width + x)];
        if (cell == tid && !forceAutotile) return false;
        cell = tid;
        changed = true;
        minModX = std::min(minModX, x); maxModX = std::max(maxModX, x);
        minModY = std::min(minModY, y); maxModY = std::max(maxModY, y);
        return true;
    };
    const int sCols = std::max(1, tilemapStampCols_);
    const int sRows = std::max(1, tilemapStampRows_);
    std::vector<int> stampIds;
    if (mode != 1 && mode != 3) {
        (void)DecodeTilemapCells(tilemapStampCsv_, sCols * sRows, stampIds);
    }
    for (std::size_t n = 0; n < sampleCount; ++n) {
        const auto& sample = samples[n];
        const int x = sample.tx, y = sample.ty;
        if (x < 0 || x >= info.width || y < 0 || y >= info.height) continue;
        if (mode == 3) {
            const int targetVal = grid[static_cast<std::size_t>(y * info.width + x)];
            const int fillVal = std::max(1, tilemapActiveTileId_);
            if (!writeLegacy(x, y, fillVal)) continue;
            std::vector<std::pair<int, int>> queue{{x, y}};
            std::size_t qHead = 0u;
            while (qHead < queue.size()) {
                const auto [cx, cy] = queue[qHead++];
                static constexpr int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& d : kDirs) {
                    const int nx = cx + d[0], ny = cy + d[1];
                    if (nx >= 0 && nx < info.width && ny >= 0 && ny < info.height &&
                        grid[static_cast<std::size_t>(ny * info.width + nx)] == targetVal &&
                        writeLegacy(nx, ny, fillVal)) {
                        queue.emplace_back(nx, ny);
                    }
                }
            }
        } else if (mode == 1) {
            for (int ry = 0; ry < sRows; ++ry) {
                for (int rx = 0; rx < sCols; ++rx) {
                    (void)writeLegacy(x + rx, y + ry, 0);
                }
            }
        } else {
            const int fallbackTile = std::max(1, sample.tileId > 0 ? sample.tileId : tilemapActiveTileId_);
            for (int ry = 0; ry < sRows; ++ry) {
                for (int rx = 0; rx < sCols; ++rx) {
                    const std::size_t si = static_cast<std::size_t>(ry * sCols + rx);
                    const int tid = (si < stampIds.size() && stampIds[si] > 0) ? stampIds[si] : fallbackTile;
                    const int ey = (sRows == 1) ? y : std::clamp(y - ry, 0, info.height - 1);
                    (void)writeLegacy(x + rx, ey, tid, info.autoTile);
                }
            }
        }
    }
    if (!changed) {
        if (recordUndo) tilemapStrokeDeltas_.clear();
        return false;
    }
    if (info.autoTile) {
        RecomputeTilemapAutoTilesRect(
            grid, info.width, info.height,
            minModX - 1, minModY - 1, maxModX + 1, maxModY + 1, 1);
    }

    const std::string encoded = EncodeTilemapRle64(grid);
    const std::string propName = (effLayer <= 0) ? "Cells" : ("Layer" + std::to_string(effLayer) + "Cells");
    (void)RecordTilemapStrokeProp(
        schemaDoc_, nullptr, ActiveRuntimeBridge().IsRunning(),
        &tilemapStrokeDeltas_, targetId, compName, propName, encoded);
    if (effLayer <= 0 && !schemaDoc_.GetPropertyValue(targetId, "Tilemap2D", "cells").empty()) {
        std::string csv;
        for (std::size_t i = 0u; i < grid.size(); ++i) {
            if (i > 0u) csv.push_back(',');
            csv += std::to_string(grid[i]);
        }
        (void)RecordTilemapStrokeProp(
            schemaDoc_, nullptr, ActiveRuntimeBridge().IsRunning(),
            &tilemapStrokeDeltas_, targetId, "Tilemap2D", "cells", csv);
    }

    if (recordUndo) {
        CommitTilemapChunkStroke(mode == 1 ? "Erase Tilemap Cell" : (mode == 3 ? "Flood Fill Tilemap" : "Paint Tilemap Cell"));
    }
    SyncTilemapCellsToExternalBridge(
        externalRuntimeBridge_.get(),
        ActiveRuntimeBridge().IsRunning(),
        targetId, effLayer, compName, propName, encoded,
        info, grid, minModX, minModY, maxModX, maxModY);
    lastSoftwareSceneHash_ = 0u;
    RenderSceneViewportAndPublishTexture();
    return true;
}

std::uint64_t StudioWorkbenchSession::PickViewportEntityAtNorm(float normX, float normY) {
    const int px = static_cast<int>(std::clamp(normX, 0.0f, 0.999f) * static_cast<float>(sceneViewportW_));
    const int py = static_cast<int>(std::clamp(normY, 0.0f, 0.999f) * static_cast<float>(sceneViewportH_));
    const auto picked = ActiveViewportBridge().PickEntitiesInRect(px, py, px, py);
    for (const auto id : picked) {
        const auto* tn = schemaDoc_.FindTreeNode(id);
        if (!tn || !tn->locked) return id;
    }
    if (!HasExternalRuntimeConnected() && cameraOrtho2D_) {
        float wx = 0.0f, wy = 0.0f;
        if (ViewportNormToWorld2D(normX, normY, wx, wy)) {
            std::vector<bridge::SchemaTreeNode> nodes;
            schemaDoc_.EnumerateTreeNodes(nodes);
            std::uint64_t tilemapHit = 0u;
            for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {
                if (!IsNodeHierarchyActive(schemaDoc_, it->nodeId) || IsNodeOrAncestorLocked(schemaDoc_, it->nodeId)) continue;
                float wxNode = 0.0f, wyNode = 0.0f, wzNode = 0.0f;
                if (!ComputeNodeWorldPos(schemaDoc_, it->nodeId, wxNode, wyNode, wzNode)) continue;
                const auto hasCard = [&](std::string_view cid) {
                    return std::find(it->attachedCardIds.begin(), it->attachedCardIds.end(), cid) != it->attachedCardIds.end();
                };
                if (hasCard("Sprite2D") || hasCard("SpriteRenderer2D")) {
                    const std::string cid = hasCard("Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                    float sw = 1.0f, sh = 1.0f;
                    const std::string sz = schemaDoc_.GetPropertyValue(it->nodeId, cid, "Size");
                    if (!sz.empty()) {
                        const auto cm = sz.find(',');
                        if (cm != std::string::npos) {
                            sw = std::max(0.2f, std::strtof(sz.substr(0u, cm).c_str(), nullptr));
                            sh = std::max(0.2f, std::strtof(sz.substr(cm + 1u).c_str(), nullptr));
                        }
                    }
                    if (std::fabs(wx - wxNode) <= sw * 0.5f && std::fabs(wy - wyNode) <= sh * 0.5f) {
                        return it->nodeId;
                    }
                } else if ((hasCard("TilemapLayer") || hasCard("Tilemap2D")) && tilemapHit == 0u) {
                    const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, it->nodeId);
                    float scX = 1.0f, scY = 1.0f;
                    ReadNodeWorldScaleXY(schemaDoc_, it->nodeId, scX, scY);
                    if (wx >= wxNode && wx <= wxNode + static_cast<float>(tm.width) * tm.tileSize * scX &&
                        wy >= wyNode && wy <= wyNode + static_cast<float>(tm.height) * tm.tileSize * scY) {
                        tilemapHit = it->nodeId;
                    }
                } else if (!hasCard("TilemapGrid") && std::hypot(wx - wxNode, wy - wyNode) <= 0.65f) {
                    return it->nodeId;
                }
            }
            if (tilemapHit != 0u) return tilemapHit;
        }
    }
    return 0u;
}

#include "MotionVectorTransformViewport.inl"

void StudioWorkbenchSession::HandleMotionViewportPointerDown(float normX, float normY, int button, int modifiers) {
    if (motionInteractivePreview_) { if (button == 0) RouteMotionInteractivePointer(normX, normY, 1); return; }
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;
    if (!motionEditor_.IsLoaded()) {
        UpdateMouseCursor();
        return;
    }
    if (button == 1 || button == 2 ||
        (button == 0 && (motionToolId_ == "pan" || ((modifiers & 4) != 0 && !IsMotionPointEditMode())))) {
        motionStagePanning_ = true;
        motionPanButton_ = button;
        UpdateMouseCursor();
        return;
    }
    if (button != 0) {
        UpdateMouseCursor();
        return;
    }
    float artX = 0.0f, artY = 0.0f;
    if (MotionViewportNormToArtboard(normX, normY, artX, artY)) {
        if (IsMotionPointEditMode()) {
            BeginMotionPointPointer(artX, artY, modifiers);
            RefreshMotionPointCursor(artX, artY);
            UpdateMouseCursor();
            return;
        }
        if (IsMotionPenMode()) {
            float width = 0.0f, height = 0.0f;
            if (motionEditor_.GetArtboardSize(width, height) &&
                artX >= 0.0f && artY >= 0.0f && artX <= width && artY <= height) {
                const float units = MotionPenUnitsPerPixel();
                const auto press = motionPenDraft_.Down(artX, artY, 9.0f * units, 2.5f * units);
                if (press == MotionPenDraft::Press::Close) (void)CommitMotionPenDraft(true);
                else if (press == MotionPenDraft::Press::Place) (void)RenderMotionViewportAndPublishTexture();
            }
            UpdateMouseCursor();
            return;
        }
        // Anim2D Direct Canvas Manipulation: Mount move / corner resize / top knob rotate & VisualTrack frame drag
        if (motionEditor_.IsAnim2d()) {
            if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && motionEditor_.ActiveClipIndex() < a2->clips.size()) {
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                const auto& clip = a2->clips[ci];
                const float span = ComputeAnim2dStageSpanPx(a2, ci);
                const float ppu = std::max(1.0f, a2->pixelsPerUnit);
                const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
                const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
                const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, span, span, motionStageZoom_, motionStagePanX_, motionStagePanY_);
                const float clickWorldX = (artX - span * 0.5f) / ppu;
                const float clickWorldY = (span * 0.5f - artY) / ppu;
                const float hitTolWorld = std::max(0.08f, 10.0f / (ppu * std::max(0.1f, fit.scale)));
                const float tNow = motionEditor_.CurrentTime();
                const bool selectOnlyTool = (motionToolId_ == "select");
                const bool rotateTool = (motionToolId_ == "rotate");
                const bool scaleTool = (motionToolId_ == "scale");

                const bool showColliders = motionShowHitboxes_ || draw2DColliderGizmos_ || drawColliderGizmos_;
                const auto* poseNow = motionEditor_.GetAnim2DEvaluatedPose();

                if (showColliders && !selectOnlyTool &&
                    anim2dSelectedFocusKind_ == "mount" &&
                    anim2dSelectedMountIdx_ >= 0 &&
                    static_cast<std::size_t>(anim2dSelectedMountIdx_) < clip.mounts.size()) {
                    const auto& sm = clip.mounts[static_cast<std::size_t>(anim2dSelectedMountIdx_)];
                    if (sm.visible && !sm.locked && sm.kind != aero_engine::anim2d::Anim2DMountKind::AnchorPoint) {
                        const StageResolvedMount2D rm = ResolveAnim2dMountForStage(poseNow, clip, sm, tNow, anim2dPreviewFlipX_);
                        const float effRot = (sm.shape == aero_engine::anim2d::Anim2DColliderShape::Aabb) ? 0.0f : rm.rotDeg;
                        const float rad = effRot * (3.14159265f / 180.0f);
                        const float cs = std::cos(rad), sn = std::sin(rad);
                        const float knobDist = rm.halfH + 20.0f / (ppu * std::max(0.1f, fit.scale));
                        const float kx = rm.x - sn * knobDist;
                        const float ky = rm.y + cs * knobDist;
                        if (sm.shape != aero_engine::anim2d::Anim2DColliderShape::Aabb &&
                            std::hypot(clickWorldX - kx, clickWorldY - ky) <= hitTolWorld * 1.4f) {
                            motionEditor_.BeginAnim2dLiveDrag();
                            anim2dCanvasDragMode_ = 3;
                            anim2dCanvasDragIndex_ = anim2dSelectedMountIdx_;
                            anim2dDragStartWorldX_ = rm.x;
                            anim2dDragStartWorldY_ = rm.y;
                            anim2dDragStartRotDeg_ = rm.rotDeg;
                            UpdateMouseCursor();
                            return;
                        }
                        const float dx = clickWorldX - rm.x;
                        const float dy = clickWorldY - rm.y;
                        const float lx = dx * cs + dy * sn;
                        const float ly = -dx * sn + dy * cs;
                        if (std::fabs(std::fabs(lx) - rm.halfW) <= hitTolWorld * 1.2f &&
                            std::fabs(std::fabs(ly) - rm.halfH) <= hitTolWorld * 1.2f) {
                            motionEditor_.BeginAnim2dLiveDrag();
                            anim2dCanvasDragMode_ = 2;
                            anim2dCanvasDragIndex_ = anim2dSelectedMountIdx_;
                            anim2dDragStartWorldX_ = rm.x;
                            anim2dDragStartWorldY_ = rm.y;
                            anim2dDragStartHalfW_ = rm.halfW;
                            anim2dDragStartHalfH_ = rm.halfH;
                            anim2dDragStartRotDeg_ = effRot;
                            UpdateMouseCursor();
                            return;
                        }
                    }
                }

                if (showColliders)
                for (std::int32_t mi = static_cast<std::int32_t>(clip.mounts.size()) - 1; mi >= 0; --mi) {
                    const auto& m = clip.mounts[static_cast<std::size_t>(mi)];
                    if (!m.visible) continue;
                    if (tNow + 1e-5f < m.startTimeSec) continue;
                    if (m.endTimeSec >= 0.0f && tNow > m.endTimeSec + 1e-5f) continue;
                    const StageResolvedMount2D rm = ResolveAnim2dMountForStage(poseNow, clip, m, tNow, anim2dPreviewFlipX_);
                    if (!rm.visible) continue;
                    bool hit = false;
                    if (m.kind == aero_engine::anim2d::Anim2DMountKind::AnchorPoint) {
                        hit = (std::hypot(clickWorldX - rm.x, clickWorldY - rm.y) <= hitTolWorld * 1.6f);
                    } else {
                        const float effRot = (m.shape == aero_engine::anim2d::Anim2DColliderShape::Aabb) ? 0.0f : rm.rotDeg;
                        const float rad = effRot * (3.14159265f / 180.0f);
                        const float cs = std::cos(rad), sn = std::sin(rad);
                        const float dx = clickWorldX - rm.x;
                        const float dy = clickWorldY - rm.y;
                        const float lx = dx * cs + dy * sn;
                        const float ly = -dx * sn + dy * cs;
                        hit = (std::fabs(lx) <= rm.halfW + hitTolWorld * 0.5f && std::fabs(ly) <= rm.halfH + hitTolWorld * 0.5f);
                    }
                    if (hit) {
                        anim2dSelectedFocusKind_ = "mount";
                        anim2dSelectedMountIdx_ = mi;
                        if (!m.locked && !selectOnlyTool) {
                            motionEditor_.BeginAnim2dLiveDrag();
                            if (rotateTool && m.shape != aero_engine::anim2d::Anim2DColliderShape::Aabb) {
                                anim2dCanvasDragMode_ = 3;
                                anim2dCanvasDragIndex_ = mi;
                                anim2dDragStartWorldX_ = rm.x;
                                anim2dDragStartWorldY_ = rm.y;
                                anim2dDragStartRotDeg_ = rm.rotDeg;
                            } else if (scaleTool && m.kind != aero_engine::anim2d::Anim2DMountKind::AnchorPoint) {
                                anim2dCanvasDragMode_ = 2;
                                anim2dCanvasDragIndex_ = mi;
                                anim2dDragStartWorldX_ = rm.x;
                                anim2dDragStartWorldY_ = rm.y;
                                anim2dDragStartHalfW_ = rm.halfW;
                                anim2dDragStartHalfH_ = rm.halfH;
                                anim2dDragStartRotDeg_ = (m.shape == aero_engine::anim2d::Anim2DColliderShape::Aabb) ? 0.0f : rm.rotDeg;
                            } else {
                                anim2dCanvasDragMode_ = 1;
                                anim2dCanvasDragIndex_ = mi;
                                anim2dDragStartWorldX_ = clickWorldX;
                                anim2dDragStartWorldY_ = clickWorldY;
                                anim2dDragStartValX_ = rm.x;
                                anim2dDragStartValY_ = rm.y;
                            }
                        }
                        SyncMotionContextInspectorToUi();
                        (void)RenderMotionViewportAndPublishTexture();
                        UpdateMouseCursor();
                        return;
                    }
                }

                // Hit-test selected visual track gizmo handles (Pivot=7, Top Rotation Knob=6, Corner Scale=5)
                auto resolveVisualWorldBox = [&](const aero_engine::anim2d::Anim2DEvaluatedVisual& vis,
                    float& outWorldW, float& outWorldH, float& outBasePivX, float& outBasePivY,
                    float& outPivWX, float& outPivWY, float& outBoxCX, float& outBoxCY,
                    float& outHwW, float& outHhW, float& outEffRotDeg, float& outCsW, float& outSnW) {
                    outWorldW = vis.worldWidth;
                    outWorldH = vis.worldHeight;
                    outBasePivX = vis.pivotX;
                    outBasePivY = vis.pivotY;
                    std::string drawTexPath(vis.baseColorPath);
                    if (drawTexPath.empty() && !a2->slots.empty()) drawTexPath = a2->slots[0].baseColorPath;
                    if (!drawTexPath.empty()) {
                        if (const auto* tex = LoadCachedViewportTexture(drawTexPath); tex && tex->img.Valid()) {
                            float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                            float spX = 0.5f, spY = 0.5f;
                            bool hasSp = false;
                            if (!vis.sliceName.empty()) {
                                for (const auto& sl : tex->imp.slices) {
                                    if (sl.name == vis.sliceName) {
                                        u0 = sl.u0; v0 = sl.v0; u1 = sl.u1; v1 = sl.v1;
                                        if (std::fabs(sl.pivotX - 0.5f) > 1e-4f || std::fabs(sl.pivotY - 0.5f) > 1e-4f) {
                                            spX = sl.pivotX; spY = sl.pivotY; hasSp = true;
                                        }
                                        break;
                                    }
                                }
                            }
                            const float texPpu = (tex->imp.pixelsPerUnit > 0.5f) ? tex->imp.pixelsPerUnit : ppu;
                            if (outWorldW <= 1e-4f) outWorldW = std::max(8.0f, std::fabs(u1 - u0) * static_cast<float>(tex->img.width)) / std::max(1.0f, texPpu);
                            if (outWorldH <= 1e-4f) outWorldH = std::max(8.0f, std::fabs(v1 - v0) * static_cast<float>(tex->img.height)) / std::max(1.0f, texPpu);
                            if (hasSp && std::fabs(outBasePivX - 0.5f) < 1e-4f && std::fabs(outBasePivY - 0.5f) < 1e-4f) {
                                outBasePivX = spX; outBasePivY = spY;
                            }
                        }
                    }
                    if (outWorldW <= 1e-4f) outWorldW = 1.0f;
                    if (outWorldH <= 1e-4f) outWorldH = 1.0f;
                    const float effPivX = anim2dPreviewFlipX_ ? (1.0f - outBasePivX) : outBasePivX;
                    outPivWX = anim2dPreviewFlipX_ ? -vis.localX : vis.localX;
                    outPivWY = vis.localY;
                    outEffRotDeg = anim2dPreviewFlipX_ ? -vis.rotationDeg : vis.rotationDeg;
                    const float radW = outEffRotDeg * (3.14159265f / 180.0f);
                    outCsW = std::cos(radW);
                    outSnW = std::sin(radW);
                    outHwW = 0.5f * outWorldW * std::max(0.05f, std::fabs(vis.scaleX));
                    outHhW = 0.5f * outWorldH * std::max(0.05f, std::fabs(vis.scaleY));
                    const float oxW = (0.5f - effPivX) * (2.0f * outHwW);
                    const float oyW = (0.5f - outBasePivY) * (2.0f * outHhW);
                    outBoxCX = outPivWX + (oxW * outCsW - oyW * outSnW);
                    outBoxCY = outPivWY + (oxW * outSnW + oyW * outCsW);
                };

                if (poseNow && !selectOnlyTool &&
                    anim2dSelectedFocusKind_ == "visual_track" &&
                    anim2dSelectedVisualTrackIdx_ >= 0 &&
                    static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size()) {
                    const auto vtIdx = static_cast<std::uint32_t>(anim2dSelectedVisualTrackIdx_);
                    const auto& selVt = clip.visualTracks[vtIdx];
                    if (selVt.visible && !selVt.locked && !selVt.frames.empty()) {
                        const std::uint32_t fi = motionEditor_.Anim2dFrameIndexAtTime(ci, tNow, vtIdx);
                        if (fi < selVt.frames.size()) {
                            for (const auto& vis : poseNow->visuals) {
                                if (vis.isEquip || vis.name != selVt.name) continue;
                                float wW = 1.0f, wH = 1.0f, bpX = 0.5f, bpY = 0.5f;
                                float pivWX = 0.0f, pivWY = 0.0f, boxCX = 0.0f, boxCY = 0.0f;
                                float hwW = 0.5f, hhW = 0.5f, effRot = 0.0f, csW = 1.0f, snW = 0.0f;
                                resolveVisualWorldBox(vis, wW, wH, bpX, bpY, pivWX, pivWY, boxCX, boxCY, hwW, hhW, effRot, csW, snW);
                                const float knobDist = hhW + 22.0f / (ppu * std::max(0.1f, fit.scale));
                                const float vKnobX = boxCX - snW * knobDist;
                                const float vKnobY = boxCY + csW * knobDist;
                                // 1. Top rotation knob -> mode 6
                                if (std::hypot(clickWorldX - vKnobX, clickWorldY - vKnobY) <= hitTolWorld * 1.4f) {
                                    motionEditor_.BeginAnim2dLiveDrag();
                                    anim2dCanvasDragMode_ = 6;
                                    anim2dCanvasDragIndex_ = static_cast<std::int32_t>(fi);
                                    anim2dDragStartWorldX_ = pivWX;
                                    anim2dDragStartWorldY_ = pivWY;
                                    anim2dDragStartRotDeg_ = vis.rotationDeg;
                                    UpdateMouseCursor();
                                    return;
                                }
                                // 2. Pivot crosshair handle -> mode 7
                                if (std::hypot(clickWorldX - pivWX, clickWorldY - pivWY) <= hitTolWorld * 1.15f) {
                                    motionEditor_.BeginAnim2dLiveDrag();
                                    anim2dCanvasDragMode_ = 7;
                                    anim2dCanvasDragIndex_ = static_cast<std::int32_t>(fi);
                                    anim2dDragStartWorldX_ = pivWX;
                                    anim2dDragStartWorldY_ = pivWY;
                                    anim2dDragStartValX_ = selVt.frames[fi].x;
                                    anim2dDragStartValY_ = selVt.frames[fi].y;
                                    anim2dDragStartPivotX_ = bpX;
                                    anim2dDragStartPivotY_ = bpY;
                                    anim2dDragStartRotDeg_ = effRot;
                                    anim2dDragSpriteWorldW_ = 2.0f * hwW;
                                    anim2dDragSpriteWorldH_ = 2.0f * hhW;
                                    anim2dDragSpriteCenterX_ = boxCX;
                                    anim2dDragSpriteCenterY_ = boxCY;
                                    UpdateMouseCursor();
                                    return;
                                }
                                // 3. 4 Corner scale handles -> mode 5
                                const float dx = clickWorldX - boxCX;
                                const float dy = clickWorldY - boxCY;
                                const float locX = dx * csW + dy * snW;
                                const float locY = -dx * snW + dy * csW;
                                if (std::fabs(std::fabs(locX) - hwW) <= hitTolWorld * 1.25f &&
                                    std::fabs(std::fabs(locY) - hhW) <= hitTolWorld * 1.25f) {
                                    motionEditor_.BeginAnim2dLiveDrag();
                                    anim2dCanvasDragMode_ = 5;
                                    anim2dCanvasDragIndex_ = static_cast<std::int32_t>(fi);
                                    anim2dDragStartWorldX_ = boxCX;
                                    anim2dDragStartWorldY_ = boxCY;
                                    anim2dDragStartRotDeg_ = effRot;
                                    anim2dDragStartScaleX_ = (std::fabs(vis.scaleX) > 1e-3f) ? vis.scaleX : 1.0f;
                                    anim2dDragStartScaleY_ = (std::fabs(vis.scaleY) > 1e-3f) ? vis.scaleY : 1.0f;
                                    anim2dDragSpriteWorldW_ = wW;
                                    anim2dDragSpriteWorldH_ = wH;
                                    UpdateMouseCursor();
                                    return;
                                }
                                break;
                            }
                        }
                    }
                }

                // Pick top-most visible visual track whose rendered sprite bounds contain the click
                if (poseNow) {
                    for (std::int32_t vi = static_cast<std::int32_t>(poseNow->visuals.size()) - 1; vi >= 0; --vi) {
                        const auto& vis = poseNow->visuals[static_cast<std::size_t>(vi)];
                        if (vis.isEquip) continue;
                        std::int32_t matchedVtIdx = -1;
                        for (std::size_t ti = 0u; ti < clip.visualTracks.size(); ++ti) {
                            if (clip.visualTracks[ti].name == vis.name) {
                                matchedVtIdx = static_cast<std::int32_t>(ti);
                                break;
                            }
                        }
                        if (matchedVtIdx < 0) continue;
                        const auto& vt = clip.visualTracks[static_cast<std::size_t>(matchedVtIdx)];
                        if (!vt.visible || vt.frames.empty()) continue;
                        float wW = 1.0f, wH = 1.0f, bpX = 0.5f, bpY = 0.5f;
                        float pivWX = 0.0f, pivWY = 0.0f, boxCX = 0.0f, boxCY = 0.0f;
                        float hwW = 0.5f, hhW = 0.5f, effRot = 0.0f, csW = 1.0f, snW = 0.0f;
                        resolveVisualWorldBox(vis, wW, wH, bpX, bpY, pivWX, pivWY, boxCX, boxCY, hwW, hhW, effRot, csW, snW);
                        const float dx = clickWorldX - boxCX;
                        const float dy = clickWorldY - boxCY;
                        const float locX = dx * csW + dy * snW;
                        const float locY = -dx * snW + dy * csW;
                        if (std::fabs(locX) <= hwW + hitTolWorld * 0.4f &&
                            std::fabs(locY) <= hhW + hitTolWorld * 0.4f) {
                            const std::uint32_t fi = motionEditor_.Anim2dFrameIndexAtTime(
                                ci, tNow, static_cast<std::uint32_t>(matchedVtIdx));
                            if (fi < vt.frames.size()) {
                                anim2dSelectedFocusKind_ = "visual_track";
                                anim2dSelectedVisualTrackIdx_ = matchedVtIdx;
                                anim2dSelectedVisualFrameIdx_ = static_cast<std::int32_t>(fi);
                                if (!vt.locked && !selectOnlyTool) {
                                    motionEditor_.BeginAnim2dLiveDrag();
                                    if (rotateTool) {
                                        anim2dCanvasDragMode_ = 6;
                                        anim2dCanvasDragIndex_ = static_cast<std::int32_t>(fi);
                                        anim2dDragStartWorldX_ = pivWX;
                                        anim2dDragStartWorldY_ = pivWY;
                                        anim2dDragStartRotDeg_ = vis.rotationDeg;
                                    } else if (scaleTool) {
                                        anim2dCanvasDragMode_ = 5;
                                        anim2dCanvasDragIndex_ = static_cast<std::int32_t>(fi);
                                        anim2dDragStartWorldX_ = boxCX;
                                        anim2dDragStartWorldY_ = boxCY;
                                        anim2dDragStartRotDeg_ = effRot;
                                        anim2dDragStartScaleX_ = (std::fabs(vis.scaleX) > 1e-3f) ? vis.scaleX : 1.0f;
                                        anim2dDragStartScaleY_ = (std::fabs(vis.scaleY) > 1e-3f) ? vis.scaleY : 1.0f;
                                        anim2dDragSpriteWorldW_ = wW;
                                        anim2dDragSpriteWorldH_ = wH;
                                    } else {
                                        anim2dCanvasDragMode_ = 4;
                                        anim2dCanvasDragIndex_ = static_cast<std::int32_t>(fi);
                                        anim2dDragStartWorldX_ = clickWorldX;
                                        anim2dDragStartWorldY_ = clickWorldY;
                                        anim2dDragStartValX_ = vt.frames[fi].x;
                                        anim2dDragStartValY_ = vt.frames[fi].y;
                                    }
                                }
                                SyncMotionContextInspectorToUi();
                                (void)RenderMotionViewportAndPublishTexture();
                                UpdateMouseCursor();
                                return;
                            }
                        }
                    }
                }
            }
            UpdateMouseCursor();
            return;
        }
        float abW = 500.0f, abH = 500.0f;
        (void)motionEditor_.GetArtboardSize(abW, abH);
        const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
        const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
        const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
        const float handleLenArt = std::max(20.0f, 56.0f / fit.scale);
        const float ikPickRadiusArt = std::max(14.0f, 22.0f / fit.scale);

        if (BeginMotionVectorViewportInteraction(artX,artY)) {
            UpdateMouseCursor();
            return;
        }
        // Priority 1 in rig tools: Live IK Target diamond handle picking/dragging
        const std::uint32_t hitIkIdx = motionEditor_.PickIkTargetAtArtboardPoint(artX, artY, ikPickRadiusArt);
        if (hitIkIdx != MOTION_EDITOR_INVALID_INDEX && !IsMotionNodeLocked(hitIkIdx)) {
            (void)motionEditor_.SelectNode(hitIkIdx);
            inspectorShowingMotionState_ = false;
            if (motionIkModeEnabled_) {
                motionIkDragging_ = true;
                motionIkDragTargetNodeIdx_ = hitIkIdx;
                activeGizmoAxis_ = StudioGizmoAxis::XY;
                hoveredGizmoAxis_ = StudioGizmoAxis::XY;
                (void)motionEditor_.SetIkTargetOverride(hitIkIdx, artX, artY);
                SyncMotionHierarchyToUi();
                SyncInspectorToUi();
                (void)RenderMotionViewportAndPublishTexture();
                UpdateMouseCursor();
                return;
            }
        }

        StudioGizmoAxis hitAxis = StudioGizmoAxis::None;
        if (!gizmoSelectToolOnly_) {
            hitAxis = motionEditor_.HitTestGizmoAtArtboardPoint(artX, artY, gizmoMode_, handleLenArt);
        }
        if (hitAxis == StudioGizmoAxis::None && hitIkIdx != MOTION_EDITOR_INVALID_INDEX) {
            hitAxis = StudioGizmoAxis::XY;
        }
        // Don't leave an invisible origin gizmo active for a selected vector in Design.
        MotionAuthoringController::MotionVectorCanvasBounds vectorBounds{};
        const bool handledByVectorBox = IsMotionVectorTransformMode() &&
            motionEditor_.GetVectorCanvasBounds(motionEditor_.SelectedNodeIndex(),vectorBounds);
        if (!handledByVectorBox && hitAxis != StudioGizmoAxis::None &&
            BeginMotionNodeDrag(motionEditor_.SelectedNodeIndex(),hitAxis,artX,artY)) {
            (void)RenderMotionViewportAndPublishTexture();
            UpdateMouseCursor();
            return;
        }

        const float pickRadiusArt = std::max(14.0f, 22.0f / fit.scale);
        const std::uint32_t prevSelected = motionEditor_.SelectedNodeIndex();
        const std::uint32_t picked = motionEditor_.PickNodeAtArtboardPoint(artX, artY, pickRadiusArt);
        if (picked != MOTION_EDITOR_INVALID_INDEX) {
            const bool selectionChanged =
                (picked != prevSelected) || inspectorShowingMotionState_ || inspectorShowingAsset_;
            (void)motionEditor_.SelectNode(picked);
            inspectorShowingMotionState_ = false;
            if (selectionChanged) {
                SyncMotionHierarchyToUi();
                SyncInspectorToUi();
                RenderMotionViewportAndPublishTexture();
                SyncStatusBarToUi();
            }
        } else if (prevSelected != MOTION_EDITOR_INVALID_INDEX) {
            (void)motionEditor_.SelectNode(MOTION_EDITOR_INVALID_INDEX);
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            RenderMotionViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
    }
    UpdateMouseCursor();
}

void StudioWorkbenchSession::HandleMotionViewportPointerMove(float normX, float normY, int modifiers) {
    if (motionInteractivePreview_) { RouteMotionInteractivePointer(normX, normY, 0); return; }
    const float dNormX = normX - lastPointerNormX_;
    const float dNormY = normY - lastPointerNormY_;
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;
    if (!motionEditor_.IsLoaded()) return;

    const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
    const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
    if (motionStagePanning_) {
        motionStagePanX_ += dNormX * static_cast<float>(vpW);
        motionStagePanY_ += dNormY * static_cast<float>(vpH);
        (void)RenderMotionViewportAndPublishTexture();
        return;
    }

    float artX = 0.0f, artY = 0.0f;
    if (MotionViewportNormToArtboard(normX, normY, artX, artY)) {
        if (IsMotionPointEditMode()) {
            MoveMotionPointPointer(artX, artY);
            RefreshMotionPointCursor(artX, artY);
            UpdateMouseCursor();
            return;
        }
        if (IsMotionPenMode()) {
            if (motionPenDraft_.Move(artX, artY, 3.0f * MotionPenUnitsPerPixel())) {
                (void)RenderMotionViewportAndPublishTexture();
            }
            return;
        }
        if (motionEditor_.IsAnim2d()) {
            if (anim2dCanvasDragMode_ == 0) {
                return; // Prevent ghost .amob gizmo hover fallthrough on .anim2d
            }
            if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && motionEditor_.ActiveClipIndex() < a2->clips.size()) {
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                const auto& clip = a2->clips[ci];
                const float span = ComputeAnim2dStageSpanPx(a2, ci);
                const float ppu = std::max(1.0f, a2->pixelsPerUnit);
                const float curWorldX = (artX - span * 0.5f) / ppu;
                const float curWorldY = (span * 0.5f - artY) / ppu;
                const bool mirrored = motionEditor_.Anim2dIsCurrentDirMirrored(ci) != anim2dPreviewFlipX_;
                const std::int32_t curDirSlot = static_cast<std::int32_t>(motionEditor_.Anim2dCurrentDirSlot(ci));
                const auto* poseNow = motionEditor_.GetAnim2DEvaluatedPose();

                if (anim2dCanvasDragMode_ >= 1 && anim2dCanvasDragMode_ <= 3 &&
                    anim2dCanvasDragIndex_ >= 0 && static_cast<std::size_t>(anim2dCanvasDragIndex_) < clip.mounts.size()) {
                    const auto mIdx = static_cast<std::uint32_t>(anim2dCanvasDragIndex_);
                    auto m = clip.mounts[mIdx];
                    const float flipSign = (mirrored && m.inheritFlipX) ? -1.0f : 1.0f;
                    const StageResolvedMount2D resolvedNow = ResolveAnim2dMountForStage(
                        poseNow, clip, m, motionEditor_.CurrentTime(), anim2dPreviewFlipX_);
                    float nextX = m.x, nextY = m.y, nextHw = m.halfW, nextHh = m.halfH, nextRot = m.rotationDeg;
                    if (anim2dCanvasDragMode_ == 1) {
                        const float dispX = anim2dDragStartValX_ + (curWorldX - anim2dDragStartWorldX_);
                        const float dispY = anim2dDragStartValY_ + (curWorldY - anim2dDragStartWorldY_);
                        if (resolvedNow.hasParentSocket) {
                            // Invert parent socket transform so attached mounts never teleport
                            const float pr = resolvedNow.parentRotDeg * (3.14159265f / 180.0f);
                            const float pc = std::cos(pr), ps = std::sin(pr);
                            const float relX = dispX - resolvedNow.parentX;
                            const float relY = dispY - resolvedNow.parentY;
                            const float psx = (std::fabs(resolvedNow.parentScaleX) > 1e-4f) ? resolvedNow.parentScaleX : 1.0f;
                            const float psy = (std::fabs(resolvedNow.parentScaleY) > 1e-4f) ? resolvedNow.parentScaleY : 1.0f;
                            const float localUnflippedX = (relX * pc + relY * ps) / psx;
                            const float localUnflippedY = (-relX * ps + relY * pc) / psy;
                            nextX = localUnflippedX * flipSign;
                            nextY = localUnflippedY;
                        } else {
                            nextX = dispX * flipSign;
                            nextY = dispY;
                        }
                    } else if (anim2dCanvasDragMode_ == 2) {
                        const float rad = anim2dDragStartRotDeg_ * (3.14159265f / 180.0f);
                        const float cs = std::cos(rad), sn = std::sin(rad);
                        const float dx = curWorldX - anim2dDragStartWorldX_;
                        const float dy = curWorldY - anim2dDragStartWorldY_;
                        nextHw = std::max(0.04f, std::fabs(dx * cs + dy * sn));
                        nextHh = std::max(0.04f, std::fabs(-dx * sn + dy * cs));
                    } else if (anim2dCanvasDragMode_ == 3) {
                        float angDeg = std::atan2(curWorldY - anim2dDragStartWorldY_, curWorldX - anim2dDragStartWorldX_) * (180.0f / 3.14159265f) - 90.0f;
                        if (resolvedNow.hasParentSocket) angDeg -= resolvedNow.parentRotDeg;
                        nextRot = angDeg * flipSign;
                    }
                    if (gizmoSnapEnabled_) {
                        const float posStep = (snapTranslateStep_ > 1e-4f && snapTranslateStep_ <= 1.0f)
                            ? snapTranslateStep_
                            : std::max(0.01f, 1.0f / ppu);
                        const float rotStep = (snapRotateStepDeg_ > 1e-4f) ? snapRotateStepDeg_ : 5.0f;
                        if (anim2dCanvasDragMode_ == 1) {
                            nextX = std::round(nextX / posStep) * posStep;
                            nextY = std::round(nextY / posStep) * posStep;
                        } else if (anim2dCanvasDragMode_ == 2) {
                            nextHw = std::max(0.04f, std::round(nextHw / posStep) * posStep);
                            nextHh = std::max(0.04f, std::round(nextHh / posStep) * posStep);
                        } else if (anim2dCanvasDragMode_ == 3) {
                            nextRot = std::round(nextRot / rotStep) * rotStep;
                        }
                    }
                    const std::string mKey = "Anim2D.CanvasMount." + std::to_string(ci) + "." + std::to_string(mIdx);
                    if (m.byDir) {
                        aero_engine::anim2d::Anim2DMountDirKey dk{};
                        dk.dirIndex = curDirSlot;
                        dk.x = nextX; dk.y = nextY;
                        dk.halfW = nextHw; dk.halfH = nextHh;
                        dk.rotationDeg = nextRot;
                        dk.visible = true;
                        (void)motionEditor_.UpsertMountDirKeyAnim2D(ci, mIdx, dk, mKey);
                    } else {
                        m.x = nextX; m.y = nextY;
                        m.halfW = nextHw; m.halfH = nextHh;
                        m.rotationDeg = nextRot;
                        (void)motionEditor_.PatchMountAnim2D(ci, mIdx, m, mKey);
                    }
                    (void)RenderMotionViewportAndPublishTexture();
                } else if (anim2dCanvasDragMode_ == 4 &&
                           anim2dSelectedVisualTrackIdx_ >= 0 &&
                           static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size()) {
                    const auto vtIdx = static_cast<std::uint32_t>(anim2dSelectedVisualTrackIdx_);
                    const auto& vt = clip.visualTracks[vtIdx];
                    if (anim2dCanvasDragIndex_ >= 0 && static_cast<std::size_t>(anim2dCanvasDragIndex_) < vt.frames.size()) {
                        const auto fi = static_cast<std::uint32_t>(anim2dCanvasDragIndex_);
                        const float flipSign = (mirrored && vt.inheritFlipX) ? -1.0f : 1.0f;
                        float nx = anim2dDragStartValX_ + (curWorldX - anim2dDragStartWorldX_) * flipSign;
                        float ny = anim2dDragStartValY_ + (curWorldY - anim2dDragStartWorldY_);
                        if (gizmoSnapEnabled_) {
                            const float posStep = (snapTranslateStep_ > 1e-4f && snapTranslateStep_ <= 1.0f)
                                ? snapTranslateStep_
                                : std::max(0.01f, 1.0f / ppu);
                            nx = std::round(nx / posStep) * posStep;
                            ny = std::round(ny / posStep) * posStep;
                        }
                        const bool isMultiDir = (clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::Single &&
                                                 clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::FlipX2Way);
                        if (isMultiDir) {
                            aero_engine::anim2d::Anim2DVisualDirOverride ov{};
                            ov.dirIndex = curDirSlot;
                            ov.frameIndex = static_cast<std::int32_t>(fi);
                            ov.hasOffset = true;
                            ov.x = nx;
                            ov.y = ny;
                            (void)motionEditor_.UpsertVisualDirOverrideAnim2D(
                                ci, vtIdx, ov,
                                "Anim2D.CanvasVDir." + std::to_string(ci) + "." + std::to_string(vtIdx) + "." + std::to_string(curDirSlot) + "." + std::to_string(fi));
                        } else {
                            auto vf = vt.frames[fi];
                            vf.x = nx;
                            vf.y = ny;
                            (void)motionEditor_.PatchVisualFrameAnim2D(
                                ci, vtIdx, fi, vf,
                                "Anim2D.CanvasVFrame." + std::to_string(ci) + "." + std::to_string(vtIdx) + "." + std::to_string(fi));
                        }
                        (void)RenderMotionViewportAndPublishTexture();
                    }
                } else if (anim2dCanvasDragMode_ >= 5 && anim2dCanvasDragMode_ <= 7 &&
                           anim2dSelectedVisualTrackIdx_ >= 0 &&
                           static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size()) {
                    const auto vtIdx = static_cast<std::uint32_t>(anim2dSelectedVisualTrackIdx_);
                    const auto& vt = clip.visualTracks[vtIdx];
                    const float tNow = motionEditor_.CurrentTime();
                    const float flipSign = (mirrored && vt.inheritFlipX) ? -1.0f : 1.0f;
                    if (anim2dCanvasDragMode_ == 5) {
                        const float radW = anim2dDragStartRotDeg_ * (3.14159265f / 180.0f);
                        const float csW = std::cos(radW), snW = std::sin(radW);
                        const float dx = curWorldX - anim2dDragStartWorldX_;
                        const float dy = curWorldY - anim2dDragStartWorldY_;
                        const float locX = std::fabs(dx * csW + dy * snW);
                        const float locY = std::fabs(-dx * snW + dy * csW);
                        const float signX = (anim2dDragStartScaleX_ < 0.0f) ? -1.0f : 1.0f;
                        const float signY = (anim2dDragStartScaleY_ < 0.0f) ? -1.0f : 1.0f;
                        float nsx = std::clamp((2.0f * locX) / std::max(0.05f, anim2dDragSpriteWorldW_), 0.05f, 16.0f);
                        float nsy = std::clamp((2.0f * locY) / std::max(0.05f, anim2dDragSpriteWorldH_), 0.05f, 16.0f);
                        if (gizmoSnapEnabled_) {
                            const float step = (snapScaleStep_ > 1e-4f) ? snapScaleStep_ : 0.1f;
                            nsx = std::max(0.05f, std::round(nsx / step) * step);
                            nsy = std::max(0.05f, std::round(nsy / step) * step);
                        }
                        aero_engine::anim2d::Anim2DCurveKey kx{};
                        kx.timeSec = tNow;
                        kx.value = nsx * signX;
                        kx.interp = aero_engine::anim2d::Anim2DKeyframeInterp::Bezier;
                        kx.outTangentX = 0.33f; kx.outTangentY = 0.33f; kx.inTangentX = 0.67f; kx.inTangentY = 0.67f;
                        aero_engine::anim2d::Anim2DCurveKey ky = kx;
                        ky.value = nsy * signY;
                        const std::string mKey = "Anim2D.CanvasVScale." + std::to_string(ci) + "." + std::to_string(vtIdx);
                        (void)motionEditor_.UpsertVisualCurveKeyAnim2D(ci, vtIdx, aero_engine::anim2d::Anim2DCurveChannel::ScaleX, kx, mKey + ".x");
                        (void)motionEditor_.UpsertVisualCurveKeyAnim2D(ci, vtIdx, aero_engine::anim2d::Anim2DCurveChannel::ScaleY, ky, mKey + ".y");
                        (void)RenderMotionViewportAndPublishTexture();
                    } else if (anim2dCanvasDragMode_ == 6) {
                        float angDeg = std::atan2(curWorldY - anim2dDragStartWorldY_, curWorldX - anim2dDragStartWorldX_) * (180.0f / 3.14159265f) - 90.0f;
                        float nextRot = angDeg * (anim2dPreviewFlipX_ ? -1.0f : 1.0f);
                        if (gizmoSnapEnabled_) {
                            const float rotStep = (snapRotateStepDeg_ > 1e-4f) ? snapRotateStepDeg_ : 5.0f;
                            nextRot = std::round(nextRot / rotStep) * rotStep;
                        }
                        bool hasRotCurve = false;
                        for (const auto& ct : vt.curves) {
                            if (ct.channel == aero_engine::anim2d::Anim2DCurveChannel::RotationDeg && !ct.keys.empty()) {
                                hasRotCurve = true;
                                break;
                            }
                        }
                        if (hasRotCurve) {
                            aero_engine::anim2d::Anim2DCurveKey kr{};
                            kr.timeSec = tNow;
                            kr.value = nextRot;
                            kr.interp = aero_engine::anim2d::Anim2DKeyframeInterp::Bezier;
                            kr.outTangentX = 0.33f; kr.outTangentY = 0.33f; kr.inTangentX = 0.67f; kr.inTangentY = 0.67f;
                            (void)motionEditor_.UpsertVisualCurveKeyAnim2D(
                                ci, vtIdx, aero_engine::anim2d::Anim2DCurveChannel::RotationDeg, kr,
                                "Anim2D.CanvasVRotC." + std::to_string(ci) + "." + std::to_string(vtIdx));
                        } else if (anim2dCanvasDragIndex_ >= 0 && static_cast<std::size_t>(anim2dCanvasDragIndex_) < vt.frames.size()) {
                            const auto fi = static_cast<std::uint32_t>(anim2dCanvasDragIndex_);
                            const bool isMultiDir = (clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::Single &&
                                                     clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::FlipX2Way);
                            if (isMultiDir) {
                                aero_engine::anim2d::Anim2DVisualDirOverride ov{};
                                ov.dirIndex = curDirSlot;
                                ov.frameIndex = static_cast<std::int32_t>(fi);
                                ov.hasRot = true;
                                ov.rotationDeg = nextRot;
                                (void)motionEditor_.UpsertVisualDirOverrideAnim2D(
                                    ci, vtIdx, ov,
                                    "Anim2D.CanvasVRotD." + std::to_string(ci) + "." + std::to_string(vtIdx) + "." + std::to_string(curDirSlot) + "." + std::to_string(fi));
                            } else {
                                auto vf = vt.frames[fi];
                                vf.rotationDeg = nextRot;
                                (void)motionEditor_.PatchVisualFrameAnim2D(
                                    ci, vtIdx, fi, vf,
                                    "Anim2D.CanvasVRotF." + std::to_string(ci) + "." + std::to_string(vtIdx) + "." + std::to_string(fi));
                            }
                        }
                        (void)RenderMotionViewportAndPublishTexture();
                    } else if (anim2dCanvasDragMode_ == 7 &&
                               anim2dCanvasDragIndex_ >= 0 &&
                               static_cast<std::size_t>(anim2dCanvasDragIndex_) < vt.frames.size()) {
                        const auto fi = static_cast<std::uint32_t>(anim2dCanvasDragIndex_);
                        const float radW = anim2dDragStartRotDeg_ * (3.14159265f / 180.0f);
                        const float csW = std::cos(radW), snW = std::sin(radW);
                        const float dx = curWorldX - anim2dDragSpriteCenterX_;
                        const float dy = curWorldY - anim2dDragSpriteCenterY_;
                        const float locX = dx * csW + dy * snW;
                        const float locY = -dx * snW + dy * csW;
                        float newEffPivX = std::clamp(0.5f + locX / std::max(1e-4f, anim2dDragSpriteWorldW_), 0.0f, 1.0f);
                        float newBasePivY = std::clamp(0.5f + locY / std::max(1e-4f, anim2dDragSpriteWorldH_), 0.0f, 1.0f);
                        float newBasePivX = anim2dPreviewFlipX_ ? (1.0f - newEffPivX) : newEffPivX;
                        if (gizmoSnapEnabled_) {
                            newBasePivX = std::clamp(std::round(newBasePivX * 20.0f) * 0.05f, 0.0f, 1.0f);
                            newBasePivY = std::clamp(std::round(newBasePivY * 20.0f) * 0.05f, 0.0f, 1.0f);
                        }
                        const float effSnapPivX = anim2dPreviewFlipX_ ? (1.0f - newBasePivX) : newBasePivX;
                        const float newOxW = (0.5f - effSnapPivX) * anim2dDragSpriteWorldW_;
                        const float newOyW = (0.5f - newBasePivY) * anim2dDragSpriteWorldH_;
                        const float newPivWX = anim2dDragSpriteCenterX_ - (newOxW * csW - newOyW * snW);
                        const float newPivWY = anim2dDragSpriteCenterY_ - (newOxW * snW + newOyW * csW);
                        auto vf = vt.frames[fi];
                        vf.pivotX = newBasePivX;
                        vf.pivotY = newBasePivY;
                        vf.x = anim2dDragStartValX_ + (newPivWX - anim2dDragStartWorldX_) * flipSign;
                        vf.y = anim2dDragStartValY_ + (newPivWY - anim2dDragStartWorldY_);
                        (void)motionEditor_.PatchVisualFrameAnim2D(
                            ci, vtIdx, fi, vf,
                            "Anim2D.CanvasVPivot." + std::to_string(ci) + "." + std::to_string(vtIdx) + "." + std::to_string(fi));
                        (void)RenderMotionViewportAndPublishTexture();
                    }
                }
            }
            return;
        }
        float abW = 500.0f, abH = 500.0f;
        (void)motionEditor_.GetArtboardSize(abW, abH);
        const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
        const float handleLenArt = std::max(20.0f, 56.0f / fit.scale);

        if (motionIkDragging_ && motionIkDragTargetNodeIdx_ != MOTION_EDITOR_INVALID_INDEX) {
            (void)motionEditor_.SetIkTargetOverride(motionIkDragTargetNodeIdx_, artX, artY);
            (void)RenderMotionViewportAndPublishTexture();
            return;
        }

        if (motionGizmoDragging_ && motionVectorDrag_.kind != MotionVectorDragKind::None) {
            UpdateMotionVectorViewportDrag(artX,artY,modifiers);
            return;
        }
        if (motionGizmoDragging_ && motionDragNodeIdx_ != MOTION_EDITOR_INVALID_INDEX) {
            float nx = motionDragNodeStartX_;
            float ny = motionDragNodeStartY_;
            float nrot = motionDragNodeStartRot_;
            float nsx = motionDragNodeStartScaleX_;
            float nsy = motionDragNodeStartScaleY_;
            const float dArtX = artX - motionDragStartArtX_;
            const float dArtY = artY - motionDragStartArtY_;

            if (gizmoMode_ == StudioGizmoMode::Translate) {
                const float effDx = (activeGizmoAxis_ == StudioGizmoAxis::Y) ? 0.0f : dArtX;
                const float effDy = (activeGizmoAxis_ == StudioGizmoAxis::X) ? 0.0f : dArtY;
                const float dLocX = motionDragParentInv00_ * effDx + motionDragParentInv01_ * effDy;
                const float dLocY = motionDragParentInv10_ * effDx + motionDragParentInv11_ * effDy;
                nx = motionDragNodeStartX_ + dLocX;
                ny = motionDragNodeStartY_ + dLocY;
                if (gizmoSnapEnabled_ && snapTranslateStep_ > 1e-4f) {
                    nx = std::round(nx / snapTranslateStep_) * snapTranslateStep_;
                    ny = std::round(ny / snapTranslateStep_) * snapTranslateStep_;
                }
            } else if (gizmoMode_ == StudioGizmoMode::Rotate) {
                const float a0 = std::atan2(motionDragStartArtY_ - motionDragPivotArtY_, motionDragStartArtX_ - motionDragPivotArtX_);
                const float a1 = std::atan2(artY - motionDragPivotArtY_, artX - motionDragPivotArtX_);
                nrot = motionDragNodeStartRot_ + WrapAngleDelta(a1 - a0);
                if (gizmoSnapEnabled_ && snapRotateStepDeg_ > 1e-4f) {
                    constexpr float kDegToRad = 3.14159265f / 180.0f;
                    const float stepRad = snapRotateStepDeg_ * kDegToRad;
                    nrot = std::round(nrot / stepRad) * stepRad;
                }
            } else if (gizmoMode_ == StudioGizmoMode::Scale) {
                const float denom = std::max(24.0f, handleLenArt);
                if (activeGizmoAxis_ == StudioGizmoAxis::X) {
                    nsx = std::clamp(motionDragNodeStartScaleX_ * (1.0f + dArtX / denom), 0.05f, 20.0f);
                } else if (activeGizmoAxis_ == StudioGizmoAxis::Y) {
                    nsy = std::clamp(motionDragNodeStartScaleY_ * (1.0f + dArtY / denom), 0.05f, 20.0f);
                } else {
                    const float factor = std::clamp(1.0f + (dArtX + dArtY) / (2.0f * denom), 0.05f, 20.0f);
                    nsx = std::clamp(motionDragNodeStartScaleX_ * factor, 0.05f, 20.0f);
                    nsy = std::clamp(motionDragNodeStartScaleY_ * factor, 0.05f, 20.0f);
                }
                if (gizmoSnapEnabled_ && snapScaleStep_ > 1e-4f) {
                    nsx = std::max(0.05f, std::round(nsx / snapScaleStep_) * snapScaleStep_);
                    nsy = std::max(0.05f, std::round(nsy / snapScaleStep_) * snapScaleStep_);
                }
            }

            (void)motionEditor_.PatchNodeRestTransformLive(
                motionDragNodeIdx_,
                nx, ny, nrot, nsx, nsy,
                motionDragNodeStartOpacity_,
                motionDragNodeStartHidden_);
            RenderMotionViewportAndPublishTexture();
            return;
        }

        const StudioGizmoAxis hov = gizmoSelectToolOnly_
            ? StudioGizmoAxis::None
            : motionEditor_.HitTestGizmoAtArtboardPoint(artX, artY, gizmoMode_, handleLenArt);
        if (hov != hoveredGizmoAxis_) {
            hoveredGizmoAxis_ = hov;
            RenderMotionViewportAndPublishTexture();
        }
    }
}

void StudioWorkbenchSession::HandleMotionViewportPointerUp(float normX, float normY, int button) {
    if (motionInteractivePreview_) { if (button == 0) RouteMotionInteractivePointer(normX, normY, 2); return; }
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;
    if (motionStagePanning_ && (button == motionPanButton_ || motionPanButton_ < 0)) {
        motionStagePanning_ = false;
        motionPanButton_ = -1;
        float artX = 0.0f, artY = 0.0f;
        if (IsMotionPointEditMode() && MotionViewportNormToArtboard(normX, normY, artX, artY))
            RefreshMotionPointCursor(artX, artY);
        UpdateMouseCursor();
        return;
    }
    if (!motionEditor_.IsLoaded() || button != 0) {
        UpdateMouseCursor();
        return;
    }
    if (IsMotionPointEditMode()) {
        float artX = 0.0f, artY = 0.0f;
        if (MotionViewportNormToArtboard(normX, normY, artX, artY)) MoveMotionPointPointer(artX, artY);
        EndMotionPointPointer(false);
        if (MotionViewportNormToArtboard(normX, normY, artX, artY)) RefreshMotionPointCursor(artX, artY);
        UpdateMouseCursor();
        return;
    }
    if (IsMotionPenMode()) {
        float artX = 0.0f, artY = 0.0f;
        if (MotionViewportNormToArtboard(normX, normY, artX, artY) &&
            motionPenDraft_.Up(artX, artY, 3.0f * MotionPenUnitsPerPixel())) {
            (void)RenderMotionViewportAndPublishTexture();
        }
        UpdateMouseCursor();
        return;
    }
    if (anim2dCanvasDragMode_ != 0) {
        const char* dragDesc = "Edit Anim2D Stage";
        switch (anim2dCanvasDragMode_) {
        case 1: dragDesc = "Move Anim2D Mount"; break;
        case 2: dragDesc = "Resize Anim2D Mount"; break;
        case 3: dragDesc = "Rotate Anim2D Mount"; break;
        case 4: dragDesc = "Drag Anim2D Visual Frame"; break;
        case 5: dragDesc = "Scale Anim2D Visual Track"; break;
        case 6: dragDesc = "Rotate Anim2D Visual Frame"; break;
        case 7: dragDesc = "Move Anim2D Visual Pivot"; break;
        default: break;
        }
        anim2dCanvasDragMode_ = 0;
        anim2dCanvasDragIndex_ = -1;
        motionEditor_.EndAnim2dLiveDrag(dragDesc);
        SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        UpdateMouseCursor();
        return;
    }
    if (motionIkDragging_) {
        const std::uint32_t ikTargetIdx = motionIkDragTargetNodeIdx_;
        motionIkDragging_ = false;
        motionIkDragTargetNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
        activeGizmoAxis_ = StudioGizmoAxis::None;
        if (motionEditor_.IsAutoKeyEnabled() && ikTargetIdx != MOTION_EDITOR_INVALID_INDEX) {
            const auto poses = motionEditor_.GetEvaluatedNodes();
            const auto nodes = motionEditor_.GetNodes();
            if (ikTargetIdx < poses.size() && ikTargetIdx < nodes.size()) {
                const auto& nd = nodes[ikTargetIdx];
                (void)motionEditor_.PatchNodeRestTransform(
                    ikTargetIdx,
                    poses[ikTargetIdx].x,
                    poses[ikTargetIdx].y,
                    nd.rotationRad,
                    nd.scaleX,
                    nd.scaleY,
                    nd.opacity,
                    nd.hidden,
                    "Motion.IkPose." + std::to_string(ikTargetIdx));
            }
            if (motionEditor_.AutoKeyNodeTransform(ikTargetIdx, motionEditor_.CurrentTime())) {
                SyncMotionTimelineToUi();
                SyncDocumentTabsToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        }
        (void)RenderMotionViewportAndPublishTexture();
        UpdateMouseCursor();
        return;
    }
    if (motionGizmoDragging_) {
        const auto vectorKind = motionVectorDrag_.kind;
        if (vectorKind != MotionVectorDragKind::None) {
            float artX = 0.0f, artY = 0.0f;
            if (MotionViewportNormToArtboard(normX,normY,artX,artY))
                UpdateMotionVectorViewportDrag(artX,artY,motionVectorDrag_.modifiers);
        }
        const bool didVectorDrag = motionVectorDrag_.changed;
        motionVectorDrag_ = {};
        const std::uint32_t draggedNodeIdx = motionDragNodeIdx_;
        motionGizmoDragging_ = false;
        activeGizmoAxis_ = StudioGizmoAxis::None;
        motionDragNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
        const char* desc = vectorKind == MotionVectorDragKind::Move ? "Move Vector" :
            (vectorKind == MotionVectorDragKind::Resize ? "Resize Vector" :
             (vectorKind == MotionVectorDragKind::Rotate ? "Rotate Vector" :
              (gizmoMode_ == StudioGizmoMode::Rotate ? "Gizmo Rotate Motion Node" :
               (gizmoMode_ == StudioGizmoMode::Scale ? "Gizmo Scale Motion Node" : "Gizmo Move Motion Node"))));
        (void)motionEditor_.EndLiveDrag(desc);
        if (motionEditor_.IsAutoKeyEnabled() && draggedNodeIdx != MOTION_EDITOR_INVALID_INDEX &&
            (vectorKind == MotionVectorDragKind::None || didVectorDrag)) {
            (void)motionEditor_.AutoKeyNodeTransform(draggedNodeIdx, motionEditor_.CurrentTime());
            SyncMotionTimelineToUi();
        }
        RenderMotionViewportAndPublishTexture();
        SyncMotionHierarchyToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
    }
    UpdateMouseCursor();
}

void StudioWorkbenchSession::HandleMotionViewportWheel(float wheelDelta, float normX, float normY) {
    if (!motionEditor_.IsLoaded()) return;
    const float notches = std::clamp(
        std::fabs(wheelDelta) >= 20.0f ? (wheelDelta / 120.0f) : wheelDelta,
        -8.0f,
        8.0f);
    if (std::fabs(notches) < 1e-4f) return;

    float artX = 0.0f, artY = 0.0f;
    const bool hadAnchor = MotionViewportNormToArtboard(normX, normY, artX, artY);

    const float factor = std::pow(1.12f, notches);
    motionStageZoom_ = std::clamp(motionStageZoom_ * factor, 0.25f, 4.0f);

    if (hadAnchor) {
        float abW = 500.0f, abH = 500.0f;
        (void)motionEditor_.GetArtboardSize(abW, abH);
        if (motionEditor_.IsAnim2d()) {
            const float span = ComputeAnim2dStageSpanPx(motionEditor_.GetAnim2DAsset(), motionEditor_.ActiveClipIndex());
            abW = span;
            abH = span;
        }
        const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
        const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
        const MotionViewportFit baseFit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, 0.0f, 0.0f);
        const float px = normX * static_cast<float>(vpW);
        const float py = normY * static_cast<float>(vpH);
        motionStagePanX_ = px - (baseFit.originX + artX * baseFit.scale);
        motionStagePanY_ = py - (baseFit.originY + artY * baseFit.scale);
    }

    SyncMotionStageToUi();
    (void)RenderMotionViewportAndPublishTexture();
}

void StudioWorkbenchSession::HandleViewportPointerDown(float normX, float normY, int button, int modifiers) {
    HandleViewportPointerDownEx(normX, normY, button, modifiers, false);
}

void StudioWorkbenchSession::HandleViewportPointerDownEx(float normX, float normY, int button, int modifiers, bool spacePan) {
    if (button == 0 && tilemapBrushEnabled_ && activeEditorMode_ == EditorContextMode::Scene &&
        !(normX >= 0.0f && normX < 1.0f && normY >= 0.0f && normY < 1.0f)) {
        (void)FinishTilemapStroke(true);
        return;
    }
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
        HandleMotionViewportPointerDown(normX, normY, button, modifiers);
        return;
    }

    if (ActiveRuntimeBridge().IsRunning()) {
        bridge::ViewportInputEvent ev{};
        ev.kind = bridge::ViewportInputEvent::Kind::PointerDown;
        ev.normX = normX;
        ev.normY = normY;
        ev.button = button;
        ev.modifiers = static_cast<std::uint32_t>(modifiers);
        ActiveViewportBridge().OnViewportInput(ev);
    }

    const bool altHeld = (modifiers & 4) != 0;
    const bool shiftHeld = (modifiers & 1) != 0;
    const KeybindingPreset preset = keybindings_.ActivePreset();
    const bool dccMmbOrbit = (preset == KeybindingPreset::Godot || preset == KeybindingPreset::Blender);

    if (button == 1) {
        if (gizmoDragActive_) {
            (void)CancelActiveGizmoDrag();
            rightMouseHeld_ = false;
            isCameraDragging_ = false;
            cameraDragMode_ = 0;
            rmbMovedBeyondDeadzone_ = true;
            rmbUsedFlyOrWheel_ = true;
            UpdateMouseCursor();
            return;
        }
        rightMouseHeld_ = true;
        rmbDownNormX_ = normX;
        rmbDownNormY_ = normY;
        rmbMovedBeyondDeadzone_ = false;
        rmbUsedFlyOrWheel_ = false;
        isCameraDragging_ = true;
        if (cameraOrtho2D_) {
            cameraDragMode_ = 2; // 2D RMB drag = 1:1 Pan (never 3D orbit)
        } else if (altHeld) {
            cameraDragMode_ = 4; // Alt + RMB = Smooth Dolly
        } else {
            cameraDragMode_ = 1; // 3D RMB = Free Look + WASD Fly
        }
    } else if (button == 2) {
        isCameraDragging_ = true;
        if (cameraOrtho2D_) {
            cameraDragMode_ = 2;
        } else if (dccMmbOrbit && !shiftHeld) {
            cameraDragMode_ = 3; // Godot/Blender MMB = Arcball Orbit
        } else {
            cameraDragMode_ = 2; // MMB (or Shift+MMB in Godot/Blender) = 1:1 Pan
        }
    } else if (button == 0 && ((altHeld && !tilemapBrushEnabled_) || spacePan)) {
        isCameraDragging_ = true;
        cameraDragMode_ = cameraOrtho2D_ ? 2 : 3; // Alt/Space + LMB = 2D Pan / 3D Orbit
    } else if (button == 0) {
        // Priority 0: Interactive 2D Tilemap Painting in SceneViewport
        if (tilemapBrushEnabled_ && !IsTilemapEditingLocked() && activeEditorMode_ == EditorContextMode::Scene) {
            std::uint64_t paintTargetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
            TilemapDocInfo tmInfo = (paintTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, paintTargetId) : TilemapDocInfo{};
            if (!tmInfo.present || tmInfo.isGridEntity) {
                paintTargetId = FindPrimaryTilemapEntityId(schemaDoc_);
                if (paintTargetId != 0u) {
                    tmInfo = ReadTilemapDocInfo(schemaDoc_, paintTargetId);
                    if (tmInfo.present) {
                        selectedEntityId_ = paintTargetId;
                        selectedEntityIds_ = {paintTargetId};
                    }
                }
            }
            const auto* tmNode = (paintTargetId != 0u) ? schemaDoc_.FindTreeNode(paintTargetId) : nullptr;
            if (tmInfo.present && tmNode) {
                const bool nodeHidden = !IsNodeHierarchyActive(schemaDoc_, paintTargetId);
                if (nodeHidden) {
                    const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
                    const std::string msg = isZh
                        ? ("\xE5\x9C\xB0\xE5\xBD\xA2\xE5\x9B\xBE\xE5\xB1\x82 '" + tmNode->name + "' \xE5\xB7\xB2\xE5\x9C\xA8\xE5\xA4\xA7\xE7\xBA\xB2\xE4\xB8\xAD\xE9\x9A\x90\xE8\x97\x8F\xEF\xBC\x8C\xE8\xAF\xB7\xE5\x85\x88\xE5\xBC\x80\xE5\x90\xAF\xE5\x8F\xAF\xE8\xA7\x81\xE6\x80\xA7\xE5\x90\x8E\xE5\x86\x8D\xE7\xBC\x96\xE8\xBE\x91")
                        : ("Tilemap layer '" + tmNode->name + "' is hidden in Outliner — enable visibility to edit");
                    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostShowViewportToast",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
                    }
                    SyncHardwareGizmosToUi();
                    UpdateMouseCursor();
                    return;
                }
                const bool nodeLocked = IsNodeOrAncestorLocked(schemaDoc_, paintTargetId);
                if (nodeLocked && tilemapBrushMode_ != 11 && tilemapBrushMode_ != 13 && tilemapBrushMode_ != 14) {
                    const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
                    const std::string msg = isZh
                        ? ("\xE5\x9C\xB0\xE5\xBD\xA2\xE5\x9B\xBE\xE5\xB1\x82 '" + tmNode->name + "' \xE5\xB7\xB2\xE9\x94\x81\xE5\xAE\x9A\xEF\xBC\x8C\xE8\xAF\xB7\xE5\x85\x88\xE5\x9C\xA8 Inspector \xE7\x82\xB9\xE5\x87\xBB Unlock \xE6\x88\x96\xE5\x9C\xA8\xE5\xA4\xA7\xE7\xBA\xB2\xE8\xA7\xA3\xE9\x94\x81\xE5\x90\x8E\xE7\xBB\x98\xE5\x88\xB6")
                        : ("Tilemap '" + tmNode->name + "' is locked — click Unlock in Inspector or Outliner to paint");
                    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostShowViewportToast",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{msg}}}});
                    }
                    SyncHardwareGizmosToUi();
                    UpdateMouseCursor();
                    return;
                }
                float wx = 0.0f, wy = 0.0f;
                float tmWx = 0.0f, tmWy = 0.0f, tmWz = 0.0f;
                if (ViewportNormToWorld2D(normX, normY, wx, wy) && ComputeNodeWorldPos(schemaDoc_, paintTargetId, tmWx, tmWy, tmWz)) {
                    float scX = 1.0f, scY = 1.0f;
                    ReadNodeWorldScaleXY(schemaDoc_, paintTargetId, scX, scY);
                    const float effCellW = tmInfo.EffectiveCellW() * scX;
                    const float effCellH = tmInfo.EffectiveCellH() * scY;
                    int tx = 0, ty = 0;
                    TileGridLocalXYToCell(tmInfo.gridShape, effCellW, effCellH, wx - tmWx, wy - tmWy, tx, ty);
                    tilemapHoverTx_ = tx;
                    tilemapHoverTy_ = ty;
                    tilemapHoverValid_ = true;

                    if (tilemapBrushMode_ >= 12) {
                        const int mode = tilemapBrushMode_;
                        if (tmInfo.gridShape != 0 || tmInfo.layerMode == 1 || !tmInfo.isLayerEntity ||
                            tmInfo.layerKind != (mode == 14 ? 5 : 3) ||
                            tx < 0 || tx >= tmInfo.width || ty < 0 || ty >= tmInfo.height) return;
                        const int mx = std::clamp(static_cast<int>(std::floor(4.0f * (wx - tmWx) / effCellW)), tx * 4, tx * 4 + 3);
                        const int my = std::clamp(static_cast<int>(std::floor(4.0f * (wy - tmWy) / effCellH)), ty * 4, ty * 4 + 3);
                        if (terrainProbeLayer_ != paintTargetId) {
                            terrainProbeLayer_ = paintTargetId;
                            terrainProbeX_ = terrainProbeY_ = terrainProbeEndX_ = terrainProbeEndY_ = -1;
                            terrainProbePath_.clear();
                        }
                        if (mode == 12) {
                            auto masks = ReadTerrainNavMasks(schemaDoc_, paintTargetId);
                            if (shiftHeld) {
                                if (masks.erase({tx, ty}) == 0u) return;
                            } else {
                                const auto previous = TerrainNavMaskAt(schemaDoc_, paintTargetId, tmInfo, masks, tx, ty);
                                masks[{tx, ty}] = static_cast<std::uint16_t>(previous ^ (1u << ((my % 4) * 4 + (mx % 4))));
                            }
                            transactionBus_.BreakCoalesceChain();
                            if (!schemaDoc_.ApplyPropertyMutation(paintTargetId, "TilemapLayer", "NavigationMasks",
                                    FormatTerrainNavMasks(masks))) return;
                            transactionBus_.BreakCoalesceChain();
                            terrainProbeX_ = mx;
                            terrainProbeY_ = my;
                            SyncUndoHistoryToUi();
                            SyncAutoSaveToUi();
                            SyncStatusBarToUi();
                        } else if (mode == 13) {
                            if (terrainProbeX_ < 0 || terrainProbeEndX_ >= 0) {
                                terrainProbeX_ = mx; terrainProbeY_ = my;
                                terrainProbeEndX_ = terrainProbeEndY_ = -1;
                                terrainProbePath_.clear();
                            } else {
                                terrainProbeEndX_ = mx; terrainProbeEndY_ = my;
                                auto masks = ReadTerrainNavMasks(schemaDoc_, paintTargetId);
                                auto sampled = TerrainNavMasks{};
                                const auto maskForCell = [&](int x, int y) {
                                    const auto it = sampled.find({x, y});
                                    if (it != sampled.end()) return it->second;
                                    const auto mask = TerrainNavMaskAt(schemaDoc_, paintTargetId, tmInfo, masks, x, y);
                                    sampled.emplace(std::make_pair(x, y), mask);
                                    return mask;
                                };
                                std::vector<aero_engine::MinitilePoint2D> path;
                                (void)aero_engine::FindMinitilePath4x4(tmInfo.width, tmInfo.height,
                                    aero_engine::MinitilePoint2D{terrainProbeX_, terrainProbeY_},
                                    aero_engine::MinitilePoint2D{mx, my}, maskForCell,
                                    [](int, int) { return 1.0; }, path);
                                for (const auto& point : path) terrainProbePath_.emplace_back(point.x, point.y);
                            }
                        } else {
                            terrainProbeX_ = tx * 4; terrainProbeY_ = ty * 4;
                            terrainProbeCanBuild_ = aero_engine::CanPlaceTileFootprint(tmInfo.width, tmInfo.height, tx, ty, 2, 2,
                                [&](int x, int y) {
                                    int id = 0; std::uint32_t flags = 0;
                                    ReadTilemapLayerCellAndFlags(schemaDoc_, paintTargetId, 0, tmInfo.width, tmInfo.height, x, y, id, flags);
                                    return aero_engine::IsTerrainPermissionCell(id);
                                });
                        }
                        SyncHardwareGizmosToUi();
                        UpdateMouseCursor();
                        return;
                    }

                    const bool allowPolyDragInPick = (tilemapBrushMode_ == 11 && tilemapHasEditCell_ && !nodeLocked &&
                        tmInfo.isLayerEntity && (tmInfo.layerKind != 0 || tmInfo.layerMode == 2) &&
                        (tilemapNavShape_ == 5 ||
                         !schemaDoc_.GetPropertyValue(paintTargetId, "TilemapLayer", NavPolyPropKey(tilemapEditCellTx_, tilemapEditCellTy_)).empty()));

                    if (tilemapBrushMode_ == 10 || tilemapBrushMode_ == 11) {
                        if (tilemapBrushMode_ == 10 || allowPolyDragInPick) {
                            // Single-Cell Polygon Vertex Edit Tool (also active on selected cell in Pick mode)
                            const auto snapNorm = [&](float v) -> float {
                                const float step = shiftHeld ? (1.0f / 16.0f) : 0.125f;
                                return std::clamp(std::round(v / step) * step, 0.0f, 1.0f);
                            };
                            auto cellWorldOrigin = [&](int ctx, int cty, float& ox, float& oy) {
                                float clx = 0.0f, cly = 0.0f;
                                TileGridCellToLocalXY(tmInfo.gridShape, effCellW, effCellH, ctx, cty, clx, cly);
                                ox = tmWx + clx - effCellW * 0.5f;
                                oy = tmWy + cly - effCellH * 0.5f;
                            };
                            auto ensureEditCellPoly = [&](int ctx, int cty) -> NavCellPolyData {
                                const std::string npKey = NavPolyPropKey(ctx, cty);
                                const std::string raw = schemaDoc_.GetPropertyValue(paintTargetId, "TilemapLayer", npKey);
                                NavCellPolyData p{};
                                if (!raw.empty() && ParseNavPolyValue(raw, p)) return p;
                                int cTid = 0;
                                std::uint32_t cFlg = 0u;
                                ReadTilemapLayerCellAndFlags(schemaDoc_, paintTargetId, 0, tmInfo.width, tmInfo.height, ctx, cty, cTid, cFlg);
                                bool inv = false;
                                const auto pts = ReadCellEffectiveNavPolygon(schemaDoc_, paintTargetId, ctx, cty, cFlg, inv);
                                p.tx = ctx;
                                p.ty = cty;
                                p.invert = inv || tilemapNavInvert_ || (tmInfo.layerMode == 2 && tilemapActiveTileId_ == 2);
                                for (const auto& pt : pts) {
                                    p.normVerts.push_back(pt.x);
                                    p.normVerts.push_back(pt.y);
                                }
                                return p;
                            };
                            if (tilemapHasEditCell_) {
                                float ox = 0.0f, oy = 0.0f;
                                cellWorldOrigin(tilemapEditCellTx_, tilemapEditCellTy_, ox, oy);
                                const float u = (wx - ox) / std::max(0.05f, effCellW);
                                const float v = (wy - oy) / std::max(0.05f, effCellH);
                                NavCellPolyData p = ensureEditCellPoly(tilemapEditCellTx_, tilemapEditCellTy_);
                                const std::size_t nPts = p.normVerts.size() / 2u;
                                int hitV = -1;
                                float bestD2 = 0.11f * 0.11f;
                                for (std::size_t vi = 0u; vi < nPts; ++vi) {
                                    const float dxv = u - p.normVerts[vi * 2u];
                                    const float dyv = v - p.normVerts[vi * 2u + 1u];
                                    const float d2 = dxv * dxv + dyv * dyv;
                                    if (d2 <= bestD2) { bestD2 = d2; hitV = static_cast<int>(vi); }
                                }
                                if (hitV >= 0) {
                                    BeginTilemapChunkStroke();
                                    tilemapViewportPainting_ = true;
                                    tilemapPolyDragVertex_ = hitV;
                                    SyncHardwareGizmosToUi();
                                    UpdateMouseCursor();
                                    return;
                                }
                                // Click inside edit cell near an edge -> insert new vertex and drag
                                if (u >= -0.05f && u <= 1.05f && v >= -0.05f && v <= 1.05f && nPts >= 3u) {
                                    int hitEdge = -1;
                                    float bestEd2 = 0.09f * 0.09f;
                                    for (std::size_t ei = 0u; ei < nPts; ++ei) {
                                        const std::size_t ej = (ei + 1u) % nPts;
                                        const float ax = p.normVerts[ei * 2u], ay = p.normVerts[ei * 2u + 1u];
                                        const float bx = p.normVerts[ej * 2u], by = p.normVerts[ej * 2u + 1u];
                                        const float abx = bx - ax, aby = by - ay;
                                        const float len2 = abx * abx + aby * aby;
                                        if (len2 <= 1e-6f) continue;
                                        const float t = std::clamp(((u - ax) * abx + (v - ay) * aby) / len2, 0.0f, 1.0f);
                                        const float ex = ax + t * abx - u, ey = ay + t * aby - v;
                                        const float d2 = ex * ex + ey * ey;
                                        if (d2 <= bestEd2) { bestEd2 = d2; hitEdge = static_cast<int>(ei); }
                                    }
                                    if (hitEdge >= 0) {
                                        BeginTilemapChunkStroke();
                                        const std::size_t insIdx = static_cast<std::size_t>(hitEdge + 1) * 2u;
                                        p.normVerts.insert(p.normVerts.begin() + static_cast<std::ptrdiff_t>(insIdx), {snapNorm(u), snapNorm(v)});
                                        const std::string npKey = NavPolyPropKey(tilemapEditCellTx_, tilemapEditCellTy_);
                                        const int cx = FloorDiv16(tilemapEditCellTx_), cy = FloorDiv16(tilemapEditCellTy_);
                                        const std::string chKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
                                        TileChunk16Data ch{}; ch.cx = cx; ch.cy = cy;
                                        const std::string rawCh = schemaDoc_.GetPropertyValue(paintTargetId, "TilemapLayer", chKey);
                                        if (!rawCh.empty()) (void)ParseTilemapChunkValue(rawCh, ch);
                                        const std::size_t ci = static_cast<std::size_t>(FloorMod16(tilemapEditCellTy_) * 16 + FloorMod16(tilemapEditCellTx_));
                                        ch.tileIds[ci] = (tmInfo.layerMode == 2 && p.invert) ? 2 : 1;
                                        ch.flags[ci] = TileCellFlagBits::PackWithNav(false, false, 0u, 0, 0, 5, p.invert);
                                        (void)RecordTilemapStrokeProp(schemaDoc_, nullptr, false, &tilemapStrokeDeltas_, paintTargetId, "TilemapLayer", chKey, FormatTilemapChunkValue(ch));
                                        (void)RecordTilemapStrokeProp(schemaDoc_, nullptr, false, &tilemapStrokeDeltas_, paintTargetId, "TilemapLayer", npKey, FormatNavPolyValue(p));
                                        tilemapViewportPainting_ = true;
                                        tilemapPolyDragVertex_ = hitEdge + 1;
                                        SyncHardwareGizmosToUi();
                                        return;
                                    }
                                }
                            }
                        }
                        // Select clicked cell as active target in Scene -> Inspector
                        tilemapEditCellTx_ = tx;
                        tilemapEditCellTy_ = ty;
                        tilemapHasEditCell_ = true;
                        tilemapPolyDragVertex_ = -1;
                        if (tilemapBrushMode_ == 11 && tmInfo.isLayerEntity && (tmInfo.layerKind != 0 || tmInfo.layerMode == 2)) {
                            int cTid = 0;
                            std::uint32_t cFlg = 0u;
                            ReadTilemapLayerCellAndFlags(schemaDoc_, paintTargetId, 0, tmInfo.width, tmInfo.height, tx, ty, cTid, cFlg);
                            const bool hasPoly = !schemaDoc_.GetPropertyValue(paintTargetId, "TilemapLayer", NavPolyPropKey(tx, ty)).empty();
                            tilemapNavShape_ = hasPoly ? 5 : TileCellFlagBits::NavShape(cFlg);
                            tilemapNavInvert_ = TileCellFlagBits::NavInvert(cFlg);
                        }
                        SyncSceneViewportOverlaysToUi();
                        SyncHardwareGizmosToUi();
                        UpdateMouseCursor();
                        return;
                    }
                    if (altHeld || tilemapBrushMode_ == 4 || tilemapBrushMode_ == 3 || tilemapBrushMode_ == 8) {
                        const int singleMode = altHeld ? 4 : tilemapBrushMode_;
                        (void)PaintTilemapCellsAtGrid(paintTargetId, tilemapActiveLayer_, tx, ty, singleMode, true);
                        tilemapPaintLastTx_ = tx;
                        tilemapPaintLastTy_ = ty;
                        SyncHardwareGizmosToUi();
                        UpdateMouseCursor();
                        return;
                    }
                    if (shiftHeld && tilemapPaintLastTx_ > -900000 &&
                        (tilemapBrushMode_ == 0 || tilemapBrushMode_ == 1 || tilemapBrushMode_ == 6 || tilemapBrushMode_ == 7 || tilemapBrushMode_ == 9)) {
                        (void)PaintTilemapLineRegion(
                            paintTargetId, tilemapActiveLayer_,
                            tilemapPaintLastTx_, tilemapPaintLastTy_, tx, ty,
                            tilemapBrushMode_ == 1, true);
                        tilemapPaintLastTx_ = tx;
                        tilemapPaintLastTy_ = ty;
                        SyncHardwareGizmosToUi();
                        UpdateMouseCursor();
                        return;
                    }
                    if (tilemapBrushMode_ == 2 || tilemapBrushMode_ == 5) {
                        tilemapViewportPainting_ = true;
                        tilemapPaintStartTx_ = tmInfo.isLayerEntity ? tx : std::clamp(tx, 0, std::max(0, tmInfo.width - 1));
                        tilemapPaintStartTy_ = tmInfo.isLayerEntity ? ty : std::clamp(ty, 0, std::max(0, tmInfo.height - 1));
                        tilemapPaintLastTx_ = tilemapPaintStartTx_;
                        tilemapPaintLastTy_ = tilemapPaintStartTy_;
                        lmbDownNormX_ = normX;
                        lmbDownNormY_ = normY;
                        SyncHardwareGizmosToUi();
                        UpdateMouseCursor();
                        return;
                    }
                    // Brush (0), Eraser (1), Terrain (6), Scatter (7), Elevation (9) stroke
                    BeginTilemapChunkStroke();
                    tilemapViewportPainting_ = true;
                    tilemapPaintLastTx_ = tx;
                    tilemapPaintLastTy_ = ty;
                    if (tilemapBrushMode_ == 7) {
                        (void)PaintTilemapScatterRegion(paintTargetId, tilemapActiveLayer_, tx, ty, false);
                    } else {
                        (void)PaintTilemapCellsAtGrid(paintTargetId, tilemapActiveLayer_, tx, ty, tilemapBrushMode_, false);
                    }
                    SyncHardwareGizmosToUi();
                    UpdateMouseCursor();
                    return;
                }
            }
        }

        // Hit-test hardware vector TRS / Rect2D Gizmo first when entities are selected and not in Select-Only mode
        if (!gizmoSelectToolOnly_ && !selectedEntityIds_.empty() && activeEditorMode_ == EditorContextMode::Scene) {
            SyncHardwareGizmosToUi();
            if (hoveredGizmoAxis_ != StudioGizmoAxis::None) {
                gizmoDragActive_ = true;
                activeGizmoAxis_ = hoveredGizmoAxis_;
                lmbHeldInViewport_ = false;
                lmbDownNormX_ = normX;
                lmbDownNormY_ = normY;
                lmbDownModifiers_ = modifiers;
                gizmoDragStartTransforms_.clear();
                rect2DDragStartStates_.clear();

                StudioVec3 sumPivot{};
                std::size_t pivotCount = 0u;
                for (const auto id : selectedEntityIds_) {
                    const auto* tn = schemaDoc_.FindTreeNode(id);
                    if (!tn || tn->locked) continue;
                    StudioTransform3D tr{};
                    tr.position.x = std::strtof(schemaDoc_.GetPropertyValue(id, "Transform", "Position.X").c_str(), nullptr);
                    tr.position.y = std::strtof(schemaDoc_.GetPropertyValue(id, "Transform", "Position.Y").c_str(), nullptr);
                    tr.position.z = std::strtof(schemaDoc_.GetPropertyValue(id, "Transform", "Position.Z").c_str(), nullptr);
                    tr.rotationEulerDeg.x = std::strtof(schemaDoc_.GetPropertyValue(id, "Transform", "Rotation.X").c_str(), nullptr);
                    tr.rotationEulerDeg.y = std::strtof(schemaDoc_.GetPropertyValue(id, "Transform", "Rotation.Y").c_str(), nullptr);
                    tr.rotationEulerDeg.z = std::strtof(schemaDoc_.GetPropertyValue(id, "Transform", "Rotation.Z").c_str(), nullptr);
                    const std::string sxStr = schemaDoc_.GetPropertyValue(id, "Transform", "Scale.X");
                    const std::string syStr = schemaDoc_.GetPropertyValue(id, "Transform", "Scale.Y");
                    const std::string szStr = schemaDoc_.GetPropertyValue(id, "Transform", "Scale.Z");
                    tr.scale.x = sxStr.empty() ? 1.0f : std::strtof(sxStr.c_str(), nullptr);
                    tr.scale.y = syStr.empty() ? 1.0f : std::strtof(syStr.c_str(), nullptr);
                    tr.scale.z = szStr.empty() ? 1.0f : std::strtof(szStr.c_str(), nullptr);
                    gizmoDragStartTransforms_[id] = tr;

                    if (rect2DGizmoMode_) {
                        Rect2DGizmoStartState rs{};
                        rs.position = tr.position;
                        const auto hasCard = [&](std::string_view cid) {
                            return std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), cid) != tn->attachedCardIds.end();
                        };
                        auto parseVec2Val = [](const std::string& sv, float defX, float defY) -> StudioVec2 {
                            const auto cm = sv.find(',');
                            if (cm == std::string::npos) return {defX, defY};
                            return {std::max(0.05f, std::strtof(sv.substr(0u, cm).c_str(), nullptr)),
                                    std::max(0.05f, std::strtof(sv.substr(cm + 1u).c_str(), nullptr))};
                        };
                        if (hasCard("Sprite2D") || hasCard("SpriteRenderer2D")) {
                            rs.cardId = hasCard("Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                            rs.propName = "Size";
                            rs.size = parseVec2Val(schemaDoc_.GetPropertyValue(id, rs.cardId, "Size"), 1.0f, 1.0f);
                        } else if (hasCard("Collision2D") || hasCard("Collider2D") || hasCard("BoxCollider2D")) {
                            rs.cardId = hasCard("Collision2D") ? "Collision2D" : (hasCard("Collider2D") ? "Collider2D" : "BoxCollider2D");
                            rs.propName = "HalfExtents";
                            rs.isHalfExtents = true;
                            const StudioVec2 he = parseVec2Val(schemaDoc_.GetPropertyValue(id, rs.cardId, "HalfExtents"), 0.5f, 0.5f);
                            rs.size = {he.x * 2.0f, he.y * 2.0f};
                        } else if (hasCard("Tilemap2D") || hasCard("TilemapLayer") || hasCard("TilemapGrid")) {
                            const TilemapDocInfo tmi = ReadTilemapDocInfo(schemaDoc_, id);
                            rs.cardId = "Transform";
                            rs.propName = "Scale";
                            rs.size = {static_cast<float>(tmi.width) * tmi.tileSize * tr.scale.x,
                                       static_cast<float>(tmi.height) * tmi.tileSize * tr.scale.y};
                        } else {
                            rs.cardId = "Transform";
                            rs.propName = "Scale";
                            rs.size = {tr.scale.x, tr.scale.y};
                        }
                        rect2DDragStartStates_[id] = std::move(rs);
                    }

                    sumPivot.x += tr.position.x;
                    sumPivot.y += tr.position.y;
                    sumPivot.z += tr.position.z;
                    ++pivotCount;
                }
                if (gizmoDragStartTransforms_.empty()) {
                    gizmoDragActive_ = false;
                    activeGizmoAxis_ = StudioGizmoAxis::None;
                } else {
                    if (gizmoPivotMode_ == GizmoPivotMode::Center && pivotCount > 0u) {
                        const float inv = 1.0f / static_cast<float>(pivotCount);
                        gizmoDragStartPivot_ = {sumPivot.x * inv, sumPivot.y * inv, sumPivot.z * inv};
                    } else if (gizmoDragStartTransforms_.count(selectedEntityId_) > 0u) {
                        gizmoDragStartPivot_ = gizmoDragStartTransforms_[selectedEntityId_].position;
                    } else {
                        gizmoDragStartPivot_ = gizmoDragStartTransforms_.begin()->second.position;
                    }

                    gizmoDragBasisX_ = {1.0f, 0.0f, 0.0f};
                    gizmoDragBasisY_ = {0.0f, 1.0f, 0.0f};
                    gizmoDragBasisZ_ = {0.0f, 0.0f, 1.0f};
                    if (localGizmoSpace_ && gizmoDragStartTransforms_.count(selectedEntityId_) > 0u &&
                        !(gizmoPivotMode_ == GizmoPivotMode::Center && gizmoDragStartTransforms_.size() > 1u)) {
                        const auto& priTr = gizmoDragStartTransforms_[selectedEntityId_];
                        ComputeEntityOrthonormalBasis(
                            priTr.rotationEulerDeg.x,
                            priTr.rotationEulerDeg.y,
                            priTr.rotationEulerDeg.z,
                            gizmoDragBasisX_,
                            gizmoDragBasisY_,
                            gizmoDragBasisZ_);
                    }

                    const std::uint32_t vpW = std::max<std::uint32_t>(64u, sceneViewportW_);
                    const std::uint32_t vpH = std::max<std::uint32_t>(64u, sceneViewportH_);
                    const float fW = static_cast<float>(vpW);
                    const float fH = static_cast<float>(vpH);
                    if (cameraOrtho2D_) {
                        const float pxPerUnit = fH / (2.0f * std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f));
                        gizmoDragPivotScreenNx_ = 0.5f + ((gizmoDragStartPivot_.x - cameraTarget_.x) * pxPerUnit) / fW;
                        gizmoDragPivotScreenNy_ = 0.5f - ((gizmoDragStartPivot_.y - cameraTarget_.y) * pxPerUnit) / fH;
                    } else {
                        float psx = fW * 0.5f, psy = fH * 0.5f, psd = 1.0f;
                        if (ProjectWorldToViewport(
                                gizmoDragStartPivot_.x, gizmoDragStartPivot_.y, gizmoDragStartPivot_.z,
                                cameraPos_, cameraTarget_, cameraFovDeg_, vpW, vpH, psx, psy, psd)) {
                            gizmoDragPivotScreenNx_ = psx / fW;
                            gizmoDragPivotScreenNy_ = psy / fH;
                        } else {
                            gizmoDragPivotScreenNx_ = 0.5f;
                            gizmoDragPivotScreenNy_ = 0.5f;
                        }
                    }

                    StudioVec3 rayO{}, rayD{}, camFwd{}, camRight{}, camUp{};
                    ComputeViewportCameraRay(
                        normX, normY, cameraOrtho2D_, cameraPos_, cameraTarget_,
                        cameraFovDeg_, cameraOrthoHalfHeight_, vpW, vpH,
                        rayO, rayD, camFwd, camRight, camUp);

                    const StudioVec3 activeAxisVec =
                        (activeGizmoAxis_ == StudioGizmoAxis::X) ? gizmoDragBasisX_ :
                        ((activeGizmoAxis_ == StudioGizmoAxis::Y) ? gizmoDragBasisY_ : gizmoDragBasisZ_);
                    gizmoDragStartAxisParam_ = RayClosestAxisParam(
                        rayO, rayD, gizmoDragStartPivot_, activeAxisVec, camFwd);

                    if (activeGizmoAxis_ == StudioGizmoAxis::XY) gizmoDragPlaneNormal_ = gizmoDragBasisZ_;
                    else if (activeGizmoAxis_ == StudioGizmoAxis::XZ) gizmoDragPlaneNormal_ = gizmoDragBasisY_;
                    else if (activeGizmoAxis_ == StudioGizmoAxis::YZ) gizmoDragPlaneNormal_ = gizmoDragBasisX_;
                    else gizmoDragPlaneNormal_ = camFwd;
                    gizmoDragStartPlaneHit_ = RayPlaneIntersectPoint(
                        rayO, rayD, gizmoDragStartPivot_, gizmoDragPlaneNormal_, camFwd);

                    gizmoDragStartAngleRad_ = std::atan2(
                        (normY - gizmoDragPivotScreenNy_) * fH,
                        (normX - gizmoDragPivotScreenNx_) * fW);

                    gizmoDragCloneCandidate_ = shiftHeld && !rect2DGizmoMode_;
                    gizmoDragCloned_ = false;
                    if (gizmoDragCloneCandidate_) {
                        gizmoDragPreCloneSceneText_ = schemaDoc_.SerializeToText();
                        gizmoDragPreCloneSelectedIds_ = selectedEntityIds_;
                    } else {
                        gizmoDragPreCloneSceneText_.clear();
                        gizmoDragPreCloneSelectedIds_.clear();
                    }

                    SyncHardwareGizmosToUi();
                    UpdateMouseCursor();
                    return;
                }
            }
        }
        lmbHeldInViewport_ = true;
        lmbDownNormX_ = normX;
        lmbDownNormY_ = normY;
        lmbDownModifiers_ = modifiers;
    }
    UpdateMouseCursor();
}

bool StudioWorkbenchSession::HandleViewportDoubleClick(float normX, float normY) {
    if (activeEditorMode_ != EditorContextMode::Scene) return false;
    std::uint64_t targetId = PickViewportEntityAtNorm(normX, normY);
    if (targetId == 0u) targetId = selectedEntityId_;
    if (targetId == 0u) return false;
    SelectEntity(targetId);
    std::vector<bridge::PropertyCardSchema> cards;
    if (schemaDoc_.GetNodePropertySchema(targetId, cards)) {
        for (const auto& c : cards) {
            if (c.cardId == "UiDocumentMount" || c.cardId == "MotionScene") {
                EditorCommandPayload pl{};
                pl.entityId = targetId;
                return ExecuteCommand("drill_down", pl);
            }
        }
    }
    if (const auto* tn = schemaDoc_.FindTreeNode(targetId); tn && tn->isPrefabInstance && !tn->prefabPath.empty()) {
        EditorCommandPayload pl{};
        pl.entityId = targetId;
        pl.assetPath = tn->prefabPath;
        return ExecuteCommand("enter_prefab_isolation", pl);
    }
    FocusCameraOnSelected();
    return true;
}

void StudioWorkbenchSession::HandleViewportPointerMove(float normX, float normY, int modifiers, bool leftHeld) {
    const bool inside = normX >= 0.0f && normX < 1.0f && normY >= 0.0f && normY < 1.0f;
    if (tilemapViewportPainting_ && (!inside || !leftHeld)) {
        // Commit the last valid brush segment, not the synthetic leave/drag sample.
        (void)FinishTilemapStroke(true);
        return;
    }
    // The Scene sends an out-of-range sentinel for Tilemap mouse leave. It isn't a camera delta.
    if (!inside && normX == -1.0f && normY == -1.0f && tilemapBrushEnabled_ && activeEditorMode_ == EditorContextMode::Scene) return;
    const float dx = normX - lastPointerNormX_;
    const float dy = normY - lastPointerNormY_;
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
        HandleMotionViewportPointerMove(normX, normY, modifiers);
        return;
    }

    if (ActiveRuntimeBridge().IsRunning()) {
        bridge::ViewportInputEvent ev{};
        ev.kind = bridge::ViewportInputEvent::Kind::PointerMove;
        ev.normX = normX;
        ev.normY = normY;
        ev.modifiers = static_cast<std::uint32_t>(modifiers);
        ActiveViewportBridge().OnViewportInput(ev);
    }

    if (rightMouseHeld_) {
        const float pxDx = (normX - rmbDownNormX_) * static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportW_));
        const float pxDy = (normY - rmbDownNormY_) * static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportH_));
        if (pxDx * pxDx + pxDy * pxDy > 16.0f) {
            rmbMovedBeyondDeadzone_ = true;
        }
    }

    if (isCameraDragging_) {
        const float aspect = static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportW_)) /
                             static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportH_));
        constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
        if (cameraOrtho2D_ || cameraDragMode_ == 2) {
            if (cameraOrtho2D_) {
                const float safeHalfH = std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f);
                const float panWorldX = -dx * 2.0f * safeHalfH * aspect;
                const float panWorldY = dy * 2.0f * safeHalfH;
                cameraTarget_.x += panWorldX;
                cameraTarget_.y += panWorldY;
                cameraPos_.x = cameraTarget_.x;
                cameraPos_.y = cameraTarget_.y;
            } else {
                float fx = cameraTarget_.x - cameraPos_.x;
                float fy = cameraTarget_.y - cameraPos_.y;
                float fz = cameraTarget_.z - cameraPos_.z;
                const float dist = std::max(0.5f, std::sqrt(fx * fx + fy * fy + fz * fz));
                fx /= dist; fy /= dist; fz /= dist;
                float rx = -fz, ry = 0.0f, rz = fx;
                const float rl = std::sqrt(rx * rx + rz * rz);
                if (rl > 1e-4f) { rx /= rl; rz /= rl; } else { rx = 1.0f; rz = 0.0f; }
                const float ux = ry * fz - rz * fy;
                const float uy = rz * fx - rx * fz;
                const float uz = rx * fy - ry * fx;
                const float halfTan = std::tan(std::clamp(cameraFovDeg_, 20.0f, 110.0f) * 0.5f * kDegToRad);
                const float spanY = 2.0f * dist * halfTan;
                const float spanX = spanY * aspect;
                const float wx = -dx * spanX;
                const float wy = dy * spanY;
                const float mx = rx * wx + ux * wy;
                const float my = ry * wx + uy * wy;
                const float mz = rz * wx + uz * wy;
                cameraPos_.x += mx; cameraPos_.y += my; cameraPos_.z += mz;
                cameraTarget_.x += mx; cameraTarget_.y += my; cameraTarget_.z += mz;
            }
        } else if (cameraDragMode_ == 1) {
            // 3D RMB Free Look (Yaw / Pitch around cameraPos_)
            const float fx = cameraTarget_.x - cameraPos_.x;
            const float fy = cameraTarget_.y - cameraPos_.y;
            const float fz = cameraTarget_.z - cameraPos_.z;
            const float dist = std::max(0.5f, std::sqrt(fx * fx + fy * fy + fz * fz));
            const float yaw = std::atan2(fx, fz) - dx * 165.0f * kDegToRad;
            const float pitch = std::clamp(
                std::asin(std::clamp(fy / dist, -0.985f, 0.985f)) - dy * 115.0f * kDegToRad,
                -1.48f,
                1.48f);
            cameraTarget_.x = cameraPos_.x + dist * std::cos(pitch) * std::sin(yaw);
            cameraTarget_.y = cameraPos_.y + dist * std::sin(pitch);
            cameraTarget_.z = cameraPos_.z + dist * std::cos(pitch) * std::cos(yaw);
        } else if (cameraDragMode_ == 3) {
            // 3D Arcball Orbit around cameraTarget_
            const float ox = cameraPos_.x - cameraTarget_.x;
            const float oy = cameraPos_.y - cameraTarget_.y;
            const float oz = cameraPos_.z - cameraTarget_.z;
            const float dist = std::max(0.5f, std::sqrt(ox * ox + oy * oy + oz * oz));
            const float yaw = std::atan2(ox, oz) - dx * 180.0f * kDegToRad;
            const float pitch = std::clamp(
                std::asin(std::clamp(oy / dist, -0.985f, 0.985f)) + dy * 130.0f * kDegToRad,
                -1.48f,
                1.48f);
            cameraPos_.x = cameraTarget_.x + dist * std::cos(pitch) * std::sin(yaw);
            cameraPos_.y = cameraTarget_.y + dist * std::sin(pitch);
            cameraPos_.z = cameraTarget_.z + dist * std::cos(pitch) * std::cos(yaw);
        } else if (cameraDragMode_ == 4) {
            // 3D Alt+RMB Smooth Dolly
            float ox = cameraPos_.x - cameraTarget_.x;
            float oy = cameraPos_.y - cameraTarget_.y;
            float oz = cameraPos_.z - cameraTarget_.z;
            const float dist = std::max(0.35f, std::sqrt(ox * ox + oy * oy + oz * oz));
            ox /= dist; oy /= dist; oz /= dist;
            const float nextDist = std::clamp(dist * std::pow(0.86f, (dx - dy) * 8.0f), 0.35f, 300.0f);
            cameraPos_.x = cameraTarget_.x + ox * nextDist;
            cameraPos_.y = cameraTarget_.y + oy * nextDist;
            cameraPos_.z = cameraTarget_.z + oz * nextDist;
        }
        SyncEditorCameraToExternalHost();
        SyncOrientationCubeToUi();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
    } else if (tilemapViewportPainting_ && !IsTilemapEditingLocked() && selectedEntityId_ != 0u) {
        const std::uint64_t paintTargetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const TilemapDocInfo tmInfo = (paintTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, paintTargetId) : TilemapDocInfo{};
        float tmWx = 0.0f, tmWy = 0.0f, tmWz = 0.0f;
        float wx = 0.0f, wy = 0.0f;
        if (tmInfo.present && ViewportNormToWorld2D(normX, normY, wx, wy) && ComputeNodeWorldPos(schemaDoc_, paintTargetId, tmWx, tmWy, tmWz)) {
            float scX = 1.0f, scY = 1.0f;
            ReadNodeWorldScaleXY(schemaDoc_, paintTargetId, scX, scY);
            const float effCellW = tmInfo.EffectiveCellW() * scX;
            const float effCellH = tmInfo.EffectiveCellH() * scY;
            int tx = 0, ty = 0;
            TileGridLocalXYToCell(tmInfo.gridShape, effCellW, effCellH, wx - tmWx, wy - tmWy, tx, ty);
            tilemapHoverTx_ = tx;
            tilemapHoverTy_ = ty;
            tilemapHoverValid_ = true;
            tilemapHoverAltEyedropper_ = (modifiers & 4) != 0;
            tilemapHoverShiftLine_ = (modifiers & 1) != 0;
            if ((tilemapBrushMode_ == 10 || tilemapBrushMode_ == 11) && tilemapPolyDragVertex_ >= 0 && tilemapHasEditCell_) {
                const bool fine = (modifiers & 1) != 0;
                const float step = fine ? (1.0f / 16.0f) : 0.125f;
                float clx = 0.0f, cly = 0.0f;
                TileGridCellToLocalXY(tmInfo.gridShape, effCellW, effCellH, tilemapEditCellTx_, tilemapEditCellTy_, clx, cly);
                const float ox = tmWx + clx - effCellW * 0.5f;
                const float oy = tmWy + cly - effCellH * 0.5f;
                const float nu = std::clamp(std::round(((wx - ox) / std::max(0.05f, effCellW)) / step) * step, 0.0f, 1.0f);
                const float nv = std::clamp(std::round(((wy - oy) / std::max(0.05f, effCellH)) / step) * step, 0.0f, 1.0f);

                const std::string npKey = NavPolyPropKey(tilemapEditCellTx_, tilemapEditCellTy_);
                NavCellPolyData p{};
                const std::string raw = schemaDoc_.GetPropertyValue(paintTargetId, "TilemapLayer", npKey);
                if (raw.empty() || !ParseNavPolyValue(raw, p)) {
                    int cTid = 0; std::uint32_t cFlg = 0u;
                    ReadTilemapLayerCellAndFlags(schemaDoc_, paintTargetId, 0, tmInfo.width, tmInfo.height, tilemapEditCellTx_, tilemapEditCellTy_, cTid, cFlg);
                    bool inv = false;
                    const auto pts = ReadCellEffectiveNavPolygon(schemaDoc_, paintTargetId, tilemapEditCellTx_, tilemapEditCellTy_, cFlg, inv);
                    p.tx = tilemapEditCellTx_;
                    p.ty = tilemapEditCellTy_;
                    p.invert = inv || tilemapNavInvert_ || (tmInfo.layerMode == 2 && tilemapActiveTileId_ == 2);
                    for (const auto& pt : pts) { p.normVerts.push_back(pt.x); p.normVerts.push_back(pt.y); }
                }
                const std::size_t vIdx = static_cast<std::size_t>(tilemapPolyDragVertex_);
                if (vIdx * 2u + 1u < p.normVerts.size() &&
                    (p.normVerts[vIdx * 2u] != nu || p.normVerts[vIdx * 2u + 1u] != nv)) {
                    p.normVerts[vIdx * 2u] = nu;
                    p.normVerts[vIdx * 2u + 1u] = nv;
                    if (tilemapStrokeDeltas_.empty()) {
                        const int cx = FloorDiv16(tilemapEditCellTx_), cy = FloorDiv16(tilemapEditCellTy_);
                        const std::string chKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
                        TileChunk16Data ch{}; ch.cx = cx; ch.cy = cy;
                        const std::string rawCh = schemaDoc_.GetPropertyValue(paintTargetId, "TilemapLayer", chKey);
                        if (!rawCh.empty()) (void)ParseTilemapChunkValue(rawCh, ch);
                        const std::size_t ci = static_cast<std::size_t>(FloorMod16(tilemapEditCellTy_) * 16 + FloorMod16(tilemapEditCellTx_));
                        const int tileId = (tmInfo.layerMode == 2 && p.invert) ? 2 : 1;
                        const auto flags = TileCellFlagBits::PackWithNav(false, false, 0u, 0, 0, 5, p.invert);
                        if (ch.tileIds[ci] != tileId || ch.flags[ci] != flags) {
                            ch.tileIds[ci] = tileId;
                            ch.flags[ci] = flags;
                            (void)RecordTilemapStrokeProp(schemaDoc_, nullptr, false, &tilemapStrokeDeltas_, paintTargetId, "TilemapLayer", chKey, FormatTilemapChunkValue(ch));
                        }
                    }
                    (void)RecordTilemapStrokeProp(schemaDoc_, nullptr, false, &tilemapStrokeDeltas_, paintTargetId, "TilemapLayer", npKey, FormatNavPolyValue(p));
                    SyncHardwareGizmosToUi();
                }
            } else if (tilemapBrushMode_ == 2 || tilemapBrushMode_ == 5) {
                tilemapPaintLastTx_ = tmInfo.isLayerEntity ? tx : std::clamp(tx, 0, std::max(0, tmInfo.width - 1));
                tilemapPaintLastTy_ = tmInfo.isLayerEntity ? ty : std::clamp(ty, 0, std::max(0, tmInfo.height - 1));
                if (tilemapBrushMode_ == 2) {
                    SyncMarqueeOverlayToUi(
                        true,
                        std::min(lmbDownNormX_, normX),
                        std::min(lmbDownNormY_, normY),
                        std::max(lmbDownNormX_, normX),
                        std::max(lmbDownNormY_, normY));
                }
                SyncHardwareGizmosToUi();
            } else if (tx != tilemapPaintLastTx_ || ty != tilemapPaintLastTy_) {
                const int prevTx = tilemapPaintLastTx_;
                const int prevTy = tilemapPaintLastTy_;
                tilemapPaintLastTx_ = tx;
                tilemapPaintLastTy_ = ty;
                if (tilemapBrushMode_ == 7) {
                    (void)PaintTilemapScatterRegion(paintTargetId, tilemapActiveLayer_, tx, ty, false);
                } else if (prevTx > -900000) {
                    (void)PaintTilemapLineRegion(
                        paintTargetId, tilemapActiveLayer_,
                        prevTx, prevTy, tx, ty,
                        tilemapBrushMode_ == 1, false);
                } else {
                    (void)PaintTilemapCellsAtGrid(paintTargetId, tilemapActiveLayer_, tx, ty, tilemapBrushMode_, false);
                }
                SyncHardwareGizmosToUi();
            }
        }
    } else if (gizmoDragActive_ && !gizmoDragStartTransforms_.empty()) {
        const std::uint32_t vpW = std::max<std::uint32_t>(64u, sceneViewportW_);
        const std::uint32_t vpH = std::max<std::uint32_t>(64u, sceneViewportH_);
        const float fW = static_cast<float>(vpW);
        const float fH = static_cast<float>(vpH);
        const float totalDx = normX - lmbDownNormX_;
        const float totalDy = normY - lmbDownNormY_;

        // Shift + Drag Gizmo: clone selected entities in-place once cursor moves past 3.5px deadzone
        if (gizmoDragCloneCandidate_ && !gizmoDragCloned_) {
            const float dragPxSq = (totalDx * fW) * (totalDx * fW) + (totalDy * fH) * (totalDy * fH);
            if (dragPxSq >= 12.25f) {
                auto nextNodes = schemaDoc_.Nodes();
                std::uint64_t maxId = 0u;
                for (const auto& nr : nextNodes) {
                    if (nr.meta.nodeId > maxId) maxId = nr.meta.nodeId;
                }
                std::vector<std::uint64_t> clonedIds;
                std::map<std::uint64_t, StudioTransform3D> clonedStartMap;
                std::uint64_t nextPrimaryClone = 0u;
                const std::size_t origNodeCount = nextNodes.size();
                for (const auto origId : gizmoDragPreCloneSelectedIds_) {
                    auto trIt = gizmoDragStartTransforms_.find(origId);
                    if (trIt == gizmoDragStartTransforms_.end()) continue;
                    const bridge::SchemaDocumentModel::NodeRecord* srcRec = nullptr;
                    for (std::size_t ni = 0u; ni < origNodeCount; ++ni) {
                        if (nextNodes[ni].meta.nodeId == origId) {
                            srcRec = &nextNodes[ni];
                            break;
                        }
                    }
                    if (!srcRec) continue;
                    bridge::SchemaDocumentModel::NodeRecord copyRec = *srcRec;
                    const std::uint64_t dupId = ++maxId;
                    copyRec.meta.nodeId = dupId;
                    copyRec.meta.name = srcRec->meta.name + "_Copy";
                    if (!copyRec.meta.uniqueName.empty()) {
                        copyRec.meta.uniqueName = copyRec.meta.uniqueName + "_" + std::to_string(dupId);
                    }
                    nextNodes.push_back(std::move(copyRec));
                    clonedStartMap[dupId] = trIt->second;
                    clonedIds.push_back(dupId);
                    if (origId == selectedEntityId_ || nextPrimaryClone == 0u) {
                        nextPrimaryClone = dupId;
                    }
                }
                if (!clonedIds.empty()) {
                    schemaDoc_.ReplaceAllNodes(std::move(nextNodes));
                    schemaDoc_.BumpNextNodeId(maxId + 1u);
                    gizmoDragCloned_ = true;
                    selectedEntityIds_ = std::move(clonedIds);
                    selectedEntityId_ = nextPrimaryClone;
                    gizmoDragStartTransforms_ = std::move(clonedStartMap);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(schemaDoc_.SerializeToText(), true);
                    }
                    SyncOutlinerToUi();
                } else {
                    gizmoDragCloneCandidate_ = false;
                }
            }
        }

        const bool ctrlHeld = (modifiers & 2) != 0;
        const bool snapOn = (gizmoSnapEnabled_ != ctrlHeld);
        const bool surfSnap = surfaceSnapEnabled_ || (heldViewportKeys_.count(36u) > 0u);

        auto snapVal = [](float v, float step) noexcept {
            return (step > 1e-4f) ? (std::round(v / step) * step) : v;
        };
        auto fmtF = [](float v) {
            char b[48]{};
            std::snprintf(b, sizeof(b), "%.4f", v);
            return std::string(b);
        };

        StudioVec3 rayO{}, rayD{}, camFwd{}, camRight{}, camUp{};
        ComputeViewportCameraRay(
            normX, normY, cameraOrtho2D_, cameraPos_, cameraTarget_,
            cameraFovDeg_, cameraOrthoHalfHeight_, vpW, vpH,
            rayO, rayD, camFwd, camRight, camUp);

        const float worldSpan = cameraOrtho2D_ ? 12.0f : std::max(2.5f, std::fabs(cameraPos_.z - gizmoDragStartPivot_.z) * 1.1f);
        const bool isCornerAxis =
            activeGizmoAxis_ == StudioGizmoAxis::CornerTL ||
            activeGizmoAxis_ == StudioGizmoAxis::CornerTR ||
            activeGizmoAxis_ == StudioGizmoAxis::CornerBL ||
            activeGizmoAxis_ == StudioGizmoAxis::CornerBR;
        if (rect2DGizmoMode_ && isCornerAxis && !rect2DDragStartStates_.empty()) {
            float w0x = 0.0f, w0y = 0.0f, w1x = 0.0f, w1y = 0.0f;
            float wDx = totalDx * worldSpan;
            float wDy = -totalDy * worldSpan;
            if (ViewportNormToWorld2D(lmbDownNormX_, lmbDownNormY_, w0x, w0y) &&
                ViewportNormToWorld2D(normX, normY, w1x, w1y)) {
                wDx = w1x - w0x;
                wDy = w1y - w0y;
            }
            if (snapOn) {
                wDx = snapVal(wDx, snapTranslateStep_);
                wDy = snapVal(wDy, snapTranslateStep_);
            }
            const float signX = (activeGizmoAxis_ == StudioGizmoAxis::CornerTR || activeGizmoAxis_ == StudioGizmoAxis::CornerBR) ? 1.0f : -1.0f;
            const float signY = (activeGizmoAxis_ == StudioGizmoAxis::CornerTL || activeGizmoAxis_ == StudioGizmoAxis::CornerTR) ? 1.0f : -1.0f;
            StudioVec2 lastDispSize{1.0f, 1.0f};
            for (const auto& [id, rs] : rect2DDragStartStates_) {
                const float nextW = std::max(0.1f, rs.size.x + signX * wDx);
                const float nextH = std::max(0.1f, rs.size.y + signY * wDy);
                lastDispSize = {nextW, nextH};
                if (rs.cardId == "Sprite2D" || rs.cardId == "SpriteRenderer2D" || rs.isHalfExtents) {
                    const float dW = nextW - rs.size.x;
                    const float dH = nextH - rs.size.y;
                    const float cx = rs.position.x + signX * dW * 0.5f;
                    const float cy = rs.position.y + signY * dH * 0.5f;
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", fmtF(cx));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", fmtF(cy));
                    const float outX = rs.isHalfExtents ? (nextW * 0.5f) : nextW;
                    const float outY = rs.isHalfExtents ? (nextH * 0.5f) : nextH;
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, rs.cardId, rs.propName, fmtF(outX) + "," + fmtF(outY));
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncPatchProperty(id, rs.cardId + "/" + rs.propName, fmtF(outX) + "," + fmtF(outY));
                    }
                    StudioTransform3D cur = gizmoDragStartTransforms_[id];
                    cur.position.x = cx;
                    cur.position.y = cy;
                    ActiveViewportBridge().PreviewTransform(id, cur);
                } else {
                    StudioTransform3D cur = gizmoDragStartTransforms_[id];
                    cur.scale.x = std::max(0.05f, cur.scale.x * (nextW / std::max(0.05f, rs.size.x)));
                    cur.scale.y = std::max(0.05f, cur.scale.y * (nextH / std::max(0.05f, rs.size.y)));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.X", fmtF(cur.scale.x));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Y", fmtF(cur.scale.y));
                    ActiveViewportBridge().PreviewTransform(id, cur);
                }
            }
            char rbuf[128]{};
            std::snprintf(rbuf, sizeof(rbuf), "Rect2D (%.2f x %.2f)%s", lastDispSize.x, lastDispSize.y, snapOn ? " [Snap]" : "");
            gizmoSnapReadoutText_ = rbuf;
        } else if (gizmoMode_ == StudioGizmoMode::Translate || (rect2DGizmoMode_ && activeGizmoAxis_ == StudioGizmoAxis::Center)) {
            StudioVec3 delta{};
            if (activeGizmoAxis_ == StudioGizmoAxis::X ||
                activeGizmoAxis_ == StudioGizmoAxis::Y ||
                activeGizmoAxis_ == StudioGizmoAxis::Z) {
                const StudioVec3 axisVec =
                    (activeGizmoAxis_ == StudioGizmoAxis::X) ? gizmoDragBasisX_ :
                    ((activeGizmoAxis_ == StudioGizmoAxis::Y) ? gizmoDragBasisY_ : gizmoDragBasisZ_);
                float tDelta = std::clamp(
                    RayClosestAxisParam(rayO, rayD, gizmoDragStartPivot_, axisVec, camFwd) - gizmoDragStartAxisParam_,
                    -250.0f,
                    250.0f);
                if (snapOn) {
                    tDelta = snapVal(tDelta, snapTranslateStep_);
                }
                delta = {axisVec.x * tDelta, axisVec.y * tDelta, axisVec.z * tDelta};
            } else {
                const StudioVec3 hitCur = RayPlaneIntersectPoint(
                    rayO, rayD, gizmoDragStartPivot_, gizmoDragPlaneNormal_, camFwd);
                const StudioVec3 rawD{
                    hitCur.x - gizmoDragStartPlaneHit_.x,
                    hitCur.y - gizmoDragStartPlaneHit_.y,
                    hitCur.z - gizmoDragStartPlaneHit_.z};
                StudioVec3 uAx = camRight;
                StudioVec3 vAx = camUp;
                if (activeGizmoAxis_ == StudioGizmoAxis::XY) { uAx = gizmoDragBasisX_; vAx = gizmoDragBasisY_; }
                else if (activeGizmoAxis_ == StudioGizmoAxis::XZ) { uAx = gizmoDragBasisX_; vAx = gizmoDragBasisZ_; }
                else if (activeGizmoAxis_ == StudioGizmoAxis::YZ) { uAx = gizmoDragBasisY_; vAx = gizmoDragBasisZ_; }
                float uComp = std::clamp(Vec3Dot(rawD, uAx), -250.0f, 250.0f);
                float vComp = std::clamp(Vec3Dot(rawD, vAx), -250.0f, 250.0f);
                if (snapOn) {
                    uComp = snapVal(uComp, snapTranslateStep_);
                    vComp = snapVal(vComp, snapTranslateStep_);
                }
                delta = {
                    uAx.x * uComp + vAx.x * vComp,
                    uAx.y * uComp + vAx.y * vComp,
                    uAx.z * uComp + vAx.z * vComp};
            }

            // Optional surface raycast snap (V held or Surface Snap enabled)
            auto queryStaticFloorTopBelow = [&](float wx, float wy, float wz) -> float {
                float bestTopY = 0.0f;
                bool found = false;
                std::vector<bridge::SchemaTreeNode> allN;
                schemaDoc_.EnumerateTreeNodes(allN);
                for (const auto& n : allN) {
                    if (!n.active) continue;
                    if (std::find(selectedEntityIds_.begin(), selectedEntityIds_.end(), n.nodeId) != selectedEntityIds_.end()) continue;
                    const bool hasMesh = std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "MeshRenderer3D") != n.attachedCardIds.end();
                    const bool hasCol3D = std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "Collider3D") != n.attachedCardIds.end();
                    if (!hasMesh && !hasCol3D) continue;
                    StudioVec3 npos{};
                    if (!FindNodeLocalPosition(n.nodeId, npos)) continue;
                    const float sx = std::max(0.05f, std::fabs(std::strtof(schemaDoc_.GetPropertyValue(n.nodeId, "Transform", "Scale.X").c_str(), nullptr)));
                    const float sy = std::max(0.05f, std::fabs(std::strtof(schemaDoc_.GetPropertyValue(n.nodeId, "Transform", "Scale.Y").c_str(), nullptr)));
                    const float sz = std::max(0.05f, std::fabs(std::strtof(schemaDoc_.GetPropertyValue(n.nodeId, "Transform", "Scale.Z").c_str(), nullptr)));
                    const std::string prim = schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive");
                    const float halfX = (sx > 0.05f ? sx : 1.0f) * (prim == "Plane" ? 4.5f : 0.5f);
                    const float halfZ = (sz > 0.05f ? sz : 1.0f) * (prim == "Plane" ? 4.5f : 0.5f);
                    const float topY = (prim == "Plane") ? npos.y : (npos.y + 0.5f * (sy > 0.05f ? sy : 1.0f));
                    if (wx >= npos.x - halfX && wx <= npos.x + halfX &&
                        wz >= npos.z - halfZ && wz <= npos.z + halfZ &&
                        topY <= wy + 1.5f) {
                        if (!found || topY > bestTopY) {
                            bestTopY = topY;
                            found = true;
                        }
                    }
                }
                return found ? bestTopY : 0.0f;
            };

            for (const auto& [id, startTr] : gizmoDragStartTransforms_) {
                StudioTransform3D cur = startTr;
                cur.position.x += delta.x;
                cur.position.y += delta.y;
                cur.position.z += delta.z;
                if (surfSnap && !cameraOrtho2D_ && activeGizmoAxis_ != StudioGizmoAxis::Y) {
                    const float halfExtY = 0.5f * std::max(0.05f, std::fabs(startTr.scale.y));
                    cur.position.y = queryStaticFloorTopBelow(cur.position.x, cur.position.y, cur.position.z) + halfExtY;
                }
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", fmtF(cur.position.x));
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", fmtF(cur.position.y));
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Z", fmtF(cur.position.z));
                ActiveViewportBridge().PreviewTransform(id, cur);
            }
            char rbuf[160]{};
            std::snprintf(rbuf, sizeof(rbuf), "%sMove (%+.2f, %+.2f, %+.2f)%s%s",
                gizmoDragCloned_ ? "Clone + " : "",
                delta.x, delta.y, delta.z,
                snapOn ? " [Snap]" : "",
                surfSnap ? " [Surf]" : "");
            gizmoSnapReadoutText_ = rbuf;
        } else if (gizmoMode_ == StudioGizmoMode::Rotate) {
            const StudioVec3 rotAxis =
                (activeGizmoAxis_ == StudioGizmoAxis::X) ? gizmoDragBasisX_ :
                ((activeGizmoAxis_ == StudioGizmoAxis::Y) ? gizmoDragBasisY_ : gizmoDragBasisZ_);
            const float facing = Vec3Dot(rotAxis, camFwd);
            float degDelta = 0.0f;
            if (std::fabs(facing) > 0.22f) {
                const float curAng = std::atan2(
                    (normY - gizmoDragPivotScreenNy_) * fH,
                    (normX - gizmoDragPivotScreenNx_) * fW);
                float dAng = curAng - gizmoDragStartAngleRad_;
                while (dAng > 3.14159265f) dAng -= 6.28318530f;
                while (dAng < -3.14159265f) dAng += 6.28318530f;
                const float rhrSign = (facing >= 0.0f) ? 1.0f : -1.0f;
                degDelta = dAng * (180.0f / 3.14159265f) * rhrSign;
            } else {
                const float axScreenX = Vec3Dot(rotAxis, camRight);
                const float axScreenY = -Vec3Dot(rotAxis, camUp);
                float tx = -axScreenY, ty = axScreenX;
                const float tLen = std::hypot(tx, ty);
                if (tLen > 1e-4f) { tx /= tLen; ty /= tLen; } else { tx = 1.0f; ty = 0.0f; }
                degDelta = (totalDx * tx + totalDy * ty) * 260.0f;
            }
            if (snapOn) degDelta = snapVal(degDelta, snapRotateStepDeg_);
            const float radDelta = degDelta * (3.14159265f / 180.0f);
            const float ca = std::cos(radDelta);
            const float sa = std::sin(radDelta);
            for (const auto& [id, startTr] : gizmoDragStartTransforms_) {
                StudioTransform3D cur = startTr;
                if (activeGizmoAxis_ == StudioGizmoAxis::X) cur.rotationEulerDeg.x += degDelta;
                else if (activeGizmoAxis_ == StudioGizmoAxis::Y) cur.rotationEulerDeg.y += degDelta;
                else cur.rotationEulerDeg.z += degDelta;

                if (gizmoPivotMode_ == GizmoPivotMode::Center && gizmoDragStartTransforms_.size() > 1u) {
                    const float ox = startTr.position.x - gizmoDragStartPivot_.x;
                    const float oy = startTr.position.y - gizmoDragStartPivot_.y;
                    const float oz = startTr.position.z - gizmoDragStartPivot_.z;
                    if (activeGizmoAxis_ == StudioGizmoAxis::Y) {
                        cur.position.x = gizmoDragStartPivot_.x + (ox * ca + oz * sa);
                        cur.position.z = gizmoDragStartPivot_.z + (-ox * sa + oz * ca);
                    } else if (activeGizmoAxis_ == StudioGizmoAxis::X) {
                        cur.position.y = gizmoDragStartPivot_.y + (oy * ca - oz * sa);
                        cur.position.z = gizmoDragStartPivot_.z + (oy * sa + oz * ca);
                    } else {
                        cur.position.x = gizmoDragStartPivot_.x + (ox * ca - oy * sa);
                        cur.position.y = gizmoDragStartPivot_.y + (ox * sa + oy * ca);
                    }
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", fmtF(cur.position.x));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", fmtF(cur.position.y));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Z", fmtF(cur.position.z));
                }
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.X", fmtF(cur.rotationEulerDeg.x));
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Y", fmtF(cur.rotationEulerDeg.y));
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Z", fmtF(cur.rotationEulerDeg.z));
                ActiveViewportBridge().PreviewTransform(id, cur);
            }
            char rbuf[112]{};
            std::snprintf(rbuf, sizeof(rbuf), "%sRot %+.1f deg%s", gizmoDragCloned_ ? "Clone + " : "", degDelta, snapOn ? " [Snap]" : "");
            gizmoSnapReadoutText_ = rbuf;
        } else {
            float signedDrag = totalDx - totalDy;
            if (activeGizmoAxis_ == StudioGizmoAxis::X ||
                activeGizmoAxis_ == StudioGizmoAxis::Y ||
                activeGizmoAxis_ == StudioGizmoAxis::Z) {
                const StudioVec3 scAxis =
                    (activeGizmoAxis_ == StudioGizmoAxis::X) ? gizmoDragBasisX_ :
                    ((activeGizmoAxis_ == StudioGizmoAxis::Y) ? gizmoDragBasisY_ : gizmoDragBasisZ_);
                float sxDir = Vec3Dot(scAxis, camRight);
                float syDir = -Vec3Dot(scAxis, camUp);
                const float sLen = std::hypot(sxDir, syDir);
                if (sLen > 1e-3f) {
                    sxDir /= sLen;
                    syDir /= sLen;
                    signedDrag = totalDx * sxDir + totalDy * syDir;
                }
            }
            float factor = std::max(0.05f, 1.0f + signedDrag * 2.5f);
            if (snapOn) factor = std::max(0.05f, snapVal(factor, snapScaleStep_));
            for (const auto& [id, startTr] : gizmoDragStartTransforms_) {
                StudioTransform3D cur = startTr;
                const float fx = (activeGizmoAxis_ == StudioGizmoAxis::X || activeGizmoAxis_ == StudioGizmoAxis::Center) ? factor : 1.0f;
                const float fy = (activeGizmoAxis_ == StudioGizmoAxis::Y || activeGizmoAxis_ == StudioGizmoAxis::Center) ? factor : 1.0f;
                const float fz = (activeGizmoAxis_ == StudioGizmoAxis::Z || activeGizmoAxis_ == StudioGizmoAxis::Center) ? factor : 1.0f;
                cur.scale.x = std::max(0.01f, startTr.scale.x * fx);
                cur.scale.y = std::max(0.01f, startTr.scale.y * fy);
                cur.scale.z = std::max(0.01f, startTr.scale.z * fz);
                if (gizmoPivotMode_ == GizmoPivotMode::Center && gizmoDragStartTransforms_.size() > 1u) {
                    cur.position.x = gizmoDragStartPivot_.x + (startTr.position.x - gizmoDragStartPivot_.x) * fx;
                    cur.position.y = gizmoDragStartPivot_.y + (startTr.position.y - gizmoDragStartPivot_.y) * fy;
                    cur.position.z = gizmoDragStartPivot_.z + (startTr.position.z - gizmoDragStartPivot_.z) * fz;
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", fmtF(cur.position.x));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", fmtF(cur.position.y));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Z", fmtF(cur.position.z));
                }
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.X", fmtF(cur.scale.x));
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Y", fmtF(cur.scale.y));
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Z", fmtF(cur.scale.z));
                ActiveViewportBridge().PreviewTransform(id, cur);
            }
            char rbuf[112]{};
            std::snprintf(rbuf, sizeof(rbuf), "%sScale x%.2f%s", gizmoDragCloned_ ? "Clone + " : "", factor, snapOn ? " [Snap]" : "");
            gizmoSnapReadoutText_ = rbuf;
        }
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
    } else if (lmbHeldInViewport_) {
        const float pxDx = (normX - lmbDownNormX_) * static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportW_));
        const float pxDy = (normY - lmbDownNormY_) * static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportH_));
        if (pxDx * pxDx + pxDy * pxDy > 25.0f) {
            marqueeActive_ = true;
            SyncMarqueeOverlayToUi(
                true,
                std::min(lmbDownNormX_, normX),
                std::min(lmbDownNormY_, normY),
                std::max(lmbDownNormX_, normX),
                std::max(lmbDownNormY_, normY));
        }
    } else if (activeEditorMode_ == EditorContextMode::Scene &&
               (tilemapBrushEnabled_ || (!gizmoSelectToolOnly_ && !selectedEntityIds_.empty()))) {
        tilemapHoverAltEyedropper_ = (modifiers & 4) != 0;
        tilemapHoverShiftLine_ = (modifiers & 1) != 0;
        SyncHardwareGizmosToUi();
    }
}

bool StudioWorkbenchSession::FinishTilemapStroke(bool refreshViewport) {
    if (!tilemapViewportPainting_) return false;
    const bool wasPolyDrag = (tilemapPolyDragVertex_ >= 0);
    tilemapPolyDragVertex_ = -1;
    if (IsTilemapEditingLocked()) {
        tilemapViewportPainting_ = false;
        tilemapPaintBeforeSceneText_.clear();
        tilemapStrokeDeltas_.clear();
        tilemapStrokeDerivedTargets_.clear();
        return true;
    }
    if (wasPolyDrag) {
        const bool changed = std::any_of(tilemapStrokeDeltas_.begin(), tilemapStrokeDeltas_.end(),
            [](const TilemapPropDeltaEntry& delta) { return delta.beforeVal != delta.afterVal; });
        if (changed) {
            lastSoftwareSceneHash_ = 0u;
            if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                for (const auto& delta : tilemapStrokeDeltas_) {
                    if (delta.beforeVal != delta.afterVal) {
                        (void)externalRuntimeBridge_->SyncPatchProperty(
                            delta.entityId, delta.cardId + "/" + delta.propKey, delta.afterVal);
                    }
                }
            }
            ReevaluateDerivedTilemapLayers(tilemapStrokeDeltas_.front().entityId);
        }
        tilemapViewportPainting_ = false;
        CommitTilemapChunkStroke("Edit Nav Cell Polygon", false);
        if (changed) SyncSceneViewportOverlaysToUi();
        SyncHardwareGizmosToUi();
        if (changed && refreshViewport) RenderSceneViewportAndPublishTexture();
        UpdateMouseCursor();
        return true;
    }
    tilemapViewportPainting_ = false;
    if (tilemapBrushMode_ == 2 && selectedEntityId_ != 0u) {
        SyncMarqueeOverlayToUi(false, 0.0f, 0.0f, 0.0f, 0.0f);
        const std::uint64_t paintTargetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        (void)PaintTilemapRectRegion(
            paintTargetId != 0u ? paintTargetId : selectedEntityId_,
            tilemapActiveLayer_,
            tilemapPaintStartTx_,
            tilemapPaintStartTy_,
            tilemapPaintLastTx_,
            tilemapPaintLastTy_,
            std::max(1, tilemapActiveTileId_),
            true);
    } else if (tilemapBrushMode_ == 5 && selectedEntityId_ != 0u) {
        const std::uint64_t paintTargetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        (void)PaintTilemapLineRegion(
            paintTargetId != 0u ? paintTargetId : selectedEntityId_,
            tilemapActiveLayer_,
            tilemapPaintStartTx_,
            tilemapPaintStartTy_,
            tilemapPaintLastTx_,
            tilemapPaintLastTy_,
            false,
            true);
    } else if (!tilemapStrokeDeltas_.empty()) {
        CommitTilemapChunkStroke(tilemapBrushMode_ == 1 ? "Erase Tilemap Stroke" : "Paint Tilemap Stroke");
        if (refreshViewport) RenderSceneViewportAndPublishTexture();
    } else if (!tilemapPaintBeforeSceneText_.empty()) {
        const std::string afterText = schemaDoc_.SerializeToText();
        const std::string beforeText = std::move(tilemapPaintBeforeSceneText_);
        tilemapPaintBeforeSceneText_.clear();
        if (afterText != beforeText) {
            (void)schemaDoc_.ParseFromText(beforeText, nullptr);
            auto skipInitialSync = std::make_shared<bool>(true);
            (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                tilemapBrushMode_ == 1 ? "Erase Tilemap Stroke" : "Paint Tilemap Stroke",
                beforeText,
                afterText,
                [this, skipInitialSync](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    const bool isInitialCommit = *skipInitialSync;
                    *skipInitialSync = false;
                    if (!isInitialCommit && externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }));
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            if (refreshViewport) RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
    }
    UpdateMouseCursor();
    return true;
}

void StudioWorkbenchSession::HandleViewportPointerUp(float normX, float normY, int button) {
    if (button == 0 && tilemapViewportPainting_ && !(normX >= 0.0f && normX < 1.0f && normY >= 0.0f && normY < 1.0f)) {
        (void)FinishTilemapStroke(true);
        return;
    }
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;

    if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
        HandleMotionViewportPointerUp(normX, normY, button);
        return;
    }

    if (ActiveRuntimeBridge().IsRunning()) {
        bridge::ViewportInputEvent ev{};
        ev.kind = bridge::ViewportInputEvent::Kind::PointerUp;
        ev.normX = normX;
        ev.normY = normY;
        ev.button = button;
        ActiveViewportBridge().OnViewportInput(ev);
    }

    if (button == 1) {
        const bool openCtxMenu = !rmbMovedBeyondDeadzone_ && !rmbUsedFlyOrWheel_ &&
                                 activeEditorMode_ == EditorContextMode::Scene &&
                                 !ActiveRuntimeBridge().IsRunning();
        rightMouseHeld_ = false;
        isCameraDragging_ = false;
        cameraDragMode_ = 0;
        rmbMovedBeyondDeadzone_ = false;
        rmbUsedFlyOrWheel_ = false;
        if (openCtxMenu) {
            if (tilemapBrushEnabled_ && !IsTilemapEditingLocked() && selectedEntityId_ != 0u) {
                const std::uint64_t paintTargetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
                const TilemapDocInfo tmInfo = (paintTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, paintTargetId) : TilemapDocInfo{};
                float wx = 0.0f, wy = 0.0f, tmWx = 0.0f, tmWy = 0.0f, tmWz = 0.0f;
                if (tmInfo.present && ViewportNormToWorld2D(normX, normY, wx, wy) && ComputeNodeWorldPos(schemaDoc_, paintTargetId, tmWx, tmWy, tmWz)) {
                    float scX = 1.0f, scY = 1.0f;
                    ReadNodeWorldScaleXY(schemaDoc_, paintTargetId, scX, scY);
                    const float effCw = tmInfo.EffectiveCellW() * scX;
                    const float effCh = tmInfo.EffectiveCellH() * scY;
                    if ((tilemapBrushMode_ == 10 || tilemapBrushMode_ == 11) && tilemapHasEditCell_) {
                        float clx = 0.0f, cly = 0.0f;
                        TileGridCellToLocalXY(tmInfo.gridShape, effCw, effCh, tilemapEditCellTx_, tilemapEditCellTy_, clx, cly);
                        const float u = (wx - (tmWx + clx - effCw * 0.5f)) / std::max(0.05f, effCw);
                        const float v = (wy - (tmWy + cly - effCh * 0.5f)) / std::max(0.05f, effCh);
                        const std::string npKey = NavPolyPropKey(tilemapEditCellTx_, tilemapEditCellTy_);
                        const std::string raw = schemaDoc_.GetPropertyValue(paintTargetId, "TilemapLayer", npKey);
                        NavCellPolyData p{};
                        if (!raw.empty() && ParseNavPolyValue(raw, p) && (p.normVerts.size() / 2u) > 3u) {
                            const std::size_t nPts = p.normVerts.size() / 2u;
                            int hitV = -1;
                            float bestD2 = 0.12f * 0.12f;
                            for (std::size_t vi = 0u; vi < nPts; ++vi) {
                                const float dxv = u - p.normVerts[vi * 2u], dyv = v - p.normVerts[vi * 2u + 1u];
                                const float d2 = dxv * dxv + dyv * dyv;
                                if (d2 <= bestD2) { bestD2 = d2; hitV = static_cast<int>(vi); }
                            }
                            if (hitV >= 0) {
                                BeginTilemapChunkStroke();
                                p.normVerts.erase(p.normVerts.begin() + static_cast<std::ptrdiff_t>(hitV * 2),
                                                  p.normVerts.begin() + static_cast<std::ptrdiff_t>(hitV * 2 + 2));
                                (void)RecordTilemapStrokeProp(schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(), &tilemapStrokeDeltas_, paintTargetId, "TilemapLayer", npKey, FormatNavPolyValue(p));
                                ReevaluateDerivedTilemapLayers(paintTargetId);
                                CommitTilemapChunkStroke("Delete Nav Polygon Vertex", false);
                                lastSoftwareSceneHash_ = 0u;
                                SyncSceneViewportOverlaysToUi();
                                SyncHardwareGizmosToUi();
                                RenderSceneViewportAndPublishTexture();
                                return;
                            }
                        }
                    }
                    if (tilemapBrushMode_ >= 11) {
                        UpdateMouseCursor();
                        return;
                    }
                    int tx = 0, ty = 0;
                    TileGridLocalXYToCell(tmInfo.gridShape, effCw, effCh, wx - tmWx, wy - tmWy, tx, ty);
                    (void)PaintTilemapCellsAtGrid(paintTargetId, tilemapActiveLayer_, tx, ty, 1, true);
                    SyncHardwareGizmosToUi();
                    UpdateMouseCursor();
                    return;
                }
            }
            const std::uint64_t hovId = PickViewportEntityAtNorm(normX, normY);
            if (hovId != 0u && !IsEntitySelected(hovId)) {
                SelectSceneEntity(hovId, true);
            }
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj,
                    "HostOpenViewportContextMenu",
                    {aero::UnifiedValue{aero::FloatValue{normX}},
                     aero::UnifiedValue{aero::FloatValue{normY}}});
            }
        }
    } else if (button == 2) {
        isCameraDragging_ = false;
        cameraDragMode_ = 0;
    } else if (button == 0) {
        if (isCameraDragging_) {
            isCameraDragging_ = false;
            cameraDragMode_ = 0;
            UpdateMouseCursor();
            return;
        }
        if (FinishTilemapStroke(true)) return;
        if (gizmoDragActive_) {
            const std::string afterText = schemaDoc_.SerializeToText();
            std::string beforeText;
            std::string txTitle = rect2DGizmoMode_ ? "Resize 2D RectTransform" : "Transform Selection";
            if (gizmoDragCloned_ && !gizmoDragPreCloneSceneText_.empty()) {
                beforeText = gizmoDragPreCloneSceneText_;
                txTitle = "Clone & Transform Selection";
                (void)schemaDoc_.ParseFromText(beforeText, nullptr);
            } else {
                auto fmtF = [](float v) {
                    char b[48]{};
                    std::snprintf(b, sizeof(b), "%.4f", v);
                    return std::string(b);
                };
                for (const auto& [id, startTr] : gizmoDragStartTransforms_) {
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", fmtF(startTr.position.x));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", fmtF(startTr.position.y));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Z", fmtF(startTr.position.z));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.X", fmtF(startTr.rotationEulerDeg.x));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Y", fmtF(startTr.rotationEulerDeg.y));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Z", fmtF(startTr.rotationEulerDeg.z));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.X", fmtF(startTr.scale.x));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Y", fmtF(startTr.scale.y));
                    (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Z", fmtF(startTr.scale.z));
                }
                for (const auto& [id, rs] : rect2DDragStartStates_) {
                    if (rs.cardId == "Sprite2D" || rs.cardId == "SpriteRenderer2D" || rs.isHalfExtents) {
                        const float outX = rs.isHalfExtents ? (rs.size.x * 0.5f) : rs.size.x;
                        const float outY = rs.isHalfExtents ? (rs.size.y * 0.5f) : rs.size.y;
                        (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, rs.cardId, rs.propName, fmtF(outX) + "," + fmtF(outY));
                    }
                }
                beforeText = schemaDoc_.SerializeToText();
            }
            if (afterText != beforeText) {
                (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    txTitle,
                    beforeText, afterText,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }));
                transactionBus_.BreakCoalesceChain();
            } else {
                (void)schemaDoc_.ParseFromText(afterText, nullptr);
            }
            gizmoDragActive_ = false;
            gizmoDragCloneCandidate_ = false;
            gizmoDragCloned_ = false;
            gizmoDragPreCloneSceneText_.clear();
            gizmoDragPreCloneSelectedIds_.clear();
            activeGizmoAxis_ = StudioGizmoAxis::None;
            gizmoSnapReadoutText_.clear();
            gizmoDragStartTransforms_.clear();
            rect2DDragStartStates_.clear();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            SyncHardwareGizmosToUi();
            RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
            lmbHeldInViewport_ = false;
            isCameraDragging_ = false;
            UpdateMouseCursor();
            return;
        }
        if (marqueeActive_) {
            const float x0f = std::min(lmbDownNormX_, normX) * static_cast<float>(sceneViewportW_);
            const float y0f = std::min(lmbDownNormY_, normY) * static_cast<float>(sceneViewportH_);
            const float x1f = std::max(lmbDownNormX_, normX) * static_cast<float>(sceneViewportW_);
            const float y1f = std::max(lmbDownNormY_, normY) * static_cast<float>(sceneViewportH_);
            const auto picked = ActiveViewportBridge().PickEntitiesInRect(
                static_cast<int>(x0f), static_cast<int>(y0f),
                static_cast<int>(x1f), static_cast<int>(y1f));
            std::vector<std::uint64_t> filtered;
            for (const auto id : picked) {
                const auto* tn = schemaDoc_.FindTreeNode(id);
                if (!tn || !tn->locked) filtered.push_back(id);
            }
            CancelViewportMarquee();
            if ((lmbDownModifiers_ & 3) != 0) {
                std::vector<std::uint64_t> merged = selectedEntityIds_;
                for (const auto id : filtered) {
                    if (std::find(merged.begin(), merged.end(), id) == merged.end()) {
                        merged.push_back(id);
                    }
                }
                SetSelectedEntities(std::move(merged));
            } else if (!filtered.empty()) {
                SetSelectedEntities(std::move(filtered));
            } else if (!selectedEntityIds_.empty() || selectedEntityId_ != 0u) {
                SelectEntity(0u);
            }
        } else if (lmbHeldInViewport_) {
            const int px = static_cast<int>(std::clamp(normX, 0.0f, 0.999f) * static_cast<float>(sceneViewportW_));
            const int py = static_cast<int>(std::clamp(normY, 0.0f, 0.999f) * static_cast<float>(sceneViewportH_));
            std::vector<std::uint64_t> candidates;
            for (const auto id : ActiveViewportBridge().PickEntitiesInRect(px, py, px, py)) {
                const auto* tn = schemaDoc_.FindTreeNode(id);
                if ((!tn || !tn->locked) && std::find(candidates.begin(), candidates.end(), id) == candidates.end()) {
                    candidates.push_back(id);
                }
            }
            if (candidates.empty()) {
                const std::uint64_t swHit = PickViewportEntityAtNorm(normX, normY);
                if (swHit != 0u) candidates.push_back(swHit);
            }
            std::uint64_t hit = 0u;
            if (!candidates.empty()) {
                const float sameDx = (normX - lastPickNormX_) * static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportW_));
                const float sameDy = (normY - lastPickNormY_) * static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportH_));
                if (sameDx * sameDx + sameDy * sameDy <= 16.0f && candidates.size() > 1u) {
                    overlapPickCycleIndex_ = (overlapPickCycleIndex_ + 1u) % candidates.size();
                } else {
                    overlapPickCycleIndex_ = 0u;
                }
                lastPickNormX_ = normX;
                lastPickNormY_ = normY;
                hit = candidates[overlapPickCycleIndex_ % candidates.size()];
            }
            if (hit != 0u) {
                if ((lmbDownModifiers_ & 2) != 0) {
                    ToggleEntitySelection(hit);
                } else if ((lmbDownModifiers_ & 1) != 0) {
                    if (!IsEntitySelected(hit)) ToggleEntitySelection(hit);
                } else {
                    SelectEntity(hit);
                }
            } else if ((lmbDownModifiers_ & 3) == 0 && (!selectedEntityIds_.empty() || selectedEntityId_ != 0u)) {
                SelectEntity(0u);
            }
        }
        lmbHeldInViewport_ = false;
        isCameraDragging_ = false;
        cameraDragMode_ = 0;
    }
    UpdateMouseCursor();
}

bool StudioWorkbenchSession::CancelActiveGizmoDrag() {
    if (!gizmoDragActive_) return false;
    auto fmtF = [](float v) {
        char b[48]{};
        std::snprintf(b, sizeof(b), "%.4f", v);
        return std::string(b);
    };
    if (gizmoDragCloned_ && !gizmoDragPreCloneSceneText_.empty()) {
        (void)schemaDoc_.ParseFromText(gizmoDragPreCloneSceneText_, nullptr);
        selectedEntityIds_ = gizmoDragPreCloneSelectedIds_;
        selectedEntityId_ = selectedEntityIds_.empty() ? 0u : selectedEntityIds_.back();
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
            (void)externalRuntimeBridge_->SyncLoadScene(gizmoDragPreCloneSceneText_, true);
        }
        SyncOutlinerToUi();
    } else {
        for (const auto& [id, startTr] : gizmoDragStartTransforms_) {
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.X", fmtF(startTr.position.x));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Y", fmtF(startTr.position.y));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Position.Z", fmtF(startTr.position.z));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.X", fmtF(startTr.rotationEulerDeg.x));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Y", fmtF(startTr.rotationEulerDeg.y));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Rotation.Z", fmtF(startTr.rotationEulerDeg.z));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.X", fmtF(startTr.scale.x));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Y", fmtF(startTr.scale.y));
            (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, "Transform", "Scale.Z", fmtF(startTr.scale.z));
            ActiveViewportBridge().PreviewTransform(id, startTr);
        }
        for (const auto& [id, rs] : rect2DDragStartStates_) {
            if (rs.cardId == "Sprite2D" || rs.cardId == "SpriteRenderer2D" || rs.isHalfExtents) {
                const float outX = rs.isHalfExtents ? (rs.size.x * 0.5f) : rs.size.x;
                const float outY = rs.isHalfExtents ? (rs.size.y * 0.5f) : rs.size.y;
                (void)schemaDoc_.SetPropertyDirectWithoutUndo(id, rs.cardId, rs.propName, fmtF(outX) + "," + fmtF(outY));
            }
        }
        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
            (void)externalRuntimeBridge_->SyncLoadScene(schemaDoc_.SerializeToText(), true);
        }
    }
    gizmoDragActive_ = false;
    gizmoDragCloneCandidate_ = false;
    gizmoDragCloned_ = false;
    gizmoDragPreCloneSceneText_.clear();
    gizmoDragPreCloneSelectedIds_.clear();
    activeGizmoAxis_ = StudioGizmoAxis::None;
    gizmoSnapReadoutText_.clear();
    gizmoDragStartTransforms_.clear();
    rect2DDragStartStates_.clear();
    lmbHeldInViewport_ = false;
    SyncInspectorToUi();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
    SyncStatusBarToUi();
    UpdateMouseCursor();
    return true;
}

void StudioWorkbenchSession::HandleViewportWheel(float wheelDelta, float normX, float normY) {
    HandleViewportWheelEx(0.0f, wheelDelta, 0, false, normX, normY);
}

void StudioWorkbenchSession::HandleViewportWheelEx(
    float wheelDeltaX,
    float wheelDeltaY,
    int modifiers,
    bool fromUi,
    float normX,
    float normY) {
    const float notchesX = std::clamp(
        std::fabs(wheelDeltaX) >= 20.0f ? (wheelDeltaX / 120.0f) : wheelDeltaX,
        -8.0f,
        8.0f);
    const float notches = std::clamp(
        std::fabs(wheelDeltaY) >= 20.0f ? (wheelDeltaY / 120.0f) : wheelDeltaY,
        -8.0f,
        8.0f);
    if (std::fabs(notches) < 1e-4f && std::fabs(notchesX) < 1e-4f) return;

    if (rightMouseHeld_) {
        rmbUsedFlyOrWheel_ = true;
        SetFlySpeed(flySpeed_ * std::pow(1.15f, notches));
        char speedMsg[64]{};
        const bool isZh = (activeLanguageCode_.rfind("zh", 0) == 0);
        std::snprintf(speedMsg, sizeof(speedMsg), isZh ? "漫游速度: %.1f m/s" : "Fly Speed: %.1f m/s", flySpeed_);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostShowViewportToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{speedMsg}}}});
        }
        return;
    }

    if (ActiveRuntimeBridge().IsRunning()) {
        bridge::ViewportInputEvent ev{};
        ev.kind = bridge::ViewportInputEvent::Kind::Wheel;
        ev.wheelDelta = notches;
        ActiveViewportBridge().OnViewportInput(ev);
        return;
    }

    const float safeW = static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportW_));
    const float safeH = static_cast<float>(std::max<std::uint32_t>(64u, sceneViewportH_));
    const float aspect = safeW / safeH;

    const auto now = std::chrono::steady_clock::now();
    if (std::fabs(notchesX) > 1e-4f) {
        lastHorizontalWheelAt_ = now;
    }
    const bool ctrlHeld = (modifiers & 2) != 0;
    const bool shiftHeld = (modifiers & 1) != 0;
    const float absY = std::fabs(notches);
    const float fracY = absY - std::floor(absY);
    const bool fractionalTouchpad = (absY > 1e-4f && fracY > 0.02f && fracY < 0.98f);
    const bool recentHoriz = (lastHorizontalWheelAt_.time_since_epoch().count() != 0) &&
                             ((now - lastHorizontalWheelAt_) < std::chrono::milliseconds(550));

    if (cameraOrtho2D_) {
        const float oldHalfH = std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f);
        // Two-finger touchpad 4-way pan (or Shift+Wheel / Tilemap Paint pan): Ctrl+Wheel/Pinch always zooms
        const bool do2dPan = !ctrlHeld &&
                             (std::fabs(notchesX) > 1e-4f ||
                              shiftHeld ||
                              (fromUi && (tilemapBrushEnabled_ || fractionalTouchpad || recentHoriz)));
        if (do2dPan) {
            const float effDx = (std::fabs(notchesX) > 1e-4f) ? notchesX : (shiftHeld ? -notches : 0.0f);
            const float effDy = (shiftHeld && std::fabs(notchesX) < 1e-4f) ? 0.0f : notches;
            const float panScale = oldHalfH * 0.28f;
            cameraTarget_.x -= effDx * panScale;
            cameraTarget_.y += effDy * panScale;
            cameraPos_.x = cameraTarget_.x;
            cameraPos_.y = cameraTarget_.y;
        } else {
            const float wxAnchor = cameraTarget_.x + (normX - 0.5f) * 2.0f * oldHalfH * aspect;
            const float wyAnchor = cameraTarget_.y + (0.5f - normY) * 2.0f * oldHalfH;
            const float newHalfH = std::clamp(oldHalfH * std::pow(0.88f, notches), 0.25f, 150.0f);
            cameraOrthoHalfHeight_ = newHalfH;
            cameraTarget_.x = wxAnchor - (normX - 0.5f) * 2.0f * newHalfH * aspect;
            cameraTarget_.y = wyAnchor - (0.5f - normY) * 2.0f * newHalfH;
            cameraPos_.x = cameraTarget_.x;
            cameraPos_.y = cameraTarget_.y;
        }
    } else {
        float fx = cameraTarget_.x - cameraPos_.x;
        float fy = cameraTarget_.y - cameraPos_.y;
        float fz = cameraTarget_.z - cameraPos_.z;
        const float focusDist = std::clamp(std::sqrt(fx * fx + fy * fy + fz * fz), 0.35f, 300.0f);
        if (focusDist > 1e-4f) { fx /= focusDist; fy /= focusDist; fz /= focusDist; }
        else { fx = 0.0f; fy = 0.0f; fz = -1.0f; }

        float rx = -fz, ry = 0.0f, rz = fx;
        const float rl = std::sqrt(rx * rx + rz * rz);
        if (rl > 1e-4f) { rx /= rl; rz /= rl; } else { rx = 1.0f; rz = 0.0f; }
        const float ux = ry * fz - rz * fy;
        const float uy = rz * fx - rx * fz;
        const float uz = rx * fy - ry * fx;

        constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
        const float halfTan = std::tan(std::clamp(cameraFovDeg_, 20.0f, 110.0f) * 0.5f * kDegToRad);
        const float ndcX = (normX - 0.5f) * 2.0f;
        const float ndcY = (0.5f - normY) * 2.0f;
        float dxRay = fx + rx * (ndcX * halfTan * aspect) + ux * (ndcY * halfTan);
        float dyRay = fy + ry * (ndcX * halfTan * aspect) + uy * (ndcY * halfTan);
        float dzRay = fz + rz * (ndcX * halfTan * aspect) + uz * (ndcY * halfTan);
        const float rayLen = std::sqrt(dxRay * dxRay + dyRay * dyRay + dzRay * dzRay);
        if (rayLen > 1e-5f) { dxRay /= rayLen; dyRay /= rayLen; dzRay /= rayLen; }

        float refDist = focusDist;
        if (std::fabs(dyRay) > 0.04f) {
            const float tGround = -cameraPos_.y / dyRay;
            if (tGround > 0.35f && tGround < focusDist * 2.5f && tGround < 250.0f) {
                refDist = std::clamp(tGround, 0.5f, 250.0f);
            }
        }
        const float factor = std::pow(0.86f, notches);
        const float nextFocusDist = std::clamp(focusDist * factor, 0.35f, 300.0f);
        const float step = (notches > 0.0f && focusDist <= 0.36f)
            ? 0.0f
            : (refDist * (1.0f - factor));

        cameraPos_.x += dxRay * step;
        cameraPos_.y += dyRay * step;
        cameraPos_.z += dzRay * step;
        // Shift target laterally toward cursor ray while scaling orbit distance smoothly
        const float latStep = step;
        const float ax = cameraPos_.x + dxRay * (refDist - latStep) - (cameraTarget_.x + fx * (refDist - focusDist));
        const float ay = cameraPos_.y + dyRay * (refDist - latStep) - (cameraTarget_.y + fy * (refDist - focusDist));
        const float az = cameraPos_.z + dzRay * (refDist - latStep) - (cameraTarget_.z + fz * (refDist - focusDist));
        (void)ax; (void)ay; (void)az;
        cameraTarget_.x = cameraPos_.x + fx * nextFocusDist + (dxRay - fx) * step;
        cameraTarget_.y = cameraPos_.y + fy * nextFocusDist + (dyRay - fy) * step;
        cameraTarget_.z = cameraPos_.z + fz * nextFocusDist + (dzRay - fz) * step;
    }

    SyncEditorCameraToExternalHost();
    SyncOrientationCubeToUi();
    SyncHardwareGizmosToUi();
    RenderSceneViewportAndPublishTexture();
}

void StudioWorkbenchSession::HandleViewportKeyInput(std::uint16_t aeroKeyCode, std::uint8_t modifiers, bool isDown) {
    if (isDown) heldViewportKeys_.insert(aeroKeyCode);
    else heldViewportKeys_.erase(aeroKeyCode);

    bridge::ViewportInputEvent ev{};
    ev.kind = isDown ? bridge::ViewportInputEvent::Kind::KeyDown : bridge::ViewportInputEvent::Kind::KeyUp;
    ev.keyCode = aeroKeyCode;
    ev.modifiers = modifiers;
    ActiveViewportBridge().OnViewportInput(ev);
}

bool StudioWorkbenchSession::SyncSceneViewportSizeToLayout() {
    std::uint32_t targetW = config_.sceneViewportWidth;
    std::uint32_t targetH = config_.sceneViewportHeight;
    auto tryMeasureNode = [&](aero::VisualNodeId nid) -> bool {
        if (!nid.IsValid() || !appHost_.World().IsAlive(nid)) return false;
        const float lw = appHost_.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportWidth);
        const float lh = appHost_.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportHeight);
        if (lw >= 32.0f && lh >= 32.0f) {
            targetW = static_cast<std::uint32_t>(std::lround(lw));
            targetH = static_cast<std::uint32_t>(std::lround(lh));
            return true;
        }
        return false;
    };
    const bool sceneNodeVisible = IsVisualNodeTreeVisible(sceneViewportNodeId_);
    if (!(sceneNodeVisible && tryMeasureNode(sceneViewportNodeId_))) {
        if (xamlLiveBackdropEnabled_ &&
            (tryMeasureNode(xamlBackdropImageNodeId_) || tryMeasureNode(xamlCanvasHostNodeId_))) {
            // Sized to active XAML Live Backdrop canvas
        } else if (motionLiveBackdrop_ && tryMeasureNode(motionViewportNodeId_)) {
            // Sized to active Motion Live Backdrop canvas
        } else {
            (void)tryMeasureNode(sceneViewportNodeId_);
        }
    }
    const float dpi = std::max(1.0f, appHost_.WindowHost().DpiScale());
    const std::uint32_t physW = std::max(64u, static_cast<std::uint32_t>(std::lround(static_cast<float>(targetW) * dpi)));
    const std::uint32_t physH = std::max(64u, static_cast<std::uint32_t>(std::lround(static_cast<float>(targetH) * dpi)));
    const bool external = HasExternalRuntimeConnected();
    const bool liveGameOwnsSize = external && ActiveRuntimeBridge().IsRunning() && !pieCameraEjected_ &&
        (splitGameViewEnabled_ || IsVisualNodeTreeVisible(gameViewportNodeId_) || tearOff_.IsPaneTornOff("game_viewport"));
    // The external bridge exposes one frame for both views. During Play the
    // visible Game surface is the primary consumer, not a Scene/backdrop left open beside it.
    const bool sceneOwnsExternalSize = !liveGameOwnsSize &&
        (sceneNodeVisible || xamlLiveBackdropEnabled_ || motionLiveBackdrop_);
    const bool restoreSceneSize = external && sceneOwnsExternalSize && externalViewportUsesGameSize_;
    const bool layoutChanged = physW != sceneViewportW_ || physH != sceneViewportH_;
    if (!layoutChanged && !restoreSceneSize) return false;
    sceneViewportW_ = physW;
    sceneViewportH_ = physH;
    if (external && !sceneOwnsExternalSize && IsGameViewportVisible()) return layoutChanged;

    void* nativeDev = nullptr;
    (void)HostSupportsD3D11ZeroCopy(appHost_, &nativeDev, nullptr);

    bridge::ViewportResizeDesc desc{};
    desc.logicalWidth = targetW;
    desc.logicalHeight = targetH;
    desc.physicalWidth = physW;
    desc.physicalHeight = physH;
    desc.dpiScale = dpi;
    if (const aero::IRenderContext* ctx = appHost_.WindowHost().RenderContext()) {
        desc.hostUiBackend = ctx->Kind();
    }
    desc.hostNativeDevice = nativeDev;
    if (external) {
        externalViewportUsesGameSize_ = false;
        lastExternalFrameCache_ = {};
        lastExternalFramePollFrame_.reset();
    }
    ActiveViewportBridge().OnViewportResized(desc);
    return layoutChanged;
}

bool StudioWorkbenchSession::IsGameViewportVisible() const noexcept {
    return config_.headless || splitGameViewEnabled_ || IsVisualNodeTreeVisible(gameViewportNodeId_) ||
        IsVisualNodeTreeVisible(cameraPipImageNodeId_) || tearOff_.IsPaneTornOff("game_viewport");
}

bool StudioWorkbenchSession::SyncGameViewportSizeToLayout() {
    float stageW = static_cast<float>(config_.sceneViewportWidth);
    float stageH = static_cast<float>(config_.sceneViewportHeight);
    if (gameViewportStageNodeId_.IsValid() && appHost_.World().IsAlive(gameViewportStageNodeId_)) {
        const float lw = appHost_.World().GetLayoutRectScalar(gameViewportStageNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
        const float lh = appHost_.World().GetLayoutRectScalar(gameViewportStageNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
        if (lw >= 32.0f && lh >= 32.0f) {
            stageW = lw;
            stageH = lh;
        }
    }
    const bool isFree = (gameViewportPreset_ == GameViewportPreset::FreeAspect);
    float fittedW = stageW;
    float fittedH = stageH;
    FitAspectInside(stageW, stageH, GamePresetTargetAspect(gameViewportPreset_), fittedW, fittedH);

    const std::uint32_t targetW = std::max(64u, static_cast<std::uint32_t>(std::lround(fittedW)));
    const std::uint32_t targetH = std::max(64u, static_cast<std::uint32_t>(std::lround(fittedH)));
    const float dpi = std::max(1.0f, appHost_.WindowHost().DpiScale());
    // Request the physical extent of the displayed pane, without rounding twice
    // at fractional DPI. Explicit resolution presets intentionally render separately.
    const float compositorDpi = appHost_.WindowHost().Mode() == aero::NativeWindowMode::Win32GdiSoftware
        ? 1.0f : dpi;
    const auto physicalPixels = [compositorDpi](float logical) {
        return static_cast<std::uint32_t>(std::lround(std::clamp(logical * compositorDpi, 64.0f, 4096.0f)));
    };
    std::uint32_t physW = physicalPixels(fittedW);
    std::uint32_t physH = physicalPixels(fittedH);
    if (gameViewportPreset_ == GameViewportPreset::Res1920x1080) {
        physW = 1920u;
        physH = 1080u;
    } else if (gameViewportPreset_ == GameViewportPreset::Res1280x720) {
        physW = 1280u;
        physH = 720u;
    }

    const bool layoutChanged = physW != gameViewportW_ || physH != gameViewportH_;
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        if (layoutChanged || isFree != lastGameUiFree_ ||
            std::fabs(fittedW - lastGameUiW_) > 0.5f ||
            std::fabs(fittedH - lastGameUiH_) > 0.5f) {
            lastGameUiFree_ = isFree;
            lastGameUiW_ = fittedW;
            lastGameUiH_ = fittedH;
            const std::string label = GamePresetLabel(gameViewportPreset_);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetGameViewportFrame",
                {aero::UnifiedValue{aero::FloatValue{fittedW}},
                 aero::UnifiedValue{aero::FloatValue{fittedH}},
                 aero::UnifiedValue{isFree},
                 aero::UnifiedValue{aero::StringValue{std::string_view{label}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(physW)},
                 aero::UnifiedValue{static_cast<std::int64_t>(physH)}});
        }
    }

    const bool external = HasExternalRuntimeConnected();
    const bool liveGameOwnsSize = external && ActiveRuntimeBridge().IsRunning() && !pieCameraEjected_ &&
        (splitGameViewEnabled_ || IsVisualNodeTreeVisible(gameViewportNodeId_) || tearOff_.IsPaneTornOff("game_viewport"));
    const bool externalGameOwnsSize = external && IsGameViewportVisible() &&
        (liveGameOwnsSize ||
            (!IsVisualNodeTreeVisible(sceneViewportNodeId_) && !xamlLiveBackdropEnabled_ && !motionLiveBackdrop_));
    // F5 and inline Live share the runner, but have separate layout caches.
    // Reclaim the target on hand-off even if neither pane has changed size.
    const auto* localHost = !external && !xamlInlinePreviewActive_ && uiPreviewRunner_
        ? uiPreviewRunner_->SandboxUiHost() : nullptr;
    const bool restoreLocalSize = localHost && (localHost->Config().viewportWidth != physW ||
                                                localHost->Config().viewportHeight != physH);
    if (!layoutChanged && !restoreLocalSize && !(externalGameOwnsSize && !externalViewportUsesGameSize_)) return false;
    gameViewportW_ = physW;
    gameViewportH_ = physH;

    const bool shouldResizePreviewBridge = (!external && !xamlInlinePreviewActive_) || externalGameOwnsSize;
    if (shouldResizePreviewBridge) {
        if (auto* previewVp = ActiveRuntimeBridge().PreviewViewportBridge()) {
            void* nativeDev = nullptr;
            (void)HostSupportsD3D11ZeroCopy(appHost_, &nativeDev, nullptr);
            bridge::ViewportResizeDesc desc{};
            desc.logicalWidth = targetW;
            desc.logicalHeight = targetH;
            desc.physicalWidth = physW;
            desc.physicalHeight = physH;
            desc.dpiScale = dpi;
            if (const auto* renderer = appHost_.WindowHost().RenderContext()) {
                desc.hostUiBackend = renderer->Kind();
            }
            desc.hostNativeDevice = nativeDev;
            if (externalGameOwnsSize) {
                externalViewportUsesGameSize_ = true;
                lastExternalFrameCache_ = {};
                lastExternalFramePollFrame_.reset();
            }
            previewVp->OnViewportResized(desc);
        }
    }
    return layoutChanged || restoreLocalSize;
}

bool StudioWorkbenchSession::SyncXamlPreviewViewportSizeToLayout() {
    // The general layout pass also visits hidden surfaces. A collapsed inline
    // editor must never overwrite the Game viewport's active render target.
    if (!uiPreviewRunner_ || !xamlInlinePreviewActive_) return false;
    std::uint32_t targetW = config_.sceneViewportWidth;
    std::uint32_t targetH = config_.sceneViewportHeight;
    if (xamlPreviewSurfaceNodeId_.IsValid() && appHost_.World().IsAlive(xamlPreviewSurfaceNodeId_)) {
        const float lw = appHost_.World().GetLayoutRectScalar(xamlPreviewSurfaceNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
        const float lh = appHost_.World().GetLayoutRectScalar(xamlPreviewSurfaceNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
        if (lw >= 32.0f && lh >= 32.0f) {
            targetW = static_cast<std::uint32_t>(std::lround(lw));
            targetH = static_cast<std::uint32_t>(std::lround(lh));
        }
    }
    const float dpi = std::max(1.0f, appHost_.WindowHost().DpiScale());
    const std::uint32_t physW = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(targetW) * dpi)), 64u, 4096u);
    const std::uint32_t physH = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(targetH) * dpi)), 64u, 4096u);
    const auto* localHost = uiPreviewRunner_->SandboxUiHost();
    if (physW == xamlPreviewViewportW_ && physH == xamlPreviewViewportH_ && localHost &&
        localHost->Config().viewportWidth == physW && localHost->Config().viewportHeight == physH) {
        return false;
    }
    xamlPreviewViewportW_ = physW;
    xamlPreviewViewportH_ = physH;

    void* nativeDev = nullptr;
    (void)HostSupportsD3D11ZeroCopy(appHost_, &nativeDev, nullptr);
    bridge::ViewportResizeDesc desc{};
    desc.logicalWidth = targetW;
    desc.logicalHeight = targetH;
    desc.physicalWidth = physW;
    desc.physicalHeight = physH;
    desc.dpiScale = dpi;
    desc.hostNativeDevice = nativeDev;
    if (nativeDev != nullptr) desc.hostUiBackend = aero::BackendKind::D3D11;
    else if (HostSupportsOpenGlZeroCopy(appHost_)) desc.hostUiBackend = aero::BackendKind::OpenGL;
    uiPreviewRunner_->OnViewportResized(desc);
    return true;
}

bool StudioWorkbenchSession::SyncSequencerViewportSizeToLayout() {
    std::uint32_t targetW = config_.sceneViewportWidth;
    std::uint32_t targetH = config_.sceneViewportHeight;
    if (sequencerViewportNodeId_.IsValid() && appHost_.World().IsAlive(sequencerViewportNodeId_)) {
        const float lw = appHost_.World().GetLayoutRectScalar(sequencerViewportNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
        const float lh = appHost_.World().GetLayoutRectScalar(sequencerViewportNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
        if (lw >= 32.0f && lh >= 32.0f) {
            targetW = static_cast<std::uint32_t>(std::lround(lw));
            targetH = static_cast<std::uint32_t>(std::lround(lh));
        }
    }
    const float dpi = std::max(1.0f, appHost_.WindowHost().DpiScale());
    const std::uint32_t physW = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(targetW) * dpi)), 64u, 2048u);
    const std::uint32_t physH = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(targetH) * dpi)), 64u, 2048u);
    if (physW == sequencerViewportW_ && physH == sequencerViewportH_) {
        return false;
    }
    sequencerViewportW_ = physW;
    sequencerViewportH_ = physH;
    return true;
}

bool StudioWorkbenchSession::SyncMotionViewportSizeToLayout() {
    std::uint32_t targetW = config_.sceneViewportWidth;
    std::uint32_t targetH = config_.sceneViewportHeight;
    if (motionViewportNodeId_.IsValid() && appHost_.World().IsAlive(motionViewportNodeId_)) {
        const float lw = appHost_.World().GetLayoutRectScalar(motionViewportNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
        const float lh = appHost_.World().GetLayoutRectScalar(motionViewportNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
        if (lw >= 32.0f && lh >= 32.0f) {
            targetW = static_cast<std::uint32_t>(std::lround(lw));
            targetH = static_cast<std::uint32_t>(std::lround(lh));
        }
    }
    const float dpi = std::max(1.0f, appHost_.WindowHost().DpiScale());
    const std::uint32_t physW = std::clamp(static_cast<std::uint32_t>(std::lround(static_cast<float>(targetW) * dpi)), 64u, 2048u);
    const std::uint32_t physH = std::clamp(static_cast<std::uint32_t>(std::lround(static_cast<float>(targetH) * dpi)), 64u, 2048u);
    if (physW == motionViewportW_ && physH == motionViewportH_) {
        return false;
    }
    motionViewportW_ = physW;
    motionViewportH_ = physH;
    return true;
}

void StudioWorkbenchSession::RenderMotionViewportIfNeeded(bool forceRender) {
    if (!motionEditor_.IsLoaded()) return;
    const bool visible = config_.headless ||
        IsVisualNodeTreeVisible(motionViewportNodeId_) ||
        tearOff_.IsPaneTornOff("motion") ||
        (activeEditorMode_ == EditorContextMode::Motion && tearOff_.IsPaneTornOff("document_stage"));
    if (!forceRender && !visible && lastPublishedMotionRevision_ != 0u) {
        return;
    }
    const bool sizeChanged = SyncMotionViewportSizeToLayout();
    const std::uint64_t patchRev = motionEditor_.GetSummary().patchRevision;
    if (!forceRender && !sizeChanged && lastPublishedMotionRevision_ != 0u &&
        lastMotionRenderedFrame_ == frameCounter_ && patchRev == lastPublishedMotionPatchRevision_) {
        return;
    }
    if (forceRender || sizeChanged || lastPublishedMotionRevision_ == 0u ||
        patchRev != lastPublishedMotionPatchRevision_ || motionEditor_.IsPlaying()) {
        (void)RenderMotionViewportAndPublishTexture();
    }
}

void StudioWorkbenchSession::RenderSceneViewportAndPublishTexture() {
    RenderSceneViewportIfNeeded(true);
}

void StudioWorkbenchSession::RenderSceneViewportIfNeeded(bool forceRender) {
    // Let the popup render using the current viewport texture. The pending selection
    // will refresh the viewport along with the other selection-dependent controls.
    if (!forceRender && sceneSelectionUiFrame_ != 0u && !deferSceneSelectionForOutlinerMenu_) return;
    const bool external = HasExternalRuntimeConnected();
    const bool visible = config_.headless ||
        xamlLiveBackdropEnabled_ ||
        motionLiveBackdrop_ ||
        IsVisualNodeTreeVisible(sceneViewportNodeId_) ||
        IsVisualNodeTreeVisible(xamlBackdropImageNodeId_) ||
        tearOff_.IsPaneTornOff("viewport");
    if (!external) ActiveViewportBridge().OnViewportVisibilityChanged(visible);
    if (!forceRender && !visible && (external || lastPublishedSceneRevision_ != 0u)) {
        return;
    }

    (void)SyncSceneViewportSizeToLayout();

    // Evaluate [SceneGizmo] editor plugins into local StudioGizmoDrawList
    lastPluginGizmos_.Clear();
    if (!pluginRegistry_.SceneGizmos().empty()) {
        std::vector<std::string> attachedTypes;
        if (const auto* selNode = schemaDoc_.FindTreeNode(selectedEntityId_)) {
            attachedTypes = selNode->attachedCardIds;
        }
        (void)pluginRegistry_.InvokeSceneGizmos(lastPluginGizmos_, selectedEntityId_, attachedTypes);
    }

    if (!HasExternalRuntimeConnected() &&
        backdropSurface_.GetStyle() != bridge::StageBackdropSurface::Style::ReferenceImage) {
        ClearTimelinePreviewOnContextChange();
        // Only the software scene renderer sees the transient property layer.
        struct RestorePreviewProperties {
            bridge::SchemaDocumentModel& document;
            const bridge::SchemaDocumentModel::PreviewProperties* previous;
            ~RestorePreviewProperties() { document.SetRenderPreviewProperties(previous); }
        } previewScope{schemaDoc_, schemaDoc_.SetRenderPreviewProperties(
            timelinePreviewProperties_.empty() ? nullptr : &timelinePreviewProperties_)};
        const std::uint32_t vpW = std::clamp<std::uint32_t>(sceneViewportW_, 64u, 2048u);
        const std::uint32_t vpH = std::clamp<std::uint32_t>(sceneViewportH_, 64u, 2048u);
        std::uint64_t stateHash = 14695981039346656037ull;
        auto mix = [&](std::uint64_t v) noexcept {
            stateHash ^= v;
            stateHash *= 1099511628211ull;
        };
        auto mixFloat = [&](float fv) noexcept {
            std::uint32_t bits = 0u;
            std::memcpy(&bits, &fv, sizeof(bits));
            mix(bits);
        };
        mix(vpW);
        mix(vpH);
        mix(selectedEntityId_);
        mix(activeEditorMode_ == EditorContextMode::Scene ? 1u : 0u);
        mix(cameraOrtho2D_ ? 1u : 0u);
        mixFloat(cameraPos_.x);
        mixFloat(cameraPos_.y);
        mixFloat(cameraPos_.z);
        mixFloat(cameraTarget_.x);
        mixFloat(cameraTarget_.y);
        mixFloat(cameraTarget_.z);
        mixFloat(cameraFovDeg_);
        mixFloat(cameraOrthoHalfHeight_);
        mix(drawWorldGrid_ ? 1u : 0u);
        mix(rect2DGizmoMode_ ? 1u : 0u);
        mix(static_cast<std::uint64_t>(shadingMode_));
        mix(static_cast<std::uint64_t>(gizmoMode_));
        mix(navMeshGizmosEnabled_ ? 1u : 0u);
        mix(tilemapDimInactiveLayers_ ? 1u : 0u);
        mix(static_cast<std::uint64_t>(tilemapDebugOverlayMode_));
        mix(selectedEntityId_);
        mix(bakedNavMeshCellCount_);
        mix(transactionBus_.Revision());
        mix(timelinePreviewRevision_);
        for (const auto& [lk, lv] : tilemapLayerVisibleByIdx_) {
            mix(static_cast<std::uint64_t>(lk * 31 + (lv ? 1 : 0)));
        }
        mix(static_cast<std::uint64_t>(std::hash<std::string>{}(activeScenePath_.generic_string())));

        if (!forceRender && stateHash == lastSoftwareSceneHash_ && !lastSceneTearOffRgba_.empty()) {
            return;
        }
        lastSoftwareSceneHash_ = stateHash;

        std::vector<std::uint8_t> rgba(static_cast<std::size_t>(vpW) * vpH * 4u, 0u);
        for (std::uint32_t y = 0u; y < vpH; ++y) {
            const float ty = static_cast<float>(y) / static_cast<float>(std::max<std::uint32_t>(vpH, 1u));
            const std::uint8_t r = static_cast<std::uint8_t>(16.0f + ty * 12.0f);
            const std::uint8_t g = static_cast<std::uint8_t>(22.0f + ty * 16.0f);
            const std::uint8_t b = static_cast<std::uint8_t>(34.0f + ty * 22.0f);
            for (std::uint32_t x = 0u; x < vpW; ++x) {
                const std::size_t off = (static_cast<std::size_t>(y) * vpW + x) * 4u;
                rgba[off + 0u] = r;
                rgba[off + 1u] = g;
                rgba[off + 2u] = b;
                rgba[off + 3u] = 255u;
            }
        }

        std::vector<bridge::SchemaTreeNode> nodes;
        schemaDoc_.EnumerateTreeNodes(nodes);
        const bool wireframeOnly = (shadingMode_ == StudioShadingMode::Wireframe);

        if (cameraOrtho2D_) {
            const float cx0 = static_cast<float>(vpW) * 0.5f;
            const float cy0 = static_cast<float>(vpH) * 0.5f;
            const float safeHalfH = std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f);
            const float pxPerUnit = static_cast<float>(vpH) / (2.0f * safeHalfH);
            if (drawWorldGrid_ && !SceneHasAnyTilemap(schemaDoc_)) {
                const float gridStep = (pxPerUnit < 10.0f) ? 4.0f : ((pxPerUnit < 22.0f) ? 2.0f : 1.0f);
                const float halfWorldW = (static_cast<float>(vpW) * 0.5f) / std::max(1.0f, pxPerUnit);
                const int gxMin = static_cast<int>(std::floor((cameraTarget_.x - halfWorldW) / gridStep)) - 1;
                const int gxMax = static_cast<int>(std::ceil((cameraTarget_.x + halfWorldW) / gridStep)) + 1;
                const int gyMin = static_cast<int>(std::floor((cameraTarget_.y - safeHalfH) / gridStep)) - 1;
                const int gyMax = static_cast<int>(std::ceil((cameraTarget_.y + safeHalfH) / gridStep)) + 1;
                for (int gi = gxMin; gi <= gxMax; ++gi) {
                    const float wx = static_cast<float>(gi) * gridStep;
                    const float sx = cx0 + (wx - cameraTarget_.x) * pxPerUnit;
                    const StudioColor c = (gi == 0) ? StudioColor{0.25f, 0.48f, 0.72f, 0.85f}
                                                     : ((gi % 4 == 0) ? StudioColor{0.20f, 0.31f, 0.48f, 0.7f}
                                                                      : StudioColor{0.13f, 0.19f, 0.30f, 0.55f});
                    DrawRgbaLine(rgba, vpW, vpH, sx, 0.0f, sx, static_cast<float>(vpH), c, 1);
                }
                for (int gj = gyMin; gj <= gyMax; ++gj) {
                    const float wy = static_cast<float>(gj) * gridStep;
                    const float sy = cy0 - (wy - cameraTarget_.y) * pxPerUnit;
                    const StudioColor c = (gj == 0) ? StudioColor{0.25f, 0.48f, 0.72f, 0.85f}
                                                     : ((gj % 4 == 0) ? StudioColor{0.20f, 0.31f, 0.48f, 0.7f}
                                                                      : StudioColor{0.13f, 0.19f, 0.30f, 0.55f});
                    DrawRgbaLine(rgba, vpW, vpH, 0.0f, sy, static_cast<float>(vpW), sy, c, 1);
                }
            }

            // Persistent bounded texture & .import cache for crisp 2D software preview
            auto loadCachedTex = [&](const std::string& relPath) -> const SoftwareViewportTexCacheEntry* {
                return LoadCachedViewportTexture(relPath);
            };
            auto blitUvSubrect = [&](const bridge::StudioImageData& img,
                                     float u0, float v0, float u1, float v1,
                                     float x0f, float y0f, float x1f, float y1f,
                                     const StudioColor& tint) {
                BlitUvSubrectToRgba(rgba, vpW, vpH, img, u0, v0, u1, v1, x0f, y0f, x1f, y1f, tint);
            };

            // Cache parsed .atileset documents per render frame
            std::unordered_map<std::string, TileSetDocument> frameTileSetCache;
            auto getCachedTileSet = [&](const TilemapDocInfo& tm) -> const TileSetDocument* {
                const std::string& p = !tm.tileSetPath.empty() ? tm.tileSetPath : tm.tilesetPath;
                if (p.size() <= 9u || p.rfind(".atileset") != p.size() - 9u) return nullptr;
                auto it = frameTileSetCache.find(p);
                if (it != frameTileSetCache.end()) return &it->second;
                std::filesystem::path absP;
                if (const auto* rec = assetDb_.FindByRelativePath(p)) absP = rec->absolutePath;
                else if (!assetDb_.ProjectRoot().empty()) absP = assetDb_.ProjectRoot() / U8Path(p);
                TileSetDocument ts{};
                if (!absP.empty() && ts.LoadFromFile(absP, nullptr)) {
                    return &frameTileSetCache.emplace(p, std::move(ts)).first->second;
                }
                return nullptr;
            };

            auto drawSingleTileGrid = [&](
                std::uint64_t layerEntityId,
                const TilemapDocInfo& tm,
                float sx,
                float sy,
                float scX,
                float scY,
                const std::vector<int>& cells,
                bool isOverlayLayer,
                int layerKind) {
                const TileSetDocument* tsDoc = getCachedTileSet(tm);
                const SoftwareViewportTexCacheEntry* fallbackTex = (!tsDoc && !tm.tilesetPath.empty()) ? loadCachedTex(tm.tilesetPath) : nullptr;
                const int fbCols = std::max(1, tm.tilesetCols);
                const int fbRows = std::max(1, tm.tilesetRows);
                const float effCw = tm.EffectiveCellW() * scX;
                const float effCh = tm.EffectiveCellH() * scY;
                const float cellPxW = effCw * pxPerUnit;
                const float cellPxH = effCh * pxPerUnit;
                const bool dimLayer = tilemapDimInactiveLayers_ && tilemapBrushEnabled_ && selectedEntityId_ != 0u &&
                    layerEntityId != 0u && layerEntityId != selectedEntityId_ &&
                    layerKind == 0;
                const float dimAlpha = dimLayer ? 0.36f : 1.0f;

                auto drawCell = [&](int tx, int ty, int tid, std::uint32_t flg) {
                    if (tid <= 0) return;
                    float lx = 0.0f, ly = 0.0f;
                    TileGridCellToLocalXY(tm.gridShape, effCw, effCh, tx, ty, lx, ly);
                    const int elev = TileCellFlagBits::Elevation(flg);
                    const float elevLiftPx = static_cast<float>(elev) * tm.elevationStepY * scY * pxPerUnit;
                    const float cxPx = sx + lx * pxPerUnit;
                    const float cyPx = sy - ly * pxPerUnit - elevLiftPx;
                    const float rx0 = cxPx - cellPxW * 0.5f;
                    const float ry0 = cyPx - cellPxH * 0.5f;
                    if (rx0 + cellPxW < 0.0f || rx0 > static_cast<float>(vpW) ||
                        ry0 + cellPxH < 0.0f || ry0 > static_cast<float>(vpH)) {
                        return;
                    }
                    StudioColor tint = tm.color;
                    tint.a *= dimAlpha;
                    if (isOverlayLayer || layerKind >= 3) {
                        StudioColor ovCol{0.96f, 0.68f, 0.16f, 0.42f * dimAlpha};
                        if (layerKind == 4) ovCol = StudioColor{0.10f, 0.12f, 0.22f, 0.65f * dimAlpha};
                        else if (layerKind == 5) ovCol = StudioColor{0.22f, 0.72f, 0.96f, 0.44f * dimAlpha};
                        else if (tid == 1) ovCol = StudioColor{0.15f, 0.85f, 0.45f, 0.42f * dimAlpha};
                        else if (tid == 2) ovCol = StudioColor{0.94f, 0.25f, 0.30f, 0.48f * dimAlpha};
                        else if (tid == 3) ovCol = StudioColor{0.94f, 0.25f, 0.34f, 0.46f * dimAlpha};
                        const bool isShapeLayer = (layerKind == 1 || layerKind == 2 || layerKind == 3 || layerKind == 5);
                        const int navShape = isShapeLayer ? TileCellFlagBits::NavShape(flg) : 0;
                        const bool navInv = isShapeLayer && TileCellFlagBits::NavInvert(flg);
                        const bool hasCustomNavPoly = (isShapeLayer && layerEntityId != 0u &&
                            !schemaDoc_.GetPropertyValue(layerEntityId, "TilemapLayer", NavPolyPropKey(tx, ty)).empty());
                        if (isShapeLayer && (navShape != 0 || navInv || hasCustomNavPoly)) {
                            bool effInv = false;
                            const auto normPoly = ReadCellEffectiveNavPolygon(schemaDoc_, layerEntityId, tx, ty, flg, effInv);
                            if (normPoly.size() >= 3u) {
                                std::vector<Pt2D> sPts;
                                sPts.reserve(normPoly.size());
                                for (const auto& np : normPoly) {
                                    sPts.push_back(Pt2D{rx0 + np.x * cellPxW, ry0 + (1.0f - np.y) * cellPxH});
                                }
                                if (effInv) {
                                    FillRgbaRect(rgba, vpW, vpH, rx0 + 1.0f, ry0 + 1.0f, rx0 + cellPxW - 1.0f, ry0 + cellPxH - 1.0f,
                                                 StudioColor{0.15f, 0.85f, 0.45f, 0.26f * dimAlpha});
                                    FillRgbaConvexQuad(rgba, vpW, vpH, sPts.data(), static_cast<int>(sPts.size()),
                                                       StudioColor{0.94f, 0.25f, 0.30f, 0.48f * dimAlpha});
                                } else {
                                    FillRgbaConvexQuad(rgba, vpW, vpH, sPts.data(), static_cast<int>(sPts.size()), ovCol);
                                }
                            } else {
                                FillRgbaRect(rgba, vpW, vpH, rx0 + 1.0f, ry0 + 1.0f, rx0 + cellPxW - 1.0f, ry0 + cellPxH - 1.0f, ovCol);
                            }
                        } else {
                            FillRgbaRect(rgba, vpW, vpH, rx0 + 1.0f, ry0 + 1.0f, rx0 + cellPxW - 1.0f, ry0 + cellPxH - 1.0f, ovCol);
                        }
                    } else if (tsDoc && !wireframeOnly) {
                        int srcId = TileCellFlagBits::SourceId(flg);
                        if (srcId <= 0) srcId = -1;
                        float uv[4]{0.0f, 0.0f, 1.0f, 1.0f};
                        int resolvedSrc = 0;
                        const int animTid = tsDoc->ResolveAnimatedTileId(tid, 0.0);
                        const TileSetSource* src = nullptr;
                        if (tsDoc->ResolveTileUv(animTid, srcId, 0, 0, resolvedSrc, uv)) {
                            src = tsDoc->FindSource(resolvedSrc);
                        }
                        const SoftwareViewportTexCacheEntry* sTex = (src && !src->path.empty()) ? loadCachedTex(src->path) : nullptr;
                        if (sTex) {
                            (void)tsDoc->ResolveTileUv(animTid, srcId, static_cast<int>(sTex->img.width), static_cast<int>(sTex->img.height), resolvedSrc, uv);
                            if (TileCellFlagBits::FlipH(flg)) std::swap(uv[0], uv[2]);
                            if (TileCellFlagBits::FlipV(flg)) std::swap(uv[1], uv[3]);
                            blitUvSubrect(sTex->img, uv[0], uv[1], uv[2], uv[3], rx0, ry0, rx0 + cellPxW, ry0 + cellPxH, tint);
                        } else {
                            FillRgbaRect(rgba, vpW, vpH, rx0 + 1.0f, ry0 + 1.0f, rx0 + cellPxW - 1.0f, ry0 + cellPxH - 1.0f, tint);
                        }
                    } else if (fallbackTex && !wireframeOnly) {
                        const int zIdx = std::max(0, tid - 1);
                        const int tc = zIdx % fbCols;
                        const int tr = (zIdx / fbCols) % fbRows;
                        float u0 = static_cast<float>(tc) / static_cast<float>(fbCols);
                        float v0 = static_cast<float>(tr) / static_cast<float>(fbRows);
                        float u1 = static_cast<float>(tc + 1) / static_cast<float>(fbCols);
                        float v1 = static_cast<float>(tr + 1) / static_cast<float>(fbRows);
                        if (TileCellFlagBits::FlipH(flg)) std::swap(u0, u1);
                        if (TileCellFlagBits::FlipV(flg)) std::swap(v0, v1);
                        blitUvSubrect(fallbackTex->img, u0, v0, u1, v1, rx0, ry0, rx0 + cellPxW, ry0 + cellPxH, tint);
                    } else {
                        static constexpr StudioColor kPalette[5] = {
                            {0.16f, 0.56f, 0.78f, 0.90f},
                            {0.18f, 0.68f, 0.48f, 0.90f},
                            {0.24f, 0.42f, 0.66f, 0.90f},
                            {0.58f, 0.34f, 0.82f, 0.90f},
                            {0.86f, 0.52f, 0.22f, 0.90f},
                        };
                        StudioColor c = kPalette[static_cast<std::size_t>((tid - 1) % 5)];
                        c.r *= tint.r; c.g *= tint.g; c.b *= tint.b; c.a *= tint.a;
                        FillRgbaRect(rgba, vpW, vpH, rx0 + 1.0f, ry0 + 1.0f, rx0 + cellPxW - 1.0f, ry0 + cellPxH - 1.0f, c);
                    }

                    // Debug Heatmap Overlays (Walkable=1, Buildable=2, Elevation=3)
                    if (tilemapDebugOverlayMode_ > 0 && tilemapDebugOverlayMode_ <= 3 && layerKind == 0) {
                        StudioColor dbgCol{0.2f, 0.85f, 0.4f, 0.42f};
                        const TileSetTileDef* td = tsDoc ? tsDoc->FindTile(tid) : nullptr;
                        if (tilemapDebugOverlayMode_ == 1) {
                            const bool ok = td ? td->walkable : true;
                            dbgCol = ok ? StudioColor{0.12f, 0.88f, 0.42f, 0.38f} : StudioColor{0.94f, 0.22f, 0.28f, 0.48f};
                        } else if (tilemapDebugOverlayMode_ == 2) {
                            const bool ok = td ? td->buildable : true;
                            dbgCol = ok ? StudioColor{0.14f, 0.78f, 0.96f, 0.38f} : StudioColor{0.94f, 0.36f, 0.22f, 0.46f};
                        } else if (tilemapDebugOverlayMode_ == 3) {
                            const float et = std::clamp((static_cast<float>(elev) + 4.0f) / 10.0f, 0.0f, 1.0f);
                            dbgCol = StudioColor{et, 0.45f + 0.4f * (1.0f - std::fabs(et - 0.5f)), 1.0f - et, 0.45f};
                        }
                        FillRgbaRect(rgba, vpW, vpH, rx0 + 1.0f, ry0 + 1.0f, rx0 + cellPxW - 1.0f, ry0 + cellPxH - 1.0f, dbgCol);
                    }
                };

                bool drewAnyCell = false;
                if (layerEntityId != 0u && tm.isLayerEntity) {
                    std::vector<TileChunk16Data> chunks;
                    EnumerateTilemapLayerChunks(schemaDoc_, layerEntityId, chunks);
                    if (!chunks.empty()) {
                        for (const auto& ch : chunks) {
                            for (int ly = 0; ly < 16; ++ly) {
                                for (int lx = 0; lx < 16; ++lx) {
                                    const std::size_t ci = static_cast<std::size_t>(ly * 16 + lx);
                                    if (ch.tileIds[ci] <= 0) continue;
                                    drewAnyCell = true;
                                    drawCell(ch.cx * 16 + lx, ch.cy * 16 + ly, ch.tileIds[ci], ch.flags[ci]);
                                }
                            }
                            if (tilemapDebugOverlayMode_ == 4) {
                                const float bx0 = sx + static_cast<float>(ch.cx * 16) * cellPxW;
                                const float bx1 = sx + static_cast<float>((ch.cx + 1) * 16) * cellPxW;
                                const float by0 = sy - static_cast<float>((ch.cy + 1) * 16) * cellPxH;
                                const float by1 = sy - static_cast<float>(ch.cy * 16) * cellPxH;
                                const StudioColor cc{0.96f, 0.82f, 0.22f, 0.85f};
                                DrawRgbaLine(rgba, vpW, vpH, bx0, by0, bx1, by0, cc, 1);
                                DrawRgbaLine(rgba, vpW, vpH, bx1, by0, bx1, by1, cc, 1);
                                DrawRgbaLine(rgba, vpW, vpH, bx1, by1, bx0, by1, cc, 1);
                                DrawRgbaLine(rgba, vpW, vpH, bx0, by1, bx0, by0, cc, 1);
                            }
                        }
                    }
                }
                if (!drewAnyCell) {
                    for (int ty = 0; ty < tm.height; ++ty) {
                        for (int tx = 0; tx < tm.width; ++tx) {
                            const std::size_t cIdx = static_cast<std::size_t>(ty * tm.width + tx);
                            if (cIdx >= cells.size() || cells[cIdx] <= 0) continue;
                            drewAnyCell = true;
                            drawCell(tx, ty, cells[cIdx], 0u);
                        }
                    }
                }
                if (!drewAnyCell) {
                    const float gx1 = sx + static_cast<float>(tm.width) * cellPxW;
                    const float gy0 = sy - static_cast<float>(tm.height) * cellPxH;
                    DrawRgbaLine(rgba, vpW, vpH, sx, gy0, gx1, gy0, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                    DrawRgbaLine(rgba, vpW, vpH, gx1, gy0, gx1, sy, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                    DrawRgbaLine(rgba, vpW, vpH, gx1, sy, sx, sy, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                    DrawRgbaLine(rgba, vpW, vpH, sx, sy, sx, gy0, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                }
            };

            // Pre-pass: render all active TilemapLayer entities sorted by (SortingOrder, documentOrder)
            struct SortedTileLayerDraw {
                int sortOrder = 0;
                std::size_t docIndex = 0u;
                std::uint64_t nodeId = 0u;
            };
            std::vector<SortedTileLayerDraw> layerDraws;
            for (std::size_t ni = 0u; ni < nodes.size(); ++ni) {
                const auto& n = nodes[ni];
                if (!IsNodeHierarchyActive(schemaDoc_, n.nodeId)) continue;
                if (std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "TilemapLayer") != n.attachedCardIds.end()) {
                    const TilemapDocInfo tmi = ReadTilemapDocInfo(schemaDoc_, n.nodeId);
                    if (tmi.layerKind == 0) layerDraws.push_back({tmi.sortingOrder, ni, n.nodeId});
                }
            }
            std::stable_sort(layerDraws.begin(), layerDraws.end(), [](const SortedTileLayerDraw& a, const SortedTileLayerDraw& b) {
                if (a.sortOrder != b.sortOrder) return a.sortOrder < b.sortOrder;
                return a.docIndex < b.docIndex;
            });
            for (const auto& ld : layerDraws) {
                const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, ld.nodeId);
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                (void)ComputeNodeWorldPos(schemaDoc_, ld.nodeId, wx, wy, wz);
                float scX = 1.0f, scY = 1.0f;
                ReadNodeWorldScaleXY(schemaDoc_, ld.nodeId, scX, scY);
                const float lsx = cx0 + (wx - cameraTarget_.x) * pxPerUnit;
                const float lsy = cy0 - (wy - cameraTarget_.y) * pxPerUnit;
                const std::vector<int> cells = ReadTilemapLayerCells(schemaDoc_, ld.nodeId, 0, tm.width * tm.height);
                drawSingleTileGrid(ld.nodeId, tm, lsx, lsy, scX, scY, cells, false, 0);
            }

            float selX = cx0, selY = cy0;
            for (const auto& n : nodes) {
                if (!IsNodeHierarchyActive(schemaDoc_, n.nodeId)) continue;
                float wx = 0.0f, wy = 0.0f, wz = 0.0f;
                (void)ComputeNodeWorldPos(schemaDoc_, n.nodeId, wx, wy, wz);
                const float sx = cx0 + (wx - cameraTarget_.x) * pxPerUnit;
                const float sy = cy0 - (wy - cameraTarget_.y) * pxPerUnit;
                if (n.nodeId == selectedEntityId_) { selX = sx; selY = sy; }

                const auto hasCard = [&](std::string_view cid) {
                    return std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), cid) != n.attachedCardIds.end();
                };
                if (hasCard("TilemapLayer") || hasCard("TilemapGrid")) {
                    continue;
                }
                if (hasCard("Tilemap2D")) {
                    const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, n.nodeId);
                    float scX = 1.0f, scY = 1.0f;
                    ReadNodeWorldScaleXY(schemaDoc_, n.nodeId, scX, scY);
                    std::vector<std::pair<int, int>> sortedLayers;
                    sortedLayers.reserve(static_cast<std::size_t>(tm.layerCount));
                    for (int li = 0; li < tm.layerCount; ++li) {
                        std::string sp = schemaDoc_.GetPropertyValue(n.nodeId, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder");
                        if (sp.empty() && li == 0) sp = schemaDoc_.GetPropertyValue(n.nodeId, "Tilemap2D", "SortingOrder");
                        const int sOrd = !sp.empty() ? std::atoi(sp.c_str()) : li;
                        sortedLayers.emplace_back(sOrd, li);
                    }
                    std::stable_sort(sortedLayers.begin(), sortedLayers.end(), [](const auto& a, const auto& b) {
                        return a.first < b.first;
                    });
                    for (const auto& [sOrd, li] : sortedLayers) {
                        (void)sOrd;
                        bool lVis = true;
                        const std::string vp = schemaDoc_.GetPropertyValue(n.nodeId, "Tilemap2D", "Layer" + std::to_string(li) + "Visible");
                        if (!vp.empty()) lVis = (vp == "true" || vp == "1" || vp == "True");
                        else if (const auto it = tilemapLayerVisibleByIdx_.find(li); it != tilemapLayerVisibleByIdx_.end()) lVis = it->second;
                        else if (li == 0) lVis = tilemapLayerVisible_;
                        if (!lVis) continue;

                        const std::string lName = schemaDoc_.GetPropertyValue(n.nodeId, "Tilemap2D", "Layer" + std::to_string(li) + "Name");
                        if (IsNavTilemapLayerName(lName)) continue;
                        const std::vector<int> cells = ReadTilemapLayerCells(schemaDoc_, n.nodeId, li, tm.width * tm.height);
                        drawSingleTileGrid(0u, tm, sx, sy, scX, scY, cells, false, 0);
                    }
                } else if (hasCard("Sprite2D") || hasCard("SpriteRenderer2D")) {
                    const std::string spCard = hasCard("Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                    std::string texPath = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "TexturePath");
                    if (texPath.empty()) texPath = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "TexturePath");
                    if (texPath.empty()) texPath = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "tex_path");
                    if (texPath.size() >= 2u && texPath.front() == '"' && texPath.back() == '"') {
                        texPath = texPath.substr(1u, texPath.size() - 2u);
                    }
                    std::string sliceName = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "SliceName");
                    if (sliceName.size() >= 2u && sliceName.front() == '"' && sliceName.back() == '"') {
                        sliceName = sliceName.substr(1u, sliceName.size() - 2u);
                    }
                    float sw = 1.0f, sh = 1.0f;
                    std::string szStr = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "Size");
                    if (szStr.empty()) szStr = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "size");
                    if (!szStr.empty()) {
                        const auto cm = szStr.find(',');
                        if (cm != std::string::npos) {
                            sw = std::max(0.15f, std::strtof(szStr.substr(0u, cm).c_str(), nullptr));
                            sh = std::max(0.15f, std::strtof(szStr.substr(cm + 1u).c_str(), nullptr));
                        }
                    }
                    StudioColor tint{1.0f, 1.0f, 1.0f, 1.0f};
                    std::string colStr = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "Color");
                    if (colStr.empty()) colStr = schemaDoc_.GetPropertyValue(n.nodeId, spCard, "color");
                    if (!colStr.empty() && colStr.front() != '#') {
                        float cv[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                        std::size_t ci = 0u, cp = 0u;
                        while (cp <= colStr.size() && ci < 4u) {
                            const std::size_t cm = colStr.find(',', cp);
                            const std::string tok = (cm == std::string::npos) ? colStr.substr(cp) : colStr.substr(cp, cm - cp);
                            if (!tok.empty()) cv[ci++] = std::strtof(tok.c_str(), nullptr);
                            if (cm == std::string::npos) break;
                            cp = cm + 1u;
                        }
                        if (ci >= 3u) tint = {cv[0], cv[1], cv[2], ci >= 4u ? cv[3] : 1.0f};
                    }
                    const float halfW = sw * pxPerUnit * 0.5f;
                    const float halfH = sh * pxPerUnit * 0.5f;
                    const SoftwareViewportTexCacheEntry* tex = loadCachedTex(texPath);
                    if (tex && !wireframeOnly) {
                        float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                        if (!sliceName.empty()) {
                            for (const auto& sl : tex->imp.slices) {
                                if (sl.name == sliceName) {
                                    u0 = sl.u0; v0 = sl.v0; u1 = sl.u1; v1 = sl.v1;
                                    break;
                                }
                            }
                        }
                        blitUvSubrect(tex->img, u0, v0, u1, v1, sx - halfW, sy - halfH, sx + halfW, sy + halfH, tint);
                    } else {
                        const StudioColor fillC = (colStr.empty() || colStr.front() == '#')
                            ? StudioColor{0.22f, 0.74f, 0.97f, 0.88f}
                            : tint;
                        FillRgbaRect(rgba, vpW, vpH, sx - halfW, sy - halfH, sx + halfW, sy + halfH, fillC);
                    }
                } else if (hasCard("MotionScene") || hasCard("MotionComponent")) {
                    FillRgbaDisc(rgba, vpW, vpH, sx, sy, pxPerUnit * 0.55f, StudioColor{0.16f, 0.72f, 0.98f, 0.45f}, true);
                    StrokeRgbaCircle(rgba, vpW, vpH, sx, sy, pxPerUnit * 0.38f, StudioColor{0.22f, 0.74f, 0.97f, 0.95f}, 2);
                } else if (hasCard("UiDocumentMount") || hasCard("UIHost")) {
                    FillRgbaRect(rgba, vpW, vpH, sx - 55.0f, sy - 30.0f, sx + 55.0f, sy + 30.0f, StudioColor{0.08f, 0.14f, 0.24f, 0.78f});
                    FillRgbaRect(rgba, vpW, vpH, sx - 45.0f, sy + 6.0f, sx + 45.0f, sy + 14.0f, StudioColor{0.16f, 0.72f, 0.98f, 0.95f});
                } else if (hasCard("MeshRenderer3D")) {
                    FillRgbaRect(rgba, vpW, vpH, sx - 18.0f, sy - 18.0f, sx + 18.0f, sy + 18.0f, StudioColor{0.24f, 0.38f, 0.54f, 0.85f});
                }
            }
            if (selectedEntityId_ != 0u && activeEditorMode_ == EditorContextMode::Scene) {
                DrawRgbaArrow(rgba, vpW, vpH, selX, selY, selX + 46.0f, selY, StudioColor{0.96f, 0.25f, 0.37f, 1.0f}, 2);
                DrawRgbaArrow(rgba, vpW, vpH, selX, selY, selX, selY - 46.0f, StudioColor{0.13f, 0.77f, 0.37f, 1.0f}, 2);
            }
        } else {
            // 3D Perspective Software Scene Preview (uses true cameraPos_ & cameraTarget_ for orbit/fly/zoom parity)
            const StudioVec3 camPos = cameraPos_;
            const StudioVec3 camTarget = cameraTarget_;

            if (drawWorldGrid_) {
                for (int g = -7; g <= 7; ++g) {
                    float x0, y0, d0, x1, y1, d1;
                    const StudioColor gc = (g == 0)
                        ? StudioColor{0.22f, 0.45f, 0.72f, 0.75f}
                        : StudioColor{0.14f, 0.22f, 0.36f, 0.55f};
                    if (ProjectWorldToViewport(static_cast<float>(g), 0.0f, -7.0f, camPos, camTarget, cameraFovDeg_, vpW, vpH, x0, y0, d0) &&
                        ProjectWorldToViewport(static_cast<float>(g), 0.0f, 7.0f, camPos, camTarget, cameraFovDeg_, vpW, vpH, x1, y1, d1)) {
                        DrawRgbaLine(rgba, vpW, vpH, x0, y0, x1, y1, gc, 1);
                    }
                    if (ProjectWorldToViewport(-7.0f, 0.0f, static_cast<float>(g), camPos, camTarget, cameraFovDeg_, vpW, vpH, x0, y0, d0) &&
                        ProjectWorldToViewport(7.0f, 0.0f, static_cast<float>(g), camPos, camTarget, cameraFovDeg_, vpW, vpH, x1, y1, d1)) {
                        DrawRgbaLine(rgba, vpW, vpH, x0, y0, x1, y1, gc, 1);
                    }
                }
            }

            // Pass 1: Tilemap2D ground floor tiles
            for (const auto& n : nodes) {
                if (!n.active) continue;
                if (std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), "Tilemap2D") == n.attachedCardIds.end()) continue;
                for (int tz = -4; tz < 4; ++tz) {
                    for (int tx = -4; tx < 4; ++tx) {
                        Pt2D q[4]{};
                        float qd[4]{};
                        const float xA = static_cast<float>(tx) * 0.94f + 0.03f;
                        const float xB = static_cast<float>(tx + 1) * 0.94f - 0.03f;
                        const float zA = static_cast<float>(tz) * 0.94f + 0.03f;
                        const float zB = static_cast<float>(tz + 1) * 0.94f - 0.03f;
                        if (ProjectWorldToViewport(xA, 0.02f, zA, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[0].x, q[0].y, qd[0]) &&
                            ProjectWorldToViewport(xB, 0.02f, zA, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[1].x, q[1].y, qd[1]) &&
                            ProjectWorldToViewport(xB, 0.02f, zB, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[2].x, q[2].y, qd[2]) &&
                            ProjectWorldToViewport(xA, 0.02f, zB, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[3].x, q[3].y, qd[3])) {
                            const bool alt = ((tx + tz) & 1) == 0;
                            if (!wireframeOnly) {
                                FillRgbaConvexQuad(rgba, vpW, vpH, q, 4,
                                    alt ? StudioColor{0.11f, 0.21f, 0.33f, 0.85f} : StudioColor{0.14f, 0.27f, 0.42f, 0.85f});
                            }
                            const StudioColor borderC{0.18f, 0.44f, 0.65f, 0.65f};
                            for (int e = 0; e < 4; ++e) {
                                DrawRgbaLine(rgba, vpW, vpH, q[e].x, q[e].y, q[(e + 1) & 3].x, q[(e + 1) & 3].y, borderC, 1);
                            }
                        }
                    }
                }
            }

            // Pass 2: 3D props, SupplyBeacon, MotionScene, UiDocumentMount
            StudioVec3 gizmoAnchor{0.0f, 1.2f, 0.0f};
            bool hasGizmoAnchor = false;
            for (const auto& n : nodes) {
                if (!n.active) continue;
                StudioVec3 pos{};
                (void)FindNodeLocalPosition(n.nodeId, pos);
                const auto hasCard = [&](std::string_view cid) {
                    return std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), cid) != n.attachedCardIds.end();
                };

                if (hasCard("MeshRenderer3D") && !hasCard("Tilemap2D")) {
                    const std::string prim = schemaDoc_.GetPropertyValue(n.nodeId, "MeshRenderer3D", "Primitive");
                    const bool isBeacon = (n.name.find("Beacon") != std::string::npos || prim == "Sphere");
                    if (prim == "Plane") {
                        Pt2D q[4]{};
                        float qd[4]{};
                        const float hx = 4.5f, hz = 4.5f;
                        if (ProjectWorldToViewport(pos.x - hx, pos.y, pos.z - hz, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[0].x, q[0].y, qd[0]) &&
                            ProjectWorldToViewport(pos.x + hx, pos.y, pos.z - hz, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[1].x, q[1].y, qd[1]) &&
                            ProjectWorldToViewport(pos.x + hx, pos.y, pos.z + hz, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[2].x, q[2].y, qd[2]) &&
                            ProjectWorldToViewport(pos.x - hx, pos.y, pos.z + hz, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[3].x, q[3].y, qd[3])) {
                            if (!wireframeOnly) {
                                FillRgbaConvexQuad(rgba, vpW, vpH, q, 4, StudioColor{0.12f, 0.19f, 0.29f, 0.88f});
                            }
                            for (int e = 0; e < 4; ++e) {
                                DrawRgbaLine(rgba, vpW, vpH, q[e].x, q[e].y, q[(e + 1) & 3].x, q[(e + 1) & 3].y,
                                    StudioColor{0.22f, 0.42f, 0.62f, 0.75f}, 1);
                            }
                        }
                        if (n.nodeId == selectedEntityId_) {
                            gizmoAnchor = pos;
                            hasGizmoAnchor = true;
                        }
                    } else if (isBeacon) {
                        Draw3DBox(rgba, vpW, vpH, camPos, camTarget, cameraFovDeg_,
                            pos.x, pos.y * 0.4f, pos.z, 0.72f, 0.35f, 0.72f,
                            StudioColor{0.16f, 0.56f, 0.78f, 0.95f},
                            StudioColor{0.10f, 0.34f, 0.52f, 0.95f},
                            StudioColor{0.22f, 0.78f, 0.98f, 1.0f}, wireframeOnly);
                        float sx = 0.0f, sy = 0.0f, sd = 0.0f;
                        if (ProjectWorldToViewport(pos.x, pos.y + 0.35f, pos.z, camPos, camTarget, cameraFovDeg_, vpW, vpH, sx, sy, sd)) {
                            const float r = std::clamp(260.0f / sd, 16.0f, 52.0f);
                            FillRgbaDisc(rgba, vpW, vpH, sx, sy, r * 1.65f, StudioColor{0.16f, 0.72f, 0.98f, 0.48f}, true);
                            FillRgbaDisc(rgba, vpW, vpH, sx, sy, r * 0.85f, StudioColor{0.16f, 0.72f, 0.98f, 0.96f}, false);
                            FillRgbaDisc(rgba, vpW, vpH, sx - r * 0.18f, sy - r * 0.18f, r * 0.38f, StudioColor{0.55f, 0.92f, 1.0f, 0.95f}, false);
                            StrokeRgbaCircle(rgba, vpW, vpH, sx, sy, r * 1.05f, StudioColor{0.22f, 0.82f, 1.0f, 0.95f}, 2);
                        }
                        if (n.nodeId == selectedEntityId_) {
                            gizmoAnchor = {pos.x, pos.y + 0.35f, pos.z};
                            hasGizmoAnchor = true;
                        }
                    } else if (prim != "Plane") {
                        Draw3DBox(rgba, vpW, vpH, camPos, camTarget, cameraFovDeg_,
                            pos.x, pos.y, pos.z, 0.85f, 1.05f, 0.75f,
                            StudioColor{0.28f, 0.35f, 0.46f, 0.96f},
                            StudioColor{0.19f, 0.24f, 0.34f, 0.96f},
                            StudioColor{0.38f, 0.48f, 0.62f, 0.95f}, wireframeOnly);
                        if (n.nodeId == selectedEntityId_) {
                            gizmoAnchor = pos;
                            hasGizmoAnchor = true;
                        }
                    }
                }

                if (hasCard("MotionScene") || hasCard("MotionComponent")) {
                    const float mx = pos.x - 1.5f;
                    const float my = std::max(1.2f, pos.y + 0.4f);
                    const float mz = pos.z + 0.5f;
                    float sx = 0.0f, sy = 0.0f, sd = 0.0f;
                    if (ProjectWorldToViewport(mx, my, mz, camPos, camTarget, cameraFovDeg_, vpW, vpH, sx, sy, sd)) {
                        const float r = std::clamp(190.0f / sd, 12.0f, 34.0f);
                        FillRgbaDisc(rgba, vpW, vpH, sx, sy, r * 1.4f, StudioColor{0.22f, 0.74f, 0.97f, 0.40f}, true);
                        StrokeRgbaCircle(rgba, vpW, vpH, sx, sy, r, StudioColor{0.22f, 0.74f, 0.97f, 0.95f}, 2);
                        StrokeRgbaCircle(rgba, vpW, vpH, sx, sy, r * 0.58f, StudioColor{1.0f, 0.22f, 0.82f, 0.95f}, 2);
                    }
                    if (n.nodeId == selectedEntityId_) {
                        gizmoAnchor = {mx, my, mz};
                        hasGizmoAnchor = true;
                    }
                }

                if (hasCard("UiDocumentMount") || hasCard("UIHost")) {
                    const float wx = (std::fabs(pos.x) < 0.05f && std::fabs(pos.z) < 0.05f) ? 1.55f : pos.x;
                    const float wy = std::max(1.45f, pos.y + 1.25f);
                    const float wz = (std::fabs(pos.x) < 0.05f && std::fabs(pos.z) < 0.05f) ? 0.85f : pos.z;
                    Pt2D q[4]{};
                    float qd[4]{};
                    const float hw = 1.55f, hh = 0.92f, slant = 0.35f;
                    if (ProjectWorldToViewport(wx - hw, wy + hh, wz + slant, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[0].x, q[0].y, qd[0]) &&
                        ProjectWorldToViewport(wx + hw, wy + hh, wz - slant, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[1].x, q[1].y, qd[1]) &&
                        ProjectWorldToViewport(wx + hw, wy - hh, wz - slant, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[2].x, q[2].y, qd[2]) &&
                        ProjectWorldToViewport(wx - hw, wy - hh, wz + slant, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[3].x, q[3].y, qd[3])) {
                        FillRgbaConvexQuad(rgba, vpW, vpH, q, 4, StudioColor{0.06f, 0.13f, 0.24f, 0.84f});
                        const Pt2D bar[4] = {
                            {q[0].x + (q[1].x - q[0].x) * 0.08f, q[0].y + (q[3].y - q[0].y) * 0.45f},
                            {q[0].x + (q[1].x - q[0].x) * 0.72f, q[1].y + (q[2].y - q[1].y) * 0.45f},
                            {q[0].x + (q[1].x - q[0].x) * 0.72f, q[1].y + (q[2].y - q[1].y) * 0.62f},
                            {q[0].x + (q[1].x - q[0].x) * 0.08f, q[0].y + (q[3].y - q[0].y) * 0.62f}
                        };
                        FillRgbaConvexQuad(rgba, vpW, vpH, bar, 4, StudioColor{0.16f, 0.72f, 0.98f, 0.95f});
                        const Pt2D hdrBar[4] = {
                            {q[0].x + (q[1].x - q[0].x) * 0.08f, q[0].y + (q[3].y - q[0].y) * 0.15f},
                            {q[0].x + (q[1].x - q[0].x) * 0.56f, q[1].y + (q[2].y - q[1].y) * 0.15f},
                            {q[0].x + (q[1].x - q[0].x) * 0.56f, q[1].y + (q[2].y - q[1].y) * 0.28f},
                            {q[0].x + (q[1].x - q[0].x) * 0.08f, q[0].y + (q[3].y - q[0].y) * 0.28f}
                        };
                        FillRgbaConvexQuad(rgba, vpW, vpH, hdrBar, 4, StudioColor{0.22f, 0.74f, 0.97f, 0.90f});
                        const float orbCx = q[0].x + (q[1].x - q[0].x) * 0.84f;
                        const float orbCy = (q[0].y + q[2].y) * 0.5f;
                        StrokeRgbaCircle(rgba, vpW, vpH, orbCx, orbCy, 14.0f, StudioColor{0.16f, 0.72f, 0.98f, 0.98f}, 2);
                        StrokeRgbaCircle(rgba, vpW, vpH, orbCx, orbCy, 8.0f, StudioColor{1.0f, 0.22f, 0.82f, 0.95f}, 2);
                        const StudioColor frameC{0.22f, 0.74f, 0.97f, 0.95f};
                        for (int e = 0; e < 4; ++e) {
                            DrawRgbaLine(rgba, vpW, vpH, q[e].x, q[e].y, q[(e + 1) & 3].x, q[(e + 1) & 3].y, frameC, 2);
                        }
                    }
                    if (n.nodeId == selectedEntityId_) {
                        gizmoAnchor = {wx, wy, wz};
                        hasGizmoAnchor = true;
                    }
                }
            }

            // Pass 2.5: Baked 3D NavMesh walkable cell wireframe overlay
            if (navMeshGizmosEnabled_ && !bakedNavMeshCellCenters_.empty()) {
                const float halfC = std::max(0.20f, bakedNavMeshCellSize_ * 0.46f);
                const std::size_t stepStride = std::max<std::size_t>(1u, bakedNavMeshCellCenters_.size() / 220u);
                for (std::size_t ci = 0u; ci < bakedNavMeshCellCenters_.size(); ci += stepStride) {
                    const StudioVec3& cc = bakedNavMeshCellCenters_[ci];
                    Pt2D q[4]{};
                    float qd[4]{};
                    if (ProjectWorldToViewport(cc.x - halfC, cc.y + 0.04f, cc.z - halfC, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[0].x, q[0].y, qd[0]) &&
                        ProjectWorldToViewport(cc.x + halfC, cc.y + 0.04f, cc.z - halfC, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[1].x, q[1].y, qd[1]) &&
                        ProjectWorldToViewport(cc.x + halfC, cc.y + 0.04f, cc.z + halfC, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[2].x, q[2].y, qd[2]) &&
                        ProjectWorldToViewport(cc.x - halfC, cc.y + 0.04f, cc.z + halfC, camPos, camTarget, cameraFovDeg_, vpW, vpH, q[3].x, q[3].y, qd[3])) {
                        FillRgbaConvexQuad(rgba, vpW, vpH, q, 4, StudioColor{0.08f, 0.82f, 0.58f, 0.24f});
                        for (int e = 0; e < 4; ++e) {
                            DrawRgbaLine(rgba, vpW, vpH, q[e].x, q[e].y, q[(e + 1) & 3].x, q[(e + 1) & 3].y,
                                StudioColor{0.18f, 0.96f, 0.72f, 0.78f}, 1);
                        }
                    }
                }
            }

            if (selectedEntityId_ != 0u && activeEditorMode_ == EditorContextMode::Scene) {
                if (!hasGizmoAnchor) {
                    (void)FindNodeLocalPosition(selectedEntityId_, gizmoAnchor);
                }
                float ox, oy, od, xx, xy, xd, yx, yy, yd, zx, zy, zd;
                if (ProjectWorldToViewport(gizmoAnchor.x, gizmoAnchor.y, gizmoAnchor.z, camPos, camTarget, cameraFovDeg_, vpW, vpH, ox, oy, od)) {
                    if (ProjectWorldToViewport(gizmoAnchor.x + 1.2f, gizmoAnchor.y, gizmoAnchor.z, camPos, camTarget, cameraFovDeg_, vpW, vpH, xx, xy, xd)) {
                        DrawRgbaArrow(rgba, vpW, vpH, ox, oy, xx, xy, StudioColor{0.96f, 0.25f, 0.37f, 1.0f}, 2);
                    }
                    if (ProjectWorldToViewport(gizmoAnchor.x, gizmoAnchor.y + 1.2f, gizmoAnchor.z, camPos, camTarget, cameraFovDeg_, vpW, vpH, yx, yy, yd)) {
                        DrawRgbaArrow(rgba, vpW, vpH, ox, oy, yx, yy, StudioColor{0.13f, 0.77f, 0.37f, 1.0f}, 2);
                    }
                    if (ProjectWorldToViewport(gizmoAnchor.x, gizmoAnchor.y, gizmoAnchor.z + 1.2f, camPos, camTarget, cameraFovDeg_, vpW, vpH, zx, zy, zd)) {
                        DrawRgbaArrow(rgba, vpW, vpH, ox, oy, zx, zy, StudioColor{0.23f, 0.51f, 0.96f, 1.0f}, 2);
                    }
                }
            }
        }

        lastSceneTearOffW_ = vpW;
        lastSceneTearOffH_ = vpH;
        lastSceneTearOffRgba_ = rgba;
        ++lastPublishedSceneRevision_;
        (void)PublishCpuRgbaTexture(appHost_, "viewport://scene_main", vpW, vpH, std::move(rgba), false);
        (void)InvokeShellMethod(appHost_, "HostInvalidateSceneViewport");
        return;
    }

    const std::uint64_t curRev = ActiveViewportBridge().CurrentFrameRevision();
    if (!forceRender && curRev != 0u && curRev == lastPublishedSceneRevision_) {
        return;
    }

    bridge::ViewportFrameOutput frame{};
    bool hasFrame = false;
    if (external) {
        PollExternalViewportFrame();
        hasFrame = lastExternalFrameCache_.frameRevision != 0u &&
            (forceRender || lastExternalFrameCache_.frameRevision != lastPublishedSceneRevision_);
        if (hasFrame) frame = lastExternalFrameCache_;
    } else {
        hasFrame = ActiveViewportBridge().PollFrameOutput(frame);
    }
    if (hasFrame) {
        if (forceRender || frame.frameRevision != lastPublishedSceneRevision_) {
            lastPublishedSceneRevision_ = frame.frameRevision;
            latestViewportMeta_ = frame.metadata;
            if (!frame.cpuFallback.empty()) {
                lastSceneTearOffW_ = frame.gpuTexture.width;
                lastSceneTearOffH_ = frame.gpuTexture.height;
            }
            (void)PublishViewportFrameOutput(appHost_, "viewport://scene_main", frame, &lastSceneTearOffRgba_);
            (void)InvokeShellMethod(appHost_, "HostInvalidateSceneViewport");
            SyncHardwareGizmosToUi();
        }
    } else if (forceRender && external) {
        SyncHardwareGizmosToUi();
    }
}

void StudioWorkbenchSession::PollExternalViewportFrame() {
    if (lastExternalFramePollFrame_ == frameCounter_) return;
    lastExternalFramePollFrame_ = frameCounter_;
    auto& viewport = ActiveViewportBridge();
    // Scene, Game, and Sequencer consume the same external frame. A hidden consumer
    // cannot disable the producer while another view still needs its output.
    viewport.OnViewportVisibilityChanged(true);
    bridge::ViewportFrameOutput frame{};
    if (viewport.PollFrameOutput(frame) && frame.frameRevision != 0u) {
        latestViewportMeta_ = frame.metadata;
        lastExternalFrameCache_ = std::move(frame);
    }
}

void StudioWorkbenchSession::RenderGameViewportAndPublishTexture() {
    RenderGameViewportIfNeeded(true);
}

void StudioWorkbenchSession::RenderGameViewportIfNeeded(bool forceRender) {
    SyncXamlRenderDiagnosticsToUi(false, forceRender);
    const bool visible = IsGameViewportVisible();
    auto* previewVp = ActiveRuntimeBridge().PreviewViewportBridge();
    if (!previewVp) return;
    if (!HasExternalRuntimeConnected()) {
        if (xamlInlinePreviewActive_) {
            return;
        }
        previewVp->OnViewportVisibilityChanged(visible);
    }
    if (!forceRender && !visible && (HasExternalRuntimeConnected() || lastPublishedGameRevision_ != 0u)) {
        return;
    }

    (void)SyncGameViewportSizeToLayout();

    if (HasExternalRuntimeConnected()) {
        PollExternalViewportFrame();
        if (lastExternalFrameCache_.frameRevision != 0u &&
            (forceRender || lastExternalFrameCache_.frameRevision != lastPublishedGameRevision_)) {
            lastPublishedGameRevision_ = lastExternalFrameCache_.frameRevision;
            auto frame = lastExternalFrameCache_;
            (void)PublishViewportFrameOutput(appHost_, "viewport://game_main", frame, &lastGameTearOffRgba_);
        }
        return;
    }

    UpdateUiPreviewRunnerContext();

    bridge::ViewportFrameOutput frame{};
    if (previewVp->PollFrameOutput(frame)) {
        if (forceRender || frame.frameRevision != lastPublishedGameRevision_) {
            lastPublishedGameRevision_ = frame.frameRevision;
            (void)PublishViewportFrameOutput(appHost_, "viewport://game_main", frame, &lastGameTearOffRgba_);
        }
    }
}

void StudioWorkbenchSession::RenderXamlPreviewViewportIfNeeded(bool forceRender) {
    if (!xamlInlinePreviewActive_ || !uiPreviewRunner_) {
        SyncXamlRenderDiagnosticsToUi(true, forceRender);
        return;
    }
    const bool visible = config_.headless ||
        xamlInlinePreviewActive_ ||
        IsVisualNodeTreeVisible(xamlPreviewSurfaceNodeId_);
    uiPreviewRunner_->OnViewportVisibilityChanged(visible);
    if (!forceRender && !visible && lastPublishedXamlPreviewRevision_ != 0u) {
        return;
    }

    (void)SyncXamlPreviewViewportSizeToLayout();
    UpdateUiPreviewRunnerContext();

    bridge::ViewportFrameOutput frame{};
    if (uiPreviewRunner_->PollFrameOutput(frame)) {
        if (forceRender || frame.frameRevision != lastPublishedXamlPreviewRevision_) {
            lastPublishedXamlPreviewRevision_ = frame.frameRevision;
            (void)PublishViewportFrameOutput(appHost_, "viewport://xaml_preview", frame, nullptr);
        }
    }
    SyncXamlRenderDiagnosticsToUi(true, forceRender);
}

#include "SessionXamlFocusGraphViewport.inl"

void StudioWorkbenchSession::SyncXamlRenderDiagnosticsToUi(bool inlinePreview, bool force) {
    SyncXamlFocusGraphToUi(inlinePreview, force);
    const std::size_t slot = inlinePreview ? 0u : 1u;
    const bool remotePlay = !inlinePreview && HasExternalRuntimeConnected();
    const bool active = inlinePreview ? xamlInlinePreviewActive_ : !xamlInlinePreviewActive_ && IsGameViewportVisible();
    const aero::AeroAppHost* sandbox = nullptr;
    if (active && !remotePlay && uiPreviewRunner_ && uiPreviewRunner_->IsRunning()) {
        sandbox = uiPreviewRunner_->SandboxUiHost();
    }
    // Push destruction/disable immediately, but cap inspection to ~20 Hz at 60 FPS.
    const bool local = sandbox != nullptr;
    if (!force && !xamlDiagnosticsHudOn_ && !xamlDiagnosticsBoundsOn_ && !xamlDiagnosticsSafeOn_) return;
    if (!force && local && local == lastXamlDiagnosticsLocal_[slot] && frameCounter_ % 3u != 0u) return;

    std::string hud;
    std::string bounds;
    if (xamlDiagnosticsHudOn_) {
        if (sandbox) {
            const auto& tree = sandbox->RenderTree();
            // A count of recorded geometry, not RHI draw calls or hardware rasterization.
            // Stencil/effect source geometry can be included; the compositor's work is not.
            std::size_t triangles = 0u;
            for (const auto& page : tree.Pages()) {
                const auto& pageHeader = page.header;
                triangles += pageHeader.IsTriangleList() ? pageHeader.vertexCount / 3u
                                                         : (pageHeader.vertexCount / 4u) * 2u;
            }
            for (const auto& mesh : tree.DynamicMeshDraws()) triangles += mesh.indices.size() / 3u;
            hud = "Visual nodes " + std::to_string(sandbox->World().LiveNodeCount())
                + " | Render nodes " + std::to_string(tree.NodeCount())
                + " | Recorded tri " + std::to_string(triangles);
        } else if (active && remotePlay && ActiveRuntimeBridge().IsRunning()) {
            hud = "UI counters unavailable for external Play";
        }
    }

    if (sandbox && xamlDiagnosticsBoundsOn_) {
        const auto& world = sandbox->World();
        const auto& cfg = sandbox->Config();
        const float vw = static_cast<float>(cfg.viewportWidth);
        const float vh = static_cast<float>(cfg.viewportHeight);
        if (vw > 0.0f && vh > 0.0f && world.Root().IsValid()) {
            // Bound read/overlay work even when a data template created thousands of natives.
            constexpr std::size_t kMaxBounds = 128u;
            constexpr std::size_t kMaxVisited = 2048u;
            std::vector<aero::VisualNodeId> pending{world.Root()};
            pending.reserve(256u);
            std::size_t count = 0u;
            using Q = aero::VisualLayoutRectQuery;
            for (std::size_t i = 0u; i < pending.size() && count < kMaxBounds; ++i) {
                const auto id = pending[i];
                const auto* node = world.GetNode(id);
                if (!node || node->layout.visibility != aero::Visibility::Visible || node->layout.opacity <= 0.0f) continue;
                for (const auto child : node->children) {
                    if (pending.size() >= kMaxVisited) break;
                    pending.push_back(child);
                }
                const float x = world.GetLayoutRectScalar(id, Q::ViewportX);
                const float y = world.GetLayoutRectScalar(id, Q::ViewportY);
                const float w = world.GetLayoutRectScalar(id, Q::ViewportWidth);
                const float h = world.GetLayoutRectScalar(id, Q::ViewportHeight);
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) ||
                    w <= 0.0f || h <= 0.0f || x + w <= 0.0f || y + h <= 0.0f || x >= vw || y >= vh ||
                    std::max({std::abs(x), w}) > vw * 4096.0f || std::max({std::abs(y), h}) > vh * 4096.0f) continue;
                for (const float value : {x / vw, y / vh, w / vw, h / vh}) {
                    if (!bounds.empty()) bounds += ',';
                    char decimal[32];
                    const auto out = std::to_chars(decimal, decimal + sizeof(decimal), value, std::chars_format::fixed, 5);
                    if (out.ec == std::errc{}) bounds.append(decimal, out.ptr);
                    else bounds += '0'; // Finite bounded values always fit the buffer.
                }
                ++count;
            }
            if (count == kMaxBounds && !hud.empty()) {
                hud += " | Bounds 128+ (capped)";
            }
        }
    }

    if (!force && local == lastXamlDiagnosticsLocal_[slot] &&
        hud == lastXamlDiagnosticsHud_[slot] && bounds == lastXamlDiagnosticsBounds_[slot]) return;
    if (const aero::ObjectRef root = appHost_.RootScriptObject(); root.valid() &&
        appHost_.InvokeScriptMethod(root, "HostSetXamlRenderDiagnostics", {
            aero::UnifiedValue{inlinePreview}, aero::UnifiedValue{local},
            aero::UnifiedValue{aero::StringValue{std::string_view{hud}}},
            aero::UnifiedValue{aero::StringValue{std::string_view{bounds}}}})) {
        lastXamlDiagnosticsLocal_[slot] = local;
        lastXamlDiagnosticsHud_[slot] = std::move(hud);
        lastXamlDiagnosticsBounds_[slot] = std::move(bounds);
    }
}

void StudioWorkbenchSession::RenderSequencerViewportIfNeeded(bool forceRender) {
    const bool visible = config_.headless ||
        activeEditorMode_ == EditorContextMode::Sequencer ||
        IsVisualNodeTreeVisible(sequencerViewportNodeId_) ||
        tearOff_.IsPaneTornOff("sequencer_stage");
    if (!forceRender && !visible && (HasExternalRuntimeConnected() || lastPublishedSequencerRevision_ != 0u)) {
        return;
    }

    const bool sizeChanged = SyncSequencerViewportSizeToLayout();

    if (HasExternalRuntimeConnected()) {
        PollExternalViewportFrame();
        if (lastExternalFrameCache_.frameRevision != 0u &&
            (forceRender || sizeChanged || lastExternalFrameCache_.frameRevision != lastPublishedSequencerRevision_)) {
            lastPublishedSequencerRevision_ = lastExternalFrameCache_.frameRevision;
            auto frame = lastExternalFrameCache_;
            (void)PublishViewportFrameOutput(appHost_, "viewport://sequencer_main", frame, nullptr);
        }
        return;
    }

    const std::uint32_t seqW = std::clamp<std::uint32_t>(sequencerViewportW_, 64u, 2048u);
    const std::uint32_t seqH = std::clamp<std::uint32_t>(sequencerViewportH_, 64u, 2048u);
    std::uint64_t seqHash = 14695981039346656037ull;
    auto mix = [&](std::uint64_t v) noexcept {
        seqHash ^= v;
        seqHash *= 1099511628211ull;
    };
    mix(seqW);
    mix(seqH);
    mix(transactionBus_.Revision());
    mix(static_cast<std::uint64_t>(sequencerEditor_.CurrentTime() * 1000.0));
    mix(lastPublishedSceneRevision_);
    if (!forceRender && !sizeChanged && seqHash == lastSoftwareSequencerHash_ && lastPublishedSequencerRevision_ != 0u) {
        return;
    }
    lastSoftwareSequencerHash_ = seqHash;

    if (lastSceneTearOffRgba_.empty() || lastSoftwareSceneHash_ == 0u) {
        RenderSceneViewportIfNeeded(true);
    }
    if (!lastSceneTearOffRgba_.empty() && lastSceneTearOffW_ > 0u && lastSceneTearOffH_ > 0u) {
        std::vector<std::uint8_t> seqRgba;
        if (lastSceneTearOffW_ == seqW && lastSceneTearOffH_ == seqH) {
            seqRgba = lastSceneTearOffRgba_;
        } else {
            seqRgba.resize(static_cast<std::size_t>(seqW) * seqH * 4u);
            for (std::uint32_t y = 0u; y < seqH; ++y) {
                const std::uint32_t sy = std::min(lastSceneTearOffH_ - 1u, (y * lastSceneTearOffH_) / seqH);
                for (std::uint32_t x = 0u; x < seqW; ++x) {
                    const std::uint32_t sx = std::min(lastSceneTearOffW_ - 1u, (x * lastSceneTearOffW_) / seqW);
                    const std::size_t sOff = (static_cast<std::size_t>(sy) * lastSceneTearOffW_ + sx) * 4u;
                    const std::size_t dOff = (static_cast<std::size_t>(y) * seqW + x) * 4u;
                    seqRgba[dOff + 0u] = lastSceneTearOffRgba_[sOff + 0u];
                    seqRgba[dOff + 1u] = lastSceneTearOffRgba_[sOff + 1u];
                    seqRgba[dOff + 2u] = lastSceneTearOffRgba_[sOff + 2u];
                    seqRgba[dOff + 3u] = 255u;
                }
            }
        }
        ++lastPublishedSequencerRevision_;
        (void)PublishCpuRgbaTexture(appHost_, "viewport://sequencer_main", seqW, seqH, std::move(seqRgba), false);
    }
}

void StudioWorkbenchSession::SyncGameViewportHudToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& rt = ActiveRuntimeBridge();
    const bool inPie = rt.IsRunning();
    const bool external = HasExternalRuntimeConnected();
    const bool nativeHud = inPie && external && !pieCameraEjected_ &&
        externalRuntimeBridge_->HasLoadedHudInPlayFrame();
    const bool paused = inPie && rt.IsPaused();
    const std::string runnerKind = external ? "External Engine" : "UI Sandbox";
    const std::string presetStr = GamePresetLabel(gameViewportPreset_);
#ifdef _WIN32
    // The cursor stays native: it is never painted into the game frame and can
    // follow Windows pointer movement between game ticks.
    struct PreviewCursor {
        HCURSOR value = nullptr;
        std::uint32_t connectionPid = 0u;
        ~PreviewCursor() { aero_bridge::ReleaseGameCursor(value); }
        void Replace(HCURSOR next) { aero_bridge::ReleaseGameCursor(value); value = next; }
    };
    static thread_local PreviewCursor cursor;
    if (!config_.headless) {
        const std::uint32_t pid = external ? externalRuntimeBridge_->ChildProcessId() : 0u;
        if (pid != cursor.connectionPid) { cursor.connectionPid = pid; cursor.Replace(nullptr); }
        if (external) {
            std::vector<std::uint8_t> packet;
            while (externalRuntimeBridge_->PopCursorTelemetry(packet)) {
                aero_bridge::shm::ShmGameCursorPixels meta{};
                if (packet.size() < sizeof(meta)) continue;
                std::memcpy(&meta, packet.data(), sizeof(meta));
                if (meta.width > 128u || meta.height > 128u ||
                    sizeof(meta) + static_cast<std::size_t>(meta.width)*meta.height*4u != packet.size()) continue;
                cursor.Replace(aero_bridge::CreateGameCursorRGBA(
                    packet.data()+sizeof(meta), meta.width, meta.height, meta.hotspotX, meta.hotspotY));
            }
        }
        const HWND hwnd = GetForegroundWindow();
        POINT pos{};
        DWORD windowPid = 0u;
        bool overGame = false;
        if (cursor.value && inPie && !paused && !pendingExternalPlayStop_ && !pieCameraEjected_ &&
            gameViewportNodeId_.IsValid() && IsVisualNodeTreeVisible(gameViewportNodeId_) && hwnd &&
            GetWindowThreadProcessId(hwnd, &windowPid) == GetCurrentThreadId() && windowPid == GetCurrentProcessId() &&
            GetCursorPos(&pos) && WindowFromPoint(pos) == hwnd) {
            ScreenToClient(hwnd, &pos);
            RECT client{};
            GetClientRect(hwnd, &client);
            if (PtInRect(&client, pos)) {
                const auto& world = appHost_.World();
                const float dpi = std::max(0.01f, appHost_.WindowHost().DpiScale());
                const float x = pos.x / dpi, y = pos.y / dpi;
                const float left = world.GetLayoutRectScalar(gameViewportNodeId_, aero::VisualLayoutRectQuery::ViewportX);
                const float top = world.GetLayoutRectScalar(gameViewportNodeId_, aero::VisualLayoutRectQuery::ViewportY);
                const float width = world.GetLayoutRectScalar(gameViewportNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
                const float height = world.GetLayoutRectScalar(gameViewportNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
                overGame = x >= left && y >= top && x < left+width && y < top+height;
            }
        }
        if (overGame) SetCursor(cursor.value);
        else if (cursor.value && GetCursor() == cursor.value) SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
    }
#endif
    std::string badge;
    // Give authored game UI both corners during normal play; keep transition
    // and pause status visible. The opt-in stats overlay is separate.
    if (!nativeHud || paused || pendingExternalPlayStop_) {
        badge = runnerKind + " | " + presetStr + " | " +
            (pendingExternalPlayStop_ ? "Stopping Preview"
                : (paused ? "Paused" : (inPie ? "LIVE PLAY" : "Edit Preview")));
        if (gameMuteAudio_) badge += " | Mute";
        if (gameStatsHudEnabled_) badge += " | Stats";
        if (inPie && gameMaximizeOnPlay_) badge += " | Maximized";
    }
    if (!hasSyncedGameHudOnce_ || badge != lastSyncedGameBadge_ || inPie != lastSyncedGameInPie_) {
        lastSyncedGameBadge_ = badge;
        lastSyncedGameInPie_ = inPie;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameViewportState",
            {aero::UnifiedValue{aero::StringValue{std::string_view{badge}}},
             aero::UnifiedValue{inPie}});
    }

    if (!hasSyncedGameHudOnce_ ||
        presetStr != lastSyncedGameToolbarPreset_ ||
        gameMuteAudio_ != lastSyncedGameMute_ ||
        gameStatsHudEnabled_ != lastSyncedGameStatsOn_ ||
        gameMaximizeOnPlay_ != lastSyncedGameMaxOnPlay_) {
        lastSyncedGameToolbarPreset_ = presetStr;
        lastSyncedGameMute_ = gameMuteAudio_;
        lastSyncedGameStatsOn_ = gameStatsHudEnabled_;
        lastSyncedGameMaxOnPlay_ = gameMaximizeOnPlay_;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameViewportToolbarState",
            {aero::UnifiedValue{aero::StringValue{std::string_view{presetStr}}},
             aero::UnifiedValue{gameMuteAudio_},
             aero::UnifiedValue{gameStatsHudEnabled_},
             aero::UnifiedValue{gameMaximizeOnPlay_}});
    }

    std::string statsText;
    if (gameStatsHudEnabled_) {
        const auto& latest = profiler_.LatestProfile();
        double frameMs = latest.cpuSimMs + latest.cpuWorldRenderMs + latest.cpuUiRenderMs;
        if (frameMs <= 0.001) frameMs = 16.67;
        const double fps = std::min(9999.0, 1000.0 / frameMs);
        char buf[256]{};
        std::snprintf(
            buf, sizeof(buf),
            "FPS: %.1f | Frame: %.2f ms | Nodes: %zu | Scripts: %zu | UI: %.*s",
            fps,
            frameMs,
            schemaDoc_.NodeCount(),
            rt.AvailableScriptTypes().size(),
            static_cast<int>(appHost_.ActiveBackendName().size()),
            appHost_.ActiveBackendName().data());
        statsText = buf;
    }
    if (!hasSyncedGameHudOnce_ || gameStatsHudEnabled_ != lastSyncedGameStatsOn_ || statsText != lastSyncedGameStatsText_) {
        lastSyncedGameStatsText_ = statsText;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameStatsHud",
            {aero::UnifiedValue{gameStatsHudEnabled_},
             aero::UnifiedValue{aero::StringValue{std::string_view{statsText}}}});
    }

    // Sandbox frames already contain their preview UI. For external hosts keep
    // the legacy editor fallback only until the engine's authored HUD is available.
    // The designer can retain its last document across a project switch. Only
    // the startup HUD belonging to this project may be used as a fallback.
    const bool currentStartupHud = !activeXamlPath_.empty() && !projectSettings_.startupXamlPath.empty() &&
        RelativeProjectPath(activeXamlPath_) == projectSettings_.startupXamlPath;
    const bool showHudOverlay = inPie && external && !nativeHud && currentStartupHud &&
        !xamlController_.SourceText().empty();
    const std::string hudXaml = showHudOverlay ? xamlController_.SourceText() : std::string{};
    if (!hasSyncedGameHudOnce_ || showHudOverlay != lastSyncedGameHudVisible_ || hudXaml != lastSyncedGameHudXaml_) {
        lastSyncedGameHudXaml_ = hudXaml;
        lastSyncedGameHudVisible_ = showHudOverlay;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGameHudXaml",
            {aero::UnifiedValue{aero::StringValue{std::string_view{hudXaml}}},
             aero::UnifiedValue{showHudOverlay}});
    }
    hasSyncedGameHudOnce_ = true;
}

void StudioWorkbenchSession::SyncSceneViewportOverlaysToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    bool showCamPip = false;
    std::string camName;
    std::string camSubtitle = "FOV 60\xC2\xB0 \xC2\xB7 16:9";
    if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
        if (std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), "CameraComponent") != tn->attachedCardIds.end()) {
            showCamPip = true;
            camName = tn->name;
            std::string proj = schemaDoc_.GetPropertyValue(selectedEntityId_, "CameraComponent", "Projection");
            if (proj.empty()) proj = schemaDoc_.GetPropertyValue(selectedEntityId_, "CameraComponent", "projection");
            const bool isOrtho = (proj == "Orthographic2D" || proj == "1" || (proj.empty() && cameraOrtho2D_));
            const char* aspectTag = "16:9";
            if (gameViewportPreset_ == GameViewportPreset::Aspect16x10) aspectTag = "16:10";
            else if (gameViewportPreset_ == GameViewportPreset::Aspect4x3) aspectTag = "4:3";
            else if (gameViewportPreset_ == GameViewportPreset::Aspect9x16) aspectTag = "9:16";
            char subBuf[96]{};
            if (isOrtho) {
                std::string ohStr = schemaDoc_.GetPropertyValue(selectedEntityId_, "CameraComponent", "OrthoHalfHeight");
                if (ohStr.empty()) ohStr = schemaDoc_.GetPropertyValue(selectedEntityId_, "CameraComponent", "ortho_half_h");
                const float orthoH = ohStr.empty() ? 5.5f : std::max(0.1f, std::strtof(ohStr.c_str(), nullptr));
                std::snprintf(subBuf, sizeof(subBuf), "Ortho %.1fm \xC2\xB7 %s", orthoH, aspectTag);
            } else {
                std::string fovStr = schemaDoc_.GetPropertyValue(selectedEntityId_, "CameraComponent", "FovDegrees");
                if (fovStr.empty()) fovStr = schemaDoc_.GetPropertyValue(selectedEntityId_, "CameraComponent", "fov");
                const int fovDeg = fovStr.empty()
                    ? static_cast<int>(std::lround(cameraFovDeg_))
                    : std::clamp(static_cast<int>(std::lround(std::strtof(fovStr.c_str(), nullptr))), 10, 160);
                std::snprintf(subBuf, sizeof(subBuf), "FOV %d\xC2\xB0 \xC2\xB7 %s", fovDeg, aspectTag);
            }
            camSubtitle = subBuf;
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSceneViewportOverlayState",
        {aero::UnifiedValue{drawWorldGrid_},
         aero::UnifiedValue{draw2DColliderGizmos_},
         aero::UnifiedValue{localGizmoSpace_},
         aero::UnifiedValue{showCamPip},
         aero::UnifiedValue{aero::StringValue{std::string_view{camName}}}});
    if (showCamPip) {
        (void)InvokeShellMethod(
            appHost_,
            "HostSetCameraPipSubtitle",
            {aero::UnifiedValue{aero::StringValue{std::string_view{camSubtitle}}}});
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSceneViewportExtendedOverlays",
        {aero::UnifiedValue{static_cast<std::int64_t>(shadingMode_)},
         aero::UnifiedValue{drawColliderGizmos_},
         aero::UnifiedValue{drawCameraGizmos_},
         aero::UnifiedValue{drawLightGizmos_},
         aero::UnifiedValue{drawOrientationCube_}});
    (void)InvokeShellMethod(
        appHost_, "HostSetNavMeshGizmoState",
        {aero::UnifiedValue{navMeshGizmosEnabled_},
         aero::UnifiedValue{static_cast<std::int64_t>(bakedNavMeshCellCount_)}});
    bool hasTilemap = false;
    if (activeEditorMode_ == EditorContextMode::Scene && selectedEntityId_ != 0u) {
        if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
            hasTilemap = NodeHasCardId(tn, "Tilemap2D") ||
                         NodeHasCardId(tn, "TilemapGrid") ||
                         NodeHasCardId(tn, "TilemapLayer");
        }
    }
    tilemapDrawerOpen_ = false;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetTilemapToolbarState",
        {aero::UnifiedValue{tilemapBrushEnabled_ && !IsTilemapEditingLocked()},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapBrushMode_)},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapActiveTileId_)},
         aero::UnifiedValue{hasTilemap && !IsTilemapEditingLocked()}});
    SyncTilemapPaletteToUi();
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetViewportToolOptions",
        {aero::UnifiedValue{static_cast<std::int64_t>(gizmoPivotMode_)},
         aero::UnifiedValue{surfaceSnapEnabled_},
         aero::UnifiedValue{aero::FloatValue{snapTranslateStep_}},
         aero::UnifiedValue{aero::FloatValue{snapRotateStepDeg_}},
         aero::UnifiedValue{aero::FloatValue{snapScaleStep_}},
         aero::UnifiedValue{aero::FloatValue{flySpeed_}},
         aero::UnifiedValue{gizmoSelectToolOnly_}});
    SyncOrientationCubeToUi();
    SyncHardwareGizmosToUi();
}

void StudioWorkbenchSession::SyncHardwareGizmosToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    lastHardwareGizmoLineCount_ = 0u;
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginHardwareGizmos");
    (void)InvokeShellMethod(appHost_, "HostSetGizmoDragActive", {aero::UnifiedValue{gizmoDragActive_}});

    const std::uint64_t overlayTmId = [&]() -> std::uint64_t {
        if (IsTilemapEditingLocked()) return 0u;
        if (selectedEntityId_ != 0u) {
            const std::uint64_t resolved = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
            if (resolved != 0u) return resolved;
            if (ReadTilemapDocInfo(schemaDoc_, selectedEntityId_).present) return selectedEntityId_;
        }
        if (cameraOrtho2D_ || tilemapBrushEnabled_ || drawWorldGrid_ || navMeshGizmosEnabled_) {
            return FindPrimaryTilemapEntityId(schemaDoc_);
        }
        return 0u;
    }();
    if (activeEditorMode_ != EditorContextMode::Scene ||
        (selectedEntityIds_.empty() && lastPluginGizmos_.Empty() && overlayTmId == 0u &&
         !(cameraOrtho2D_ && drawWorldGrid_))) {
        hoveredGizmoAxis_ = StudioGizmoAxis::None;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostCommitHardwareGizmos",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::FloatValue{0.5f}},
             aero::UnifiedValue{aero::FloatValue{0.5f}}});
        return;
    }

    const std::uint32_t vpW = std::max<std::uint32_t>(64u, sceneViewportW_);
    const std::uint32_t vpH = std::max<std::uint32_t>(64u, sceneViewportH_);
    const float fW = static_cast<float>(vpW);
    const float fH = static_cast<float>(vpH);

    const float* vm = latestViewportMeta_.viewMatrix;
    const float* pm = latestViewportMeta_.projMatrix;
    const bool useHostMatrices =
        HasExternalRuntimeConnected() &&
        (std::fabs(pm[0]) > 1e-5f || std::fabs(pm[5]) > 1e-5f);

    auto projectWorldNorm = [&](StudioVec3 wpos, float& outNx, float& outNy) noexcept -> bool {
        if (useHostMatrices) {
            const float vx = vm[0] * wpos.x + vm[1] * wpos.y + vm[2] * wpos.z + vm[3];
            const float vy = vm[4] * wpos.x + vm[5] * wpos.y + vm[6] * wpos.z + vm[7];
            const float vz = vm[8] * wpos.x + vm[9] * wpos.y + vm[10] * wpos.z + vm[11];
            const float vw = vm[12] * wpos.x + vm[13] * wpos.y + vm[14] * wpos.z + vm[15];
            const float cx = pm[0] * vx + pm[1] * vy + pm[2] * vz + pm[3] * vw;
            const float cy = pm[4] * vx + pm[5] * vy + pm[6] * vz + pm[7] * vw;
            const float cw = pm[12] * vx + pm[13] * vy + pm[14] * vz + pm[15] * vw;
            if (cameraOrtho2D_) {
                if (std::fabs(cw) < 1e-6f) return false;
                outNx = (cx / cw) * 0.5f + 0.5f;
                outNy = 0.5f - (cy / cw) * 0.5f;
                return true;
            }
            if (cw <= 0.05f) return false;
            outNx = (cx / cw) * 0.5f + 0.5f;
            outNy = 0.5f - (cy / cw) * 0.5f;
            return true;
        }
        if (cameraOrtho2D_) {
            const float pxPerUnit = fH / (2.0f * std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f));
            outNx = 0.5f + ((wpos.x - cameraTarget_.x) * pxPerUnit) / fW;
            outNy = 0.5f - ((wpos.y - cameraTarget_.y) * pxPerUnit) / fH;
            return true;
        }
        const StudioVec3 camPos = cameraPos_;
        const StudioVec3 camTarget = cameraTarget_;
        float sx = 0.0f, sy = 0.0f, sd = 0.0f;
        if (!ProjectWorldToViewport(wpos.x, wpos.y, wpos.z, camPos, camTarget, cameraFovDeg_, vpW, vpH, sx, sy, sd)) {
            return false;
        }
        outNx = sx / fW;
        outNy = sy / fH;
        return true;
    };

    auto pushPrim = [&](int kind, float nx0, float ny0, float nx1, float ny1, int a, int r, int g, int b, float thick) {
        ++lastHardwareGizmoLineCount_;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddHardwareGizmoPrim",
            {aero::UnifiedValue{static_cast<std::int64_t>(kind)},
             aero::UnifiedValue{aero::FloatValue{nx0}},
             aero::UnifiedValue{aero::FloatValue{ny0}},
             aero::UnifiedValue{aero::FloatValue{nx1}},
             aero::UnifiedValue{aero::FloatValue{ny1}},
             aero::UnifiedValue{static_cast<std::int64_t>(a)},
             aero::UnifiedValue{static_cast<std::int64_t>(r)},
             aero::UnifiedValue{static_cast<std::int64_t>(g)},
             aero::UnifiedValue{static_cast<std::int64_t>(b)},
             aero::UnifiedValue{aero::FloatValue{thick}}});
    };

    // Emit Tilemap Viewport-Aligned Terrain Grid, Navigation Layer Overlays & Live Brush Preview
    std::string tilemapReadout;
    float tilemapReadoutNx = 0.5f;
    float tilemapReadoutNy = 0.5f;
    if (cameraOrtho2D_ && overlayTmId != 0u) {
        const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, overlayTmId);
        StudioVec3 tmPos{};
        if (tm.present && tm.width > 0 && tm.height > 0 && ComputeNodeWorldPos(schemaDoc_, overlayTmId, tmPos.x, tmPos.y, tmPos.z)) {
            float scX = 1.0f, scY = 1.0f;
            ReadNodeWorldScaleXY(schemaDoc_, overlayTmId, scX, scY);
            const float cellW = std::max(0.05f, tm.tileSize * scX);
            const float cellH = std::max(0.05f, tm.tileSize * scY);

            float visMinX = 0.0f, visMinY = 0.0f, visMaxX = 0.0f, visMaxY = 0.0f;
            (void)ViewportNormToWorld2D(0.0f, 1.0f, visMinX, visMinY);
            (void)ViewportNormToWorld2D(1.0f, 0.0f, visMaxX, visMaxY);
            if (visMinX > visMaxX) std::swap(visMinX, visMaxX);
            if (visMinY > visMaxY) std::swap(visMinY, visMaxY);

            const int minTx = std::max(0, static_cast<int>(std::floor((visMinX - tmPos.x) / cellW)));
            const int maxTx = std::min(tm.width - 1, static_cast<int>(std::ceil((visMaxX - tmPos.x) / cellW)) - 1);
            const int minTy = std::max(0, static_cast<int>(std::floor((visMinY - tmPos.y) / cellH)));
            const int maxTy = std::min(tm.height - 1, static_cast<int>(std::ceil((visMaxY - tmPos.y) / cellH)) - 1);

            // Semantic layers are editor-only overlays, explicitly selected in Tilemap Brushes.
            const int previewLayerKind = tilemapDebugOverlayMode_ == 5 ? 1 :
                                         tilemapDebugOverlayMode_ == 6 ? 3 :
                                         tilemapDebugOverlayMode_ == 7 ? 5 :
                                         tilemapDebugOverlayMode_ == 8 ? 4 : 0;
            if (previewLayerKind != 0) {
                auto resolveOverlayStyle = [](int lKind, int tid,
                                              int& outFr, int& outFg, int& outFb, int& outFa,
                                              int& outBr, int& outBg, int& outBb, int& outBa) {
                    if (lKind == 1) {
                        // Cliff / Collision layer: distinct crimson-coral fill & crisp boundary
                        outFr = 244; outFg = 72; outFb = 62; outFa = 82;
                        outBr = 255; outBg = 118; outBb = 102; outBa = 225;
                    } else if (lKind == 2) {
                        outFr = 245; outFg = 175; outFb = 42; outFa = 85;
                        outBr = 255; outBg = 205; outBb = 86; outBa = 220;
                    } else if (lKind == 4) {
                        outFr = 30; outFg = 36; outFb = 64; outFa = tid == 0 ? 150 : 75;
                        outBr = 96; outBg = 112; outBb = 164; outBa = 185;
                    } else if (lKind == 5) {
                        outFr = 56; outFg = 189; outFb = 248; outFa = 82;
                        outBr = 112; outBg = 218; outBb = 255; outBa = 215;
                    } else if (tid == 1) {
                        outFr = 36; outFg = 218; outFb = 115; outFa = 82;
                        outBr = 78; outBg = 242; outBb = 152; outBa = 215;
                    } else if (tid == 2) {
                        outFr = 56; outFg = 189; outFb = 248; outFa = 82;
                        outBr = 112; outBg = 218; outBb = 255; outBa = 215;
                    } else if (tid == 3) {
                        outFr = 244; outFg = 63; outFb = 94; outFa = 92;
                        outBr = 255; outBg = 110; outBb = 134; outBa = 220;
                    } else {
                        outFr = 245; outFg = 175; outFb = 42; outFa = 85;
                        outBr = 255; outBg = 205; outBb = 86; outBa = 215;
                    }
                };
                auto emitOverlayCells = [&](const std::vector<int>& cells, int lKind, float ox, float oy, float oz, float cw, float ch, int lw, int lh) {
                    // Semantic grids may have another origin or cell size (e.g. RTS fog).
                    const int lMinTx = std::max(0, static_cast<int>(std::floor((visMinX - ox) / cw)));
                    const int lMaxTx = std::min(lw - 1, static_cast<int>(std::ceil((visMaxX - ox) / cw)) - 1);
                    const int lMinTy = std::max(0, static_cast<int>(std::floor((visMinY - oy) / ch)));
                    const int lMaxTy = std::min(lh - 1, static_cast<int>(std::ceil((visMaxY - oy) / ch)) - 1);
                    if (lMaxTx < lMinTx || lMaxTy < lMinTy) return;
                    const int spanW = lMaxTx - lMinTx + 1;
                    const int spanH = lMaxTy - lMinTy + 1;
                    auto cellAt = [&](int tx, int ty) noexcept -> int {
                        if (tx < 0 || tx >= lw || ty < 0 || ty >= lh) return 0;
                        const std::size_t idx = static_cast<std::size_t>(ty * lw + tx);
                        return idx < cells.size() ? cells[idx] : 0;
                    };

                    // Greedy 2D rectangle merge for all non-empty cells (zero subsampling, invariant across pan/zoom)
                    std::vector<std::uint8_t> visited(static_cast<std::size_t>(spanW * spanH), 0u);
                    for (int ry = 0; ry < spanH; ++ry) {
                        const int ty = lMinTy + ry;
                        for (int rx = 0; rx < spanW; ++rx) {
                            const std::size_t vIdx = static_cast<std::size_t>(ry * spanW + rx);
                            if (visited[vIdx]) continue;
                            const int tx = lMinTx + rx;
                            const int tid = cellAt(tx, ty);
                            if (lKind == 4 ? tid >= 2 : tid <= 0) {
                                visited[vIdx] = 1u;
                                continue;
                            }
                            int rw = 1;
                            while (rx + rw < spanW &&
                                   !visited[static_cast<std::size_t>(ry * spanW + (rx + rw))] &&
                                   cellAt(lMinTx + rx + rw, ty) == tid) {
                                ++rw;
                            }
                            int rh = 1;
                            while (ry + rh < spanH) {
                                bool rowOk = true;
                                for (int dx = 0; dx < rw; ++dx) {
                                    if (visited[static_cast<std::size_t>((ry + rh) * spanW + (rx + dx))] ||
                                        cellAt(lMinTx + rx + dx, lMinTy + ry + rh) != tid) {
                                        rowOk = false;
                                        break;
                                    }
                                }
                                if (!rowOk) break;
                                ++rh;
                            }
                            for (int dy = 0; dy < rh; ++dy) {
                                for (int dx = 0; dx < rw; ++dx) {
                                    visited[static_cast<std::size_t>((ry + dy) * spanW + (rx + dx))] = 1u;
                                }
                            }
                            float nx0 = 0.0f, ny0 = 0.0f, nx1 = 0.0f, ny1 = 0.0f;
                            const float wx0 = ox + static_cast<float>(tx) * cw;
                            const float wy0 = oy + static_cast<float>(ty) * ch;
                            const float wx1 = ox + static_cast<float>(tx + rw) * cw;
                            const float wy1 = oy + static_cast<float>(ty + rh) * ch;
                            if (projectWorldNorm({wx0, wy1, oz}, nx0, ny0) &&
                                projectWorldNorm({wx1, wy0, oz}, nx1, ny1)) {
                                int fr = 0, fg = 0, fb = 0, fa = 0, br = 0, bg = 0, bb = 0, ba = 0;
                                resolveOverlayStyle(lKind, tid, fr, fg, fb, fa, br, bg, bb, ba);
                                pushPrim(4, nx0, ny0, nx1, ny1, fa, fr, fg, fb, 1.0f);
                            }
                        }
                    }

                    // Coalesced horizontal boundary edges (bottom and top edges against empty/different neighbor)
                    for (int ty = lMinTy; ty <= lMaxTy; ++ty) {
                        for (int side = 0; side < 2; ++side) {
                            const int ny = (side == 0) ? (ty - 1) : (ty + 1);
                            const float wy = oy + static_cast<float>(ty + side) * ch;
                            int tx = lMinTx;
                            while (tx <= lMaxTx) {
                                const int tid = cellAt(tx, ty);
                                if (tid <= 0 || cellAt(tx, ny) == tid) {
                                    ++tx;
                                    continue;
                                }
                                int runEnd = tx + 1;
                                while (runEnd <= lMaxTx && cellAt(runEnd, ty) == tid && cellAt(runEnd, ny) != tid) {
                                    ++runEnd;
                                }
                                float lx0 = 0.0f, ly0 = 0.0f, lx1 = 0.0f, ly1 = 0.0f;
                                if (projectWorldNorm({ox + static_cast<float>(tx) * cw, wy, oz}, lx0, ly0) &&
                                    projectWorldNorm({ox + static_cast<float>(runEnd) * cw, wy, oz}, lx1, ly1)) {
                                    int fr = 0, fg = 0, fb = 0, fa = 0, br = 0, bg = 0, bb = 0, ba = 0;
                                    resolveOverlayStyle(lKind, tid, fr, fg, fb, fa, br, bg, bb, ba);
                                    pushPrim(0, lx0, ly0, lx1, ly1, ba, br, bg, bb, 1.4f);
                                }
                                tx = runEnd;
                            }
                        }
                    }

                    // Coalesced vertical boundary edges (left and right edges against empty/different neighbor)
                    for (int tx = lMinTx; tx <= lMaxTx; ++tx) {
                        for (int side = 0; side < 2; ++side) {
                            const int nx = (side == 0) ? (tx - 1) : (tx + 1);
                            const float wx = ox + static_cast<float>(tx + side) * cw;
                            int ty = lMinTy;
                            while (ty <= lMaxTy) {
                                const int tid = cellAt(tx, ty);
                                if (tid <= 0 || cellAt(nx, ty) == tid) {
                                    ++ty;
                                    continue;
                                }
                                int runEnd = ty + 1;
                                while (runEnd <= lMaxTy && cellAt(tx, runEnd) == tid && cellAt(nx, runEnd) != tid) {
                                    ++runEnd;
                                }
                                float lx0 = 0.0f, ly0 = 0.0f, lx1 = 0.0f, ly1 = 0.0f;
                                if (projectWorldNorm({wx, oy + static_cast<float>(runEnd) * ch, oz}, lx0, ly0) &&
                                    projectWorldNorm({wx, oy + static_cast<float>(ty) * ch, oz}, lx1, ly1)) {
                                    int fr = 0, fg = 0, fb = 0, fa = 0, br = 0, bg = 0, bb = 0, ba = 0;
                                    resolveOverlayStyle(lKind, tid, fr, fg, fb, fa, br, bg, bb, ba);
                                    pushPrim(0, lx0, ly0, lx1, ly1, ba, br, bg, bb, 1.4f);
                                }
                                ty = runEnd;
                            }
                        }
                    }
                };
                if (tm.isLayerEntity) {
                    std::vector<bridge::SchemaTreeNode> previewNodes;
                    schemaDoc_.EnumerateTreeNodes(previewNodes);
                    struct OverlayLayerItem {
                        std::uint64_t lid = 0u;
                        TilemapDocInfo info{};
                    };
                    std::vector<OverlayLayerItem> ovLayers;
                    for (const auto& node : previewNodes) {
                        if (std::find(node.attachedCardIds.begin(), node.attachedCardIds.end(), "TilemapLayer") ==
                                node.attachedCardIds.end() || !IsNodeHierarchyActive(schemaDoc_, node.nodeId)) continue;
                        const TilemapDocInfo li = ReadTilemapDocInfo(schemaDoc_, node.nodeId);
                        if (li.layerKind != previewLayerKind && !(previewLayerKind == 1 && li.layerKind == 2)) continue;
                        ovLayers.push_back(OverlayLayerItem{node.nodeId, li});
                    }
                    std::stable_sort(ovLayers.begin(), ovLayers.end(), [](const OverlayLayerItem& a, const OverlayLayerItem& b) {
                        return a.info.sortingOrder < b.info.sortingOrder;
                    });
                    for (const auto& item : ovLayers) {
                        float lx = 0.0f, ly = 0.0f, lz = 0.0f;
                        (void)ComputeNodeWorldPos(schemaDoc_, item.lid, lx, ly, lz);
                        float lscX = 1.0f, lscY = 1.0f;
                        ReadNodeWorldScaleXY(schemaDoc_, item.lid, lscX, lscY);
                        const std::vector<int> cells = ReadTilemapLayerCells(schemaDoc_, item.lid, 0, item.info.width * item.info.height);
                        emitOverlayCells(cells, item.info.layerKind, lx, ly, lz, std::max(0.05f, item.info.EffectiveCellW() * lscX), std::max(0.05f, item.info.EffectiveCellH() * lscY), item.info.width, item.info.height);
                    }
                } else if (previewLayerKind == 3) {
                    for (int li = 0; li < tm.layerCount; ++li) {
                        const std::string lName = schemaDoc_.GetPropertyValue(overlayTmId, "Tilemap2D", "Layer" + std::to_string(li) + "Name");
                        if (!IsNavTilemapLayerName(lName)) continue;
                        bool lVis = true;
                        const std::string vp = schemaDoc_.GetPropertyValue(overlayTmId, "Tilemap2D", "Layer" + std::to_string(li) + "Visible");
                        if (!vp.empty()) lVis = (vp == "true" || vp == "1" || vp == "True");
                        else if (const auto it = tilemapLayerVisibleByIdx_.find(li); it != tilemapLayerVisibleByIdx_.end()) lVis = it->second;
                        if (!lVis) continue;
                        const std::vector<int> cells = ReadTilemapLayerCells(schemaDoc_, overlayTmId, li, tm.width * tm.height);
                        emitOverlayCells(cells, 3, tmPos.x, tmPos.y, tmPos.z, cellW, cellH, tm.width, tm.height);
                    }
                }
            }

            const bool overlayTmActive = (overlayTmId != 0u && IsNodeHierarchyActive(schemaDoc_, overlayTmId));

            // 2) Godot-style Local Tilemap Reference Grid with radial gradient fade (shown only while brushing)
            if (tilemapBrushEnabled_ && overlayTmActive) {
                const float tmMaxX = tmPos.x + static_cast<float>(tm.width) * cellW;
                const float tmMaxY = tmPos.y + static_cast<float>(tm.height) * cellH;
                float bx0 = 0.0f, by0 = 0.0f, bx1 = 0.0f, by1 = 0.0f;
                if (projectWorldNorm({tmPos.x, tmMaxY, tmPos.z}, bx0, by0) &&
                    projectWorldNorm({tmMaxX, tmPos.y, tmPos.z}, bx1, by1)) {
                    pushPrim(5, bx0, by0, bx1, by1, 130, 56, 189, 248, 1.4f);
                }
                float gwx = 0.0f, gwy = 0.0f;
                if (ViewportNormToWorld2D(lastPointerNormX_, lastPointerNormY_, gwx, gwy)) {
                    const float curTxF = (gwx - tmPos.x) / cellW;
                    const float curTyF = (gwy - tmPos.y) / cellH;
                    if (curTxF >= -4.0f && curTxF <= static_cast<float>(tm.width) + 4.0f &&
                        curTyF >= -4.0f && curTyF <= static_cast<float>(tm.height) + 4.0f) {
                        const float radius = 6.5f;
                        const int gx0 = std::max(0, static_cast<int>(std::floor(curTxF - radius)));
                        const int gx1 = std::min(tm.width, static_cast<int>(std::ceil(curTxF + radius)));
                        const int gy0 = std::max(0, static_cast<int>(std::floor(curTyF - radius)));
                        const int gy1 = std::min(tm.height, static_cast<int>(std::ceil(curTyF + radius)));

                        for (int ctx = gx0; ctx <= gx1; ++ctx) {
                            const float wx = tmPos.x + static_cast<float>(ctx) * cellW;
                            const bool major = (ctx % 4 == 0);
                            for (int ty = gy0; ty < gy1; ++ty) {
                                const float dx = static_cast<float>(ctx) - curTxF;
                                const float dy = (static_cast<float>(ty) + 0.5f) - curTyF;
                                const float dist = std::sqrt(dx * dx + dy * dy);
                                if (dist >= radius) continue;
                                const float t = 1.0f - (dist / radius);
                                const float fade = t * t;
                                const int alpha = static_cast<int>(std::lround((major ? 165.0f : 115.0f) * fade));
                                if (alpha < 6) continue;
                                const float wyA = tmPos.y + static_cast<float>(ty) * cellH;
                                const float wyB = tmPos.y + static_cast<float>(ty + 1) * cellH;
                                float lx0 = 0.0f, ly0 = 0.0f, lx1 = 0.0f, ly1 = 0.0f;
                                if (projectWorldNorm({wx, wyB, tmPos.z}, lx0, ly0) &&
                                    projectWorldNorm({wx, wyA, tmPos.z}, lx1, ly1)) {
                                    pushPrim(0, lx0, ly0, lx1, ly1, alpha, 120, 195, 245, major ? 1.2f : 0.9f);
                                }
                            }
                        }
                        for (int cty = gy0; cty <= gy1; ++cty) {
                            const float wy = tmPos.y + static_cast<float>(cty) * cellH;
                            const bool major = (cty % 4 == 0);
                            for (int tx = gx0; tx < gx1; ++tx) {
                                const float dx = (static_cast<float>(tx) + 0.5f) - curTxF;
                                const float dy = static_cast<float>(cty) - curTyF;
                                const float dist = std::sqrt(dx * dx + dy * dy);
                                if (dist >= radius) continue;
                                const float t = 1.0f - (dist / radius);
                                const float fade = t * t;
                                const int alpha = static_cast<int>(std::lround((major ? 165.0f : 115.0f) * fade));
                                if (alpha < 6) continue;
                                const float wxA = tmPos.x + static_cast<float>(tx) * cellW;
                                const float wxB = tmPos.x + static_cast<float>(tx + 1) * cellW;
                                float lx0 = 0.0f, ly0 = 0.0f, lx1 = 0.0f, ly1 = 0.0f;
                                if (projectWorldNorm({wxA, wy, tmPos.z}, lx0, ly0) &&
                                    projectWorldNorm({wxB, wy, tmPos.z}, lx1, ly1)) {
                                    pushPrim(0, lx0, ly0, lx1, ly1, alpha, 120, 195, 245, major ? 1.2f : 0.9f);
                                }
                            }
                        }
                    }
                }
            }

            // 3) Live Tilemap Brush Footprint, Multi-Grid Polygon Outline, Line Preview & Debug Chunks
            if (tilemapDebugOverlayMode_ == 4 && tm.isLayerEntity && overlayTmActive) {
                std::vector<TileChunk16Data> dbgChunks;
                EnumerateTilemapLayerChunks(schemaDoc_, overlayTmId, dbgChunks);
                for (const auto& ch : dbgChunks) {
                    float cnx0 = 0.0f, cny0 = 0.0f, cnx1 = 0.0f, cny1 = 0.0f;
                    const float cwx0 = tmPos.x + static_cast<float>(ch.cx * 16) * cellW;
                    const float cwx1 = tmPos.x + static_cast<float>((ch.cx + 1) * 16) * cellW;
                    const float cwy0 = tmPos.y + static_cast<float>(ch.cy * 16) * cellH;
                    const float cwy1 = tmPos.y + static_cast<float>((ch.cy + 1) * 16) * cellH;
                    if (projectWorldNorm({cwx0, cwy1, tmPos.z}, cnx0, cny0) &&
                        projectWorldNorm({cwx1, cwy0, tmPos.z}, cnx1, cny1)) {
                        pushPrim(5, cnx0, cny0, cnx1, cny1, 185, 250, 204, 21, 1.4f);
                    }
                }
            }
            if (tilemapBrushEnabled_ && overlayTmActive && tilemapBrushMode_ >= 12 && tm.gridShape == 0 &&
                terrainProbeLayer_ == overlayTmId) {
                const float cellX = tm.EffectiveCellW() * scX, cellY = tm.EffectiveCellH() * scY;
                const auto project = [&](float tx, float ty, float& nx, float& ny) {
                    return projectWorldNorm({tmPos.x + tx * cellX, tmPos.y + ty * cellY, tmPos.z}, nx, ny);
                };
                const auto box = [&](float x, float y, float w, float h, bool good, bool edge) {
                    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                    if (project(x, y + h, x0, y0) && project(x + w, y, x1, y1)) {
                        pushPrim(5, x0, y0, x1, y1, edge ? 125 : 75, good ? 38 : 236,
                                 good ? 232 : 62, good ? 150 : 76, edge ? 2.4f : 1.1f);
                    }
                };
                const int mode = tilemapBrushMode_;
                float wx = 0, wy = 0;
                const bool hasPointer = ViewportNormToWorld2D(lastPointerNormX_, lastPointerNormY_, wx, wy);
                const int hx = hasPointer ? static_cast<int>(std::floor((wx - tmPos.x) / cellX)) : -1;
                const int hy = hasPointer ? static_cast<int>(std::floor((wy - tmPos.y) / cellY)) : -1;
                if (mode == 12) {
                    const auto masks = ReadTerrainNavMasks(schemaDoc_, overlayTmId);
                    const auto drawMask = [&](int x, int y, std::uint16_t bits, bool edge) {
                        for (int i = 0; i < 16; ++i) {
                            box(static_cast<float>(x) + static_cast<float>(i % 4) * 0.25f,
                                static_cast<float>(y) + static_cast<float>(i / 4) * 0.25f,
                                0.25f, 0.25f, (bits & (1u << i)) != 0u, edge);
                        }
                    };
                    unsigned shown = 0;
                    for (const auto& entry : masks) {
                        const auto [x, y] = entry.first;
                        if (x >= minTx && x <= maxTx && y >= minTy && y <= maxTy && (x != hx || y != hy)) {
                            drawMask(x, y, entry.second, false);
                            if (++shown == 240u) break;
                        }
                    }
                    if (hx >= 0 && hx < tm.width && hy >= 0 && hy < tm.height) {
                        const auto bits = TerrainNavMaskAt(schemaDoc_, overlayTmId, tm, masks, hx, hy);
                        drawMask(hx, hy, bits, true);
                        char label[64]{};
                        std::snprintf(label, sizeof(label), "4x4 (%d,%d) 0x%04X", hx, hy, static_cast<unsigned>(bits));
                        tilemapReadout = label;
                    } else {
                        tilemapReadout = "4x4: click to toggle; Shift+click to restore";
                    }
                } else if (mode == 13) {
                    const auto point = [&](int x, int y) {
                        box(static_cast<float>(x) / 4.0f, static_cast<float>(y) / 4.0f, 0.25f, 0.25f, true, true);
                    };
                    if (terrainProbeX_ >= 0) point(terrainProbeX_, terrainProbeY_);
                    if (terrainProbeEndX_ >= 0) point(terrainProbeEndX_, terrainProbeEndY_);
                    for (std::size_t i = 1; i < terrainProbePath_.size(); ++i) {
                        const auto [ax, ay] = terrainProbePath_[i - 1];
                        const auto [bx, by] = terrainProbePath_[i];
                        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                        if (project((ax + 0.5f) / 4.0f, (ay + 0.5f) / 4.0f, x0, y0) &&
                            project((bx + 0.5f) / 4.0f, (by + 0.5f) / 4.0f, x1, y1)) {
                            pushPrim(0, x0, y0, x1, y1, 255, 63, 238, 241, 2.8f);
                        }
                    }
                    tilemapReadout = terrainProbeX_ < 0 ? "Test path: click start subcell" :
                        terrainProbeEndX_ < 0 ? "Test path: click goal subcell" :
                        terrainProbePath_.empty() ? "No static path (check endpoint and masks)" :
                        "Static path: " + std::to_string(terrainProbePath_.size() - 1) + " subcell steps";
                } else if (mode == 14) {
                    if (terrainProbeX_ >= 0) {
                        box(terrainProbeX_ / 4.0f, terrainProbeY_ / 4.0f, 2.0f, 2.0f, terrainProbeCanBuild_, true);
                        tilemapReadout = terrainProbeCanBuild_ ? "2x2: buildable on terrain" : "2x2: blocked by terrain or map edge";
                    } else {
                        tilemapReadout = "Test 2x2: click bottom-left cell";
                    }
                }
                tilemapReadoutNx = 0.30f;
                tilemapReadoutNy = 0.09f;
            }
            if (tilemapBrushEnabled_ && overlayTmActive && tilemapBrushMode_ < 12) {
                float pwx = 0.0f, pwy = 0.0f;
                if (ViewportNormToWorld2D(lastPointerNormX_, lastPointerNormY_, pwx, pwy)) {
                    const float effCw = tm.EffectiveCellW() * scX;
                    const float effCh = tm.EffectiveCellH() * scY;
                    int hoverTx = 0, hoverTy = 0;
                    TileGridLocalXYToCell(tm.gridShape, effCw, effCh, pwx - tmPos.x, pwy - tmPos.y, hoverTx, hoverTy);
                    const bool inBounds = tm.isLayerEntity || (hoverTx >= 0 && hoverTx < tm.width && hoverTy >= 0 && hoverTy < tm.height);
                    if (inBounds) {
                        const auto* tmNode = schemaDoc_.FindTreeNode(overlayTmId);
                        const bool isLocked = IsNodeOrAncestorLocked(schemaDoc_, overlayTmId);
                        const int previewMode = tilemapHoverAltEyedropper_ ? 4 : tilemapBrushMode_;
                        int cr = 34, cg = 211, cb = 238;
                        if (isLocked) { cr = 249; cg = 115; cb = 22; }
                        else if (previewMode == 1) { cr = 244; cg = 63; cb = 94; }
                        else if (previewMode == 3) { cr = 250; cg = 204; cb = 21; }
                        else if (previewMode == 4) { cr = 96; cg = 165; cb = 250; }
                        else if (previewMode == 6) { cr = 74; cg = 222; cb = 128; }
                        else if (previewMode == 7) { cr = 192; cg = 132; cb = 252; }
                        else if (previewMode == 8) { cr = 251; cg = 146; cb = 60; }
                        else if (previewMode == 9) { cr = 56; cg = 189; cb = 248; }
                        else if (previewMode == 11) { cr = 56; cg = 189; cb = 248; }

                        if (tm.gridShape == 0) {
                            int fx0 = hoverTx, fy0 = hoverTy, fx1 = hoverTx + 1, fy1 = hoverTy + 1;
                            if (tilemapViewportPainting_ && previewMode == 2) {
                                fx0 = std::min(tilemapPaintStartTx_, tilemapPaintLastTx_);
                                fx1 = std::max(tilemapPaintStartTx_, tilemapPaintLastTx_) + 1;
                                fy0 = std::min(tilemapPaintStartTy_, tilemapPaintLastTy_);
                                fy1 = std::max(tilemapPaintStartTy_, tilemapPaintLastTy_) + 1;
                            } else if (previewMode == 0 || previewMode == 1) {
                                const int sCols = std::max(1, tilemapStampCols_);
                                const int sRows = std::max(1, tilemapStampRows_);
                                fx1 = tm.isLayerEntity ? (hoverTx + sCols) : std::min(tm.width, hoverTx + sCols);
                                if (previewMode == 0 && sRows > 1) {
                                    fy0 = tm.isLayerEntity ? (hoverTy - (sRows - 1)) : std::max(0, hoverTy - (sRows - 1));
                                    fy1 = hoverTy + 1;
                                } else {
                                    fy1 = tm.isLayerEntity ? (hoverTy + sRows) : std::min(tm.height, hoverTy + sRows);
                                }
                            }
                            float hnx0 = 0.0f, hny0 = 0.0f, hnx1 = 0.0f, hny1 = 0.0f;
                            if (projectWorldNorm({tmPos.x + static_cast<float>(fx0) * effCw, tmPos.y + static_cast<float>(fy1) * effCh, tmPos.z}, hnx0, hny0) &&
                                projectWorldNorm({tmPos.x + static_cast<float>(fx1) * effCw, tmPos.y + static_cast<float>(fy0) * effCh, tmPos.z}, hnx1, hny1)) {
                                pushPrim(4, hnx0, hny0, hnx1, hny1, isLocked ? 65 : 75, cr, cg, cb, 1.0f);
                                pushPrim(5, hnx0, hny0, hnx1, hny1, 240, cr, cg, cb, 2.0f);
                                tilemapReadoutNx = (hnx0 + hnx1) * 0.5f;
                                tilemapReadoutNy = std::min(hny0, hny1);
                            }
                            if ((tm.layerKind == 1 || tm.layerKind == 2 || tm.layerKind == 3 || tm.layerKind == 5 || tm.layerMode == 2) &&
                                previewMode != 11 && tilemapNavShape_ >= 1 && tilemapNavShape_ <= 4) {
                                const auto shPts = BuildNavShapeNormPolygon(tilemapNavShape_, tilemapPlaceFlipH_, tilemapPlaceFlipV_, tilemapPlaceRot90_);
                                const float cellWx0 = tmPos.x + static_cast<float>(hoverTx) * effCw;
                                const float cellWy0 = tmPos.y + static_cast<float>(hoverTy) * effCh;
                                for (std::size_t si = 0u; si < shPts.size(); ++si) {
                                    const auto& pA = shPts[si];
                                    const auto& pB = shPts[(si + 1u) % shPts.size()];
                                    float sx0 = 0.0f, sy0 = 0.0f, sx1 = 0.0f, sy1 = 0.0f;
                                    if (projectWorldNorm({cellWx0 + pA.x * effCw, cellWy0 + pA.y * effCh, tmPos.z}, sx0, sy0) &&
                                        projectWorldNorm({cellWx0 + pB.x * effCw, cellWy0 + pB.y * effCh, tmPos.z}, sx1, sy1)) {
                                        pushPrim(0, sx0, sy0, sx1, sy1, 245, 74, 222, 128, 2.4f);
                                    }
                                }
                            }
                        } else {
                            // Diamond or Hexagon outline for Iso / Hex grids
                            float clx = 0.0f, cly = 0.0f;
                            TileGridCellToLocalXY(tm.gridShape, effCw, effCh, hoverTx, hoverTy, clx, cly);
                            const float wx = tmPos.x + clx;
                            const float wy = tmPos.y + cly + static_cast<float>(tilemapPlaceElevation_) * tm.elevationStepY * scY;
                            std::vector<StudioVec2> polyPts;
                            if (tm.gridShape == 1 || tm.gridShape == 2) {
                                polyPts = {{wx, wy + effCh * 0.5f}, {wx + effCw * 0.5f, wy}, {wx, wy - effCh * 0.5f}, {wx - effCw * 0.5f, wy}};
                            } else if (tm.gridShape == 3) {
                                polyPts = {{wx, wy + effCh * 0.5f}, {wx + effCw * 0.5f, wy + effCh * 0.25f}, {wx + effCw * 0.5f, wy - effCh * 0.25f},
                                           {wx, wy - effCh * 0.5f}, {wx - effCw * 0.5f, wy - effCh * 0.25f}, {wx - effCw * 0.5f, wy + effCh * 0.25f}};
                            } else {
                                polyPts = {{wx + effCw * 0.5f, wy}, {wx + effCw * 0.25f, wy + effCh * 0.5f}, {wx - effCw * 0.25f, wy + effCh * 0.5f},
                                           {wx - effCw * 0.5f, wy}, {wx - effCw * 0.25f, wy - effCh * 0.5f}, {wx + effCw * 0.25f, wy - effCh * 0.5f}};
                            }
                            for (std::size_t pi = 0u; pi < polyPts.size(); ++pi) {
                                const auto& pA = polyPts[pi];
                                const auto& pB = polyPts[(pi + 1u) % polyPts.size()];
                                float nx0 = 0.0f, ny0 = 0.0f, nx1 = 0.0f, ny1 = 0.0f;
                                if (projectWorldNorm({pA.x, pA.y, tmPos.z}, nx0, ny0) &&
                                    projectWorldNorm({pB.x, pB.y, tmPos.z}, nx1, ny1)) {
                                    pushPrim(0, nx0, ny0, nx1, ny1, 240, cr, cg, cb, 2.0f);
                                }
                            }
                            float cnx = 0.5f, cny = 0.5f;
                            if (projectWorldNorm({wx, wy + effCh * 0.5f, tmPos.z}, cnx, cny)) {
                                tilemapReadoutNx = cnx;
                                tilemapReadoutNy = cny;
                            }
                        }

                        // Line Rubberband preview (Shift+Line or Line tool)
                        const bool showLine = (previewMode == 5 && tilemapViewportPainting_) ||
                            (tilemapHoverShiftLine_ && tilemapPaintLastTx_ > -900000);
                        if (showLine) {
                            const int sxTx = (previewMode == 5 && tilemapViewportPainting_) ? tilemapPaintStartTx_ : tilemapPaintLastTx_;
                            const int sxTy = (previewMode == 5 && tilemapViewportPainting_) ? tilemapPaintStartTy_ : tilemapPaintLastTy_;
                            float slx0 = 0.0f, sly0 = 0.0f, slx1 = 0.0f, sly1 = 0.0f;
                            TileGridCellToLocalXY(tm.gridShape, effCw, effCh, sxTx, sxTy, slx0, sly0);
                            TileGridCellToLocalXY(tm.gridShape, effCw, effCh, hoverTx, hoverTy, slx1, sly1);
                            float nxs = 0.0f, nys = 0.0f, nxe = 0.0f, nye = 0.0f;
                            if (projectWorldNorm({tmPos.x + slx0, tmPos.y + sly0, tmPos.z}, nxs, nys) &&
                                projectWorldNorm({tmPos.x + slx1, tmPos.y + sly1, tmPos.z}, nxe, nye)) {
                                pushPrim(0, nxs, nys, nxe, nye, 230, cr, cg, cb, 2.2f);
                            }
                        }

                        char xformBuf[48]{};
                        if (tilemapPlaceRot90_ != 0 || tilemapPlaceFlipH_ || tilemapPlaceFlipV_ || tilemapPlaceElevation_ != 0) {
                            std::snprintf(xformBuf, sizeof(xformBuf), " R%d%s%s E%+d",
                                (tilemapPlaceRot90_ & 3) * 90,
                                tilemapPlaceFlipH_ ? " FH" : "",
                                tilemapPlaceFlipV_ ? " FV" : "",
                                tilemapPlaceElevation_);
                        }
                        char tbuf[144]{};
                        const char* prefix = (previewMode == 11) ? "Pick" : "Tile";
                        if (tm.isLayerEntity && tmNode) {
                            std::snprintf(tbuf, sizeof(tbuf), "%s (%d, %d) [%s]%s%s",
                                prefix, hoverTx, hoverTy, tmNode->name.c_str(), xformBuf, isLocked ? " [LOCKED]" : "");
                        } else {
                            std::snprintf(tbuf, sizeof(tbuf), "%s (%d, %d) L%d%s%s",
                                prefix, hoverTx, hoverTy, tilemapActiveLayer_, xformBuf, isLocked ? " [LOCKED]" : "");
                        }
                        tilemapReadout = tbuf;
                    }
                    if (tilemapHasEditCell_) {
                        float clx = 0.0f, cly = 0.0f;
                        TileGridCellToLocalXY(tm.gridShape, effCw, effCh, tilemapEditCellTx_, tilemapEditCellTy_, clx, cly);
                        const float ox = tmPos.x + clx - effCw * 0.5f;
                        const float oy = tmPos.y + cly - effCh * 0.5f;
                        float snx0 = 0.0f, sny0 = 0.0f, snx1 = 0.0f, sny1 = 0.0f;
                        if (projectWorldNorm({ox, oy + effCh, tmPos.z}, snx0, sny0) &&
                            projectWorldNorm({ox + effCw, oy, tmPos.z}, snx1, sny1)) {
                            pushPrim(5, snx0, sny0, snx1, sny1, 245, 250, 204, 21, 2.2f);
                        }
                        if (tilemapBrushMode_ == 10 || tm.layerKind != 0 || tm.layerMode == 2) {
                            int cTid = 0;
                            std::uint32_t cFlg = 0u;
                            ReadTilemapLayerCellAndFlags(schemaDoc_, overlayTmId, 0, tm.width, tm.height, tilemapEditCellTx_, tilemapEditCellTy_, cTid, cFlg);
                            bool editInv = false;
                            const auto ePts = ReadCellEffectiveNavPolygon(schemaDoc_, overlayTmId, tilemapEditCellTx_, tilemapEditCellTy_, cFlg, editInv);
                            const int er = editInv ? 248 : 34;
                            const int eg = editInv ? 113 : 211;
                            const int eb = editInv ? 113 : 238;
                            for (std::size_t pi = 0u; pi < ePts.size(); ++pi) {
                                const auto& pA = ePts[pi];
                                const auto& pB = ePts[(pi + 1u) % ePts.size()];
                                float vx0 = 0.0f, vy0 = 0.0f, vx1 = 0.0f, vy1 = 0.0f;
                                if (projectWorldNorm({ox + pA.x * effCw, oy + pA.y * effCh, tmPos.z}, vx0, vy0) &&
                                    projectWorldNorm({ox + pB.x * effCw, oy + pB.y * effCh, tmPos.z}, vx1, vy1)) {
                                    pushPrim(0, vx0, vy0, vx1, vy1, 250, er, eg, eb, 2.4f);
                                }
                            }
                            const bool hasPoly = !schemaDoc_.GetPropertyValue(overlayTmId, "TilemapLayer", NavPolyPropKey(tilemapEditCellTx_, tilemapEditCellTy_)).empty();
                            if (tilemapBrushMode_ == 10 || (tilemapBrushMode_ == 11 && (tilemapNavShape_ == 5 || hasPoly))) {
                                const float hHalf = 0.0075f;
                                for (std::size_t pi = 0u; pi < ePts.size(); ++pi) {
                                    float hx = 0.0f, hy = 0.0f;
                                    if (projectWorldNorm({ox + ePts[pi].x * effCw, oy + ePts[pi].y * effCh, tmPos.z}, hx, hy)) {
                                        const bool activeV = (static_cast<int>(pi) == tilemapPolyDragVertex_);
                                        pushPrim(2, hx - hHalf, hy - hHalf, hx + hHalf, hy + hHalf,
                                                 255, activeV ? 250 : er, activeV ? 204 : eg, activeV ? 21 : eb, 1.5f);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 1. Selection wire boxes for all selected entities + compute active Pivot / Center origin
    StudioVec3 sumPos{};
    std::size_t validCount = 0u;
    StudioVec3 primaryPos{};
    bool hasPrimaryPos = false;

    for (const auto id : selectedEntityIds_) {
        StudioVec3 pos{};
        if (!FindNodeLocalPosition(id, pos)) continue;
        sumPos.x += pos.x; sumPos.y += pos.y; sumPos.z += pos.z;
        ++validCount;
        if (id == selectedEntityId_ || !hasPrimaryPos) {
            primaryPos = pos;
            hasPrimaryPos = true;
        }

        const bool isPrimary = (id == selectedEntityId_);
        const int br = 255;
        const int bg = isPrimary ? 196 : 220;
        const int bb = isPrimary ? 45 : 120;
        if (cameraOrtho2D_) {
            float x0, y0, x1, y1;
            if (projectWorldNorm({pos.x - 0.52f, pos.y - 0.52f, pos.z}, x0, y0) &&
                projectWorldNorm({pos.x + 0.52f, pos.y + 0.52f, pos.z}, x1, y1)) {
                pushPrim(0, x0, y0, x1, y0, 225, br, bg, bb, 1.5f);
                pushPrim(0, x1, y0, x1, y1, 225, br, bg, bb, 1.5f);
                pushPrim(0, x1, y1, x0, y1, 225, br, bg, bb, 1.5f);
                pushPrim(0, x0, y1, x0, y0, 225, br, bg, bb, 1.5f);
            }
        } else {
            static constexpr int kBoxEdges[12][2] = {
                {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
            const float h = 0.54f;
            const StudioVec3 corners[8] = {
                {pos.x - h, pos.y - h, pos.z - h}, {pos.x + h, pos.y - h, pos.z - h},
                {pos.x + h, pos.y + h, pos.z - h}, {pos.x - h, pos.y + h, pos.z - h},
                {pos.x - h, pos.y - h, pos.z + h}, {pos.x + h, pos.y - h, pos.z + h},
                {pos.x + h, pos.y + h, pos.z + h}, {pos.x - h, pos.y + h, pos.z + h}};
            float cnX[8]{}, cnY[8]{};
            bool okBox = true;
            for (int c = 0; c < 8; ++c) {
                if (!projectWorldNorm(corners[c], cnX[c], cnY[c])) { okBox = false; break; }
            }
            if (okBox) {
                for (const auto& ed : kBoxEdges) {
                    pushPrim(0, cnX[ed[0]], cnY[ed[0]], cnX[ed[1]], cnY[ed[1]], 215, br, bg, bb, 1.4f);
                }
            }
        }
    }

    // Emit any plugin gizmos into the GPU vector batch
    for (const auto& cmd : lastPluginGizmos_.commands) {
        if (cmd.kind == StudioGizmoCommandKind::Line3D) {
            float x0, y0, x1, y1;
            if (projectWorldNorm(cmd.p0, x0, y0) && projectWorldNorm(cmd.p1, x1, y1)) {
                pushPrim(0, x0, y0, x1, y1,
                    static_cast<int>(std::clamp(cmd.color.a, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(std::clamp(cmd.color.r, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(std::clamp(cmd.color.g, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(std::clamp(cmd.color.b, 0.0f, 1.0f) * 255.0f),
                    1.8f);
            }
        } else if (cmd.kind == StudioGizmoCommandKind::Line2D) {
            pushPrim(0, cmd.p0.x, cmd.p0.y, cmd.p1.x, cmd.p1.y,
                static_cast<int>(std::clamp(cmd.color.a, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(cmd.color.r, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(cmd.color.g, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(cmd.color.b, 0.0f, 1.0f) * 255.0f),
                1.8f);
        }
    }

    float pivotNx = 0.5f, pivotNy = 0.5f;
    if (!gizmoSelectToolOnly_ && validCount > 0u) {
        const StudioVec3 origin = (gizmoPivotMode_ == GizmoPivotMode::Center && validCount > 1u)
            ? StudioVec3{sumPos.x / static_cast<float>(validCount), sumPos.y / static_cast<float>(validCount), sumPos.z / static_cast<float>(validCount)}
            : primaryPos;

        if (projectWorldNorm(origin, pivotNx, pivotNy)) {
            const float camDist = std::sqrt(
                (cameraPos_.x - origin.x) * (cameraPos_.x - origin.x) +
                (cameraPos_.y - origin.y) * (cameraPos_.y - origin.y) +
                (cameraPos_.z - origin.z) * (cameraPos_.z - origin.z));
            const float gLen = cameraOrtho2D_ ? 1.35f : std::clamp(camDist * 0.16f, 0.75f, 6.0f);

            StudioVec3 bx{1.0f, 0.0f, 0.0f};
            StudioVec3 by{0.0f, 1.0f, 0.0f};
            StudioVec3 bz{0.0f, 0.0f, 1.0f};
            if (localGizmoSpace_ && selectedEntityId_ != 0u &&
                !(gizmoPivotMode_ == GizmoPivotMode::Center && validCount > 1u)) {
                const float rxD = std::strtof(schemaDoc_.GetPropertyValue(selectedEntityId_, "Transform", "Rotation.X").c_str(), nullptr);
                const float ryD = std::strtof(schemaDoc_.GetPropertyValue(selectedEntityId_, "Transform", "Rotation.Y").c_str(), nullptr);
                const float rzD = std::strtof(schemaDoc_.GetPropertyValue(selectedEntityId_, "Transform", "Rotation.Z").c_str(), nullptr);
                ComputeEntityOrthonormalBasis(rxD, ryD, rzD, bx, by, bz);
            }

            float xEndNx = pivotNx, xEndNy = pivotNy;
            float yEndNx = pivotNx, yEndNy = pivotNy;
            float zEndNx = pivotNx, zEndNy = pivotNy;
            (void)projectWorldNorm({origin.x + bx.x * gLen, origin.y + bx.y * gLen, origin.z + bx.z * gLen}, xEndNx, xEndNy);
            (void)projectWorldNorm({origin.x + by.x * gLen, origin.y + by.y * gLen, origin.z + by.z * gLen}, yEndNx, yEndNy);
            if (!cameraOrtho2D_) {
                (void)projectWorldNorm({origin.x + bz.x * gLen, origin.y + bz.y * gLen, origin.z + bz.z * gLen}, zEndNx, zEndNy);
            }

            // Compute 2D RectTransform bounds when rect2DGizmoMode_ is active
            float rectMinWx = origin.x - 0.5f, rectMaxWx = origin.x + 0.5f;
            float rectMinWy = origin.y - 0.5f, rectMaxWy = origin.y + 0.5f;
            float rNx0 = pivotNx - 0.04f, rNy0 = pivotNy - 0.04f;
            float rNx1 = pivotNx + 0.04f, rNy1 = pivotNy + 0.04f;
            if (rect2DGizmoMode_ && selectedEntityId_ != 0u) {
                if (const auto* selTn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
                    StudioVec3 selPos{};
                    (void)FindNodeLocalPosition(selectedEntityId_, selPos);
                    const auto hasCard = [&](std::string_view cid) {
                        return std::find(selTn->attachedCardIds.begin(), selTn->attachedCardIds.end(), cid) != selTn->attachedCardIds.end();
                    };
                    auto parseVec2 = [](const std::string& s, float dx, float dy) -> StudioVec2 {
                        const auto cm = s.find(',');
                        if (cm == std::string::npos) return {dx, dy};
                        return {std::max(0.05f, std::strtof(s.substr(0u, cm).c_str(), nullptr)),
                                std::max(0.05f, std::strtof(s.substr(cm + 1u).c_str(), nullptr))};
                    };
                    if (hasCard("Sprite2D") || hasCard("SpriteRenderer2D")) {
                        const std::string cid = hasCard("Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                        const StudioVec2 sz = parseVec2(schemaDoc_.GetPropertyValue(selectedEntityId_, cid, "Size"), 1.0f, 1.0f);
                        rectMinWx = selPos.x - sz.x * 0.5f; rectMaxWx = selPos.x + sz.x * 0.5f;
                        rectMinWy = selPos.y - sz.y * 0.5f; rectMaxWy = selPos.y + sz.y * 0.5f;
                    } else if (hasCard("Tilemap2D") || hasCard("TilemapLayer") || hasCard("TilemapGrid")) {
                        const TilemapDocInfo tmi = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
                        float wPosX = selPos.x, wPosY = selPos.y, wPosZ = selPos.z;
                        (void)ComputeNodeWorldPos(schemaDoc_, selectedEntityId_, wPosX, wPosY, wPosZ);
                        float scX = 1.0f, scY = 1.0f;
                        ReadNodeWorldScaleXY(schemaDoc_, selectedEntityId_, scX, scY);
                        rectMinWx = wPosX;
                        rectMinWy = wPosY;
                        rectMaxWx = wPosX + static_cast<float>(tmi.width) * tmi.tileSize * scX;
                        rectMaxWy = wPosY + static_cast<float>(tmi.height) * tmi.tileSize * scY;
                    } else if (hasCard("Collision2D") || hasCard("Collider2D") || hasCard("BoxCollider2D")) {
                        const std::string cid = hasCard("Collision2D") ? "Collision2D" : (hasCard("Collider2D") ? "Collider2D" : "BoxCollider2D");
                        const StudioVec2 he = parseVec2(schemaDoc_.GetPropertyValue(selectedEntityId_, cid, "HalfExtents"), 0.5f, 0.5f);
                        const StudioVec2 off = parseVec2(schemaDoc_.GetPropertyValue(selectedEntityId_, cid, "Offset"), 0.0f, 0.0f);
                        rectMinWx = selPos.x + off.x - he.x; rectMaxWx = selPos.x + off.x + he.x;
                        rectMinWy = selPos.y + off.y - he.y; rectMaxWy = selPos.y + off.y + he.y;
                    }
                    float tlX = 0.0f, tlY = 0.0f, brX = 0.0f, brY = 0.0f;
                    if (projectWorldNorm({rectMinWx, rectMaxWy, selPos.z}, tlX, tlY) &&
                        projectWorldNorm({rectMaxWx, rectMinWy, selPos.z}, brX, brY)) {
                        rNx0 = tlX; rNy0 = tlY;
                        rNx1 = brX; rNy1 = brY;
                        (void)projectWorldNorm({(rectMinWx + rectMaxWx) * 0.5f, (rectMinWy + rectMaxWy) * 0.5f, selPos.z}, pivotNx, pivotNy);
                    }
                }
            }

            // Update hover hit-test when not actively dragging
            if (!gizmoDragActive_) {
                auto distToSegPx = [&](float px, float py, float ax, float ay, float bx2, float by2) noexcept {
                    const float mx = px * fW, my = py * fH;
                    const float sx0 = ax * fW, sy0 = ay * fH;
                    const float sx1 = bx2 * fW, sy1 = by2 * fH;
                    const float vx = sx1 - sx0, vy = sy1 - sy0;
                    const float l2 = vx * vx + vy * vy;
                    const float t = (l2 > 1e-4f) ? std::clamp(((mx - sx0) * vx + (my - sy0) * vy) / l2, 0.0f, 1.0f) : 0.0f;
                    const float dx2 = mx - (sx0 + vx * t);
                    const float dy2 = my - (sy0 + vy * t);
                    return std::sqrt(dx2 * dx2 + dy2 * dy2);
                };

                StudioGizmoAxis bestAx = StudioGizmoAxis::None;
                float bestDist = 14.0f;
                const float dCenter = std::hypot((lastPointerNormX_ - pivotNx) * fW, (lastPointerNormY_ - pivotNy) * fH);
                if (rect2DGizmoMode_) {
                    const std::pair<StudioGizmoAxis, std::pair<float, float>> corners[4] = {
                        {StudioGizmoAxis::CornerTL, {rNx0, rNy0}},
                        {StudioGizmoAxis::CornerTR, {rNx1, rNy0}},
                        {StudioGizmoAxis::CornerBL, {rNx0, rNy1}},
                        {StudioGizmoAxis::CornerBR, {rNx1, rNy1}},
                    };
                    for (const auto& [ax, pt] : corners) {
                        const float dc = std::hypot((lastPointerNormX_ - pt.first) * fW, (lastPointerNormY_ - pt.second) * fH);
                        if (dc < bestDist) {
                            bestDist = dc;
                            bestAx = ax;
                        }
                    }
                    if (bestAx == StudioGizmoAxis::None && dCenter < 12.0f) {
                        bestAx = StudioGizmoAxis::Center;
                    }
                } else if (dCenter < 10.0f) {
                    bestAx = StudioGizmoAxis::Center;
                    bestDist = dCenter;
                } else if (gizmoMode_ == StudioGizmoMode::Rotate) {
                    auto testRing = [&](StudioVec3 u, StudioVec3 v, StudioGizmoAxis ax) {
                        constexpr int kSeg = 20;
                        for (int s = 0; s < kSeg; ++s) {
                            const float a0 = (6.2831853f * static_cast<float>(s)) / static_cast<float>(kSeg);
                            const float a1 = (6.2831853f * static_cast<float>(s + 1)) / static_cast<float>(kSeg);
                            float p0x, p0y, p1x, p1y;
                            const float r = gLen * 0.85f;
                            if (projectWorldNorm({origin.x + (u.x * std::cos(a0) + v.x * std::sin(a0)) * r,
                                                  origin.y + (u.y * std::cos(a0) + v.y * std::sin(a0)) * r,
                                                  origin.z + (u.z * std::cos(a0) + v.z * std::sin(a0)) * r}, p0x, p0y) &&
                                projectWorldNorm({origin.x + (u.x * std::cos(a1) + v.x * std::sin(a1)) * r,
                                                  origin.y + (u.y * std::cos(a1) + v.y * std::sin(a1)) * r,
                                                  origin.z + (u.z * std::cos(a1) + v.z * std::sin(a1)) * r}, p1x, p1y)) {
                                const float d = distToSegPx(lastPointerNormX_, lastPointerNormY_, p0x, p0y, p1x, p1y);
                                if (d < bestDist) { bestDist = d; bestAx = ax; }
                            }
                        }
                    };
                    if (!cameraOrtho2D_) {
                        testRing(by, bz, StudioGizmoAxis::X);
                        testRing(bx, bz, StudioGizmoAxis::Y);
                    }
                    testRing(bx, by, StudioGizmoAxis::Z);
                } else {
                    if (gizmoMode_ == StudioGizmoMode::Translate) {
                        float plXYx = -1.0f, plXYy = -1.0f;
                        if (projectWorldNorm({origin.x + (bx.x + by.x) * gLen * 0.28f,
                                              origin.y + (bx.y + by.y) * gLen * 0.28f,
                                              origin.z + (bx.z + by.z) * gLen * 0.28f}, plXYx, plXYy)) {
                            const float dxy = std::hypot((lastPointerNormX_ - plXYx) * fW, (lastPointerNormY_ - plXYy) * fH);
                            if (dxy < 9.5f && dxy < bestDist) { bestDist = dxy; bestAx = StudioGizmoAxis::XY; }
                        }
                        if (!cameraOrtho2D_) {
                            float plXZx = -1.0f, plXZy = -1.0f;
                            if (projectWorldNorm({origin.x + (bx.x + bz.x) * gLen * 0.28f,
                                                  origin.y + (bx.y + bz.y) * gLen * 0.28f,
                                                  origin.z + (bx.z + bz.z) * gLen * 0.28f}, plXZx, plXZy)) {
                                const float dxz = std::hypot((lastPointerNormX_ - plXZx) * fW, (lastPointerNormY_ - plXZy) * fH);
                                if (dxz < 9.5f && dxz < bestDist) { bestDist = dxz; bestAx = StudioGizmoAxis::XZ; }
                            }
                            float plYZx = -1.0f, plYZy = -1.0f;
                            if (projectWorldNorm({origin.x + (by.x + bz.x) * gLen * 0.28f,
                                                  origin.y + (by.y + bz.y) * gLen * 0.28f,
                                                  origin.z + (by.z + bz.z) * gLen * 0.28f}, plYZx, plYZy)) {
                                const float dyz = std::hypot((lastPointerNormX_ - plYZx) * fW, (lastPointerNormY_ - plYZy) * fH);
                                if (dyz < 9.5f && dyz < bestDist) { bestDist = dyz; bestAx = StudioGizmoAxis::YZ; }
                            }
                        }
                    }
                    if (bestAx == StudioGizmoAxis::None) {
                        const float dxSeg = distToSegPx(lastPointerNormX_, lastPointerNormY_, pivotNx, pivotNy, xEndNx, xEndNy);
                        if (dxSeg < bestDist) { bestDist = dxSeg; bestAx = StudioGizmoAxis::X; }
                        const float dySeg = distToSegPx(lastPointerNormX_, lastPointerNormY_, pivotNx, pivotNy, yEndNx, yEndNy);
                        if (dySeg < bestDist) { bestDist = dySeg; bestAx = StudioGizmoAxis::Y; }
                        if (!cameraOrtho2D_) {
                            const float dzSeg = distToSegPx(lastPointerNormX_, lastPointerNormY_, pivotNx, pivotNy, zEndNx, zEndNy);
                            if (dzSeg < bestDist) { bestDist = dzSeg; bestAx = StudioGizmoAxis::Z; }
                        }
                    }
                }
                hoveredGizmoAxis_ = bestAx;
            }

            auto axisRgba = [&](StudioGizmoAxis ax, int& outR, int& outG, int& outB) noexcept {
                if (activeGizmoAxis_ == ax || hoveredGizmoAxis_ == ax) {
                    outR = 255; outG = 232; outB = 58;
                    return;
                }
                if (ax == StudioGizmoAxis::X || ax == StudioGizmoAxis::YZ) { outR = 244; outG = 63; outB = 94; }
                else if (ax == StudioGizmoAxis::Y || ax == StudioGizmoAxis::XZ) { outR = 34; outG = 197; outB = 94; }
                else if (ax == StudioGizmoAxis::Z || ax == StudioGizmoAxis::XY) { outR = 59; outG = 130; outB = 246; }
                else { outR = 245; outG = 247; outB = 252; }
            };

            if (rect2DGizmoMode_) {
                pushPrim(0, rNx0, rNy0, rNx1, rNy0, 240, 56, 189, 248, 2.0f);
                pushPrim(0, rNx1, rNy0, rNx1, rNy1, 240, 56, 189, 248, 2.0f);
                pushPrim(0, rNx1, rNy1, rNx0, rNy1, 240, 56, 189, 248, 2.0f);
                pushPrim(0, rNx0, rNy1, rNx0, rNy0, 240, 56, 189, 248, 2.0f);
                const std::pair<StudioGizmoAxis, std::pair<float, float>> corners[4] = {
                    {StudioGizmoAxis::CornerTL, {rNx0, rNy0}},
                    {StudioGizmoAxis::CornerTR, {rNx1, rNy0}},
                    {StudioGizmoAxis::CornerBL, {rNx0, rNy1}},
                    {StudioGizmoAxis::CornerBR, {rNx1, rNy1}},
                };
                for (const auto& [ax, pt] : corners) {
                    int r, g, b;
                    if (activeGizmoAxis_ == ax || hoveredGizmoAxis_ == ax) {
                        r = 255; g = 232; b = 58;
                    } else {
                        r = 56; g = 189; b = 248;
                    }
                    pushPrim(2, pt.first - 5.0f / fW, pt.second - 5.0f / fH, pt.first + 5.0f / fW, pt.second + 5.0f / fH, 250, r, g, b, 1.5f);
                }
                int cr, cg, cb;
                axisRgba(StudioGizmoAxis::Center, cr, cg, cb);
                pushPrim(2, pivotNx - 4.5f / fW, pivotNy - 4.5f / fH, pivotNx + 4.5f / fW, pivotNy + 4.5f / fH, 235, cr, cg, cb, 1.2f);
            } else if (gizmoMode_ == StudioGizmoMode::Translate) {
                int r, g, b;
                // XY, XZ, YZ planar handles
                float plNx = 0.0f, plNy = 0.0f;
                if (projectWorldNorm({origin.x + (bx.x + by.x) * gLen * 0.28f,
                                      origin.y + (bx.y + by.y) * gLen * 0.28f,
                                      origin.z + (bx.z + by.z) * gLen * 0.28f}, plNx, plNy)) {
                    axisRgba(StudioGizmoAxis::XY, r, g, b);
                    pushPrim(2, plNx - 4.5f / fW, plNy - 4.5f / fH, plNx + 4.5f / fW, plNy + 4.5f / fH, 175, r, g, b, 1.0f);
                }
                if (!cameraOrtho2D_) {
                    if (projectWorldNorm({origin.x + (bx.x + bz.x) * gLen * 0.28f,
                                          origin.y + (bx.y + bz.y) * gLen * 0.28f,
                                          origin.z + (bx.z + bz.z) * gLen * 0.28f}, plNx, plNy)) {
                        axisRgba(StudioGizmoAxis::XZ, r, g, b);
                        pushPrim(2, plNx - 4.5f / fW, plNy - 4.5f / fH, plNx + 4.5f / fW, plNy + 4.5f / fH, 175, r, g, b, 1.0f);
                    }
                    if (projectWorldNorm({origin.x + (by.x + bz.x) * gLen * 0.28f,
                                          origin.y + (by.y + bz.y) * gLen * 0.28f,
                                          origin.z + (by.z + bz.z) * gLen * 0.28f}, plNx, plNy)) {
                        axisRgba(StudioGizmoAxis::YZ, r, g, b);
                        pushPrim(2, plNx - 4.5f / fW, plNy - 4.5f / fH, plNx + 4.5f / fW, plNy + 4.5f / fH, 175, r, g, b, 1.0f);
                    }
                }
                axisRgba(StudioGizmoAxis::X, r, g, b);
                pushPrim(1, pivotNx, pivotNy, xEndNx, xEndNy, 255, r, g, b, 2.4f);
                axisRgba(StudioGizmoAxis::Y, r, g, b);
                pushPrim(1, pivotNx, pivotNy, yEndNx, yEndNy, 255, r, g, b, 2.4f);
                if (!cameraOrtho2D_) {
                    axisRgba(StudioGizmoAxis::Z, r, g, b);
                    pushPrim(1, pivotNx, pivotNy, zEndNx, zEndNy, 255, r, g, b, 2.4f);
                }
                axisRgba(StudioGizmoAxis::Center, r, g, b);
                pushPrim(2, pivotNx - 4.5f / fW, pivotNy - 4.5f / fH, pivotNx + 4.5f / fW, pivotNy + 4.5f / fH, 235, r, g, b, 1.2f);
            } else if (gizmoMode_ == StudioGizmoMode::Rotate) {
                auto emitRing = [&](StudioVec3 u, StudioVec3 v, StudioGizmoAxis ax) {
                    int r, g, b;
                    axisRgba(ax, r, g, b);
                    constexpr int kSeg = 24;
                    const float rad = gLen * 0.85f;
                    for (int s = 0; s < kSeg; ++s) {
                        const float a0 = (6.2831853f * static_cast<float>(s)) / static_cast<float>(kSeg);
                        const float a1 = (6.2831853f * static_cast<float>(s + 1)) / static_cast<float>(kSeg);
                        float p0x, p0y, p1x, p1y;
                        if (projectWorldNorm({origin.x + (u.x * std::cos(a0) + v.x * std::sin(a0)) * rad,
                                              origin.y + (u.y * std::cos(a0) + v.y * std::sin(a0)) * rad,
                                              origin.z + (u.z * std::cos(a0) + v.z * std::sin(a0)) * rad}, p0x, p0y) &&
                            projectWorldNorm({origin.x + (u.x * std::cos(a1) + v.x * std::sin(a1)) * rad,
                                              origin.y + (u.y * std::cos(a1) + v.y * std::sin(a1)) * rad,
                                              origin.z + (u.z * std::cos(a1) + v.z * std::sin(a1)) * rad}, p1x, p1y)) {
                            pushPrim(0, p0x, p0y, p1x, p1y, 240, r, g, b, 2.2f);
                        }
                    }
                };
                if (!cameraOrtho2D_) {
                    emitRing(by, bz, StudioGizmoAxis::X);
                    emitRing(bx, bz, StudioGizmoAxis::Y);
                }
                emitRing(bx, by, StudioGizmoAxis::Z);
            } else {
                int r, g, b;
                axisRgba(StudioGizmoAxis::X, r, g, b);
                pushPrim(0, pivotNx, pivotNy, xEndNx, xEndNy, 255, r, g, b, 2.4f);
                pushPrim(2, xEndNx - 4.5f / fW, xEndNy - 4.5f / fH, xEndNx + 4.5f / fW, xEndNy + 4.5f / fH, 255, r, g, b, 1.0f);
                axisRgba(StudioGizmoAxis::Y, r, g, b);
                pushPrim(0, pivotNx, pivotNy, yEndNx, yEndNy, 255, r, g, b, 2.4f);
                pushPrim(2, yEndNx - 4.5f / fW, yEndNy - 4.5f / fH, yEndNx + 4.5f / fW, yEndNy + 4.5f / fH, 255, r, g, b, 1.0f);
                if (!cameraOrtho2D_) {
                    axisRgba(StudioGizmoAxis::Z, r, g, b);
                    pushPrim(0, pivotNx, pivotNy, zEndNx, zEndNy, 255, r, g, b, 2.4f);
                    pushPrim(2, zEndNx - 4.5f / fW, zEndNy - 4.5f / fH, zEndNx + 4.5f / fW, zEndNy + 4.5f / fH, 255, r, g, b, 1.0f);
                }
                axisRgba(StudioGizmoAxis::Center, r, g, b);
                pushPrim(2, pivotNx - 5.0f / fW, pivotNy - 5.0f / fH, pivotNx + 5.0f / fW, pivotNy + 5.0f / fH, 245, r, g, b, 1.2f);
            }
        }
    }

    const std::string& commitReadout = gizmoSnapReadoutText_.empty() ? tilemapReadout : gizmoSnapReadoutText_;
    const float commitRx = gizmoSnapReadoutText_.empty() ? tilemapReadoutNx : pivotNx;
    const float commitRy = gizmoSnapReadoutText_.empty() ? tilemapReadoutNy : pivotNy;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostCommitHardwareGizmos",
        {aero::UnifiedValue{aero::StringValue{std::string_view{commitReadout}}},
         aero::UnifiedValue{aero::FloatValue{commitRx}},
         aero::UnifiedValue{aero::FloatValue{commitRy}}});
}

void StudioWorkbenchSession::SyncOrientationCubeToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    const float* m = latestViewportMeta_.viewMatrix;
    const bool visible = drawOrientationCube_ && !cameraOrtho2D_ && HasExternalRuntimeConnected();
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetOrientationCubeBasis",
        {aero::UnifiedValue{aero::FloatValue{m[0]}},
         aero::UnifiedValue{aero::FloatValue{m[1]}},
         aero::UnifiedValue{aero::FloatValue{m[2]}},
         aero::UnifiedValue{aero::FloatValue{m[4]}},
         aero::UnifiedValue{aero::FloatValue{m[5]}},
         aero::UnifiedValue{aero::FloatValue{m[6]}},
         aero::UnifiedValue{aero::FloatValue{m[8]}},
         aero::UnifiedValue{aero::FloatValue{m[9]}},
         aero::UnifiedValue{aero::FloatValue{m[10]}},
         aero::UnifiedValue{visible}});
}

} // namespace aero_studio
