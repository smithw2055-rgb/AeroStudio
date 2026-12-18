#pragma once

#include "XamlPathVertexEdit.hpp"
#include "aero/render/UIResourceStore.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>

namespace aero_studio::xaml_drawing {

inline std::string NumberText(double value) {
    char out[48]{};
    const auto r = std::to_chars(out, out + sizeof(out), value, std::chars_format::fixed, 6);
    if (r.ec != std::errc{}) return {};
    auto* end = r.ptr;
    while (end > out && end[-1] == '0') --end;
    if (end > out && end[-1] == '.') --end;
    return std::string(out, end);
}

inline std::optional<double> LiteralNumber(std::string_view text) {
    std::size_t i = 0;
    path_vertex::Number n;
    if (!path_vertex::ReadNumber(text, i, false, n)) return std::nullopt;
    path_vertex::SkipSpace(text, i);
    return i == text.size() ? std::optional<double>{n.value} : std::nullopt;
}

inline std::optional<std::array<double, 2>> Pair(std::string_view s) {
    std::size_t i = 0;
    path_vertex::Number x, y;
    if (!path_vertex::ReadNumber(s, i, false, x) || !path_vertex::ReadNumber(s, i, true, y)) return std::nullopt;
    path_vertex::SkipSpace(s, i);
    if (i != s.size()) return std::nullopt;
    return std::array<double, 2>{x.value, y.value};
}

inline bool StandardTag(const aero::XamlDomDocument& dom, const aero::XamlDomElement& e) {
    if (!e.prefix.empty()) return false;
    for (const auto* p = &e; p; p = dom.GetElement(p->parentId)) {
        if (auto ns = dom.GetAttributeValue(p->id, "xmlns")) {
            return *ns == "http://schemas.microsoft.com/winfx/2006/xaml/presentation";
        }
    }
    return true;
}

struct Mapping {
    std::int32_t elemId = -1;
    const aero::VisualNode* visual = nullptr;
    aero::Rect local{};
    std::string token;
    std::string tagName;
    bool isCanvas = true;
};

inline std::optional<Mapping> MapVisual(const XamlDesignerController& designer, const aero::AeroAppHost& host,
    aero::VisualNodeId board, std::string_view docIdentity, std::int32_t elem) {
    const auto& dom = designer.Dom();
    if (docIdentity.empty() || designer.IsolatedScopeElementId() >= 0 || !designer.IsElementEffectivelyVisible(elem))
        return std::nullopt;
    const auto* selfEl = dom.GetElement(elem);
    if (!selfEl) return std::nullopt;
    for (auto p = selfEl; p; p = dom.GetElement(p->parentId)) {
        if (designer.IsElementLocked(p->id) || !StandardTag(dom, *p)) return std::nullopt;
    }
    const auto* bounds = designer.FindElementBounds(elem);
    const auto& world = host.World();
    const auto* live = bounds ? world.GetNode(bounds->visualNodeId) : nullptr;
    const auto* origin = world.GetNode(board);
    if (!live || !origin || live == origin || !live->layout.hasValidArrange || !origin->layout.hasValidArrange ||
        live->layout.effectiveRtl || origin->layout.effectiveRtl || live->layout.hasPerspective3D ||
        origin->layout.hasPerspective3D || live->layout.worldTransform != origin->layout.worldTransform) return std::nullopt;
    auto p = live->parent;
    for (int i = 0; p != board && i < 64; ++i) {
        const auto* parent = world.GetNode(p);
        if (!parent) return std::nullopt;
        p = parent->parent;
    }
    if (p != board) return std::nullopt;
    const auto& matrix = origin->layout.worldTransform;
    if (!std::isfinite(matrix.m00) || matrix.m00 <= 0 || matrix.m00 != matrix.m11 ||
        matrix.m01 != 0 || matrix.m10 != 0 || !std::isfinite(matrix.tx) || !std::isfinite(matrix.ty)) return std::nullopt;
    auto r = live->layout.layoutRect;
    r.x -= origin->layout.layoutRect.x;
    r.y -= origin->layout.layoutRect.y;
    if (!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.width) || !std::isfinite(r.height) ||
        r.width < 1 || r.height < 1) return std::nullopt;
    std::string token(docIdentity);
    token += ":view:" + std::to_string(elem) + ":" + std::to_string(bounds->visualNodeId.index) +
        ":" + std::to_string(bounds->visualNodeId.generation);
    for (float n : {r.x, r.y, r.width, r.height, matrix.m00, matrix.tx, matrix.ty, host.WindowHost().DpiScale()}) {
        token += ":" + NumberText(n);
    }
    return Mapping{elem, live, r, std::move(token), selfEl->localName, selfEl->localName == "Canvas"};
}

