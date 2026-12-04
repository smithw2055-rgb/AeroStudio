#include "SessionInternal.hpp"

#include "aero/render/PagedRenderTree.hpp"
#include "aero/render/SoftwareRasterizer.hpp"
#include "aero/visual/VisualRenderAdapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace aero_studio {

using namespace detail;

namespace {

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

} // namespace

bool StudioWorkbenchSession::MotionViewportNormToArtboard(
    float normX,
    float normY,
    float& outArtX,
    float& outArtY) const {
    float abW = 500.0f, abH = 500.0f;
    if (!motionEditor_.IsLoaded() || !motionEditor_.GetArtboardSize(abW, abH)) {
        return false;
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
    const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
    const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
    const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
    outNormX = (fit.originX + artX * fit.scale) / static_cast<float>(vpW);
    outNormY = (fit.originY + artY * fit.scale) / static_cast<float>(vpH);
    return true;
}

void StudioWorkbenchSession::AttachMotionPreviewWorld() {
    if (!motionEditor_.IsLoaded()) return;
    motionEditor_.DetachLive();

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
        motionPreviewNodeId_ = motionPreviewWorld_->CreateNode(aero::VisualKind::MotionScene);
        motionPreviewWorld_->AddChild(motionPreviewRootId_, motionPreviewNodeId_);
    }
    if (motionPreviewWorld_->SetMotionDocument(motionPreviewNodeId_, doc)) {
        (void)motionPreviewWorld_->SetMotionStretch(
            motionPreviewNodeId_, aero::Stretch::Uniform, aero::StretchDirection::Both);
        (void)motionEditor_.AttachToVisualNode(motionPreviewWorld_.get(), motionPreviewNodeId_);
    }
}

