#pragma once

#include "XamlTransform3DAuthoring.hpp"
#include "aero/visual/VisualTree.hpp"

#include <array>
#include <cmath>
#include <optional>
#include <string>

namespace aero_studio::xaml_move_3d {

inline constexpr std::array<std::string_view, 3> kTranslate{"TranslateX", "TranslateY", "TranslateZ"};

// Homogeneous canvas coordinates. The viewport/Windows DPI and editor zoom/pan have
// already been removed; document Viewbox scale and the native camera are preserved.
struct HPoint {
    float x = 0.0f, y = 0.0f, w = 0.0f;
};

inline HPoint Project(const aero::Matrix4x4& m, float x, float y, float z, float w) {
    const auto r = [&](int i) { return m.m[i][0]*x + m.m[i][1]*y + m.m[i][2]*z + m.m[i][3]*w; };
    return {r(0), r(1), r(3)};
}

inline bool IsVisible(HPoint p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.w) && p.w > 0.001f;
}

struct Axis {
    HPoint origin, delta;
    float value = 0.0f;
    bool editable = false;

    [[nodiscard]] aero::Point Tangent() const {
        const float k = delta.w / origin.w;
        return {delta.x / origin.w - (origin.x / origin.w) * k,
                delta.y / origin.w - (origin.y / origin.w) * k};
    }
    [[nodiscard]] float ScreenUnitsPerDip() const {
        const auto t = Tangent();
        return std::hypot(t.x, t.y);
    }
    // Along this projection ray, a source-space displacement t appears as
    // |derivative| * t / (1 + k*t). This inverts the actual perspective, not
    // a constant pixel-to-DIP approximation.
    [[nodiscard]] std::optional<float> Solve(float displayedDistance) const {
        const auto speed = ScreenUnitsPerDip();
        if (!editable || !std::isfinite(displayedDistance) || speed < 0.001f) return {};
        const float s = displayedDistance / speed;
        const float denom = 1.0f - delta.w / origin.w * s;
        if (!std::isfinite(denom) || denom <= 0.01f) return {};
        const float t = s / denom;
        return std::isfinite(t) ? std::optional<float>{t} : std::nullopt;
    }
};

struct Projection {
    std::array<HPoint, 4> corners;
    std::array<Axis, 3> axes;

    [[nodiscard]] bool CanPreview(size_t axis, float offset) const {
        if (axis >= axes.size() || !axes[axis].editable || !std::isfinite(offset) ||
            std::abs(axes[axis].value + offset) > xaml_transform_3d::kLimit) return false;
        const auto& step = axes[axis].delta;
        for (const auto& p : corners) {
            const HPoint after{p.x + offset*step.x, p.y + offset*step.y, p.w + offset*step.w};
            if (!IsVisible(after) || after.w < p.w * 0.05f ||
                std::abs(after.x / after.w) > 1000000.0f || std::abs(after.y / after.w) > 1000000.0f)
                return false;
        }
        return true;
    }
};

inline std::string GestureToken(const std::string& selection, const Projection& projection) {
    std::size_t h = std::hash<std::string>{}(selection);
    const auto num = [&](float v) {
        h ^= std::hash<float>{}(v) + static_cast<std::size_t>(0x9e3779b9u) + (h << 6u) + (h >> 2u);
    };
    const auto point = [&](HPoint p) { num(p.x); num(p.y); num(p.w); };
    for (const auto& p : projection.corners) point(p);
    for (const auto& a : projection.axes) { point(a.origin); point(a.delta); num(a.value); num(a.editable ? 1.0f : 0.0f); }
    return selection + ":" + std::to_string(h);
}