inline bool HasVisualChild(const aero::XamlDomDocument& dom, const aero::XamlDomElement& el) {
    for (const std::int32_t cid : el.children) {
        const auto* ch = dom.GetElement(cid);
        if (!ch) continue;
        const std::string& tag = ch->localName.empty() ? ch->rawName : ch->localName;
        if (tag.find('.') != std::string::npos) continue;
        if (tag == "Style" || tag == "ControlTemplate" || tag == "DataTemplate" ||
            tag == "Storyboard" || tag == "VisualStateGroup" || tag == "VisualState" ||
            tag == "VisualTransition" || tag == "Trigger" || tag == "DataTrigger" ||
            tag == "RowDefinition" || tag == "ColumnDefinition" || tag == "ResourceDictionary") continue;
        return true;
    }
    return false;
}

inline bool IsPenHostContainerTag(const aero::XamlDomDocument& dom, const aero::XamlDomElement& el, bool allowNonCanvas) {
    if (el.localName == "Canvas") return true;
    if (!allowNonCanvas) return false;
    if (el.localName == "Grid") return true;
    if (el.localName == "Border" || el.localName == "Window" || el.localName == "UserControl") {
        return !HasVisualChild(dom, el);
    }
    return false;
}

inline std::optional<Mapping> PenTargetAt(const XamlDesignerController& designer, const aero::AeroAppHost& host,
    aero::VisualNodeId board, std::string_view docIdentity,
    std::optional<std::array<double, 2>> point = std::nullopt) {
    const auto& dom = designer.Dom();
    const auto tryTarget = [&](std::int32_t id, bool allowNonCanvas) -> std::optional<Mapping> {
        const auto* el = dom.GetElement(id);
        if (!el || !StandardTag(dom, *el) || !IsPenHostContainerTag(dom, *el, allowNonCanvas)) return std::nullopt;
        return MapVisual(designer, host, board, docIdentity, el->id);
    };
    const auto containsPt = [&](const Mapping& m) -> bool {
        if (!point) return true;
        return (*point)[0] >= m.local.x + 2.0 && (*point)[1] >= m.local.y + 2.0 &&
               (*point)[0] <= m.local.x + m.local.width - 2.0 && (*point)[1] <= m.local.y + m.local.height - 2.0;
    };
    // 0. If a starting pointer position is supplied, prefer the deepest Canvas containing that point.
    if (point) {
        std::optional<Mapping> bestCanvas;
        int bestDepth = -1;
        for (const auto& b : designer.ElementBounds()) {
            if (b.tagName != "Canvas" || b.depth < bestDepth) continue;
            if (auto m = tryTarget(b.elementId, false); m && containsPt(*m)) {
                bestDepth = b.depth;
                bestCanvas = std::move(*m);
            }
        }
        if (bestCanvas) return bestCanvas;
    }
    // 1. Prefer the selected Canvas or nearest enclosing Canvas ancestor.
    for (std::int32_t cur = designer.SelectedElementId(); cur >= 0;) {
        if (auto m = tryTarget(cur, false); m && containsPt(*m)) return m;
        const auto* el = dom.GetElement(cur);
        cur = el ? el->parentId : -1;
    }
    // 2. Root Canvas or direct Canvas child of root.
    if (auto m = tryTarget(dom.RootElementId(), false); m && containsPt(*m)) return m;
    if (const auto* root = dom.GetElement(dom.RootElementId())) {
        for (const std::int32_t childId : root->children) {
            if (auto m = tryTarget(childId, false); m && containsPt(*m)) return m;
        }
    }
    // 3. Any visible, unlocked Canvas anywhere in the document (e.g. Window -> Grid -> Canvas).
    {
        std::optional<Mapping> bestCanvas;
        float bestArea = -1.0f;
        for (const auto& el : dom.Elements()) {
            if (el.localName != "Canvas") continue;
            if (auto m = tryTarget(el.id, false); m && containsPt(*m)) {
                const float area = m->local.width * m->local.height;
                if (area > bestArea) {
                    bestArea = area;
                    bestCanvas = std::move(*m);
                }
            }
        }
        if (bestCanvas) return bestCanvas;
    }
    // 4. Blend / Noesis Studio fallback: allow drawing <Path> directly inside Grid (or empty container).
    if (point) {
        std::optional<Mapping> bestContainer;
        int bestDepth = -1;
        for (const auto& b : designer.ElementBounds()) {
            if (b.depth < bestDepth) continue;
            if (auto m = tryTarget(b.elementId, true); m && containsPt(*m)) {
                bestDepth = b.depth;
                bestContainer = std::move(*m);
            }
        }
        if (bestContainer) return bestContainer;
    }
    for (std::int32_t cur = designer.SelectedElementId(); cur >= 0;) {
        if (auto m = tryTarget(cur, true); m && containsPt(*m)) return m;
        const auto* el = dom.GetElement(cur);
        cur = el ? el->parentId : -1;
    }
    if (const auto* root = dom.GetElement(dom.RootElementId())) {
        for (const std::int32_t childId : root->children) {
            if (auto m = tryTarget(childId, true); m && containsPt(*m)) return m;
        }
    }
    if (auto m = tryTarget(dom.RootElementId(), true); m && containsPt(*m)) return m;
    return std::nullopt;
}

