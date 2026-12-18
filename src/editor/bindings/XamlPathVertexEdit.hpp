#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero/asset/MtsdfPathBaker.hpp"
#include "aero_studio/editors/XamlDesignerController.hpp"

#include <charconv>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace aero_studio::path_vertex {

struct Number {
    std::size_t offset = 0;
    std::size_t length = 0;
    double value = 0.0;
};

struct Vertex {
    char op = 'L';
    std::size_t opOffset = 0;
    Number x, y;
};

struct ControlHandle {
    Number x, y;
    int anchorIdx = 0;
};

inline std::string FormatFixed(double value) {
    if (std::fabs(value) < 1e-5) value = 0.0;
    char tmp[64]{};
    const auto r = std::to_chars(tmp, tmp + sizeof(tmp), value, std::chars_format::fixed, 4);
    if (r.ec != std::errc{}) return {};
    auto* end = r.ptr;
    while (end > tmp && end[-1] == '0') --end;
    if (end > tmp && end[-1] == '.') --end;
    if (end == tmp) return "0";
    return std::string(tmp, end);
}

inline bool IsSpace(char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

inline void SkipSpace(std::string_view s, std::size_t& at) noexcept {
    while (at < s.size() && IsSpace(s[at])) ++at;
}

inline bool ReadNumber(std::string_view s, std::size_t& at, bool needsSeparator, Number& out) {
    const auto prev = at;
    SkipSpace(s, at);
    if (needsSeparator) {
        if (at < s.size() && s[at] == ',') { ++at; SkipSpace(s, at); }
        else if (at == prev) return false;
    }
    if (at == s.size()) return false;
    const char* first = s.data() + at;
    const char* last = s.data() + s.size();
    if (first != last && *first == '+') {
        ++first;
        if (first == last || *first == '-' || *first == '+') return false;
    }
    double v = 0.0;
    const auto r = std::from_chars(first, last, v, std::chars_format::general);
    if (r.ec != std::errc{} || r.ptr == first || !std::isfinite(v) || std::fabs(v) > 100000.0)
        return false;
    out = {at, static_cast<std::size_t>(r.ptr - (s.data() + at)), v};
    at += out.length;
    return true;
}

// Only explicit absolute commands with unambiguous numeric separators.
// Curves are not flattened or reserialized; endpoints AND Bézier control handles are exposed.
inline std::optional<std::vector<Vertex>> EndPoints(std::string_view s, std::vector<ControlHandle>* outHandles = nullptr) {
    std::vector<Vertex> out;
    if (outHandles) outHandles->clear();
    std::size_t at = 0;
    bool figure = false;
    bool drawn = false;
    double curX = 0.0, curY = 0.0;
    double startX = 0.0, startY = 0.0;
    while (true) {
        SkipSpace(s, at);
        if (at == s.size()) break;
        const std::size_t opPos = at;
        const char op = s[at++];
        if (op == 'Z' || op == 'z') {
            if (!figure) return std::nullopt;
            figure = false;
            curX = startX;
            curY = startY;
            continue;
        }
        if (out.size() >= 128 || (op != 'M' && !figure)) return std::nullopt;
        if (op == 'H' || op == 'V') {
            Number n{};
            if (!ReadNumber(s, at, false, n)) return std::nullopt;
            if (op == 'H') {
                curX = n.value;
                out.push_back({'H', opPos, n, Number{0, 0, curY}});
            } else {
                curY = n.value;
                out.push_back({'V', opPos, Number{0, 0, curX}, n});
            }
            drawn = true;
            continue;
        }
        const int nargs = op == 'M' || op == 'L' ? 2 : op == 'Q' ? 4 : op == 'C' ? 6 : 0;
        if (nargs == 0) return std::nullopt;
        Number args[6];
        for (int i = 0; i < nargs; ++i)
            if (!ReadNumber(s, at, i != 0, args[i])) return std::nullopt;
        const int prevAnchor = static_cast<int>(out.size()) - 1;
        const int curAnchor = static_cast<int>(out.size());
        if (outHandles && op == 'C' && prevAnchor >= 0) {
            outHandles->push_back(ControlHandle{args[0], args[1], prevAnchor});
            outHandles->push_back(ControlHandle{args[2], args[3], curAnchor});
        } else if (outHandles && op == 'Q') {
            outHandles->push_back(ControlHandle{args[0], args[1], curAnchor});
        }
        curX = args[nargs - 2].value;
        curY = args[nargs - 1].value;
        if (op == 'M') {
            startX = curX;
            startY = curY;
        }
        out.push_back({op, opPos, args[nargs - 2], args[nargs - 1]});
        figure = true;
        drawn = drawn || op != 'M';
    }
    if (!drawn || out.size() < 2 || s.size() > 32768) return std::nullopt;
    return out;
}

inline bool FitsNativeRect(std::string_view s, float width, float height) {
    const auto r = aero::MeasureSvgPathBounds(s);
    // AeroGUI2's None path renderer takes a different fallback for a flat raw
    // bounds axis, so do not claim identity mapping in that case.
    return std::isfinite(r.x) && std::isfinite(r.y) &&
        r.width > 0.01f && r.height > 0.01f && r.x >= 0.0f && r.y >= 0.0f &&
        r.x + r.width <= width && r.y + r.height <= height;
}

struct Edit {
    const aero::XamlDomAttribute* attr = nullptr;
    std::vector<Vertex> points;
    std::vector<ControlHandle> handles;
    std::string token;
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
};

inline std::optional<Edit> Inspect(
    const XamlDesignerController& designer, aero::AeroAppHost& host, aero::VisualNodeId board,
    std::string_view docKey, std::int32_t selected) {
    const auto& dom = designer.Dom();
    const auto* el = dom.GetElement(selected);
    const auto* bounds = designer.FindElementBounds(selected);
    if (docKey.empty() || designer.SelectedElementId() != selected || designer.SelectedElementIds().size() != 1 ||
        designer.IsolatedScopeElementId() >= 0 || !el || !bounds || el->localName != "Path" ||
        !el->children.empty() || !designer.IsElementEffectivelyVisible(selected)) return std::nullopt;
    const auto* parent = dom.GetElement(el->parentId);
    if (!parent || (parent->localName != "Canvas" && parent->localName != "Grid")) return std::nullopt;
    for (auto p = el; p; p = dom.GetElement(p->parentId))
        if (designer.IsElementLocked(p->id)) return std::nullopt;
    auto hasFixedPositiveSize = [&](const char* prop) {
        const auto raw = dom.GetAttributeValue(selected, prop);
        if (!raw) return false;
        std::size_t i = 0;
        Number n;
        if (!ReadNumber(*raw, i, false, n) || n.value <= 0.0) return false;
        SkipSpace(*raw, i);
        return i == raw->size();
    };
    if (!hasFixedPositiveSize("Width") || !hasFixedPositiveSize("Height")) return std::nullopt;
    const auto* attr = dom.FindAttribute(selected, "Data");
    if (!attr || attr->rawName != "Data" || attr->rawValueLiteral != attr->value ||
        attr->value.size() > 32768) return std::nullopt;
    const auto authoredStretch = dom.GetAttributeValue(selected, "Stretch");
    if (authoredStretch && *authoredStretch != "None") return std::nullopt;

    const auto& world = host.World();
    const auto* live = world.GetNode(bounds->visualNodeId);
    const auto* origin = world.GetNode(board);
    if (!live || !origin || !live->layout.hasValidArrange || !origin->layout.hasValidArrange ||
        live->kind != aero::VisualKind::Vector || live->layout.effectiveRtl || origin->layout.effectiveRtl ||
        live->layout.hasPerspective3D || origin->layout.hasPerspective3D ||
        live->layout.worldTransform != origin->layout.worldTransform) return std::nullopt;
    const auto& visual = live->Vector();
    const auto& rect = live->layout.layoutRect;
    if (visual.shapeKind != aero::VectorShapeKind::SvgPath || visual.stretch != aero::Stretch::None ||
        visual.pathOrParams != attr->value || visual.trimStart != 0.0f || visual.trimEnd != 1.0f ||
        !FitsNativeRect(attr->value, rect.width, rect.height)) return std::nullopt;
    // Require the matched visual to really be under this live artboard.
    auto id = live->parent;
    bool underBoard = false;
    for (int depth = 0; depth < 64; ++depth) {
        if (id == board) { underBoard = true; break; }
        const auto* ancestor = world.GetNode(id);
        if (!ancestor) break;
        id = ancestor->parent;
    }
    if (!underBoard) return std::nullopt;
    std::vector<ControlHandle> handles;
    auto points = EndPoints(attr->rawValueLiteral, &handles);
    if (!points) return std::nullopt;
    Edit info;
    info.attr = attr;
    info.points = std::move(*points);
    info.handles = std::move(handles);
    info.x = rect.x - origin->layout.layoutRect.x;
    info.y = rect.y - origin->layout.layoutRect.y;
    info.width = rect.width;
    info.height = rect.height;
    const auto& m = origin->layout.worldTransform;
    if (!std::isfinite(info.x) || !std::isfinite(info.y) || !std::isfinite(info.width) ||
        !std::isfinite(info.height) || !std::isfinite(m.tx) || !std::isfinite(m.ty) ||
        !std::isfinite(m.m00) || m.m00 <= 0.0f || m.m00 != m.m11 ||
        m.m01 != 0.0f || m.m10 != 0.0f) return std::nullopt;
    info.token = std::string(docKey) + "\n" +
        std::to_string(std::hash<std::string_view>{}(dom.SourceText())) + ":" +
        std::to_string(bounds->visualNodeId.index) + ":" + std::to_string(bounds->visualNodeId.generation);
    const auto append = [&](float f) {
        char tmp[48]{};
        const auto r = std::to_chars(tmp, tmp + sizeof(tmp), f);
        info.token.push_back(':');
        if (r.ec == std::errc{}) info.token.append(tmp, r.ptr);
    };
    append(info.x); append(info.y); append(info.width); append(info.height);
    append(m.m00); append(m.tx); append(m.ty); append(host.WindowHost().DpiScale());
    return info;
}

// Keep the precise binary32 pointer deltas across the command queue without
// the general editor's decimal rounding/position snap.
inline double PointerDelta(std::int64_t mantissa, std::int64_t exponent) {
    if (exponent < -150 || exponent > 0 || mantissa < -16777215 || mantissa > 16777215)
        return std::numeric_limits<double>::quiet_NaN();
    return std::ldexp(static_cast<double>(mantissa), static_cast<int>(exponent));
}

inline std::optional<std::string> Move(const Edit& e, std::size_t index, double dx, double dy) {
    if (index >= e.points.size() || !std::isfinite(dx) || !std::isfinite(dy)) return std::nullopt;
    const auto& pt = e.points[index];
    std::string data = e.attr->rawValueLiteral;
    auto replace = [&](const Number& n, double d) {
        if (d == 0.0) return true;
        const std::string formatted = FormatFixed(n.value + d);
        if (formatted.empty()) return false;
        data.replace(n.offset, n.length, formatted);
        return true;
    };
    if (pt.op == 'H') {
        if (std::fabs(dy) < 1e-6) {
            if (!replace(pt.x, dx)) return std::nullopt;
        } else {
            const std::string nx = FormatFixed(pt.x.value + dx);
            const std::string ny = FormatFixed(pt.y.value + dy);
            if (nx.empty() || ny.empty()) return std::nullopt;
            const std::size_t spanEnd = pt.x.offset + pt.x.length;
            if (spanEnd < pt.opOffset || spanEnd > data.size()) return std::nullopt;
            data.replace(pt.opOffset, spanEnd - pt.opOffset, "L " + nx + "," + ny);
        }
    } else if (pt.op == 'V') {
        if (std::fabs(dx) < 1e-6) {
            if (!replace(pt.y, dy)) return std::nullopt;
        } else {
            const std::string nx = FormatFixed(pt.x.value + dx);
            const std::string ny = FormatFixed(pt.y.value + dy);
            if (nx.empty() || ny.empty()) return std::nullopt;
            const std::size_t spanEnd = pt.y.offset + pt.y.length;
            if (spanEnd < pt.opOffset || spanEnd > data.size()) return std::nullopt;
            data.replace(pt.opOffset, spanEnd - pt.opOffset, "L " + nx + "," + ny);
        }
    } else {
        // X precedes Y in the literal; replacing Y first keeps the X span valid.
        if (!replace(pt.y, dy) || !replace(pt.x, dx)) return std::nullopt;
    }
    if (!FitsNativeRect(data, e.width, e.height)) return std::nullopt;
    return data;
}

inline std::optional<std::string> MoveControlHandle(const Edit& e, std::size_t handleIndex, double dx, double dy) {
    if (handleIndex >= e.handles.size() || !std::isfinite(dx) || !std::isfinite(dy)) return std::nullopt;
    const auto& h = e.handles[handleIndex];
    std::string data = e.attr->rawValueLiteral;
    auto replace = [&](const Number& n, double d) {
        if (d == 0.0) return true;
        const std::string formatted = FormatFixed(n.value + d);
        if (formatted.empty()) return false;
        data.replace(n.offset, n.length, formatted);
        return true;
    };
    if (!replace(h.y, dy) || !replace(h.x, dx)) return std::nullopt;
    if (!FitsNativeRect(data, e.width, e.height) || !EndPoints(data)) return std::nullopt;
    return data;
}

struct FigureSeg {
    char op = 'L'; // 'M', 'L', 'Q', 'C'
    double x = 0.0, y = 0.0;
    double c1x = 0.0, c1y = 0.0;
    double c2x = 0.0, c2y = 0.0;
};

inline bool ParseSingleFigure(std::string_view s, std::vector<FigureSeg>& segs, bool& closed) {
    segs.clear();
    closed = false;
    std::size_t at = 0;
    bool figure = false;
    double curX = 0.0, curY = 0.0;
    while (true) {
        SkipSpace(s, at);
        if (at == s.size()) break;
        const char op = s[at++];
        if (op == 'Z' || op == 'z') {
            if (!figure || closed) return false;
            closed = true;
            continue;
        }
        if (closed) return false; // Multi-subpath figures stay source-only for structural ops.
        if (op == 'M') {
            if (figure) return false;
            Number nx{}, ny{};
            if (!ReadNumber(s, at, false, nx) || !ReadNumber(s, at, true, ny)) return false;
            curX = nx.value; curY = ny.value;
            segs.push_back({'M', curX, curY, curX, curY, curX, curY});
            figure = true;
        } else if (op == 'L' && figure) {
            Number nx{}, ny{};
            if (!ReadNumber(s, at, false, nx) || !ReadNumber(s, at, true, ny)) return false;
            curX = nx.value; curY = ny.value;
            segs.push_back({'L', curX, curY, curX, curY, curX, curY});
        } else if (op == 'H' && figure) {
            Number nx{};
            if (!ReadNumber(s, at, false, nx)) return false;
            curX = nx.value;
            segs.push_back({'L', curX, curY, curX, curY, curX, curY});
        } else if (op == 'V' && figure) {
            Number ny{};
            if (!ReadNumber(s, at, false, ny)) return false;
            curY = ny.value;
            segs.push_back({'L', curX, curY, curX, curY, curX, curY});
        } else if (op == 'Q' && figure) {
            Number a[4]{};
            for (int i = 0; i < 4; ++i) if (!ReadNumber(s, at, i != 0, a[i])) return false;
            curX = a[2].value; curY = a[3].value;
            segs.push_back({'Q', curX, curY, a[0].value, a[1].value, curX, curY});
        } else if (op == 'C' && figure) {
            Number a[6]{};
            for (int i = 0; i < 6; ++i) if (!ReadNumber(s, at, i != 0, a[i])) return false;
            curX = a[4].value; curY = a[5].value;
            segs.push_back({'C', curX, curY, a[0].value, a[1].value, a[2].value, a[3].value});
        } else {
            return false;
        }
    }
    return segs.size() >= 2;
}

inline std::string SerializeFigure(const std::vector<FigureSeg>& segs, bool closed) {
    std::string out;
    for (std::size_t i = 0; i < segs.size(); ++i) {
        const auto& seg = segs[i];
        if (i > 0) out += ' ';
        if (seg.op == 'M' || seg.op == 'L') {
            out.push_back(seg.op);
            out += ' ';
            out += FormatFixed(seg.x) + "," + FormatFixed(seg.y);
        } else if (seg.op == 'Q') {
            out += "Q " + FormatFixed(seg.c1x) + "," + FormatFixed(seg.c1y) + " " +
                FormatFixed(seg.x) + "," + FormatFixed(seg.y);
        } else if (seg.op == 'C') {
            out += "C " + FormatFixed(seg.c1x) + "," + FormatFixed(seg.c1y) + " " +
                FormatFixed(seg.c2x) + "," + FormatFixed(seg.c2y) + " " +
                FormatFixed(seg.x) + "," + FormatFixed(seg.y);
        }
    }
    if (closed) out += " Z";
    return out;
}

inline std::optional<std::string> InsertVertexOnSegment(const Edit& e, std::size_t segIndex, double t) {
    std::vector<FigureSeg> segs;
    bool closed = false;
    if (!ParseSingleFigure(e.attr->rawValueLiteral, segs, closed) || segs.size() >= 127) return std::nullopt;
    const double u = std::clamp(t, 0.08, 0.92);
    const double om = 1.0 - u;
    if (segIndex == segs.size() && closed) {
        const auto& a = segs.back();
        const auto& b = segs.front();
        const double mx = a.x * om + b.x * u;
        const double my = a.y * om + b.y * u;
        segs.push_back({'L', mx, my, mx, my, mx, my});
    } else if (segIndex >= 1 && segIndex < segs.size()) {
        const auto prev = segs[segIndex - 1];
        const auto cur = segs[segIndex];
        if (cur.op == 'L') {
            const double mx = prev.x * om + cur.x * u;
            const double my = prev.y * om + cur.y * u;
            segs.insert(segs.begin() + static_cast<std::ptrdiff_t>(segIndex), FigureSeg{'L', mx, my, mx, my, mx, my});
        } else if (cur.op == 'Q') {
            const double q0x = prev.x * om + cur.c1x * u, q0y = prev.y * om + cur.c1y * u;
            const double q1x = cur.c1x * om + cur.x * u, q1y = cur.c1y * om + cur.y * u;
            const double mx = q0x * om + q1x * u, my = q0y * om + q1y * u;
            segs[segIndex] = FigureSeg{'Q', cur.x, cur.y, q1x, q1y, cur.x, cur.y};
            segs.insert(segs.begin() + static_cast<std::ptrdiff_t>(segIndex), FigureSeg{'Q', mx, my, q0x, q0y, mx, my});
        } else if (cur.op == 'C') {
            const double p01x = prev.x * om + cur.c1x * u, p01y = prev.y * om + cur.c1y * u;
            const double p12x = cur.c1x * om + cur.c2x * u, p12y = cur.c1y * om + cur.c2y * u;
            const double p23x = cur.c2x * om + cur.x * u, p23y = cur.c2y * om + cur.y * u;
            const double p012x = p01x * om + p12x * u, p012y = p01y * om + p12y * u;
            const double p123x = p12x * om + p23x * u, p123y = p12y * om + p23y * u;
            const double mx = p012x * om + p123x * u, my = p012y * om + p123y * u;
            segs[segIndex] = FigureSeg{'C', cur.x, cur.y, p123x, p123y, p23x, p23y};
            segs.insert(segs.begin() + static_cast<std::ptrdiff_t>(segIndex), FigureSeg{'C', mx, my, p01x, p01y, p012x, p012y});
        } else {
            return std::nullopt;
        }
    } else {
        return std::nullopt;
    }
    const std::string data = SerializeFigure(segs, closed);
    if (!FitsNativeRect(data, e.width, e.height) || !EndPoints(data)) return std::nullopt;
    return data;
}

inline std::optional<std::string> DeleteVertex(const Edit& e, std::size_t vertexIndex) {
    std::vector<FigureSeg> segs;
    bool closed = false;
    if (!ParseSingleFigure(e.attr->rawValueLiteral, segs, closed) || segs.size() <= 2 || vertexIndex >= segs.size())
        return std::nullopt;
    segs.erase(segs.begin() + static_cast<std::ptrdiff_t>(vertexIndex));
    segs[0].op = 'M';
    if (closed && segs.size() < 3) {
        bool anyCurve = false;
        for (const auto& s : segs) if (s.op == 'C' || s.op == 'Q') anyCurve = true;
        if (!anyCurve) closed = false;
    }
    const std::string data = SerializeFigure(segs, closed);
    if (!FitsNativeRect(data, e.width, e.height) || !EndPoints(data)) return std::nullopt;
    return data;
}

inline std::optional<std::string> ToggleSmoothVertex(const Edit& e, std::size_t vertexIndex) {
    std::vector<FigureSeg> segs;
    bool closed = false;
    if (!ParseSingleFigure(e.attr->rawValueLiteral, segs, closed) || vertexIndex >= segs.size()) return std::nullopt;
    const std::size_t target = (vertexIndex == 0 && segs.size() > 1) ? 1u : vertexIndex;
    auto& seg = segs[target];
    if (seg.op == 'C' || seg.op == 'Q') {
        seg.op = 'L';
    } else {
        const auto& prev = segs[target - 1];
        const auto& next = (target + 1 < segs.size()) ? segs[target + 1] : (closed ? segs[0] : seg);
        const auto& prevPrev = (target >= 2) ? segs[target - 2] : (closed ? segs.back() : prev);
        auto clampX = [&](double v) { return std::clamp(v, 0.5, static_cast<double>(e.width) - 0.5); };
        auto clampY = [&](double v) { return std::clamp(v, 0.5, static_cast<double>(e.height) - 0.5); };
        double c1x = prev.x + (seg.x - prevPrev.x) * 0.22;
        double c1y = prev.y + (seg.y - prevPrev.y) * 0.22;
        double c2x = seg.x - (next.x - prev.x) * 0.22;
        double c2y = seg.y - (next.y - prev.y) * 0.22;
        if (std::hypot(c1x - prev.x, c1y - prev.y) < 2.0 && std::hypot(c2x - seg.x, c2y - seg.y) < 2.0) {
            const double dx = seg.x - prev.x, dy = seg.y - prev.y;
            c1x = prev.x + dx * 0.33 - dy * 0.2;
            c1y = prev.y + dy * 0.33 + dx * 0.2;
            c2x = prev.x + dx * 0.67 - dy * 0.2;
            c2y = prev.y + dy * 0.67 + dx * 0.2;
        }
        seg.op = 'C';
        seg.c1x = clampX(c1x); seg.c1y = clampY(c1y);
        seg.c2x = clampX(c2x); seg.c2y = clampY(c2y);
    }
    const std::string data = SerializeFigure(segs, closed);
    if (!FitsNativeRect(data, e.width, e.height) || !EndPoints(data)) return std::nullopt;
    return data;
}

inline std::optional<std::string> ToggleClosePath(const Edit& e) {
    std::vector<FigureSeg> segs;
    bool closed = false;
    if (!ParseSingleFigure(e.attr->rawValueLiteral, segs, closed)) return std::nullopt;
    if (!closed && segs.size() < 3) {
        bool anyCurve = false;
        for (const auto& s : segs) if (s.op == 'C' || s.op == 'Q') anyCurve = true;
        if (!anyCurve) return std::nullopt;
    }
    const std::string data = SerializeFigure(segs, !closed);
    if (!FitsNativeRect(data, e.width, e.height) || !EndPoints(data)) return std::nullopt;
    return data;
}

} // namespace aero_studio::path_vertex