bool StudioWorkbenchSession::RenderMotionViewportAndPublishTexture() {
    if (!motionEditor_.IsLoaded()) return false;
    const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
    const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
    float abW = 500.0f, abH = 500.0f;
    (void)motionEditor_.GetArtboardSize(abW, abH);
    const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);

    // Populate dedicated Motion gizmo list (never clobbers lastPluginGizmos_)
    lastMotionGizmos_.Clear();
    const float handleLenArt = std::max(20.0f, 56.0f / fit.scale);
    const bool showColliders = motionShowHitboxes_ || draw2DColliderGizmos_ || drawColliderGizmos_;
    motionEditor_.BuildViewportGizmos(
        gizmoMode_,
        hoveredGizmoAxis_,
        activeGizmoAxis_,
        showColliders,
        lastMotionGizmos_,
        handleLenArt);

    // Rasterize live MotionScene via AeroGUI2 VisualRenderAdapter + SoftwareRasterizer
    std::vector<std::uint8_t> rgba;
    if (!motionPreviewWorld_ || !motionEditor_.GetSummary().isAttachedLive) {
        AttachMotionPreviewWorld();
    }
    const bool useLiveBackdrop = motionLiveBackdrop_;
    if (motionPreviewWorld_ && motionPreviewRootId_.IsValid() && motionPreviewNodeId_.IsValid()) {
        motionPreviewWorld_->SetSize(motionPreviewRootId_, static_cast<float>(vpW), static_cast<float>(vpH));
        motionPreviewWorld_->SetMargin(motionPreviewNodeId_, fit.originX, fit.originY, 0.0f, 0.0f);
        motionPreviewWorld_->SetSize(motionPreviewNodeId_, fit.abW * fit.scale, fit.abH * fit.scale);
        motionPreviewWorld_->UpdateLayout(static_cast<float>(vpW), static_cast<float>(vpH));
        aero::VisualRenderAdapter adapter;
        aero::PagedRenderTree tree;
        tree.SetUseGpuVectorStencil(false);
        (void)adapter.BuildPagedRenderTree(*motionPreviewWorld_, nullptr, tree);
        if (!useLiveBackdrop) {
            aero::SoftwareRasterizer::RasterizeTreeToRgba8(
                tree,
                vpW,
                vpH,
                rgba,
                aero::Color{0.11f, 0.12f, 0.145f, 1.0f});
        } else {
            std::vector<std::uint8_t> motionRgba;
            aero::SoftwareRasterizer::RasterizeTreeToRgba8(
                tree,
                vpW,
                vpH,
                motionRgba,
                aero::Color{0.0f, 0.0f, 0.0f, 0.0f});

            // Prepare dimmed parent backdrop (Scene and/or captured parent HUD, fallback to blueprint grid)
            rgba.resize(static_cast<std::size_t>(vpW) * vpH * 4u);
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
    if (motionOnionSkinEnabled_) {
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

    // Overlay 2D Skeleton, Gizmo handles, and Collider wireframes
    for (const auto& cmd : lastMotionGizmos_.commands) {
        if (cmd.kind != StudioGizmoCommandKind::Line2D) continue;
        const float sx0 = fit.originX + cmd.p0.x * fit.scale;
        const float sy0 = fit.originY + cmd.p0.y * fit.scale;
        const float sx1 = fit.originX + cmd.p1.x * fit.scale;
        const float sy1 = fit.originY + cmd.p1.y * fit.scale;
        const int thick = (cmd.pickId >= 0x1000u && cmd.pickId < 0x2000u) ? 2 : 1;
        DrawRgbaLine(rgba, vpW, vpH, sx0, sy0, sx1, sy1, cmd.color, thick);
    }

    lastMotionTearOffRgba_ = rgba;
    ++lastPublishedMotionRevision_;
    lastPublishedMotionPatchRevision_ = motionEditor_.GetSummary().patchRevision;
    return PublishCpuRgbaTexture(appHost_, "viewport://motion_main", vpW, vpH, std::move(rgba), false);
}

// ============================================================================
// Viewport & Runtime Bridge Forwarding (100% engine-free SPI)
// ============================================================================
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

void StudioWorkbenchSession::SetGameInputKey(std::uint16_t aeroKeyCode, bool pressed) {
    if (xamlInlinePreviewActive_ && uiPreviewRunner_) {
        uiPreviewRunner_->SendInputKey(aeroKeyCode, pressed);
        return;
    }
    if (HasExternalRuntimeConnected() && externalRuntimeBridge_) {
        (void)externalRuntimeBridge_->SyncPatchProperty(
            0u, "__input_key", std::to_string(aeroKeyCode) + "=" + (pressed ? "1" : "0"));
    }
    ActiveRuntimeBridge().SendInputKey(aeroKeyCode, pressed);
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
        const std::string sprSz = schemaDoc_.GetPropertyValue(id, "SpriteRenderer2D", "Size");
        if (!sprSz.empty()) {
            const auto cm = sprSz.find(',');
            if (cm != std::string::npos) {
                rx = std::max(rx, std::fabs(std::strtof(sprSz.substr(0u, cm).c_str(), nullptr)) * 0.5f);
                ry = std::max(ry, std::fabs(std::strtof(sprSz.substr(cm + 1u).c_str(), nullptr)) * 0.5f);
            }
        }
        const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, id);
        if (tm.present) {
            const float tw = static_cast<float>(tm.width) * tm.tileSize;
            const float th = static_cast<float>(tm.height) * tm.tileSize;
            minB.x = std::min(minB.x, p.x);
            minB.y = std::min(minB.y, p.y);
            minB.z = std::min(minB.z, p.z - 0.5f);
            maxB.x = std::max(maxB.x, p.x + tw);
            maxB.y = std::max(maxB.y, p.y + th);
            maxB.z = std::max(maxB.z, p.z + 0.5f);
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

bool StudioWorkbenchSession::PaintTilemapRectRegion(
    std::uint64_t entityId,
    int layerIdx,
    int x0,
    int y0,
    int x1,
    int y1,
    int tileId,
    bool recordUndo) {
    const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, entityId);
    if (!info.present || info.width <= 0 || info.height <= 0) return false;
    const int effLayer = std::clamp(layerIdx, 0, std::max(0, info.layerCount - 1));
    const int cx0 = std::clamp(std::min(x0, x1), 0, info.width - 1);
    const int cx1 = std::clamp(std::max(x0, x1), 0, info.width - 1);
    const int cy0 = std::clamp(std::min(y0, y1), 0, info.height - 1);
    const int cy1 = std::clamp(std::max(y0, y1), 0, info.height - 1);

    const std::string beforeText = recordUndo ? schemaDoc_.SerializeToText() : std::string{};
    std::vector<int> grid = ReadTilemapLayerCells(schemaDoc_, entityId, effLayer, info.width * info.height);
    const int writeVal = std::max(0, tileId);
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
    if (!changed) return false;
    if (info.autoTile) {
        RecomputeTilemapAutoTilesRect(
            grid, info.width, info.height, cx0 - 1, cy0 - 1, cx1 + 1, cy1 + 1,
            writeVal > 0 ? writeVal : std::max(1, tilemapActiveTileId_));
    }
    const std::string encoded = EncodeTilemapRle64(grid);
    const std::string propName = (effLayer <= 0) ? "Cells" : ("Layer" + std::to_string(effLayer) + "Cells");
    (void)schemaDoc_.SetPropertyDirectWithoutUndo(entityId, "Tilemap2D", propName, encoded);
    if (effLayer <= 0 && !schemaDoc_.GetPropertyValue(entityId, "Tilemap2D", "cells").empty()) {
        std::string csv;
        for (std::size_t i = 0u; i < grid.size(); ++i) {
            if (i > 0u) csv.push_back(',');
            csv += std::to_string(grid[i]);
        }
        (void)schemaDoc_.SetPropertyDirectWithoutUndo(entityId, "Tilemap2D", "cells", csv);
    }

    if (recordUndo) {
        const std::string afterText = schemaDoc_.SerializeToText();
        (void)schemaDoc_.ParseFromText(beforeText, nullptr);
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Paint Tilemap Rect",
                beforeText,
                afterText,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
    } else if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
        const int chunkSz = std::max(info.width, info.height);
        std::vector<int> chunk(static_cast<std::size_t>(chunkSz * chunkSz), 0);
        for (int y = 0; y < info.height; ++y) {
            for (int x = 0; x < info.width; ++x) {
                chunk[static_cast<std::size_t>(y * chunkSz + x)] = grid[static_cast<std::size_t>(y * info.width + x)];
            }
        }
        (void)externalRuntimeBridge_->SyncPaintTileChunk(entityId, effLayer, 0, 0, chunkSz, chunk.data(), chunk.size());
    }
    RenderSceneViewportAndPublishTexture();
    return true;
}

bool StudioWorkbenchSession::PaintTilemapCellsAtGrid(
    std::uint64_t entityId,
    int layerIdx,
    int tx,
    int ty,
    int mode,
    bool recordUndo) {
    const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, entityId);
    if (!info.present || info.width <= 0 || info.height <= 0) return false;
    if (tx < 0 || tx >= info.width || ty < 0 || ty >= info.height) return false;
    const int effLayer = std::clamp(layerIdx, 0, std::max(0, info.layerCount - 1));
    std::vector<int> grid = ReadTilemapLayerCells(schemaDoc_, entityId, effLayer, info.width * info.height);

    // Mode 4: Eyedropper
    if (mode == 4) {
        const int sampled = grid[static_cast<std::size_t>(ty * info.width + tx)];
        if (sampled > 0) {
            tilemapActiveTileId_ = sampled;
            tilemapStampCols_ = 1;
            tilemapStampRows_ = 1;
            tilemapStampCsv_ = std::to_string(sampled);
            tilemapBrushMode_ = 0;
            SyncSceneViewportOverlaysToUi();
            return true;
        }
        return false;
    }

    const std::string beforeText = recordUndo ? schemaDoc_.SerializeToText() : std::string{};
    bool changed = false;
    int minModX = tx, maxModX = tx, minModY = ty, maxModY = ty;

    if (mode == 3) {
        // Flood Fill (4-connected BFS)
        const int targetVal = grid[static_cast<std::size_t>(ty * info.width + tx)];
        const int fillVal = std::max(1, tilemapActiveTileId_);
        if (targetVal == fillVal) return false;
        std::vector<std::pair<int, int>> queue;
        queue.emplace_back(tx, ty);
        grid[static_cast<std::size_t>(ty * info.width + tx)] = fillVal;
        changed = true;
        std::size_t qHead = 0u;
        while (qHead < queue.size()) {
            const auto [cx, cy] = queue[qHead++];
            minModX = std::min(minModX, cx); maxModX = std::max(maxModX, cx);
            minModY = std::min(minModY, cy); maxModY = std::max(maxModY, cy);
            static constexpr int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& d : kDirs) {
                const int nx = cx + d[0];
                const int ny = cy + d[1];
                if (nx >= 0 && nx < info.width && ny >= 0 && ny < info.height) {
                    const std::size_t nIdx = static_cast<std::size_t>(ny * info.width + nx);
                    if (grid[nIdx] == targetVal) {
                        grid[nIdx] = fillVal;
                        queue.emplace_back(nx, ny);
                    }
                }
            }
        }
    } else if (mode == 1) {
        // Eraser (respects brush stamp size)
        const int sCols = std::max(1, tilemapStampCols_);
        const int sRows = std::max(1, tilemapStampRows_);
        for (int ry = 0; ry < sRows; ++ry) {
            for (int rx = 0; rx < sCols; ++rx) {
                const int gx = tx + rx;
                const int gy = ty + ry;
                if (gx >= 0 && gx < info.width && gy >= 0 && gy < info.height) {
                    const std::size_t idx = static_cast<std::size_t>(gy * info.width + gx);
                    if (grid[idx] != 0) {
                        grid[idx] = 0;
                        changed = true;
                        maxModX = std::max(maxModX, gx);
                        maxModY = std::max(maxModY, gy);
                    }
                }
            }
        }
    } else {
        // Brush (supports multi-tile stamp CSV)
        const int sCols = std::max(1, tilemapStampCols_);
        const int sRows = std::max(1, tilemapStampRows_);
        std::vector<int> stampIds;
        (void)DecodeTilemapCells(tilemapStampCsv_, sCols * sRows, stampIds);
        for (int& sid : stampIds) {
            if (sid <= 0) sid = std::max(1, tilemapActiveTileId_);
        }
        for (int ry = 0; ry < sRows; ++ry) {
            for (int rx = 0; rx < sCols; ++rx) {
                const int gx = tx + rx;
                const int gy = ty - ry;
                const int effGy = (sRows == 1) ? ty : std::clamp(gy, 0, info.height - 1);
                if (gx >= 0 && gx < info.width && effGy >= 0 && effGy < info.height) {
                    const std::size_t sIdx = static_cast<std::size_t>(ry * sCols + rx);
                    const int tid = (sIdx < stampIds.size()) ? stampIds[sIdx] : std::max(1, tilemapActiveTileId_);
                    const std::size_t gIdx = static_cast<std::size_t>(effGy * info.width + gx);
                    if (grid[gIdx] != tid || info.autoTile) {
                        grid[gIdx] = tid;
                        changed = true;
                        minModY = std::min(minModY, effGy);
                        maxModX = std::max(maxModX, gx);
                        maxModY = std::max(maxModY, effGy);
                    }
                }
            }
        }
    }

    if (!changed) return false;
    if (info.autoTile) {
        RecomputeTilemapAutoTilesRect(
            grid, info.width, info.height,
            minModX - 1, minModY - 1, maxModX + 1, maxModY + 1,
            1);
    }

    const std::string encoded = EncodeTilemapRle64(grid);
    const std::string propName = (effLayer <= 0) ? "Cells" : ("Layer" + std::to_string(effLayer) + "Cells");
    (void)schemaDoc_.SetPropertyDirectWithoutUndo(entityId, "Tilemap2D", propName, encoded);
    if (effLayer <= 0 && !schemaDoc_.GetPropertyValue(entityId, "Tilemap2D", "cells").empty()) {
        std::string csv;
        for (std::size_t i = 0u; i < grid.size(); ++i) {
            if (i > 0u) csv.push_back(',');
            csv += std::to_string(grid[i]);
        }
        (void)schemaDoc_.SetPropertyDirectWithoutUndo(entityId, "Tilemap2D", "cells", csv);
    }

    if (recordUndo) {
        const std::string afterText = schemaDoc_.SerializeToText();
        (void)schemaDoc_.ParseFromText(beforeText, nullptr);
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                mode == 1 ? "Erase Tilemap Cell" : (mode == 3 ? "Flood Fill Tilemap" : "Paint Tilemap Cell"),
                beforeText,
                afterText,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
    } else if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
        const int chunkSz = std::max(info.width, info.height);
        std::vector<int> chunk(static_cast<std::size_t>(chunkSz * chunkSz), 0);
        for (int y = 0; y < info.height; ++y) {
            for (int x = 0; x < info.width; ++x) {
                chunk[static_cast<std::size_t>(y * chunkSz + x)] = grid[static_cast<std::size_t>(y * info.width + x)];
            }
        }
        (void)externalRuntimeBridge_->SyncPaintTileChunk(entityId, effLayer, 0, 0, chunkSz, chunk.data(), chunk.size());
    }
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
                if (!it->active || it->locked) continue;
                StudioVec3 pos{};
                if (!FindNodeLocalPosition(it->nodeId, pos)) continue;
                const auto hasCard = [&](std::string_view cid) {
                    return std::find(it->attachedCardIds.begin(), it->attachedCardIds.end(), cid) != it->attachedCardIds.end();
                };
                if (hasCard("SpriteRenderer2D")) {
                    float sw = 1.0f, sh = 1.0f;
                    const std::string sz = schemaDoc_.GetPropertyValue(it->nodeId, "SpriteRenderer2D", "Size");
                    if (!sz.empty()) {
                        const auto cm = sz.find(',');
                        if (cm != std::string::npos) {
                            sw = std::max(0.2f, std::strtof(sz.substr(0u, cm).c_str(), nullptr));
                            sh = std::max(0.2f, std::strtof(sz.substr(cm + 1u).c_str(), nullptr));
                        }
                    }
                    if (std::fabs(wx - pos.x) <= sw * 0.5f && std::fabs(wy - pos.y) <= sh * 0.5f) {
                        return it->nodeId;
                    }
                } else if (hasCard("Tilemap2D") && tilemapHit == 0u) {
                    const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, it->nodeId);
                    if (wx >= pos.x && wx <= pos.x + static_cast<float>(tm.width) * tm.tileSize &&
                        wy >= pos.y && wy <= pos.y + static_cast<float>(tm.height) * tm.tileSize) {
                        tilemapHit = it->nodeId;
                    }
                } else if (std::hypot(wx - pos.x, wy - pos.y) <= 0.65f) {
                    return it->nodeId;
                }
            }
            if (tilemapHit != 0u) return tilemapHit;
        }
    }
    return 0u;
}