inline std::optional<Mapping> PenTarget(const XamlDesignerController& designer, const aero::AeroAppHost& host,
    aero::VisualNodeId board, std::string_view docIdentity) {
    return PenTargetAt(designer, host, board, docIdentity, std::nullopt);
}

struct PenAnchor {
    std::array<double, 2> pos{};
    std::array<double, 2> in{};
    std::array<double, 2> out{};
};

inline std::optional<PenAnchor> ParsePenAnchor(std::string_view s) {
    std::size_t i = 0;
    path_vertex::Number vals[6]{};
    if (!path_vertex::ReadNumber(s, i, false, vals[0]) || !path_vertex::ReadNumber(s, i, true, vals[1])) {
        return std::nullopt;
    }
    path_vertex::SkipSpace(s, i);
    if (i == s.size()) {
        const std::array<double, 2> p{vals[0].value, vals[1].value};
        return PenAnchor{p, p, p};
    }
    for (int k = 2; k < 6; ++k) {
        if (!path_vertex::ReadNumber(s, i, true, vals[k])) return std::nullopt;
    }
    path_vertex::SkipSpace(s, i);
    if (i != s.size()) return std::nullopt;
    return PenAnchor{
        {vals[0].value, vals[1].value},
        {vals[2].value, vals[3].value},
        {vals[4].value, vals[5].value}};
}

inline bool SamePt(const std::array<double, 2>& a, const std::array<double, 2>& b) {
    return std::abs(a[0] - b[0]) < 0.05 && std::abs(a[1] - b[1]) < 0.05;
}

inline void ExpandCubicBounds(
    const std::array<double, 2>& p0, const std::array<double, 2>& c1,
    const std::array<double, 2>& c2, const std::array<double, 2>& p1,
    std::array<double, 2>& lo, std::array<double, 2>& hi) {
    auto eval = [](double a, double b, double c, double d, double t) {
        const double u = 1.0 - t;
        return u * u * u * a + 3.0 * u * u * t * b + 3.0 * u * t * t * c + t * t * t * d;
    };
    for (std::size_t axis = 0; axis < 2; ++axis) {
        const double x0 = p0[axis], x1 = c1[axis], x2 = c2[axis], x3 = p1[axis];
        lo[axis] = std::min(lo[axis], std::min(x0, x3));
        hi[axis] = std::max(hi[axis], std::max(x0, x3));
        const double A = -x0 + 3.0 * x1 - 3.0 * x2 + x3;
        const double B = 2.0 * (x0 - 2.0 * x1 + x2);
        const double C = x1 - x0;
        auto checkT = [&](double t) {
            if (t > 0.0 && t < 1.0) {
                const double v = eval(x0, x1, x2, x3, t);
                lo[axis] = std::min(lo[axis], v);
                hi[axis] = std::max(hi[axis], v);
            }
        };
        if (std::abs(A) < 1e-9) {
            if (std::abs(B) > 1e-9) checkT(-C / B);
        } else {
            const double disc = B * B - 4.0 * A * C;
            if (disc >= 0.0) {
                const double sq = std::sqrt(disc);
                checkT((-B + sq) / (2.0 * A));
                checkT((-B - sq) / (2.0 * A));
            }
        }
    }
}