inline std::optional<Projection> Build(const XamlDesignerController& designer, const aero::VisualWorld& world,
                                       aero::VisualNodeId hostId, const xaml_transform_3d::Selection& selection) {
    if (selection.token.empty() || selection.kind != xaml_transform_3d::Kind::Composite) return {};
    const auto* bound = designer.FindElementBounds(selection.owner);
    if (!bound || !bound->canvas) return {};
    const auto* node = world.GetNode(bound->visualNodeId);
    const auto* host = world.GetNode(hostId);
    if (!node || !host || !node->layout.hasValidArrange || host->layout.hasPerspective3D) return {};
    const auto* parent = world.GetNode(node->parent);
    if (!parent) return {};

    aero::Matrix2D screenToCanvas{};
    if (!host->layout.worldTransform.TryInvert(screenToCanvas)) return {};
    screenToCanvas.tx -= host->layout.layoutRect.x;
    screenToCanvas.ty -= host->layout.layoutRect.y;
    const auto post = aero::Matrix4x4::FromMatrix2D(screenToCanvas);
    const auto worldToCanvas = aero::Matrix4x4::Multiply(post, node->layout.hasPerspective3D
        ? node->WorldMatrix3D() : aero::Matrix4x4::FromMatrix2D(node->layout.worldTransform));

    const auto layout = node->layout.layoutRect;
    if (layout.width <= 0.1f || layout.height <= 0.1f) return {};
    Projection out{};
    out.corners = {Project(worldToCanvas, layout.x, layout.y, 0, 1),
        Project(worldToCanvas, layout.x + layout.width, layout.y, 0, 1),
        Project(worldToCanvas, layout.x + layout.width, layout.y + layout.height, 0, 1),
        Project(worldToCanvas, layout.x, layout.y + layout.height, 0, 1)};
    for (const auto& p : out.corners) if (!IsVisible(p)) return {};
    const auto center = Project(worldToCanvas, layout.x + layout.width * 0.5f,
        layout.y + layout.height * 0.5f, 0, 1);
    if (!IsVisible(center)) return {};

    // Keep this order aligned with AeroGUI's UpdateWorldTransformsRecursive:
    // camera * parent model * own Viewbox * Translate(own3D) * rotations/scales * self2D.
    // A translation derivative is taken *before* the own 3D rotations/scales, not from
    // the content plane's tangent. Parent 3D rotation can tilt all three movement axes.
    auto parent2D = parent->layout.worldTransform;
    if (!parent->layout.hasPerspective3D && parent->extensionRole != 0u) {
        for (const auto& ext : world.Extensions()) {
            if (ext) parent2D = aero::Matrix2D::Multiply(parent2D, ext->GetChildTransformOverride(world, *parent, bound->visualNodeId));
        }
    }
    auto pre = parent->layout.hasPerspective3D ? parent->ModelMatrix3D() : aero::Matrix4x4::FromMatrix2D(parent2D);
    const auto ownViewbox = aero::Matrix2D::Scaling(node->layout.viewboxScaleX, node->layout.viewboxScaleY)
        .AroundPivot(node->layout.viewboxOriginX, node->layout.viewboxOriginY);
    if (!ownViewbox.IsIdentity()) pre = aero::Matrix4x4::Multiply(pre, aero::Matrix4x4::FromMatrix2D(ownViewbox));
    const auto& mounted = node->Transform3D();
    const auto vp = world.LastLayoutViewport();
    const float camera = mounted.camDist > 10.0f ? mounted.camDist :
        (parent->EffectiveCamDist() > 10.0f ? parent->EffectiveCamDist() : 1000.0f);
    const auto moveToCanvas = aero::Matrix4x4::Multiply(post,
        aero::Matrix4x4::Multiply(aero::Matrix4x4::PerspectiveCamera(camera, vp.width*0.5f, vp.height*0.5f), pre));
    const float observed[] = {mounted.tx, mounted.ty, mounted.tz};
    for (size_t i = 0; i < out.axes.size(); ++i) {
        auto& axis = out.axes[i];
        axis.origin = center;
        axis.delta = Project(moveToCanvas, i == 0 ? 1.0f : 0.0f,
            i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f, 0.0f);
        const auto& field = selection.fields[i + 3];
        axis.editable = field.editable && xaml_vfx::Number(field.value, -xaml_transform_3d::kLimit,
            xaml_transform_3d::kLimit, &axis.value) &&
            std::abs(observed[i] - axis.value) < 0.002f;
        // A camera-centered object's Z vector has no directional image at its
        // center. Use the projected corner with the strongest depth signal.
        if (i == 2 && axis.ScreenUnitsPerDip() < 0.04f) {
            auto best = axis;
            for (const auto& p : out.corners) {
                auto contender = axis;
                contender.origin = p;
                if (contender.ScreenUnitsPerDip() > best.ScreenUnitsPerDip()) best = contender;
            }
            axis = best;
        }
        const auto speed = axis.ScreenUnitsPerDip();
        if (!std::isfinite(speed) || speed < 0.001f) axis.editable = false;
    }
    return out;
}

} // namespace aero_studio::xaml_move_3d