void StudioWorkbenchSession::HandleMotionViewportPointerDown(float normX, float normY, int button, int modifiers) {
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;
    if (!motionEditor_.IsLoaded()) {
        UpdateMouseCursor();
        return;
    }
    if (button == 1 || button == 2 || (button == 0 && (motionToolId_ == "pan" || (modifiers & 4) != 0))) {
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
        float abW = 500.0f, abH = 500.0f;
        (void)motionEditor_.GetArtboardSize(abW, abH);
        const std::uint32_t vpW = std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u);
        const std::uint32_t vpH = std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u);
        const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
        const float handleLenArt = std::max(20.0f, 56.0f / fit.scale);
        const float ikPickRadiusArt = std::max(14.0f, 22.0f / fit.scale);

        // Priority 1: Live IK Target diamond handle picking/dragging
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
        if (hitAxis != StudioGizmoAxis::None &&
            motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX &&
            !IsMotionNodeLocked(motionEditor_.SelectedNodeIndex())) {
            const auto nodes = motionEditor_.GetNodes();
            const std::uint32_t selIdx = motionEditor_.SelectedNodeIndex();
            std::vector<aero::motion::MotionMat2D> worldMats;
            if (selIdx < nodes.size() && motionEditor_.ComputeNodeWorldMatrices(worldMats) && selIdx < worldMats.size()) {
                const auto& nd = nodes[selIdx];
                activeGizmoAxis_ = hitAxis;
                hoveredGizmoAxis_ = hitAxis;
                motionGizmoDragging_ = true;
                motionDragNodeIdx_ = selIdx;
                motionDragStartArtX_ = artX;
                motionDragStartArtY_ = artY;
                motionDragPivotArtX_ = worldMats[selIdx].tx;
                motionDragPivotArtY_ = worldMats[selIdx].ty;
                motionDragNodeStartX_ = nd.x;
                motionDragNodeStartY_ = nd.y;
                motionDragNodeStartRot_ = nd.rotationRad;
                motionDragNodeStartScaleX_ = nd.scaleX;
                motionDragNodeStartScaleY_ = nd.scaleY;
                motionDragNodeStartOpacity_ = nd.opacity;
                motionDragNodeStartHidden_ = nd.hidden;
                motionDragParentInv00_ = 1.0f;
                motionDragParentInv01_ = 0.0f;
                motionDragParentInv10_ = 0.0f;
                motionDragParentInv11_ = 1.0f;
                if (nd.parentIndex < worldMats.size()) {
                    const auto& pm = worldMats[nd.parentIndex];
                    const float det = pm.m00 * pm.m11 - pm.m01 * pm.m10;
                    if (std::fabs(det) > 1e-5f) {
                        const float invDet = 1.0f / det;
                        motionDragParentInv00_ =  pm.m11 * invDet;
                        motionDragParentInv01_ = -pm.m01 * invDet;
                        motionDragParentInv10_ = -pm.m10 * invDet;
                        motionDragParentInv11_ =  pm.m00 * invDet;
                    }
                }
                (void)motionEditor_.BeginLiveDrag();
                RenderMotionViewportAndPublishTexture();
                UpdateMouseCursor();
                return;
            }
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

void StudioWorkbenchSession::HandleMotionViewportPointerMove(float normX, float normY, int /*modifiers*/) {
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
        float abW = 500.0f, abH = 500.0f;
        (void)motionEditor_.GetArtboardSize(abW, abH);
        const MotionViewportFit fit = ComputeMotionViewportFit(vpW, vpH, abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
        const float handleLenArt = std::max(20.0f, 56.0f / fit.scale);

        if (motionIkDragging_ && motionIkDragTargetNodeIdx_ != MOTION_EDITOR_INVALID_INDEX) {
            (void)motionEditor_.SetIkTargetOverride(motionIkDragTargetNodeIdx_, artX, artY);
            (void)RenderMotionViewportAndPublishTexture();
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
    lastPointerNormX_ = normX;
    lastPointerNormY_ = normY;
    if (motionStagePanning_ && (button == motionPanButton_ || motionPanButton_ < 0)) {
        motionStagePanning_ = false;
        motionPanButton_ = -1;
        UpdateMouseCursor();
        return;
    }
    if (!motionEditor_.IsLoaded() || button != 0) {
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
        const std::uint32_t draggedNodeIdx = motionDragNodeIdx_;
        motionGizmoDragging_ = false;
        activeGizmoAxis_ = StudioGizmoAxis::None;
        motionDragNodeIdx_ = MOTION_EDITOR_INVALID_INDEX;
        const char* desc = (gizmoMode_ == StudioGizmoMode::Rotate)
            ? "Gizmo Rotate Motion Node"
            : (gizmoMode_ == StudioGizmoMode::Scale ? "Gizmo Scale Motion Node" : "Gizmo Move Motion Node");
        (void)motionEditor_.EndLiveDrag(desc);
        if (motionEditor_.IsAutoKeyEnabled() && draggedNodeIdx != MOTION_EDITOR_INVALID_INDEX) {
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
    } else if (button == 0 && altHeld) {
        isCameraDragging_ = true;
        cameraDragMode_ = cameraOrtho2D_ ? 2 : 3; // Alt + LMB = 3D Arcball Orbit (2D Pan)
    } else if (button == 0) {
        // Priority 0: Interactive 2D Tilemap Painting in SceneViewport
        if (tilemapBrushEnabled_ && activeEditorMode_ == EditorContextMode::Scene && selectedEntityId_ != 0u) {
            const TilemapDocInfo tmInfo = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
            const auto* tmNode = schemaDoc_.FindTreeNode(selectedEntityId_);
            if (tmInfo.present && tmNode && !tmNode->locked) {
                float wx = 0.0f, wy = 0.0f;
                StudioVec3 tmPos{};
                if (ViewportNormToWorld2D(normX, normY, wx, wy) && FindNodeLocalPosition(selectedEntityId_, tmPos)) {
                    const float effTileSz = std::max(0.05f, tmInfo.tileSize);
                    const int tx = static_cast<int>(std::floor((wx - tmPos.x) / effTileSz));
                    const int ty = static_cast<int>(std::floor((wy - tmPos.y) / effTileSz));
                    if (tilemapBrushMode_ == 4 || tilemapBrushMode_ == 3) {
                        (void)PaintTilemapCellsAtGrid(selectedEntityId_, tilemapActiveLayer_, tx, ty, tilemapBrushMode_, true);
                        UpdateMouseCursor();
                        return;
                    }
                    if (tilemapBrushMode_ == 2) {
                        tilemapViewportPainting_ = true;
                        tilemapPaintStartTx_ = std::clamp(tx, 0, std::max(0, tmInfo.width - 1));
                        tilemapPaintStartTy_ = std::clamp(ty, 0, std::max(0, tmInfo.height - 1));
                        tilemapPaintLastTx_ = tilemapPaintStartTx_;
                        tilemapPaintLastTy_ = tilemapPaintStartTy_;
                        lmbDownNormX_ = normX;
                        lmbDownNormY_ = normY;
                        UpdateMouseCursor();
                        return;
                    }
                    // Brush (0) or Eraser (1) stroke
                    tilemapPaintBeforeSceneText_ = schemaDoc_.SerializeToText();
                    tilemapViewportPainting_ = true;
                    tilemapPaintLastTx_ = tx;
                    tilemapPaintLastTy_ = ty;
                    (void)PaintTilemapCellsAtGrid(selectedEntityId_, tilemapActiveLayer_, tx, ty, tilemapBrushMode_, false);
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
                        if (hasCard("SpriteRenderer2D")) {
                            rs.cardId = "SpriteRenderer2D";
                            rs.propName = "Size";
                            rs.size = parseVec2Val(schemaDoc_.GetPropertyValue(id, "SpriteRenderer2D", "Size"), 1.0f, 1.0f);
                        } else if (hasCard("Collider2D") || hasCard("BoxCollider2D")) {
                            rs.cardId = hasCard("Collider2D") ? "Collider2D" : "BoxCollider2D";
                            rs.propName = "HalfExtents";
                            rs.isHalfExtents = true;
                            const StudioVec2 he = parseVec2Val(schemaDoc_.GetPropertyValue(id, rs.cardId, "HalfExtents"), 0.5f, 0.5f);
                            rs.size = {he.x * 2.0f, he.y * 2.0f};
                        } else if (hasCard("Tilemap2D")) {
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

void StudioWorkbenchSession::HandleViewportPointerMove(float normX, float normY, int modifiers) {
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
    } else if (tilemapViewportPainting_ && selectedEntityId_ != 0u) {
        const TilemapDocInfo tmInfo = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        StudioVec3 tmPos{};
        float wx = 0.0f, wy = 0.0f;
        if (tmInfo.present && ViewportNormToWorld2D(normX, normY, wx, wy) && FindNodeLocalPosition(selectedEntityId_, tmPos)) {
            const float effTileSz = std::max(0.05f, tmInfo.tileSize);
            const int tx = static_cast<int>(std::floor((wx - tmPos.x) / effTileSz));
            const int ty = static_cast<int>(std::floor((wy - tmPos.y) / effTileSz));
            if (tilemapBrushMode_ == 2) {
                tilemapPaintLastTx_ = std::clamp(tx, 0, std::max(0, tmInfo.width - 1));
                tilemapPaintLastTy_ = std::clamp(ty, 0, std::max(0, tmInfo.height - 1));
                SyncMarqueeOverlayToUi(
                    true,
                    std::min(lmbDownNormX_, normX),
                    std::min(lmbDownNormY_, normY),
                    std::max(lmbDownNormX_, normX),
                    std::max(lmbDownNormY_, normY));
            } else if (tx != tilemapPaintLastTx_ || ty != tilemapPaintLastTy_) {
                tilemapPaintLastTx_ = tx;
                tilemapPaintLastTy_ = ty;
                (void)PaintTilemapCellsAtGrid(selectedEntityId_, tilemapActiveLayer_, tx, ty, tilemapBrushMode_, false);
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
                if (rs.cardId == "SpriteRenderer2D" || rs.isHalfExtents) {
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
    } else if (!gizmoSelectToolOnly_ && !selectedEntityIds_.empty() && activeEditorMode_ == EditorContextMode::Scene) {
        SyncHardwareGizmosToUi();
    }
}

void StudioWorkbenchSession::HandleViewportPointerUp(float normX, float normY, int button) {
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
            const std::uint64_t hovId = PickViewportEntityAtNorm(normX, normY);
            if (hovId != 0u && !IsEntitySelected(hovId)) {
                SelectEntity(hovId);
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
        if (tilemapViewportPainting_) {
            tilemapViewportPainting_ = false;
            if (tilemapBrushMode_ == 2 && selectedEntityId_ != 0u) {
                SyncMarqueeOverlayToUi(false, 0.0f, 0.0f, 0.0f, 0.0f);
                (void)PaintTilemapRectRegion(
                    selectedEntityId_,
                    tilemapActiveLayer_,
                    tilemapPaintStartTx_,
                    tilemapPaintStartTy_,
                    tilemapPaintLastTx_,
                    tilemapPaintLastTy_,
                    std::max(1, tilemapActiveTileId_),
                    true);
            } else if (!tilemapPaintBeforeSceneText_.empty()) {
                const std::string afterText = schemaDoc_.SerializeToText();
                const std::string beforeText = std::move(tilemapPaintBeforeSceneText_);
                tilemapPaintBeforeSceneText_.clear();
                if (afterText != beforeText) {
                    (void)schemaDoc_.ParseFromText(beforeText, nullptr);
                    (void)transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                        tilemapBrushMode_ == 1 ? "Erase Tilemap Stroke" : "Paint Tilemap Stroke",
                        beforeText,
                        afterText,
                        [this](const std::string& txt) {
                            (void)schemaDoc_.ParseFromText(txt, nullptr);
                            if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                                (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                            }
                        }));
                    transactionBus_.BreakCoalesceChain();
                    SyncInspectorToUi();
                    SyncUndoHistoryToUi();
                    SyncAutoSaveToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
            }
            UpdateMouseCursor();
            return;
        }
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
                    if (rs.cardId == "SpriteRenderer2D" || rs.isHalfExtents) {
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
            if (rs.cardId == "SpriteRenderer2D" || rs.isHalfExtents) {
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
    const float notches = std::clamp(
        std::fabs(wheelDelta) >= 20.0f ? (wheelDelta / 120.0f) : wheelDelta,
        -8.0f,
        8.0f);
    if (std::fabs(notches) < 1e-4f) return;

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

    if (cameraOrtho2D_) {
        const float oldHalfH = std::clamp(cameraOrthoHalfHeight_, 0.25f, 150.0f);
        const float wxAnchor = cameraTarget_.x + (normX - 0.5f) * 2.0f * oldHalfH * aspect;
        const float wyAnchor = cameraTarget_.y + (0.5f - normY) * 2.0f * oldHalfH;
        const float newHalfH = std::clamp(oldHalfH * std::pow(0.88f, notches), 0.25f, 150.0f);
        cameraOrthoHalfHeight_ = newHalfH;
        cameraTarget_.x = wxAnchor - (normX - 0.5f) * 2.0f * newHalfH * aspect;
        cameraTarget_.y = wyAnchor - (0.5f - normY) * 2.0f * newHalfH;
        cameraPos_.x = cameraTarget_.x;
        cameraPos_.y = cameraTarget_.y;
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
    if (physW == sceneViewportW_ && physH == sceneViewportH_) {
        return false;
    }
    sceneViewportW_ = physW;
    sceneViewportH_ = physH;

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
    ActiveViewportBridge().OnViewportResized(desc);
    return true;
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

    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        if (isFree != lastGameUiFree_ ||
            std::fabs(fittedW - lastGameUiW_) > 0.5f ||
            std::fabs(fittedH - lastGameUiH_) > 0.5f) {
            lastGameUiFree_ = isFree;
            lastGameUiW_ = fittedW;
            lastGameUiH_ = fittedH;
            std::string resLabel;
            if (!isFree) {
                resLabel = std::to_string(static_cast<int>(std::lround(fittedW))) + "x" +
                           std::to_string(static_cast<int>(std::lround(fittedH)));
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetGameViewportFittedSize",
                {aero::UnifiedValue{isFree},
                 aero::UnifiedValue{aero::FloatValue{fittedW}},
                 aero::UnifiedValue{aero::FloatValue{fittedH}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{resLabel}}}});
        }
    }

    std::uint32_t targetW = std::max(64u, static_cast<std::uint32_t>(std::lround(fittedW)));
    std::uint32_t targetH = std::max(64u, static_cast<std::uint32_t>(std::lround(fittedH)));
    float effDpi = std::max(1.0f, appHost_.WindowHost().DpiScale());
    if (gameViewportPreset_ == GameViewportPreset::Res1920x1080) {
        targetW = 1920u; targetH = 1080u; effDpi = 1.0f;
    } else if (gameViewportPreset_ == GameViewportPreset::Res1280x720) {
        targetW = 1280u; targetH = 720u; effDpi = 1.0f;
    }
    const std::uint32_t physW = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(targetW) * effDpi)), 64u, 4096u);
    const std::uint32_t physH = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(targetH) * effDpi)), 64u, 4096u);
    if (physW == gameViewportW_ && physH == gameViewportH_) {
        return false;
    }
    gameViewportW_ = physW;
    gameViewportH_ = physH;

    const bool shouldResizePreviewBridge =
        (!HasExternalRuntimeConnected() && !xamlInlinePreviewActive_) ||
        (HasExternalRuntimeConnected() &&
         !IsVisualNodeTreeVisible(sceneViewportNodeId_) &&
         !xamlLiveBackdropEnabled_ &&
         !motionLiveBackdrop_);
    if (shouldResizePreviewBridge) {
        if (auto* previewVp = ActiveRuntimeBridge().PreviewViewportBridge()) {
            void* nativeDev = nullptr;
            (void)HostSupportsD3D11ZeroCopy(appHost_, &nativeDev, nullptr);
            bridge::ViewportResizeDesc desc{};
            desc.logicalWidth = targetW;
            desc.logicalHeight = targetH;
            desc.physicalWidth = physW;
            desc.physicalHeight = physH;
            desc.dpiScale = effDpi;
            desc.hostNativeDevice = nativeDev;
            previewVp->OnViewportResized(desc);
        }
    }
    return true;
}

bool StudioWorkbenchSession::SyncXamlPreviewViewportSizeToLayout() {
    if (!uiPreviewRunner_) return false;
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
    if (physW == xamlPreviewViewportW_ && physH == xamlPreviewViewportH_) {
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
    if (forceRender || sizeChanged || lastPublishedMotionRevision_ == 0u ||
        patchRev != lastPublishedMotionPatchRevision_ || motionEditor_.IsPlaying()) {
        (void)RenderMotionViewportAndPublishTexture();
    }
}

void StudioWorkbenchSession::RenderSceneViewportAndPublishTexture() {
    RenderSceneViewportIfNeeded(true);
}

void StudioWorkbenchSession::RenderSceneViewportIfNeeded(bool forceRender) {
    const bool visible = config_.headless ||
        xamlLiveBackdropEnabled_ ||
        motionLiveBackdrop_ ||
        IsVisualNodeTreeVisible(sceneViewportNodeId_) ||
        IsVisualNodeTreeVisible(xamlBackdropImageNodeId_) ||
        tearOff_.IsPaneTornOff("viewport");
    ActiveViewportBridge().OnViewportVisibilityChanged(visible);
    if (!forceRender && !visible && lastPublishedSceneRevision_ != 0u) {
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
        mix(bakedNavMeshCellCount_);
        mix(transactionBus_.Revision());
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
            if (drawWorldGrid_) {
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

            // Lightweight per-render texture & .import cache for crisp 2D software preview
            struct CachedTexEntry {
                bridge::StudioImageData img{};
                TextureImportSettings imp{};
                bool valid = false;
            };
            std::unordered_map<std::string, CachedTexEntry> swTexCache;
            auto loadCachedTex = [&](const std::string& relPath) -> const CachedTexEntry* {
                if (relPath.empty()) return nullptr;
                auto it = swTexCache.find(relPath);
                if (it != swTexCache.end()) return it->second.valid ? &it->second : nullptr;
                CachedTexEntry entry{};
                std::filesystem::path absP;
                if (const AssetRecord* rec = assetDb_.FindByRelativePath(relPath)) {
                    absP = rec->absolutePath;
                } else if (!assetDb_.ProjectRoot().empty()) {
                    absP = assetDb_.ProjectRoot() / U8Path(relPath);
                }
                std::error_code ec;
                if (!absP.empty() && std::filesystem::exists(absP, ec) &&
                    bridge::StudioImageLoader::LoadRgbaFromFile(absP, entry.img, nullptr) && entry.img.Valid()) {
                    entry.valid = true;
                    std::filesystem::path impP = absP;
                    impP += ".import";
                    (void)SpriteSheetSlicer::LoadTextureImportSidecar(impP, entry.imp, nullptr);
                }
                auto [insIt, _] = swTexCache.emplace(relPath, std::move(entry));
                return insIt->second.valid ? &insIt->second : nullptr;
            };
            auto blitUvSubrect = [&](const bridge::StudioImageData& img,
                                     float u0, float v0, float u1, float v1,
                                     float x0f, float y0f, float x1f, float y1f,
                                     const StudioColor& tint) {
                if (!img.Valid()) return;
                const int px0 = std::max(0, static_cast<int>(std::floor(std::min(x0f, x1f))));
                const int py0 = std::max(0, static_cast<int>(std::floor(std::min(y0f, y1f))));
                const int px1 = std::min(static_cast<int>(vpW) - 1, static_cast<int>(std::ceil(std::max(x0f, x1f))));
                const int py1 = std::min(static_cast<int>(vpH) - 1, static_cast<int>(std::ceil(std::max(y0f, y1f))));
                const float spanX = std::max(1.0f, std::fabs(x1f - x0f));
                const float spanY = std::max(1.0f, std::fabs(y1f - y0f));
                for (int py = py0; py <= py1; ++py) {
                    const float ty = std::clamp((static_cast<float>(py) + 0.5f - std::min(y0f, y1f)) / spanY, 0.0f, 1.0f);
                    const float v = v0 + (v1 - v0) * ty;
                    const int sy = std::clamp(static_cast<int>(v * static_cast<float>(img.height)), 0, static_cast<int>(img.height) - 1);
                    for (int px = px0; px <= px1; ++px) {
                        const float tx = std::clamp((static_cast<float>(px) + 0.5f - std::min(x0f, x1f)) / spanX, 0.0f, 1.0f);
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
            };

            float selX = cx0, selY = cy0;
            for (const auto& n : nodes) {
                if (!n.active) continue;
                StudioVec3 pos{};
                (void)FindNodeLocalPosition(n.nodeId, pos);
                const float sx = cx0 + (pos.x - cameraTarget_.x) * pxPerUnit;
                const float sy = cy0 - (pos.y - cameraTarget_.y) * pxPerUnit;
                if (n.nodeId == selectedEntityId_) { selX = sx; selY = sy; }

                const auto hasCard = [&](std::string_view cid) {
                    return std::find(n.attachedCardIds.begin(), n.attachedCardIds.end(), cid) != n.attachedCardIds.end();
                };
                if (hasCard("Tilemap2D")) {
                    const TilemapDocInfo tm = ReadTilemapDocInfo(schemaDoc_, n.nodeId);
                    const CachedTexEntry* tex = loadCachedTex(tm.tilesetPath);
                    const int tCols = std::max(1, tm.tilesetCols);
                    const int tRows = std::max(1, tm.tilesetRows);
                    const float cellPx = tm.tileSize * pxPerUnit;
                    bool drewAnyCell = false;
                    for (int li = 0; li < tm.layerCount; ++li) {
                        bool lVis = true;
                        const std::string vp = schemaDoc_.GetPropertyValue(n.nodeId, "Tilemap2D", "Layer" + std::to_string(li) + "Visible");
                        if (!vp.empty()) lVis = (vp == "true" || vp == "1" || vp == "True");
                        else if (const auto it = tilemapLayerVisibleByIdx_.find(li); it != tilemapLayerVisibleByIdx_.end()) lVis = it->second;
                        else if (li == 0) lVis = tilemapLayerVisible_;
                        if (!lVis) continue;

                        const std::vector<int> cells = ReadTilemapLayerCells(schemaDoc_, n.nodeId, li, tm.width * tm.height);
                        for (int ty = 0; ty < tm.height; ++ty) {
                            for (int tx = 0; tx < tm.width; ++tx) {
                                const std::size_t cIdx = static_cast<std::size_t>(ty * tm.width + tx);
                                if (cIdx >= cells.size() || cells[cIdx] <= 0) continue;
                                drewAnyCell = true;
                                const int tid = cells[cIdx];
                                const float rx0 = sx + static_cast<float>(tx) * cellPx;
                                const float ry0 = sy - static_cast<float>(ty + 1) * cellPx;
                                if (tex && !wireframeOnly) {
                                    const int zIdx = std::max(0, tid - 1);
                                    const int tc = zIdx % tCols;
                                    const int tr = (zIdx / tCols) % tRows;
                                    blitUvSubrect(
                                        tex->img,
                                        static_cast<float>(tc) / static_cast<float>(tCols),
                                        static_cast<float>(tr) / static_cast<float>(tRows),
                                        static_cast<float>(tc + 1) / static_cast<float>(tCols),
                                        static_cast<float>(tr + 1) / static_cast<float>(tRows),
                                        rx0, ry0, rx0 + cellPx, ry0 + cellPx,
                                        StudioColor{1.0f, 1.0f, 1.0f, tm.color.a});
                                } else {
                                    static constexpr StudioColor kPalette[5] = {
                                        {0.16f, 0.56f, 0.78f, 0.90f},
                                        {0.18f, 0.68f, 0.48f, 0.90f},
                                        {0.24f, 0.42f, 0.66f, 0.90f},
                                        {0.58f, 0.34f, 0.82f, 0.90f},
                                        {0.86f, 0.52f, 0.22f, 0.90f},
                                    };
                                    StudioColor c = kPalette[static_cast<std::size_t>((tid - 1) % 5)];
                                    c.r *= tm.color.r; c.g *= tm.color.g; c.b *= tm.color.b;
                                    FillRgbaRect(rgba, vpW, vpH, rx0 + 1.0f, ry0 + 1.0f, rx0 + cellPx - 1.0f, ry0 + cellPx - 1.0f, c);
                                }
                            }
                        }
                    }
                    if (!drewAnyCell) {
                        // Subtle empty-grid outline so freshly created Tilemap2D is clearly visible
                        const float gx1 = sx + static_cast<float>(tm.width) * cellPx;
                        const float gy0 = sy - static_cast<float>(tm.height) * cellPx;
                        DrawRgbaLine(rgba, vpW, vpH, sx, gy0, gx1, gy0, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                        DrawRgbaLine(rgba, vpW, vpH, gx1, gy0, gx1, sy, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                        DrawRgbaLine(rgba, vpW, vpH, gx1, sy, sx, sy, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                        DrawRgbaLine(rgba, vpW, vpH, sx, sy, sx, gy0, StudioColor{0.22f, 0.54f, 0.76f, 0.65f}, 1);
                    }
                } else if (hasCard("SpriteRenderer2D")) {
                    std::string texPath = schemaDoc_.GetPropertyValue(n.nodeId, "SpriteRenderer2D", "TexturePath");
                    if (texPath.empty()) texPath = schemaDoc_.GetPropertyValue(n.nodeId, "SpriteRenderer2D", "tex_path");
                    if (texPath.size() >= 2u && texPath.front() == '"' && texPath.back() == '"') {
                        texPath = texPath.substr(1u, texPath.size() - 2u);
                    }
                    std::string sliceName = schemaDoc_.GetPropertyValue(n.nodeId, "SpriteRenderer2D", "SliceName");
                    if (sliceName.size() >= 2u && sliceName.front() == '"' && sliceName.back() == '"') {
                        sliceName = sliceName.substr(1u, sliceName.size() - 2u);
                    }
                    float sw = 1.0f, sh = 1.0f;
                    std::string szStr = schemaDoc_.GetPropertyValue(n.nodeId, "SpriteRenderer2D", "Size");
                    if (szStr.empty()) szStr = schemaDoc_.GetPropertyValue(n.nodeId, "SpriteRenderer2D", "size");
                    if (!szStr.empty()) {
                        const auto cm = szStr.find(',');
                        if (cm != std::string::npos) {
                            sw = std::max(0.15f, std::strtof(szStr.substr(0u, cm).c_str(), nullptr));
                            sh = std::max(0.15f, std::strtof(szStr.substr(cm + 1u).c_str(), nullptr));
                        }
                    }
                    StudioColor tint{1.0f, 1.0f, 1.0f, 1.0f};
                    std::string colStr = schemaDoc_.GetPropertyValue(n.nodeId, "SpriteRenderer2D", "Color");
                    if (colStr.empty()) colStr = schemaDoc_.GetPropertyValue(n.nodeId, "SpriteRenderer2D", "color");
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
                    const CachedTexEntry* tex = loadCachedTex(texPath);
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
        return;
    }

    const std::uint64_t curRev = ActiveViewportBridge().CurrentFrameRevision();
    if (!forceRender && curRev != 0u && curRev == lastPublishedSceneRevision_) {
        return;
    }

    bridge::ViewportFrameOutput frame{};
    if (ActiveViewportBridge().PollFrameOutput(frame)) {
        if (HasExternalRuntimeConnected()) {
            lastExternalFrameCache_ = frame;
        }
        if (forceRender || frame.frameRevision != lastPublishedSceneRevision_) {
            lastPublishedSceneRevision_ = frame.frameRevision;
            latestViewportMeta_ = frame.metadata;
            if (!frame.cpuFallback.empty()) {
                lastSceneTearOffW_ = frame.gpuTexture.width;
                lastSceneTearOffH_ = frame.gpuTexture.height;
            }
            (void)PublishViewportFrameOutput(appHost_, "viewport://scene_main", frame, &lastSceneTearOffRgba_);
            SyncHardwareGizmosToUi();
        }
    } else if (forceRender && HasExternalRuntimeConnected()) {
        if (lastExternalFrameCache_.frameRevision != 0u) {
            (void)PublishViewportFrameOutput(appHost_, "viewport://scene_main", lastExternalFrameCache_, &lastSceneTearOffRgba_);
        }
        SyncHardwareGizmosToUi();
    }
}

void StudioWorkbenchSession::RenderGameViewportAndPublishTexture() {
    RenderGameViewportIfNeeded(true);
}

void StudioWorkbenchSession::RenderGameViewportIfNeeded(bool forceRender) {
    const bool visible = config_.headless ||
        splitGameViewEnabled_ ||
        IsVisualNodeTreeVisible(gameViewportNodeId_) ||
        IsVisualNodeTreeVisible(cameraPipImageNodeId_) ||
        tearOff_.IsPaneTornOff("game_viewport");
    auto* previewVp = ActiveRuntimeBridge().PreviewViewportBridge();
    if (!previewVp) return;
    if (!HasExternalRuntimeConnected()) {
        if (xamlInlinePreviewActive_) {
            return;
        }
        previewVp->OnViewportVisibilityChanged(visible);
    }
    if (!forceRender && !visible && lastPublishedGameRevision_ != 0u) {
        return;
    }

    (void)SyncGameViewportSizeToLayout();

    if (HasExternalRuntimeConnected()) {
        bridge::ViewportFrameOutput fresh{};
        if (previewVp->PollFrameOutput(fresh)) {
            lastExternalFrameCache_ = fresh;
            latestViewportMeta_ = fresh.metadata;
            if (!fresh.cpuFallback.empty()) {
                lastSceneTearOffW_ = fresh.gpuTexture.width;
                lastSceneTearOffH_ = fresh.gpuTexture.height;
            }
        }
        if (lastExternalFrameCache_.frameRevision != 0u &&
            (forceRender || lastExternalFrameCache_.frameRevision != lastPublishedGameRevision_)) {
            lastPublishedGameRevision_ = lastExternalFrameCache_.frameRevision;
            (void)PublishViewportFrameOutput(appHost_, "viewport://game_main", lastExternalFrameCache_, &lastGameTearOffRgba_);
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
}

void StudioWorkbenchSession::RenderSequencerViewportIfNeeded(bool forceRender) {
    const bool visible = config_.headless ||
        activeEditorMode_ == EditorContextMode::Sequencer ||
        IsVisualNodeTreeVisible(sequencerViewportNodeId_) ||
        tearOff_.IsPaneTornOff("sequencer_stage");
    if (!forceRender && !visible && lastPublishedSequencerRevision_ != 0u) {
        return;
    }

    const bool sizeChanged = SyncSequencerViewportSizeToLayout();

    if (HasExternalRuntimeConnected()) {
        bridge::ViewportFrameOutput fresh{};
        if (ActiveViewportBridge().PollFrameOutput(fresh)) {
            lastExternalFrameCache_ = fresh;
            latestViewportMeta_ = fresh.metadata;
            if (!fresh.cpuFallback.empty()) {
                lastSceneTearOffW_ = fresh.gpuTexture.width;
                lastSceneTearOffH_ = fresh.gpuTexture.height;
            }
        }
        if (lastExternalFrameCache_.frameRevision != 0u &&
            (forceRender || sizeChanged || lastExternalFrameCache_.frameRevision != lastPublishedSequencerRevision_)) {
            lastPublishedSequencerRevision_ = lastExternalFrameCache_.frameRevision;
            (void)PublishViewportFrameOutput(appHost_, "viewport://sequencer_main", lastExternalFrameCache_, nullptr);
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
    const std::string runnerKind = HasExternalRuntimeConnected() ? "External Engine" : "UI Sandbox";
    const std::string presetStr = GamePresetLabel(gameViewportPreset_);
    std::string badge = runnerKind + " | " + presetStr + " | " + (inPie ? "LIVE PLAY" : "Edit Preview");
    if (gameMuteAudio_) badge += " | Mute";
    if (gameStatsHudEnabled_) badge += " | Stats";
    if (inPie && gameMaximizeOnPlay_) badge += " | Maximized";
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

    // When StandaloneUiPreviewRunner is active, GameViewport already renders the sandbox UI texture directly;
    // only overlayGameHudXaml when an external 3D engine host is mounted!
    const bool showHudOverlay = inPie && HasExternalRuntimeConnected() && !xamlController_.SourceText().empty();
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
            hasTilemap = std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), "Tilemap2D") != tn->attachedCardIds.end();
        }
    }
    tilemapDrawerOpen_ = hasTilemap;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetTilemapToolbarState",
        {aero::UnifiedValue{tilemapBrushEnabled_},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapBrushMode_)},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapActiveTileId_)},
         aero::UnifiedValue{hasTilemap}});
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

    if (activeEditorMode_ != EditorContextMode::Scene ||
        (selectedEntityIds_.empty() && lastPluginGizmos_.Empty())) {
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
                    if (hasCard("SpriteRenderer2D")) {
                        const StudioVec2 sz = parseVec2(schemaDoc_.GetPropertyValue(selectedEntityId_, "SpriteRenderer2D", "Size"), 1.0f, 1.0f);
                        rectMinWx = selPos.x - sz.x * 0.5f; rectMaxWx = selPos.x + sz.x * 0.5f;
                        rectMinWy = selPos.y - sz.y * 0.5f; rectMaxWy = selPos.y + sz.y * 0.5f;
                    } else if (hasCard("Tilemap2D")) {
                        const TilemapDocInfo tmi = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
                        const std::string sxS = schemaDoc_.GetPropertyValue(selectedEntityId_, "Transform", "Scale.X");
                        const std::string syS = schemaDoc_.GetPropertyValue(selectedEntityId_, "Transform", "Scale.Y");
                        const float scX = sxS.empty() ? 1.0f : std::max(0.05f, std::strtof(sxS.c_str(), nullptr));
                        const float scY = syS.empty() ? 1.0f : std::max(0.05f, std::strtof(syS.c_str(), nullptr));
                        rectMinWx = selPos.x;
                        rectMinWy = selPos.y;
                        rectMaxWx = selPos.x + static_cast<float>(tmi.width) * tmi.tileSize * scX;
                        rectMaxWy = selPos.y + static_cast<float>(tmi.height) * tmi.tileSize * scY;
                    } else if (hasCard("Collider2D") || hasCard("BoxCollider2D")) {
                        const std::string cid = hasCard("Collider2D") ? "Collider2D" : "BoxCollider2D";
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

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostCommitHardwareGizmos",
        {aero::UnifiedValue{aero::StringValue{std::string_view{gizmoSnapReadoutText_}}},
         aero::UnifiedValue{aero::FloatValue{pivotNx}},
         aero::UnifiedValue{aero::FloatValue{pivotNy}}});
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