inline std::optional<std::string> PenMarkup(std::string_view pairs, const aero::Rect& canvas, bool close, bool isCanvas = true) {
    if (pairs.empty() || pairs.size() > 16384) return std::nullopt;
    std::vector<PenAnchor> anchors;
    bool hasCurves = false;
    while (!pairs.empty()) {
        const auto sep = pairs.find(';');
        auto an = ParsePenAnchor(pairs.substr(0, sep));
        if (!an || anchors.size() >= 128) return std::nullopt;
        an->pos[0] -= canvas.x; an->pos[1] -= canvas.y;
        an->in[0]  -= canvas.x; an->in[1]  -= canvas.y;
        an->out[0] -= canvas.x; an->out[1] -= canvas.y;
        if (!anchors.empty() && SamePt(anchors.back().pos, an->pos)) return std::nullopt;
        if (an->pos[0] < 2 || an->pos[1] < 2 ||
            an->pos[0] > canvas.width - 2 || an->pos[1] > canvas.height - 2) return std::nullopt;
        if (!SamePt(an->in, an->pos) || !SamePt(an->out, an->pos)) hasCurves = true;
        anchors.push_back(*an);
        if (sep == std::string_view::npos) break;
        pairs.remove_prefix(sep + 1);
        if (pairs.empty()) return std::nullopt;
    }
    const std::size_t minClosePts = hasCurves ? 2u : 3u;
    if (anchors.size() < (close ? minClosePts : 2u) || SamePt(anchors.front().pos, anchors.back().pos)) return std::nullopt;
    auto lo = anchors.front().pos, hi = lo;
    double twiceArea = 0;
    for (std::size_t i = 0; i < anchors.size(); ++i) {
        const auto& pt = anchors[i].pos;
        const auto& next = anchors[(i + 1) % anchors.size()].pos;
        twiceArea += pt[0] * next[1] - next[0] * pt[1];
        for (std::size_t a = 0; a < 2; ++a) {
            lo[a] = std::min(lo[a], pt[a]);
            hi[a] = std::max(hi[a], pt[a]);
        }
        if (i > 0) {
            if (!SamePt(anchors[i - 1].out, anchors[i - 1].pos) || !SamePt(anchors[i].in, anchors[i].pos)) {
                ExpandCubicBounds(anchors[i - 1].pos, anchors[i - 1].out, anchors[i].in, anchors[i].pos, lo, hi);
            }
        }
    }
    if (close && (!SamePt(anchors.back().out, anchors.back().pos) || !SamePt(anchors.front().in, anchors.front().pos))) {
        ExpandCubicBounds(anchors.back().pos, anchors.back().out, anchors.front().in, anchors.front().pos, lo, hi);
    }
    if (hi[0] - lo[0] <= 0.01 || hi[1] - lo[1] <= 0.01 || (close && !hasCurves && std::abs(twiceArea) < 0.25)) return std::nullopt;
    auto buildPath = [&](double& outX, double& outY, double& outW, double& outH, bool includeHandles) -> std::string {
        auto bLo = lo, bHi = hi;
        if (includeHandles) {
            for (const auto& an : anchors) {
                for (std::size_t a = 0; a < 2; ++a) {
                    bLo[a] = std::min({bLo[a], an.in[a], an.out[a]});
                    bHi[a] = std::max({bHi[a], an.in[a], an.out[a]});
                }
            }
        }
        outX = bLo[0] - 2.0; outY = bLo[1] - 2.0;
        outW = bHi[0] - outX + 2.0; outH = bHi[1] - outY + 2.0;
        std::string p = "M " + NumberText(anchors[0].pos[0] - outX) + "," + NumberText(anchors[0].pos[1] - outY);
        for (std::size_t i = 1; i < anchors.size(); ++i) {
            const auto& prev = anchors[i - 1];
            const auto& cur = anchors[i];
            if (SamePt(prev.out, prev.pos) && SamePt(cur.in, cur.pos)) {
                p += " L " + NumberText(cur.pos[0] - outX) + "," + NumberText(cur.pos[1] - outY);
            } else {
                p += " C " + NumberText(prev.out[0] - outX) + "," + NumberText(prev.out[1] - outY) +
                    " " + NumberText(cur.in[0] - outX) + "," + NumberText(cur.in[1] - outY) +
                    " " + NumberText(cur.pos[0] - outX) + "," + NumberText(cur.pos[1] - outY);
            }
        }
        if (close) {
            const auto& last = anchors.back();
            const auto& first = anchors.front();
            if (!SamePt(last.out, last.pos) || !SamePt(first.in, first.pos)) {
                p += " C " + NumberText(last.out[0] - outX) + "," + NumberText(last.out[1] - outY) +
                    " " + NumberText(first.in[0] - outX) + "," + NumberText(first.in[1] - outY) +
                    " " + NumberText(first.pos[0] - outX) + "," + NumberText(first.pos[1] - outY);
            }
            p += " Z";
        }
        return p;
    };
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
    std::string path = buildPath(x, y, w, h, false);
    if (!path_vertex::FitsNativeRect(path, static_cast<float>(w), static_cast<float>(h))) {
        if (!hasCurves) return std::nullopt;
        path = buildPath(x, y, w, h, true);
        if (!path_vertex::FitsNativeRect(path, static_cast<float>(w), static_cast<float>(h))) return std::nullopt;
    }
    const std::string placement = isCanvas
        ? ("Canvas.Left=\"" + NumberText(x) + "\" Canvas.Top=\"" + NumberText(y) + "\"")
        : ("HorizontalAlignment=\"Left\" VerticalAlignment=\"Top\" Margin=\"" +
           NumberText(std::max(0.0, x)) + "," + NumberText(std::max(0.0, y)) + ",0,0\"");
    return "<Path " + placement +
        " Width=\"" + NumberText(w) + "\" Height=\"" + NumberText(h) +
        "\" Stretch=\"None\" Stroke=\"#FF60A5FA\" StrokeThickness=\"2\"" +
        (close ? " Fill=\"#4060A5FA\"" : "") + " Data=\"" + path + "\"/>";
}

struct Stop {
    const aero::XamlDomElement* el = nullptr;
    const aero::XamlDomAttribute* offset = nullptr;
    double t = 0;
    aero::Color color{};
};

struct Gradient {
    Mapping map;
    const aero::XamlDomElement* brushEl = nullptr;
    const aero::XamlDomAttribute* startAttr = nullptr;
    const aero::XamlDomAttribute* endAttr = nullptr;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::vector<Stop> stops;
};

inline bool IsHexColor(std::string_view s) {
    return (s.size() == 4 || s.size() == 5 || s.size() == 7 || s.size() == 9) && s.front() == '#' &&
        s.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string_view::npos;
}

// Supports Border/Panel.Background (Border inset by BorderThickness)
// and Rectangle/Ellipse/Path/Polygon.Fill inline LinearGradientBrush with verified coordinate mapping.
inline bool IsGradientBoxTag(std::string_view tag) {
    return tag == "Border" || tag == "Grid" || tag == "Canvas" || tag == "StackPanel" ||
           tag == "DockPanel" || tag == "WrapPanel" || tag == "UniformGrid";
}

inline bool IsGradientShapeTag(std::string_view tag) {
    return tag == "Rectangle" || tag == "Ellipse" || tag == "Path" || tag == "Polygon";
}

inline std::optional<Gradient> InspectGradient(const XamlDesignerController& designer, const aero::AeroAppHost& host,
    aero::VisualNodeId board, std::string_view docIdentity, std::int32_t elem) {
    const auto& dom = designer.Dom();
    const auto* e = dom.GetElement(elem);
    if (!e || designer.SelectedElementId() != elem || designer.SelectedElementIds().size() != 1) return std::nullopt;
    const bool isBox = IsGradientBoxTag(e->localName);
    const bool isShape = IsGradientShapeTag(e->localName);
    if (!isBox && !isShape) return std::nullopt;
    const std::string_view attrProp = isBox ? "Background" : "Fill";
    const std::string propTag = e->localName + "." + std::string(attrProp);
    if (dom.FindAttribute(elem, attrProp)) return std::nullopt;
    auto map = MapVisual(designer, host, board, docIdentity, elem);
    if (!map) return std::nullopt;

    std::int32_t gradId = 0;
    float visualOpacity = 1.0f;
    if (isBox) {
        const auto& box = map->visual->box;
        gradId = box.bgGradId;
        visualOpacity = box.bgOpacity;
        if (e->localName == "Border") {
            map->local.x += box.borderThickness.left;
            map->local.y += box.borderThickness.top;
            map->local.width -= (box.borderThickness.left + box.borderThickness.right);
            map->local.height -= (box.borderThickness.top + box.borderThickness.bottom);
        }
        if (map->local.width < 1.0f || map->local.height < 1.0f) return std::nullopt;
    } else {
        if (map->visual->kind != aero::VisualKind::Vector) return std::nullopt;
        const auto& vec = map->visual->Vector();
        gradId = vec.fillGradId;
        visualOpacity = vec.fillOpacity;
    }
    if (gradId < 1) return std::nullopt;
    const aero::XamlDomElement* prop = nullptr;
    for (auto id : e->children) {
        const auto* ch = dom.GetElement(id);
        if (!ch || ch->localName != propTag) continue;
        if (prop || !StandardTag(dom, *ch)) return std::nullopt;
        prop = ch;
    }
    if (!prop || prop->children.size() != 1) return std::nullopt;
    const auto* brush = dom.GetElement(prop->children.front());
    if (!brush || brush->localName != "LinearGradientBrush" || !StandardTag(dom, *brush)) return std::nullopt;
    for (const auto& a : brush->attributes) {
        const auto& key = a.rawName;
        if (key != "StartPoint" && key != "EndPoint" && key != "MappingMode" && key != "SpreadMethod" &&
            key != "Opacity" && key != "xmlns") return std::nullopt;
    }
    const double opacity = LiteralNumber(dom.GetAttributeValue(brush->id, "Opacity").value_or("1")).value_or(-1);
    if (opacity < 0 || opacity > 1 || !std::isfinite(visualOpacity) ||
        std::abs(visualOpacity - opacity) > 0.00001 ||
        dom.GetAttributeValue(brush->id, "MappingMode").value_or("RelativeToBoundingBox") != "RelativeToBoundingBox" ||
        dom.GetAttributeValue(brush->id, "SpreadMethod").value_or("Pad") != "Pad") return std::nullopt;

    const auto store = host.ResourceStore();
    const auto* actual = store ? store->GradientBrushes().Find(static_cast<std::uint32_t>(gradId)) : nullptr;
    if (!actual || actual->kind != aero::GradientBrushKind::Linear ||
        actual->mappingMode != aero::BrushMappingMode::RelativeToBoundingBox ||
        actual->spreadMethod != aero::GradientSpreadMethod::Pad || actual->isMutableClone ||
        actual->opacity != 1.0f) return std::nullopt;
    const auto matchesPoint = [&](std::string_view name, const aero::Point& actualPoint) {
        if (!std::isfinite(actualPoint.x) || !std::isfinite(actualPoint.y) || actualPoint.x < 0 || actualPoint.x > 1 ||
            actualPoint.y < 0 || actualPoint.y > 1) return false;
        const auto authored = dom.GetAttributeValue(brush->id, name);
        if (!authored) return true;
        auto xy = Pair(*authored);
        return xy && std::abs((*xy)[0] - actualPoint.x) < 0.00001 && std::abs((*xy)[1] - actualPoint.y) < 0.00001;
    };
    if (!matchesPoint("StartPoint", actual->startPoint) || !matchesPoint("EndPoint", actual->endPoint)) return std::nullopt;

    const auto* container = brush;
    if (brush->children.size() == 1) {
        const auto* first = dom.GetElement(brush->children.front());
        if (first && first->localName == "LinearGradientBrush.GradientStops" && StandardTag(dom, *first)) container = first;
    }
    if (container->children.size() < 2 || container->children.size() > 24 ||
        actual->stops.size() != container->children.size()) return std::nullopt;
    Gradient out;
    out.map = std::move(*map);
    out.brushEl = brush;
    out.startAttr = dom.FindAttribute(brush->id, "StartPoint");
    out.endAttr = dom.FindAttribute(brush->id, "EndPoint");
    for (auto id : container->children) {
        const auto* stop = dom.GetElement(id);
        const auto* offset = dom.FindAttribute(id, "Offset");
        const auto* col = dom.FindAttribute(id, "Color");
        if (!stop || !stop->isSelfClosing || stop->localName != "GradientStop" || !StandardTag(dom, *stop) ||
            !offset || !col || offset->value != offset->rawValueLiteral || col->value != col->rawValueLiteral ||
            !IsHexColor(col->value)) return std::nullopt;
        for (const auto& a : stop->attributes) {
            if (a.rawName != "Offset" && a.rawName != "Color" && a.rawName != "x:Name") return std::nullopt;
        }
        const auto t = LiteralNumber(offset->value);
        if (!t || *t < 0 || *t > 1 || (!out.stops.empty() && *t - out.stops.back().t < 0.0001)) return std::nullopt;
        const auto color = aero::ParseColorLiteral(col->value);
        const auto& rendered = actual->stops[out.stops.size()];
        if (std::abs(rendered.offset - *t) > 0.00001 ||
            std::abs(rendered.color.r - color.r) > 0.005 || std::abs(rendered.color.g - color.g) > 0.005 ||
            std::abs(rendered.color.b - color.b) > 0.005 ||
            std::abs(rendered.color.a - color.a) > 0.005) return std::nullopt;
        out.stops.push_back({stop, offset, *t, color});
    }
    const auto& r = out.map.local;
    out.x0 = r.x + r.width * actual->startPoint.x;
    out.y0 = r.y + r.height * actual->startPoint.y;
    out.x1 = r.x + r.width * actual->endPoint.x;
    out.y1 = r.y + r.height * actual->endPoint.y;
    if (std::hypot(out.x1 - out.x0, out.y1 - out.y0) < 8.0) return std::nullopt;
    out.map.token += ":grad:" + std::to_string(gradId) + ":" + std::to_string(actual->contentRevision);
    return out;
}

inline std::optional<aero::XamlTextPatch> StopPatch(const Gradient& g, std::string_view action, std::int64_t index,
    double x, double y) {
    if (action == "move_start" || action == "move_end") {
        if (!std::isfinite(x) || !std::isfinite(y) || !g.brushEl) return std::nullopt;
        const auto& r = g.map.local;
        if (r.width < 1.0f || r.height < 1.0f) return std::nullopt;
        const double nx = std::clamp((x - r.x) / r.width, 0.0, 1.0);
        const double ny = std::clamp((y - r.y) / r.height, 0.0, 1.0);
        const double px = r.x + r.width * nx;
        const double py = r.y + r.height * ny;
        const double ox = (action == "move_start") ? g.x1 : g.x0;
        const double oy = (action == "move_start") ? g.y1 : g.y0;
        if (std::hypot(px - ox, py - oy) < 8.0) return std::nullopt;
        const std::string val = NumberText(nx) + "," + NumberText(ny);
        const auto* attr = (action == "move_start") ? g.startAttr : g.endAttr;
        if (attr) {
            if (attr->rawValueLiteral == val) return std::nullopt;
            return aero::XamlTextPatch{attr->valueInnerSpan.startOffset, attr->valueInnerSpan.Length(), val};
        }
        const std::string_view attrName = (action == "move_start") ? "StartPoint" : "EndPoint";
        const std::size_t insertPos = g.brushEl->openTagSpan.endOffset - (g.brushEl->isSelfClosing ? 2u : 1u);
        return aero::XamlTextPatch{insertPos, 0u, " " + std::string(attrName) + "=\"" + val + "\""};
    }
    const auto inRange = index >= 0 && index < static_cast<std::int64_t>(g.stops.size());
    if (action == "remove") {
        if (!inRange || g.stops.size() <= 2 || g.stops[static_cast<std::size_t>(index)].el->attributes.size() != 2) return std::nullopt;
        const auto span = g.stops[static_cast<std::size_t>(index)].el->fullSpan;
        return aero::XamlTextPatch{span.startOffset, span.Length(), ""};
    }
    if (!std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
    const double dx = g.x1 - g.x0, dy = g.y1 - g.y0;
    const double len = dx * dx + dy * dy;
    double t = std::clamp(((x - g.x0) * dx + (y - g.y0) * dy) / len, 0.0, 1.0);
    constexpr double gap = 0.001;
    if (action == "move") {
        if (!inRange) return std::nullopt;
        const auto i = static_cast<std::size_t>(index);
        const double min = i == 0 ? 0.0 : g.stops[i - 1].t + gap;
        const double max = i + 1 == g.stops.size() ? 1.0 : g.stops[i + 1].t - gap;
        if (max < min) return std::nullopt;
        t = std::clamp(t, min, max);
        if (std::abs(t - g.stops[i].t) < 0.0000005) return std::nullopt;
        const auto span = g.stops[i].offset->valueInnerSpan;
        return aero::XamlTextPatch{span.startOffset, span.Length(), NumberText(t)};
    }
    if (action != "add" || g.stops.size() >= 24 ||
        std::hypot(x - (g.x0 + dx * t), y - (g.y0 + dy * t)) > 12.0 ||
        std::any_of(g.stops.begin(), g.stops.end(), [&](const Stop& s) { return std::abs(s.t - t) < gap; })) return std::nullopt;

    const auto next = std::upper_bound(g.stops.begin(), g.stops.end(), t, [](double at, const Stop& stop) { return at < stop.t; });
    auto color = (next == g.stops.end() ? g.stops.back() : *next).color;
    if (next != g.stops.begin() && next != g.stops.end()) {
        const auto& before = *(next - 1);
        const float f = static_cast<float>((t - before.t) / (next->t - before.t));
        const auto& a = before.color;
        const auto& b = next->color;
        color = aero::Color{a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f, a.a + (b.a - a.a) * f};
    }
    const auto byte = [](float v) { return static_cast<unsigned int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    char hex[10]{};
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X%02X", byte(color.a), byte(color.r), byte(color.g), byte(color.b));
    const auto& anchor = next == g.stops.end() ? g.stops.back() : *next;
    const auto pos = next == g.stops.end() ? anchor.el->fullSpan.endOffset : anchor.el->fullSpan.startOffset;
    return aero::XamlTextPatch{pos, 0u, "<GradientStop Offset=\"" + NumberText(t) + "\" Color=\"" + hex + "\"/>"};
}

struct GradientCreateTarget {
    Mapping map;
    std::string propName;
    std::string startHex;
};

// Allows dragging or 1-click applying with Gradient (D) on a solid-filled or unfilled
// Border / Panel / Rectangle / Ellipse / Path / Polygon to create an inline LinearGradientBrush.
inline std::optional<GradientCreateTarget> InspectGradientCreateTarget(
    const XamlDesignerController& designer, const aero::AeroAppHost& host,
    aero::VisualNodeId board, std::string_view docIdentity, std::int32_t elem) {
    const auto& dom = designer.Dom();
    const auto* e = dom.GetElement(elem);
    if (!e || designer.SelectedElementId() != elem || designer.SelectedElementIds().size() != 1) return std::nullopt;
    const bool isBox = IsGradientBoxTag(e->localName);
    const bool isShape = IsGradientShapeTag(e->localName);
    if (!isBox && !isShape) return std::nullopt;
    const std::string propName = isBox ? "Background" : "Fill";
    const std::string propTag = e->localName + "." + propName;
    for (auto cid : e->children) {
        if (const auto* ch = dom.GetElement(cid); ch && ch->localName == propTag) return std::nullopt;
    }
    std::string startHex = "#FF3B82F6";
    if (const auto attr = dom.GetAttributeValue(elem, propName)) {
        const auto pos = attr->find_first_not_of(" \r\n\t");
        if (pos != std::string_view::npos && (*attr)[pos] == '{') return std::nullopt;
        if (IsHexColor(*attr)) {
            const auto parsed = aero::ParseColorLiteral(*attr);
            if (parsed.a >= 0.05f) startHex = std::string(*attr);
        } else {
            const auto parsed = aero::ParseColorLiteral(*attr);
            if (parsed.a >= 0.05f) {
                const auto byte = [](float v) { return static_cast<unsigned int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
                char hex[10]{};
                std::snprintf(hex, sizeof(hex), "#%02X%02X%02X%02X", byte(parsed.a), byte(parsed.r), byte(parsed.g), byte(parsed.b));
                startHex = hex;
            }
        }
    }
    auto map = MapVisual(designer, host, board, docIdentity, elem);
    if (!map) return std::nullopt;
    if (e->localName == "Border") {
        const auto& box = map->visual->box;
        map->local.x += box.borderThickness.left;
        map->local.y += box.borderThickness.top;
        map->local.width -= (box.borderThickness.left + box.borderThickness.right);
        map->local.height -= (box.borderThickness.top + box.borderThickness.bottom);
        if (map->local.width < 4.0f || map->local.height < 4.0f) return std::nullopt;
    }
    map->token += ":gradcreate:" + propName;
    return GradientCreateTarget{std::move(*map), propName, std::move(startHex)};
}

inline std::optional<std::string> CreateLinearGradientMarkup(
    const aero::XamlDomDocument& dom, const GradientCreateTarget& target,
    double x0, double y0, double x1, double y1) {
    if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1)) return std::nullopt;
    if (std::hypot(x1 - x0, y1 - y0) < 8.0) return std::nullopt;
    const auto* el = dom.GetElement(target.map.elemId);
    if (!el) return std::nullopt;
    const auto& r = target.map.local;
    if (r.width < 4.0f || r.height < 4.0f) return std::nullopt;
    const double sx0 = std::clamp((x0 - r.x) / r.width, 0.0, 1.0);
    const double sy0 = std::clamp((y0 - r.y) / r.height, 0.0, 1.0);
    const double sx1 = std::clamp((x1 - r.x) / r.width, 0.0, 1.0);
    const double sy1 = std::clamp((y1 - r.y) / r.height, 0.0, 1.0);
    if (std::hypot((sx1 - sx0) * r.width, (sy1 - sy0) * r.height) < 8.0) return std::nullopt;
    const auto base = aero::ParseColorLiteral(target.startHex);
    const auto byte = [](float v) { return static_cast<unsigned int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    char endHex[10]{};
    const float lum = 0.299f * base.r + 0.587f * base.g + 0.114f * base.b;
    const float scale = lum > 0.45f ? 0.55f : 1.45f;
    std::snprintf(endHex, sizeof(endHex), "#%02X%02X%02X%02X",
        byte(base.a > 0.05f ? base.a : 1.0f),
        byte(std::clamp(base.r * scale + (lum <= 0.45f ? 0.12f : 0.0f), 0.0f, 1.0f)),
        byte(std::clamp(base.g * scale + (lum <= 0.45f ? 0.12f : 0.0f), 0.0f, 1.0f)),
        byte(std::clamp(base.b * scale + (lum <= 0.45f ? 0.18f : 0.0f), 0.0f, 1.0f)));
    aero::XamlDomDocument working = dom;
    if (working.FindAttribute(target.map.elemId, target.propName)) {
        const auto rm = working.BuildRemoveAttributePatch(target.map.elemId, target.propName);
        if (!rm || !aero::XamlDomDocument::Parse(aero::XamlDomDocument::ApplyPatches(working.SourceText(), {*rm}), working))
            return std::nullopt;
    }
    const std::string propTag = el->localName + "." + target.propName;
    const std::string nl = working.SourceText().find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const std::size_t baseIndent = working.GetElement(target.map.elemId)->leadingLineIndentSpaces;
    const std::string i1 = nl + std::string(baseIndent + 8u, ' ');
    const std::string i2 = nl + std::string(baseIndent + 12u, ' ');
    const std::string i0 = nl + std::string(baseIndent + 4u, ' ');
    const std::string snippet =
        "<" + propTag + ">" + i1 +
        "<LinearGradientBrush StartPoint=\"" + NumberText(sx0) + "," + NumberText(sy0) +
        "\" EndPoint=\"" + NumberText(sx1) + "," + NumberText(sy1) + "\">" + i2 +
        "<GradientStop Offset=\"0\" Color=\"" + target.startHex + "\"/>" + i2 +
        "<GradientStop Offset=\"1\" Color=\"" + std::string(endHex) + "\"/>" + i1 +
        "</LinearGradientBrush>" + i0 + "</" + propTag + ">";
    if (!working.InsertChildInPlace(target.map.elemId, snippet)) return std::nullopt;
    return working.SourceText();
}

} // namespace aero_studio::xaml_drawing
