#include "aero_studio/motion/MotionVectorExport.hpp"
#include "aero/visual/UnifiedMotionRuntime.hpp"
#include "aero/render/ImageDecoders.hpp"
#include "aero/render/UIResourceStore.hpp"
#include "aero/motion/MotionTextLayout.hpp"
#include "aero/visual/MotionVectorHitTest.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <utility>

namespace aero::motion {
namespace {

std::string Num(double x) {
    if (!std::isfinite(x) || x == 0.0) return "0";
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(12) << x;
    return stream.str();
}

std::string Json(std::string_view text) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 32) {
            out += "\\u00";
            out += hex[c >> 4u];
            out += hex[c & 15u];
        } else {
            out += static_cast<char>(c);
        }
    }
    return out + '"';
}

std::string Xml(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else if (static_cast<unsigned char>(c) >= 32u) out += c;
    }
    return out;
}

template<class T>
ConstSpan<T> Slice(ConstSpan<T> values, Range32 r) { return values.subspan(r.offset, r.count); }

constexpr double Degrees = 180.0 / 3.14159265358979323846;
constexpr double Kappa = 0.5522847498307936;

struct Point { double x = 0.0; double y = 0.0; };
Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
std::string Pair(Point p) { return "[" + Num(p.x) + "," + Num(p.y) + "]"; }
std::string XY(Point p) { return Num(p.x) + " " + Num(p.y); }

struct Vertex { Point p, in, out; };
struct Path {
    bool closed = true;
    std::vector<Vertex> vertices;
    std::vector<std::vector<Vertex>> baked;

    std::string Svg(const std::vector<Vertex>& shape, bool forceCubic) const {
        std::string d = "M" + XY(shape.front().p);
        for (std::size_t i = 1; i < shape.size() + (closed ? 1u : 0u); ++i) {
            const auto& a = shape[i - 1];
            const auto& b = shape[i % shape.size()];
            if (!forceCubic && a.out.x == 0.0 && a.out.y == 0.0 && b.in.x == 0.0 && b.in.y == 0.0)
                d += "L" + XY(b.p);
            else
                d += "C" + XY(a.p + a.out) + " " + XY(b.p + b.in) + " " + XY(b.p);
        }
        if (closed) d += "Z";
        return d;
    }

    std::string Svg() const { return Svg(vertices, false); }

    std::string LottieBezier(const std::vector<Vertex>& shape) const {
        std::string p, in, out;
        for (const auto& v : shape) {
            if (!p.empty()) { p += ','; in += ','; out += ','; }
            p += Pair(v.p);
            in += Pair(v.in);
            out += Pair(v.out);
        }
        return "{\"c\":" + std::string(closed ? "true" : "false") +
            ",\"v\":[" + p + "],\"i\":[" + in + "],\"o\":[" + out + "]}";
    }

    std::string LottieBezier() const { return LottieBezier(vertices); }
    std::string Lottie(const std::vector<double>& times, double fps) const {
        if (baked.size() < 2u)
            return "{\"ty\":\"sh\",\"ks\":{\"a\":0,\"k\":" + LottieBezier() + "}}";
        std::string out = "{\"ty\":\"sh\",\"ks\":{\"a\":1,\"k\":[";
        for (std::size_t i = 0; i < baked.size(); ++i) {
            if (i) out += ',';
            out += "{\"t\":" + Num(times[i]*fps) + ",\"s\":[" + LottieBezier(baked[i]) + "]";
            if (i + 1 < baked.size())
                out += ",\"e\":[" + LottieBezier(baked[i+1]) + "],\"i\":{\"x\":1,\"y\":1},\"o\":{\"x\":0,\"y\":0}";
            out += '}';
        }
        return out + "]}}";
    }

};

struct Key {
    double t, v;
    MotionInterpKind interp = MotionInterpKind::Hold;
    double x1 = 0.0, y1 = 0.0, x2 = 1.0, y2 = 1.0;
};

constexpr std::array<MotionPropTarget, 6> Properties{
    MotionPropTarget::X, MotionPropTarget::Y, MotionPropTarget::RotationRad,
    MotionPropTarget::ScaleX, MotionPropTarget::ScaleY, MotionPropTarget::Opacity};

using Tracks = std::array<std::vector<Key>, Properties.size()>;

struct Exporter {
    const MotionDocumentView& doc;
    const MotionArtboardDef& ab;
    const MotionVectorExportOptions& options;
    MotionVectorExportResult result;
    ConstSpan<MotionNodeDef> nodes;
    MotionTextOwnerIndex textOwners;
    std::vector<Tracks> tracks;
    double fps = 60.0;
    double duration = 1.0 / 60.0;
    double speed = 1.0;
    bool loop = false;
    bool alternate = false;
    bool lottie = false;
    std::string css;
    std::string prefix = "amob";
    std::string assets, layers;
    std::vector<const MotionArtboardDef*> ancestry;
    std::string svgDefs;
    std::size_t gradientId = 0;
    std::size_t maskId = 0, textPathId = 0;
    std::vector<bool> maskUnsupported;
    std::vector<const MotionTrackDef*> stopColorTracks;
    std::size_t animationId = 0;
    std::size_t rasterPixels = 0, rasterLayerId = 0;
    std::size_t bitmapId = 0, bitmapDataBytes = 0, meshTriangleFrames = 0;
    std::uint32_t selectedClip = kMotionInvalidIndex;
    bool skinAttempted = false;
    std::size_t skinBakedVertices = 0;
    std::vector<double> skinTimes;
    std::vector<std::vector<MotionMat2D>> skinMatrices;

    Exporter(const MotionDocumentView& d, const MotionArtboardDef& board, bool asLottie, const MotionVectorExportOptions& opts)
        : doc(d), ab(board), options(opts), nodes(Slice(d.nodes, board.nodesRange)), textOwners(d.texts),
          tracks(nodes.size()), lottie(asLottie), ancestry{&board}, maskUnsupported(nodes.size()), stopColorTracks(nodes.size()) {}

    void Warn(std::string warning) {
        if (std::find(result.warnings.begin(), result.warnings.end(), warning) == result.warnings.end())
            result.warnings.push_back(std::move(warning));
    }

    std::size_t Local(std::uint32_t index) const {
        if (index >= ab.nodesRange.offset && index - ab.nodesRange.offset < nodes.size())
            return index - ab.nodesRange.offset;
        if (doc.artboards.size() == 1u && index < nodes.size()) return index;
        return nodes.size();
    }

    bool Load(std::uint32_t localClip, bool staticOnly = false) {
        if (!std::isfinite(ab.width) || !std::isfinite(ab.height) || ab.width <= 0 || ab.height <= 0) {
            result.error = "Artboard has invalid dimensions.";
            return false;
        }
        if (ab.stateMachinesRange.count || !doc.listeners.empty() || !doc.bindings.empty() ||
            !doc.viewModels.empty())
            Warn("State machines, listeners and bindings are not represented; only the selected timeline is exported.");
        if (!doc.constraints.empty() || !doc.physics.empty() || !doc.slots.empty() || !doc.colliders.empty())
            Warn("Constraints are sampled only for baked skin geometry; physics, slot attachment and collider data are not exported.");
        if (!doc.spriteFrames.empty())
            Warn("Sprite frame assets are not exported.");
        if (doc.skippedOptionalSections) Warn("Unknown optional AMOB sections were not exported.");

        if (staticOnly) return true;
        const auto clips = Slice(doc.clips, ab.clipsRange);
        if (localClip == kMotionInvalidIndex) {
            if (clips.empty()) return true;
            localClip = 0;
            if (ab.defaultClipIdx >= ab.clipsRange.offset &&
                ab.defaultClipIdx - ab.clipsRange.offset < clips.size())
                localClip = ab.defaultClipIdx - ab.clipsRange.offset;
        }
        if (localClip >= clips.size()) {
            result.error = "Selected clip is outside the artboard.";
            return false;
        }
        selectedClip = localClip;
        const auto& clip = clips[localClip];
        if (std::isfinite(clip.fps) && clip.fps > 0) fps = clip.fps;
        else Warn("Invalid clip FPS; using 60.");
        if (std::isfinite(clip.durationSec) && clip.durationSec > 0) duration = clip.durationSec;
        else Warn("Invalid clip duration; using one frame.");
        if (std::isfinite(clip.speed) && clip.speed > 0) speed = clip.speed;
        else Warn("Non-positive or invalid clip speed is not represented.");
        if (!std::isfinite(clip.durationSec) || clip.durationSec <= 0) duration = 1.0 / fps;
        if (clip.workStartSec != 0 || std::abs(clip.workEndSec - duration) > 1e-5)
            Warn("The work area is not exported; output contains the full clip.");
        if (clip.eventsRange.count) Warn("Timeline events are not exported.");
        loop = clip.loopMode != MotionLoopMode::OneShot;
        alternate = clip.loopMode == MotionLoopMode::PingPong || clip.autoReverse != 0;
        if (lottie && (loop || alternate || speed != 1.0))
            Warn("Lottie loop, reverse and speed are player settings; the file retains native frame timing.");
        for (const auto& t : Slice(doc.tracks, clip.tracksRange)) {
            const auto p = std::find(Properties.begin(), Properties.end(), t.propTarget);
            const auto n = Local(t.targetNodeIdx);
            if (n < nodes.size() && t.keyFramesRange.count != 0u && (t.propTarget == MotionPropTarget::Width ||
                t.propTarget == MotionPropTarget::Height || t.propTarget == MotionPropTarget::CornerRadius ||
                t.propTarget == MotionPropTarget::VertexX || t.propTarget == MotionPropTarget::VertexY ||
                t.propTarget == MotionPropTarget::SkewX || t.propTarget == MotionPropTarget::SkewY ||
                t.propTarget == MotionPropTarget::Hidden)) maskUnsupported[n] = true;
            if (t.propTarget == MotionPropTarget::StopColor && n < nodes.size() &&
                nodes[n].sourceObjectId == n && n != 0u && t.valueKind == MotionTrackValueKind::ColorRgba &&
                t.targetPathOverride.byteLen == 0u) {
                stopColorTracks[n] = &t;
                continue;
            }
            if (p == Properties.end() || n >= nodes.size() || t.valueKind != MotionTrackValueKind::Float ||
                t.targetPathOverride.byteLen != 0u) {
                Warn("Unsupported tracks omitted (only local X/Y, rotation, scale and opacity float tracks are supported; animated paints export their base appearance).");
                continue;
            }
            if (t.flags & 1u) Warn("Fill-stop tracks use a held final value.");
            std::vector<Key> keys;
            bool valid = true;
            for (const auto& k : Slice(doc.keyFrames, t.keyFramesRange)) {
                if (!std::isfinite(k.timeSec) || !std::isfinite(k.scalarValue) ||
                    k.timeSec < 0.0 || k.timeSec > duration || (!keys.empty() && k.timeSec <= keys.back().t)) {
                    Warn("Tracks with out-of-range, non-finite or non-increasing keys were omitted.");
                    valid = false;
                    break;
                }
                Key key{k.timeSec, k.scalarValue, k.interpKind};
                if (k.interpKind == MotionInterpKind::CubicBezier &&
                    std::isfinite(k.p0) && std::isfinite(k.p1) && std::isfinite(k.p2) && std::isfinite(k.p3)) {
                    key.x1 = std::clamp<double>(k.p0, 0, 1);
                    key.y1 = k.p1;
                    key.x2 = std::clamp<double>(k.p2, 0, 1);
                    key.y2 = k.p3;
                } else if (k.interpKind != MotionInterpKind::Hold && k.interpKind != MotionInterpKind::Linear) {
                    key.interp = MotionInterpKind::Linear;
                    Warn("Unsupported easing (such as WPF or Spring) is approximated by linear interpolation.");
                }
                keys.push_back(key);
            }
            if (!valid || keys.empty()) continue;
            if (keys.size() > 1) {
                if (keys.front().t > 0) keys.insert(keys.begin(), Key{0, keys.front().v});
                if (keys.back().t < duration) {
                    keys.back().interp = MotionInterpKind::Hold;
                    keys.push_back(Key{duration, keys.back().v});
                }
            }
            auto& dest = tracks[n][static_cast<std::size_t>(p - Properties.begin())];
            if (!dest.empty()) Warn("Duplicate property tracks use the last supported track.");
            dest = std::move(keys);
        }
        return true;
    }

    Path Geometry(const MotionPathDef& path) {
        Path g;

        if (path.kind == MotionPathKind::Points) {
            g.closed = path.closed != 0;
            for (const auto& v : Slice(doc.pathVertices, path.verticesRange)) {
                if (v.vertexFlags & 7u) g.vertices.push_back({{v.x, v.y}, {v.inX, v.inY}, {v.outX, v.outY}});
                else {
                    if (v.inX > 0.1f) Warn("Rounded straight vertices are exported as unrounded vertices.");
                    g.vertices.push_back({{v.x, v.y}, {}, {}});
                }
            }
            return g;
        }
        const double w = path.width, h = path.height;
        if (!(w > 0 && h > 0 && std::isfinite(w) && std::isfinite(h))) return g;
        const double x = -path.originX * w, y = -path.originY * h;
        if (path.kind == MotionPathKind::Ellipse) {
            const double rx = w / 2, ry = h / 2, cx = x + rx, cy = y + ry;
            g.vertices = {{{cx, y}, {-rx*Kappa, 0}, {rx*Kappa, 0}},
                {{x+w, cy}, {0, -ry*Kappa}, {0, ry*Kappa}},
                {{cx, y+h}, {rx*Kappa, 0}, {-rx*Kappa, 0}},
                {{x, cy}, {0, ry*Kappa}, {0, -ry*Kappa}}};
        } else if (path.kind == MotionPathKind::Rectangle) {
            const double limit = std::min(w, h)/2;
            auto radius = [limit](double r) { return std::isfinite(r) ? std::clamp(r, 0.0, limit) : 0.0; };
            const double a = radius(path.radiusTL), b = radius(path.radiusTR);
            const double c = radius(path.radiusBR);
            const double d = radius(path.radiusBL);
            g.vertices = {{{x+a,y},{-a*Kappa,0},{}}, {{x+w-b,y},{},{b*Kappa,0}},
                {{x+w,y+b},{0,-b*Kappa},{}}, {{x+w,y+h-c},{},{0,c*Kappa}},
                {{x+w-c,y+h},{c*Kappa,0},{}}, {{x+d,y+h},{},{-d*Kappa,0}},
                {{x,y+h-d},{0,d*Kappa},{}}, {{x,y+a},{},{0,-a*Kappa}}};
        } else {
            Warn("Polygon and star primitives are not exported.");
        }
        return g;
    }

    static std::array<double, 6> Defaults(const MotionNodeDef& n) {
        return {n.x, n.y, n.rotationRad, n.scaleX, n.scaleY, n.opacity};
    }

    std::string SvgChannel(std::size_t p, const std::vector<Key>& keys, double initial, std::string body) {
        if (!keys.empty()) initial = keys.front().v;
        const char* name = p == 5 ? "opacity:" : "transform:";
        auto value = [p](double v) -> std::string {
            switch (p) {
            case 0: return "translateX(" + Num(v) + "px)";
            case 1: return "translateY(" + Num(v) + "px)";
            case 2: return "rotate(" + Num(v * Degrees) + "deg)";
            case 3: return "scaleX(" + Num(v) + ")";
            case 4: return "scaleY(" + Num(v) + ")";
            default: return Num(v);
            }
        };
        const double identity = p < 3 ? 0.0 : 1.0;
        if (keys.size() < 2 && initial == identity) return body;
        std::string style = std::string("transform-origin:0 0;") + name + value(initial);
        if (keys.size() > 1) {
            const auto id = prefix + "-anim-" + std::to_string(++animationId);
            css += "@keyframes " + id + "{";
            for (const auto& k : keys) {
                css += Num(k.t * 100.0 / duration) + "%{" + name + value(k.v) + ";animation-timing-function:";
                if (k.interp == MotionInterpKind::Hold) css += "steps(1,end)";
                else if (k.interp == MotionInterpKind::CubicBezier)
                    css += "cubic-bezier(" + Num(k.x1) + "," + Num(k.y1) + "," + Num(k.x2) + "," + Num(k.y2) + ")";
                else css += "linear";
                css += ";}";
            }
            css += "}\n";
            style += ";animation:" + id + " " + Num(duration / speed) + "s linear " +
                (loop ? "infinite" : alternate ? "2" : "1") +
                (alternate ? " alternate" : "") + " both";
        }
        return "<g style=\"" + style + "\">" + body + "</g>";
    }

    template<class Value>
    std::string LottieProperty(const std::vector<Key>& keys, double initial, Value value, bool scalar) {
        if (keys.size() <= 1)
            return "{\"a\":0,\"k\":" + value(keys.empty() ? initial : keys.front().v) + "}";
        auto arrayValue = [&](double v) {
            return scalar ? "[" + value(v) + "]" : value(v);
        };
        std::string out = "{\"a\":1,\"k\":[";
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (i) out += ',';
            const auto& k = keys[i];
            out += "{\"t\":" + Num(k.t * fps) + ",\"s\":" + arrayValue(k.v);
            if (i + 1 < keys.size()) {
                if (k.interp == MotionInterpKind::Hold) out += ",\"h\":1";
                else out += ",\"e\":" + arrayValue(keys[i+1].v) +
                    ",\"o\":{\"x\":" + Num(k.x1) + ",\"y\":" + Num(k.y1) +
                    "},\"i\":{\"x\":" + Num(k.x2) + ",\"y\":" + Num(k.y2) + "}";
            }
            out += "}";
        }
        return out + "]}";
    }

    std::string LottieChannel(std::size_t p, const std::vector<Key>& keys, double initial, std::string body) {
        if (!keys.empty()) initial = keys.front().v;
        if (keys.size() <= 1 && initial == (p < 3 ? 0.0 : 1.0)) return body;
        const std::string pointZero = "{\"a\":0,\"k\":[0,0]}";
        std::string position = pointZero, scale = "{\"a\":0,\"k\":[100,100]}";
        std::string rotation = "{\"a\":0,\"k\":0}", opacity = "{\"a\":0,\"k\":100}";
        switch (p) {
        case 0: position = LottieProperty(keys, initial, [](double v) { return Pair({v, 0}); }, false); break;
        case 1: position = LottieProperty(keys, initial, [](double v) { return Pair({0, v}); }, false); break;
        case 2: rotation = LottieProperty(keys, initial, [](double v) { return Num(v * Degrees); }, true); break;
        case 3: scale = LottieProperty(keys, initial, [](double v) { return Pair({v * 100, 100}); }, false); break;
        case 4: scale = LottieProperty(keys, initial, [](double v) { return Pair({100, v * 100}); }, false); break;
        default: opacity = LottieProperty(keys, initial, [](double v) { return Num(v * 100); }, true); break;
        }
        return "{\"ty\":\"gr\",\"it\":[" + body + ",{\"ty\":\"tr\",\"a\":" + pointZero +
            ",\"p\":" + position + ",\"s\":" + scale + ",\"r\":" + rotation + ",\"o\":" + opacity +
            ",\"sk\":{\"a\":0,\"k\":0},\"sa\":{\"a\":0,\"k\":0}}]}";
    }

    static int Channel(std::uint32_t argb, unsigned shift) { return static_cast<int>((argb >> shift) & 255u); }


    static std::string SvgRgb(std::uint32_t rgb) {
        return "rgb(" + std::to_string(Channel(rgb,16)) + "," +
            std::to_string(Channel(rgb,8)) + "," + std::to_string(Channel(rgb,0)) + ")";
    }


    const MotionTrackDef* StopColorTrack(const MotionPaintStopDef& stop) const {
        if (stop.sourceObjectId == 0u || stop.sourceObjectId >= stopColorTracks.size()) return nullptr;
        return stopColorTracks[stop.sourceObjectId];
    }

    std::vector<Key> ColorKeyIndices(const MotionTrackDef& track, std::vector<std::uint32_t>& colors) {
        std::vector<Key> keys;
        for (const auto& source : Slice(doc.keyFrames, track.keyFramesRange)) {
            if (!std::isfinite(source.timeSec) || source.timeSec < 0 || source.timeSec > duration ||
                (!keys.empty() && source.timeSec <= keys.back().t)) {
                Warn("A gradient stop color track with invalid key times was omitted.");
                return {};
            }
            Key key{source.timeSec, static_cast<double>(colors.size()), source.interpKind};
            if (source.interpKind == MotionInterpKind::CubicBezier &&
                std::isfinite(source.p0) && std::isfinite(source.p1) &&
                std::isfinite(source.p2) && std::isfinite(source.p3)) {
                key.x1 = std::clamp<double>(source.p0, 0.0, 1.0);
                key.y1 = source.p1;
                key.x2 = std::clamp<double>(source.p2, 0.0, 1.0);
                key.y2 = source.p3;
            } else if (source.interpKind != MotionInterpKind::Linear && source.interpKind != MotionInterpKind::Hold) {
                key.interp = MotionInterpKind::Linear;
                Warn("Unsupported gradient easing is approximated by linear interpolation.");
            }
            colors.push_back(source.rgbaOrU32);
            keys.push_back(key);
        }
        if (keys.size() > 1u) {
            if (keys.front().t > 0) keys.insert(keys.begin(), Key{0,0});
            if (keys.back().t < duration) {
                keys.back().interp = MotionInterpKind::Hold;
                keys.push_back(Key{duration,keys.back().v});
            }
        }
        return keys;
    }

    std::string Gradient(const MotionPaintDef& paint) {
        const bool radial = paint.style == MotionPaintStyle::RadialGradient;
        const Point start{paint.gradX0, paint.gradY0}, end{paint.gradX1, paint.gradY1};
        const double radius = std::hypot(end.x - start.x, end.y - start.y);
        std::vector<MotionPaintStopDef> stops;
        for (auto stop : Slice(doc.paintStops, paint.stopsRange)) {
            if (!std::isfinite(stop.position)) {
                Warn("Non-finite gradient stops were omitted.");
                continue;
            }
            stop.position = std::clamp(stop.position, 0.0f, 1.0f);
            stops.push_back(stop);
        }
        if (stops.empty() || !std::isfinite(radius) || radius <= 1e-6) {
            Warn("Gradients without valid stops or with a degenerate axis were omitted.");
            return {};
        }
        std::stable_sort(stops.begin(), stops.end(), [](const auto& a, const auto& b) {
            return a.position < b.position;
        });
        if (stops.size() == 1) {
            stops.front().position = 0.0f;
            auto last = stops.front();
            last.position = 1.0f;
            stops.push_back(last);
        }
        if (lottie) {
            std::size_t animated = stops.size();
            for (std::size_t i = 0; i < stops.size(); ++i) {
                if (const auto* track = StopColorTrack(stops[i])) {
                    if (animated < stops.size()) {
                        Warn("Lottie gradients with independently animated stops preserve base colors only.");
                        animated = stops.size();
                        break;
                    }
                    if (track->keyFramesRange.count) animated = i;
                }
            }
            std::vector<std::uint32_t> colors;
            std::vector<Key> keys;
            if (animated < stops.size())
                keys = ColorKeyIndices(*StopColorTrack(stops[animated]), colors);
            bool hasAlpha = std::any_of(stops.begin(), stops.end(), [](const auto& stop) { return Channel(stop.argb,24) < 255; });
            hasAlpha = hasAlpha || std::any_of(colors.begin(), colors.end(), [](auto color) { return Channel(color,24) < 255; });
            auto vector = [&](double keyIndex) {
                std::string rgb, alpha;
                for (std::size_t i = 0; i < stops.size(); ++i) {
                    const auto& stop = stops[i];
                    const auto argb = i == animated && !keys.empty() ? colors[static_cast<std::size_t>(keyIndex)] : stop.argb;
                    if (!rgb.empty()) { rgb += ','; alpha += ','; }
                    const auto offset = Num(stop.position);
                    rgb += offset + "," + Num(Channel(argb,16)/255.0) + "," +
                        Num(Channel(argb,8)/255.0) + "," + Num(Channel(argb,0)/255.0);
                    alpha += offset + "," + Num(Channel(argb,24)/255.0);
                }
                return "[" + rgb + (hasAlpha ? "," + alpha : "") + "]";
            };
            return ",\"t\":" + std::string(radial ? "2" : "1") +
                ",\"s\":{\"a\":0,\"k\":" + Pair(start) + "},\"e\":{\"a\":0,\"k\":" + Pair(end) +
                "},\"h\":{\"a\":0,\"k\":0},\"a\":{\"a\":0,\"k\":0},\"g\":{\"p\":" +
                std::to_string(stops.size()) + ",\"k\":" + LottieProperty(keys, 0, vector, false) + "}";
        }
        const auto id = prefix + "-grad-" + std::to_string(++gradientId);
        const std::string tag = radial ? "radialGradient" : "linearGradient";
        svgDefs += "<" + tag + " id=\"" + id + "\" gradientUnits=\"userSpaceOnUse\"";
        if (radial)
            svgDefs += " cx=\"" + Num(start.x) + "\" cy=\"" + Num(start.y) + "\" r=\"" + Num(radius) + "\"";
        else
            svgDefs += " x1=\"" + Num(start.x) + "\" y1=\"" + Num(start.y) + "\" x2=\"" +
                Num(end.x) + "\" y2=\"" + Num(end.y) + "\"";
        svgDefs += ">";
        for (const auto& stop : stops) {
            const auto* track = StopColorTrack(stop);
            std::vector<std::uint32_t> colors;
            const auto keys = track ? ColorKeyIndices(*track, colors) : std::vector<Key>{};
            const auto initial = keys.empty() ? stop.argb : colors.front();
            svgDefs += "<stop offset=\"" + Num(stop.position) + "\" stop-color=\"" + SvgRgb(initial) +
                "\" stop-opacity=\"" + Num(Channel(initial,24)/255.0) + "\"";
            if (keys.size() > 1u) {
                const auto anim = prefix + "-stop-" + std::to_string(++animationId);
                css += "@keyframes " + anim + "{";
                for (const auto& k : keys) {
                    const auto color = colors[static_cast<std::size_t>(k.v)];
                    css += Num(k.t * 100.0 / duration) + "%{stop-color:" + SvgRgb(color) +
                        ";stop-opacity:" + Num(Channel(color,24)/255.0) + ";animation-timing-function:";
                    if (k.interp == MotionInterpKind::Hold) css += "steps(1,end)";
                    else if (k.interp == MotionInterpKind::CubicBezier)
                        css += "cubic-bezier(" + Num(k.x1) + "," + Num(k.y1) + "," + Num(k.x2) + "," + Num(k.y2) + ")";
                    else css += "linear";
                    css += ";}";
                }
                css += "}\n";
                svgDefs += " style=\"animation:" + anim + " " + Num(duration / speed) + "s linear " +
                    (loop ? "infinite" : alternate ? "2" : "1") + (alternate ? " alternate" : "") + " both\"";
            }
            svgDefs += "/>";
        }
        svgDefs += "</" + tag + ">\n";
        return "url(#" + id + ")";
    }


    static Point Apply(const MotionMat2D& m, Point p) {
        return {m.m00*p.x + m.m01*p.y + m.tx, m.m10*p.x + m.m11*p.y + m.ty};
    }

    bool EnsureSkinSamples() {
        if (!skinTimes.empty()) return true;
        if (skinAttempted) return false;
        skinAttempted = true;
        if (!doc.Valid()) return false;
        const double count = selectedClip == kMotionInvalidIndex ? 1 : std::ceil(duration*fps)+1;
        if (count > 1201 || count * static_cast<double>(nodes.size()) > 1500000) {
            Warn("Skin bake exceeds the 1200-frame or matrix budget; using rest geometry.");
            return false;
        }
        if (selectedClip != kMotionInvalidIndex) {
            const auto& clip = doc.clips[ab.clipsRange.offset + selectedClip];
            if (clip.workStartSec != 0.0f || std::abs(clip.workEndSec-duration) > 1e-5) {
                Warn("Skin bake requires the full clip work area; using rest geometry.");
                return false;
            }
        }
        const auto artboardIdx = static_cast<std::uint32_t>(&ab - doc.artboards.data());
        std::vector<MotionEvaluatedNodePose> poses;
        for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i) {
            const double t = i+1 == static_cast<std::size_t>(count) && count > 1 ? duration : static_cast<double>(i)/fps;
            skinTimes.push_back(t);
            skinMatrices.emplace_back();
            UnifiedMotionRuntime::EvaluateNestedArtboardPose(doc, artboardIdx,
                selectedClip == kMotionInvalidIndex ? std::uint8_t{0} : std::uint8_t{3}, selectedClip,
                static_cast<float>(t / duration), 1.0f, true, poses, skinMatrices.back());
            if (skinMatrices.back().size() != nodes.size()) {
                skinTimes.clear();
                skinMatrices.clear();
                return false;
            }
        }
        return true;
    }

    bool BakeSkin(Path& path, const MotionPathDef& raw, std::size_t owner, std::size_t shape) {
        if (raw.kind != MotionPathKind::Points || raw.skinBonesRange.count < 2u) return false;
        const auto bones = Slice(doc.skinBones, raw.skinBonesRange);
        const auto vertices = Slice(doc.pathVertices, raw.verticesRange);
        if (bones.size() != raw.skinBonesRange.count || vertices.size() != path.vertices.size()) return false;
        // Keep the shape transform in its normal paint space. Animated ancestor transforms
        // remain editable; the baked vertex tracks represent the additional weighted deformation.
        if (!EnsureSkinSamples() || skinTimes.size()*vertices.size() > 200000 ||
            skinBakedVertices + skinTimes.size()*vertices.size() > 750000) return false;
        for (const auto& vertex : vertices)
            if (!(vertex.vertexFlags & 8u) || (!(vertex.vertexFlags & 7u) && vertex.inX > 0.1f)) return false;
        for (std::size_t i=0; i<bones.size(); ++i)
            if (!(i == 0 && bones[i].boneNodeIdx == kMotionInvalidIndex) &&
                Local(bones[i].boneNodeIdx) >= nodes.size()) return false;

        std::vector<std::vector<Vertex>> samples;
        for (const auto& matrices : skinMatrices) {
            const auto& shapeWorld = matrices[shape];
            const double det = static_cast<double>(shapeWorld.m00)*shapeWorld.m11 -
                static_cast<double>(shapeWorld.m01)*shapeWorld.m10;
            if (!std::isfinite(det) || std::abs(det) < 1e-8) return false;
            auto shapeLocal = [&](Point p) -> Point {
                const double x=p.x-shapeWorld.tx, y=p.y-shapeWorld.ty;
                return {(shapeWorld.m11*x-shapeWorld.m01*y)/det, (shapeWorld.m00*y-shapeWorld.m10*x)/det};
            };
            auto deform = [&](Point p, std::uint32_t packedIndices, std::uint32_t packedWeights) {
                Point sum;
                double total = 0;
                for (unsigned shift = 0; shift < 32; shift += 8) {
                    const unsigned w = (packedWeights >> shift) & 255u;
                    const unsigned i = (packedIndices >> shift) & 255u;
                    if (!w || i >= bones.size()) continue;
                    const auto& bone = bones[i];
                    const auto q = i == 0 && bone.boneNodeIdx == kMotionInvalidIndex ? Apply(matrices[owner], p) :
                        Apply(matrices[Local(bone.boneNodeIdx)], Apply(bone.invBindMulSkinBind, p));
                    sum.x += q.x*w; sum.y += q.y*w;
                    total += w;
                }
                return shapeLocal(total > 0 ? Point{sum.x/total,sum.y/total} : Apply(matrices[owner], p));
            };
            samples.emplace_back();
            for (const auto& v : vertices) {
                const Point rest{v.x,v.y};
                const auto p = deform(rest, v.boneIndicesPacked, v.boneWeightsPacked);
                Point in, out;
                if (v.vertexFlags & 7u) {
                    const auto ip = deform(rest + Point{v.inX,v.inY},
                        v.inBoneWeightsPacked ? v.inBoneIndicesPacked : v.boneIndicesPacked,
                        v.inBoneWeightsPacked ? v.inBoneWeightsPacked : v.boneWeightsPacked);
                    const auto op = deform(rest + Point{v.outX,v.outY},
                        v.outBoneWeightsPacked ? v.outBoneIndicesPacked : v.boneIndicesPacked,
                        v.outBoneWeightsPacked ? v.outBoneWeightsPacked : v.boneWeightsPacked);
                    in = {ip.x-p.x,ip.y-p.y}; out = {op.x-p.x,op.y-p.y};
                }
                if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(in.x) ||
                    !std::isfinite(in.y) || !std::isfinite(out.x) || !std::isfinite(out.y)) return false;
                samples.back().push_back({p,in,out});
            }
        }
        path.vertices = samples.front();
        skinBakedVertices += skinTimes.size()*vertices.size();
        if (samples.size() > 1) path.baked = std::move(samples);
        return true;
    }

    std::string SvgPathAnimation(const std::vector<Path>& paths) {
        if (!std::any_of(paths.begin(), paths.end(), [](const Path& p) { return !p.baked.empty(); })) return {};
        std::string times, values;
        const std::size_t count = skinTimes.size();
        const double fullDuration = duration * (alternate ? 2.0 : 1.0);
        auto append = [&](std::size_t i, double t) {
            if (!times.empty()) { times += ';'; values += ';'; }
            times += Num(t/fullDuration);
            for (const auto& p : paths) values += p.Svg(p.baked.empty() ? p.vertices : p.baked[i], true);
        };
        for (std::size_t i = 0; i < count; ++i) append(i,skinTimes[i]);
        if (alternate)
            for (std::size_t i = count-1; i-- > 0;) append(i,2*duration-skinTimes[i]);
        return "<animate attributeName=\"d\" calcMode=\"linear\" dur=\"" + Num(fullDuration/speed) +
            "s\" repeatCount=\"" + (loop ? "indefinite" : "1") + "\" fill=\"freeze\" keyTimes=\"" +
            times + "\" values=\"" + values + "\"/>";
    }

    std::string Styled(const std::vector<Path>& paths, ConstSpan<MotionPaintDef> paints) {
        std::string body;
        for (const auto& paint : paints) {
            if (!paint.enabled || paint.style == MotionPaintStyle::None) continue;
            const bool gradient = paint.style == MotionPaintStyle::LinearGradient ||
                paint.style == MotionPaintStyle::RadialGradient;
            if (!gradient && paint.style != MotionPaintStyle::Solid) {
                Warn("Custom or unsupported shader paints were omitted.");
                continue;
            }
            if (paint.trimsRange.count || paint.featherPx != 0.0f || paint.blendMode != 0u)
                Warn("Trim, feather and non-normal blend are not exported.");
            if (paint.isStroke && !paint.transformAffectsStroke && lottie)
                Warn("Lottie strokes scale with transforms.");
            if (paint.isStroke && !(paint.strokeThickness > 0)) continue;
            const auto gradientData = gradient ? Gradient(paint) : std::string{};
            if (gradient && gradientData.empty()) continue;
            const auto rgb = paint.solidArgb;
            const double alpha = (gradient ? 1.0 : Channel(rgb, 24) / 255.0) *
                std::clamp<double>(paint.opacity, 0, 1);
            const auto cap = std::min<unsigned>(paint.strokeCap, 2u);
            const auto join = std::min<unsigned>(paint.strokeJoin, 2u);
            std::string group;
            if (lottie) {
                for (const auto& p : paths) { if (!group.empty()) group += ','; group += p.Lottie(skinTimes, fps); }
                const std::string color = "[" + Num(Channel(rgb,16)/255.0) + "," +
                    Num(Channel(rgb,8)/255.0) + "," + Num(Channel(rgb,0)/255.0) + ",1]";
                const auto type = paint.isStroke ? (gradient ? "gs" : "st") : (gradient ? "gf" : "fl");
                group += ",{\"ty\":\"" + std::string(type) + "\"";
                if (paint.isStroke) group += ",\"lc\":" + std::to_string(1u + cap) +
                    ",\"lj\":" + std::to_string(1u + join) + ",\"ml\":4,\"w\":{\"a\":0,\"k\":" +
                    Num(paint.strokeThickness) + "}";
                else group += ",\"r\":" + std::string(paint.evenOdd ? "2" : "1");
                group += gradient ? gradientData : ",\"c\":{\"a\":0,\"k\":" + color + "}";
                group += ",\"o\":{\"a\":0,\"k\":" + Num(alpha*100) + "}}";
                // AMOB stores back-to-front; Lottie draws earlier sibling groups over later groups.
                const auto item = "{\"ty\":\"gr\",\"it\":[" + group + "]}";
                body = body.empty() ? item : item + "," + body;
            } else {
                static constexpr const char* caps[]{"butt","round","square"};
                static constexpr const char* joins[]{"miter","round","bevel"};
                const auto color = gradient ? gradientData : SvgRgb(rgb);
                for (const auto& p : paths) { group += p.Svg(); }
                body += "<path d=\"" + group + "\"";
                if (paint.isStroke) {
                    body += " fill=\"none\" stroke=\"" + color + "\" stroke-opacity=\"" + Num(alpha) +
                        "\" stroke-width=\"" + Num(paint.strokeThickness) + "\" stroke-linecap=\"" + caps[cap] +
                        "\" stroke-linejoin=\"" + joins[join] + "\"";
                    if (!paint.transformAffectsStroke) body += " vector-effect=\"non-scaling-stroke\"";
                } else body += " fill=\"" + color + "\" fill-opacity=\"" + Num(alpha) +
                    "\" fill-rule=\"" + (paint.evenOdd ? "evenodd" : "nonzero") + "\"";
                const auto animation = SvgPathAnimation(paths);
                body += animation.empty() ? "/>" : ">" + animation + "</path>";
            }
        }
        return body;
    }



    std::string LottieTextOutlines(std::size_t n, MotionTextOwnerIndex::Range rows,
                                   const MotionTextPathDef* link) {
        // Export the same positions that MotionView uses. Never guess outlines for
        // fallback/synthesized glyphs or mix fonts in a single baked shape.
        if (std::distance(rows.begin(), rows.end()) != 1) return {};
        const auto& run = **rows.begin();
        const auto text = doc.ResolveString(run.text);
        if (text.empty() || text.size() > 2048 ||
            !std::isfinite(run.fontSize) || run.fontSize <= 0 || run.italic ||
            run.fontWeight != 400) return {};
        if (link && (text.size() > 512 ||
            !std::all_of(text.begin(), text.end(), [](unsigned char c){ return c >= 32 && c < 127; }))) return {};

        auto& fonts = options.fontAtlas ? *options.fontAtlas : UIResourceStore::Default().Fonts();
        const auto authoredFamily = doc.ResolveString(run.fontFamily);
        const auto family = authoredFamily.empty() ? fonts.DefaultFontFamily() : std::string(authoredFamily);
        if (family.empty() || family.find(',') != std::string::npos || !fonts.HasFontFamily(family)) return {};
        const auto* face = fonts.FindFontFace(family);
        if (!face || face->IsItalic() ||
            std::abs(static_cast<int>(face->WeightClass()) - 400) > 100 || !face->UnitsPerEm()) return {};

        const auto shaped = ShapeMotionText(fonts, doc, rows);
        const auto& layout = shaped.layout;
        if (layout.lines.empty() || !layout.usedTrueTypeMetrics || layout.glyphs.size() > 512u) return {};
        for (const auto& glyph : layout.glyphs) {
            if (!glyph.isWhitespace && (!glyph.glyphIndex || glyph.syntheticBold || glyph.syntheticItalic ||
                face->FindGlyphIndex(glyph.codePoint) != glyph.glyphIndex)) return {};
        }
        std::vector<MotionTextGlyphPose> poses;
        if (link) {
            if (layout.lines.size() != 1) return {};
            const auto source = Local(link->pathNodeIdx);
            if (source >= nodes.size() || maskUnsupported[source]) return {};
            const auto paths = Slice(doc.paths, nodes[source].pathsRange);
            if (link->pathIndex >= paths.size() || paths[link->pathIndex].skinBonesRange.count) return {};
            if (source != n) {
                for (auto node : {source, n}) {
                    for (std::size_t depth = 0; node < nodes.size() && depth < nodes.size();
                         node = Local(nodes[node].parentNodeIdx), ++depth)
                        if (std::any_of(tracks[node].begin(), tracks[node].begin() + 5,
                            [](const auto& keys){ return !keys.empty(); })) return {};
                }
            }
            if (!EnsureSkinSamples()) return {};
            const auto& world = skinMatrices.front();
            std::vector<std::array<float, 2>> guide;
            if (!SampleMotionTextPath(doc, static_cast<std::uint32_t>(&ab - doc.artboards.data()), {},
                    {world.data(), world.size()}, *link, guide)) return {};
            poses = PlaceMotionPathGlyphs(layout, guide, *link, run.anchor);
        } else {
            poses.reserve(layout.glyphs.size());
            for (std::size_t i = 0; i < layout.glyphs.size(); ++i)
                poses.push_back({i, shaped.x, shaped.y, 1.0f, 0.0f, 0.0f, 0.0f});
        }
        const auto scale=static_cast<double>(run.fontSize)/face->UnitsPerEm();
        MotionPaintDef paint;
        paint.style=MotionPaintStyle::Solid; paint.solidArgb=run.argb;
        std::string body;
        std::size_t emittedPoints=0;
        for(const auto& g:poses) {
            const auto& glyph=layout.glyphs[g.index];
            if(glyph.isWhitespace) continue;
            TtfGlyphOutline outline;
            if(!face->ExtractGlyphOutline(glyph.glyphIndex,outline)) return {};
            std::vector<Path> contours;
            Path contour;
            auto point=[&](double x,double y) -> Point {
                const double u=glyph.penX-g.pivot+x*scale,v=glyph.baselineY-g.basis-y*scale;
                return {g.x+g.c*u-g.s*v,g.y+g.s*u+g.c*v};
            };
            auto delta=[](Point a,Point b)->Point{return {a.x-b.x,a.y-b.y};};
            auto equal=[](Point a,Point b){return std::hypot(a.x-b.x,a.y-b.y)<1e-7;};
            for(const auto& s:outline.segments) {
                if(++emittedPoints>16000) return {};
                const auto a=point(s.p0x,s.p0y), b=point(s.p1x,s.p1y), c=point(s.p2x,s.p2y);
                if(contour.vertices.empty()) contour.vertices.push_back({a,{},{}});
                else if(!equal(contour.vertices.back().p,a)) return {};
                const auto out=delta(b,a), in=delta(b,c);
                contour.vertices.back().out=s.isQuadratic?Point{out.x*2/3,out.y*2/3}:Point{};
                const auto handle=s.isQuadratic?Point{in.x*2/3,in.y*2/3}:Point{};
                if(equal(c,contour.vertices.front().p)) {
                    contour.vertices.front().in=handle;
                    if(contour.vertices.size()>1) contours.push_back(std::move(contour));
                    contour=Path{};
                } else contour.vertices.push_back({c,handle,{}});
            }
            if(!contour.vertices.empty()) return {};
            if(contours.empty()) continue;
            auto glyphBody=Styled(contours,{&paint,1});
            if(!body.empty()) body+=',';
            body+=glyphBody;
        }
        return body;
    }

    std::string SvgTextPath(std::size_t n, std::string_view text) {
        for (const auto& link : doc.textPaths) {
            if (link.ownerNodeIdx != ab.nodesRange.offset + n) continue;
            const auto source = Local(link.pathNodeIdx);
            if (source >= nodes.size() || !std::isfinite(link.startOffset)) {
                Warn("Invalid text-on-path attachment was omitted."); return {};
            }
            const auto paths = Slice(doc.paths,nodes[source].pathsRange);
            if (link.pathIndex >= paths.size() || paths[link.pathIndex].skinBonesRange.count ||
                maskUnsupported[source]) {
                Warn("Skinned, animated or invalid text-on-path geometry is not exported."); return {};
            }
            auto path = Geometry(paths[link.pathIndex]);
            if (path.vertices.size() < 2u) {
                Warn("Unsupported text-on-path geometry is not exported."); return {};
            }
            if (source != n) {
                auto chain=[&](std::size_t i) {
                    std::vector<std::size_t> list;
                    for (;i<nodes.size() && list.size()<nodes.size();i=Local(nodes[i].parentNodeIdx))
                        list.push_back(i);
                    if (i<nodes.size()) list.clear();
                    return list;
                };
                auto a=chain(n), b=chain(source);
                if (a.empty() || b.empty()) { Warn("Cyclic text-on-path attachment was omitted."); return {}; }
                while (!a.empty() && !b.empty() && a.back()==b.back()) {a.pop_back();b.pop_back();}
                auto animated=[&](const std::vector<std::size_t>& branch) {
                    for (auto i : branch) for(std::size_t p=0;p<5;++p)
                        if (!tracks[i][p].empty()) return true;
                    return false;
                };
                if (animated(a) || animated(b)) {
                    Warn("Text-on-path with independently animated placement is not exported."); return {};
                }
                if (!EnsureSkinSamples()) {
                    Warn("Text-on-path coordinates could not be sampled."); return {};
                }
                const auto& dst=skinMatrices.front()[n];
                const auto& src=skinMatrices.front()[source];
                const double det=static_cast<double>(dst.m00)*dst.m11-static_cast<double>(dst.m01)*dst.m10;
                if (!std::isfinite(det) || std::abs(det)<1e-8) {
                    Warn("Text-on-path attachment has a singular transform."); return {};
                }
                auto inv=[&](Point p) -> Point {
                    p.x-=dst.tx;p.y-=dst.ty;
                    return {(dst.m11*p.x-dst.m01*p.y)/det,(dst.m00*p.y-dst.m10*p.x)/det};
                };
                for (auto& v:path.vertices) {
                    const auto pos=inv(Apply(src,v.p));
                    const auto in=inv(Apply(src,v.p+v.in)), out=inv(Apply(src,v.p+v.out));
                    v={pos,{in.x-pos.x,in.y-pos.y},{out.x-pos.x,out.y-pos.y}};
                }
            }
            if (link.side == 1u) {
                std::reverse(path.closed ? path.vertices.begin()+1 : path.vertices.begin(),path.vertices.end());
                for (auto& v:path.vertices) std::swap(v.in,v.out);
            }
            const auto id=prefix+"-text-path-"+std::to_string(++textPathId);
            svgDefs+="<path id=\""+id+"\" d=\""+path.Svg()+"\"/>\n";
            const auto offset=link.offsetIsPercent ? Num(link.startOffset*100.0)+"%" : Num(link.startOffset);
            return "<textPath href=\"#"+id+"\" startOffset=\""+offset+"\">"+Xml(text)+"</textPath>";
        }
        return Xml(text);
    }

    std::string Draw(std::size_t n) {
        std::vector<Path> paths;
        // Imported Rive files often store geometry on child path nodes, with paint on the
        // owning shape. Aggregate the static child geometry in the shape's coordinate space.
        struct Affine {
            double xx = 1, xy = 0, yx = 0, yy = 1;
            Point t;
            Point Vector(Point p) const { return {xx*p.x+xy*p.y, yx*p.x+yy*p.y}; }
            Affine Child(const std::array<double, 6>& v) const {
                const double c = std::cos(v[2]), s = std::sin(v[2]);
                const auto u = Vector({c*v[3], s*v[3]});
                const auto w = Vector({-s*v[4], c*v[4]});
                return {u.x, w.x, u.y, w.y, Vector({v[0], v[1]}) + t};
            }
        };
        std::vector<bool> visiting(nodes.size(), false);
        auto collect = [&](std::size_t i, const Affine& matrix, auto& self) -> void {
            if (visiting[i]) { Warn("A cyclic child path hierarchy was omitted."); return; }
            visiting[i] = true;
            for (const auto& p : Slice(doc.paths, nodes[i].pathsRange)) {
                auto path = Geometry(p);
                if (path.vertices.size() < 2u) continue;
                if (p.skinBonesRange.count > 1u) {
                    if (BakeSkin(path, p, i, n)) {
                        paths.push_back(std::move(path));
                        continue;
                    }
                    Warn("A skinned path could not be baked and uses rest geometry.");
                }
                for (auto& vertex : path.vertices) {
                    vertex.p = matrix.Vector(vertex.p) + matrix.t;
                    vertex.in = matrix.Vector(vertex.in);
                    vertex.out = matrix.Vector(vertex.out);
                }
                paths.push_back(std::move(path));
            }
            for (auto child : Slice(doc.u32Indices, nodes[i].childrenRange)) {
                const auto j = Local(child);
                if (j >= nodes.size() || nodes[j].hidden || nodes[j].kind == MotionNodeKind::Shape ||
                    nodes[j].kind == MotionNodeKind::ImageMesh || nodes[j].kind == MotionNodeKind::NestedArtboard) continue;
                auto defaults = Defaults(nodes[j]);
                for (std::size_t p = 0; p < Properties.size() - 1u; ++p) {
                    if (tracks[j][p].empty()) continue;
                    defaults[p] = tracks[j][p].front().v;
                    if (tracks[j][p].size() > 1u) Warn("Animated child paths use their first transform value; animate the owning shape for portable export.");
                }
                self(j, matrix.Child(defaults), self);
            }
            visiting[i] = false;
        };
        collect(n, Affine{}, collect);

        std::string body;
        const auto rows = textOwners.Find(static_cast<std::uint32_t>(ab.nodesRange.offset + n));
        if (lottie && rows.begin() != rows.end()) {
            const auto* link = FindMotionTextPath(doc, (**rows.begin()).ownerNodeIdx);
            auto outlines = LottieTextOutlines(n, rows, link);
            if (!outlines.empty()) {
                const std::string_view label = link ? "Outlined path text" : "Outlined text";
                body = "{\"ty\":\"gr\",\"nm\":\"" + std::string(label) + "\",\"it\":[" + outlines + "]}";
            } else {
                Warn(link ? "Text-on-path is not represented in Lottie when its font, shaping or geometry cannot be baked."
                          : "Semantic text is omitted from Lottie when its font, shaping or outlines cannot be baked.");
            }
        }
        if (!lottie) for (const auto* row : rows) {
            const auto& run = *row;
            const auto content = doc.ResolveString(run.text);
            if (content.empty()) continue;
            if (content.find_first_of("\r\n") != std::string_view::npos || !std::isfinite(run.fontSize) || run.fontSize <= 0) {
                Warn("Multiline or invalid semantic text is omitted from SVG.");
                continue;
            }
            const auto textContent = SvgTextPath(n, content);
            if (textContent.empty()) continue;
            const auto family = doc.ResolveString(run.fontFamily);
            const auto anchor = run.anchor == 1u ? "middle" : run.anchor == 2u ? "end" : "start";
            body += "<text xml:space=\"preserve\" x=\"0\" y=\"0\" font-size=\"" + Num(run.fontSize) +
                "\" text-anchor=\"" + anchor + "\" fill=\"" + SvgRgb(run.argb) + "\" fill-opacity=\"" +
                Num(Channel(run.argb,24)/255.0) + "\" font-weight=\"" + std::to_string(run.fontWeight) + "\"";
            if (!family.empty()) body += " font-family=\"" + Xml(family) + "\"";
            if (run.italic) body += " font-style=\"italic\"";
            if (run.origin != 0u) body += " dominant-baseline=\"text-before-edge\"";
            body += ">" + textContent + "</text>";
            Warn("SVG semantic text uses the viewer's installed fonts; fonts are not embedded.");
        }
        if (!paths.empty()) {
            auto painted = Styled(paths, Slice(doc.paints, nodes[n].paintsRange));
            if (!painted.empty() && !body.empty() && lottie) body += ',';
            body += painted;
        }

        if (body.empty()) return {};
        std::size_t visited = 0;
        for (auto i = n; i < nodes.size() && visited < nodes.size(); ++visited) {
            const auto& v = nodes[i];
            if (v.hidden) return {};

            if (v.blendMode || v.featherPx != 0.0f) Warn("Node blending and feather are not exported.");
            if (v.kind == MotionNodeKind::Bone) Warn("Bone chains export basic transforms only; bone-length offsets and rig evaluation may differ.");
            const auto defaults = Defaults(v);
            for (std::size_t p = Properties.size(); p-- > 0;) {
                body = lottie ? LottieChannel(p, tracks[i][p], defaults[p], std::move(body)) :
                    SvgChannel(p, tracks[i][p], defaults[p], std::move(body));
            }
            i = Local(v.parentNodeIdx);
            if (visited + 1 == nodes.size() && i < nodes.size()) {
                Warn("A cyclic node hierarchy was omitted.");
                return {};
            }
        }
        const double ox = ab.originX * ab.width, oy = ab.originY * ab.height;
        const std::vector<Key> noKeys;
        if (lottie) {
            body = LottieChannel(1, noKeys, oy, std::move(body));
            body = LottieChannel(0, noKeys, ox, std::move(body));
        } else if (ox != 0 || oy != 0) {
            body = "<g transform=\"translate(" + XY({ox, oy}) + ")\">" + body + "</g>";
        }
        return body;
    }


    struct MaskExport {
        std::string svgOpen;
        std::string svgClose;
        std::string lottie;
    };

    MaskExport ExportMasks(std::size_t shape) {
        MaskExport out;
        std::vector<std::size_t> seen;
        for (auto ancestor = shape; ancestor < nodes.size() && seen.size() < nodes.size();
             ancestor = Local(nodes[ancestor].parentNodeIdx)) {
            if (std::find(seen.begin(), seen.end(), ancestor) != seen.end()) break;
            seen.push_back(ancestor);
            for (const auto& ref : Slice(doc.clipRefs, nodes[ancestor].clipsRange)) {
                if (!ref.enabled) continue;
                const auto source = Local(ref.sourceNodeIdx);
                if (source >= nodes.size()) {
                    Warn("Invalid clipping path references were omitted.");
                    continue;
                }

                if (ref.maskMode != MotionMaskMode::Geometric) {
                    if (lottie) {
                        Warn("Painted alpha/luminance masks are not exported to Lottie; they are not replaced by hard clipping.");
                        continue;
                    }
                    bool staticSource = true;
                    std::size_t depth = 0;
                    for (auto i = source; i < nodes.size(); i = Local(nodes[i].parentNodeIdx)) {
                        if (++depth > nodes.size() || maskUnsupported[i] || nodes[i].clipsRange.count ||
                            std::any_of(tracks[i].begin(),tracks[i].end(),[](const auto& t) { return t.size() > 1u; })) {
                            staticSource = false;
                            break;
                        }
                    }
                    if (!staticSource || nodes[source].childrenRange.count) {
                        Warn("Animated, nested or multiply masked painted masks are not exported to SVG.");
                        continue;
                    }
                    auto body = Draw(source);
                    if (body.empty()) {
                        Warn("Painted mask source has no supported SVG appearance.");
                        continue;
                    }
                    const auto id = prefix + "-paint-mask-" + std::to_string(++maskId);
                    const char* mode = ref.maskMode == MotionMaskMode::Alpha ? "alpha" : "luminance";
                    svgDefs += "<mask id=\"" + id +
                        "\" maskUnits=\"userSpaceOnUse\" maskContentUnits=\"userSpaceOnUse\" x=\"0\" y=\"0\" width=\"" +
                        Num(ab.width) + "\" height=\"" + Num(ab.height) + "\" style=\"mask-type:" + mode + "\">" +
                        body + "</mask>\n";
                    out.svgOpen += "<g mask=\"url(#" + id + ")\">";
                    out.svgClose += "</g>";
                    continue;
                }

                std::vector<std::size_t> chain;
                bool supported = true;
                for (auto i = source; i < nodes.size(); i = Local(nodes[i].parentNodeIdx)) {
                    if (chain.size() == nodes.size()) { supported = false; break; }
                    chain.push_back(i);
                    supported = supported && !maskUnsupported[i];
                    for (std::size_t p = 0; p < Properties.size() - 1u; ++p)
                        supported = supported && tracks[i][p].size() < 2;
                }
                if (!supported || !nodes[source].pathsRange.count) {
                    Warn("Animated transforms or child-only clipping geometry are not exported.");
                    continue;
                }
                auto paths = Slice(doc.paths, nodes[source].pathsRange);
                if (paths.empty() || (lottie && paths.size() != 1u)) {
                    Warn("Lottie masks support one closed source path; compound masks were omitted.");
                    continue;
                }
                std::string svg, json;
                for (const auto& raw : paths) {
                    auto path = Geometry(raw);
                    if (path.vertices.size() < 2u || !path.closed || raw.skinBonesRange.count != 0u) {
                        supported = false;
                        break;
                    }
                    for (const auto i : chain) {
                        auto v = Defaults(nodes[i]);
                        for (std::size_t p = 0; p < Properties.size() - 1u; ++p)
                            if (!tracks[i][p].empty()) v[p] = tracks[i][p].front().v;
                        const double c = std::cos(v[2]), s = std::sin(v[2]);
                        auto vector = [&](Point p) {
                            return Point{c*v[3]*p.x-s*v[4]*p.y,s*v[3]*p.x+c*v[4]*p.y};
                        };
                        for (auto& vertex : path.vertices) {
                            vertex.p = vector(vertex.p) + Point{v[0],v[1]};
                            vertex.in = vector(vertex.in);
                            vertex.out = vector(vertex.out);
                        }
                    }
                    for (auto& vertex : path.vertices)
                        vertex.p = vertex.p + Point{ab.originX * ab.width, ab.originY * ab.height};
                    if (lottie) json = path.LottieBezier();
                    else svg += path.Svg();
                }
                if (!supported) {
                    Warn("Open, skinned or unsupported clip paths were omitted.");
                    continue;
                }
                if (lottie) {
                    const char mode = out.lottie.empty() ? 'a' : 'i';
                    if (!out.lottie.empty()) out.lottie += ',';
                    out.lottie += "{\"inv\":false,\"mode\":\"";
                    out.lottie += mode;
                    out.lottie += "\",\"pt\":{\"a\":0,\"k\":" + json + "},\"o\":{\"a\":0,\"k\":100}}";
                } else {
                    const auto id = prefix + "-mask-" + std::to_string(++maskId);
                    svgDefs += "<clipPath id=\"" + id + "\" clipPathUnits=\"userSpaceOnUse\"><path d=\"" +
                        svg + "\" clip-rule=\"" + (ref.evenOdd ? "evenodd" : "nonzero") + "\"/></clipPath>\n";
                    out.svgOpen += "<g clip-path=\"url(#" + id + ")\">";
                    out.svgClose += "</g>";
                }
            }
        }
        return out;
    }


    struct Drawable { std::string name, body, masks, precomp, transform, bounds; };

    std::array<double, 6> FirstPose(std::size_t i) const {
        auto pose = Defaults(nodes[i]);
        for (std::size_t p = 0; p < Properties.size(); ++p)
            if (!tracks[i][p].empty()) pose[p] = tracks[i][p].front().v;
        return pose;
    }

    void DrawNested(std::size_t n, std::vector<Drawable>& drawables) {
        const auto& node = nodes[n];
        if (node.targetArtboardIdx >= doc.artboards.size()) {
            Warn("A nested artboard reference was invalid.");
            return;
        }
        const auto& board = doc.artboards[node.targetArtboardIdx];
        if (ancestry.size() >= 8u || std::find(ancestry.begin(), ancestry.end(), &board) != ancestry.end()) {
            Warn("A cyclic or deeply nested artboard reference was omitted.");
            return;
        }
        std::vector<std::size_t> parents;
        for (auto i = n; i < nodes.size(); i = Local(nodes[i].parentNodeIdx)) {
            if (parents.size() == nodes.size()) { Warn("A cyclic nested artboard node hierarchy was omitted."); return; }
            if (nodes[i].hidden) return;
            parents.push_back(i);
        }
        static constexpr std::array<double, 6> identity{0,0,0,1,1,1};
        if (lottie) {
            for (auto i : parents) {
                const bool animated = std::any_of(tracks[i].begin(), tracks[i].end(),
                    [](const auto& track) { return track.size() > 1u; });
                if (animated || (i != n && FirstPose(i) != identity)) {
                    Warn("Lottie nested artboards with animated or transformed ancestors are omitted.");
                    return;
                }
            }
        }
        if (board.clipsRange.count || board.stateMachinesRange.count || node.childrenRange.count)
            Warn("Nested artboards preserve authored geometry but not nested clip drivers or state machines.");
        if (node.blendMode || node.featherPx != 0.0f)
            Warn("Nested artboard instance blending and feather are not exported.");
        const auto id = prefix + "-comp-" + std::to_string(n);
        Exporter child(doc, board, lottie, options);
        child.ancestry = ancestry;
        child.ancestry.push_back(&board);
        child.prefix = id;
        if (!child.Load(kMotionInvalidIndex, true)) {
            Warn("A nested artboard was omitted: " + child.result.error);
            return;
        }
        child.duration = duration;
        child.fps = fps;
        child.Finish();
        for (auto& warning : child.result.warnings) Warn(std::move(warning));
        if (!child.result.ok) {
            Warn("A nested artboard was omitted: " + child.result.error);
            return;
        }
        const std::string name(doc.ResolveString(node.name));
        const double ox = board.originX * board.width, oy = board.originY * board.height;
        const auto masks = ExportMasks(n);
        if (lottie) {
            const auto pose = FirstPose(n);
            const auto staticProperty = [](const std::string& value) { return "{\"a\":0,\"k\":" + value + "}"; };
            const std::string transform = "{\"p\":" + staticProperty(Pair({
                pose[0] + ab.originX * ab.width, pose[1] + ab.originY * ab.height})) +
                ",\"a\":" + staticProperty(Pair({ox,oy})) +
                ",\"s\":" + staticProperty(Pair({100*pose[3],100*pose[4]})) +
                ",\"r\":" + staticProperty(Num(pose[2]*Degrees)) +
                ",\"o\":" + staticProperty(Num(pose[5]*100)) + "}";
            const std::string bounds = ",\"w\":" + Num(std::max(1.0,std::round(static_cast<double>(board.width)))) +
                ",\"h\":" + Num(std::max(1.0,std::round(static_cast<double>(board.height))));
            if (!masks.lottie.empty()) Warn("Clipping on transformed Lottie nested artboards is omitted.");
            if (!assets.empty()) assets += ',';
            assets += "{\"id\":" + Json(id) + ",\"layers\":[" + child.layers + "]}";
            if (!child.assets.empty()) assets += "," + child.assets;
            drawables.push_back({name, {}, {}, id, transform, bounds});
        } else {
            auto body = "<g transform=\"translate(" + XY({-ox,-oy}) + ")\">" + child.result.text + "</g>";
            for (auto i : parents) {
                const auto defaults = Defaults(nodes[i]);
                for (std::size_t p = Properties.size(); p-- > 0;)
                    body = SvgChannel(p, tracks[i][p], defaults[p], std::move(body));
            }
            body = "<g transform=\"translate(" + XY({ab.originX*ab.width,ab.originY*ab.height}) + ")\">" +
                body + "</g>";
            drawables.push_back({name, masks.svgOpen + body + masks.svgClose, {}, {}, {}, {}});
        }
    }


    static bool PortableBitmap(const MotionVectorBitmap& bitmap) {
        if (!bitmap.width || !bitmap.height || bitmap.width > 16384 || bitmap.height > 16384 ||
            bitmap.dataUri.size() > 12u*1024u*1024u) return false;
        const std::string_view uri(bitmap.dataUri);
        const std::string_view png("data:image/png;base64,"), jpeg("data:image/jpeg;base64,");
        const auto offset = uri.substr(0,png.size()) == png ? png.size() :
            uri.substr(0,jpeg.size()) == jpeg ? jpeg.size() : 0u;
        if (!offset) return false;
        auto data = uri.substr(offset);
        if (data.size() < 4 || data.size() % 4u) return false;
        const auto padding = data.find('=');
        if (padding != std::string_view::npos) {
            if (data.size() - padding > 2 || data.find_first_not_of('=',padding) != std::string_view::npos) return false;
            data = data.substr(0,padding);
        }
        return std::all_of(data.begin(),data.end(),[](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') || c == '+' || c == '/';
        });
    }


    using Bytes = std::vector<std::uint8_t>;
    static constexpr const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static Bytes DecodeBitmapUri(std::string_view uri) {
        Bytes out;
        unsigned n=0, bits=0;
        for (const char c : uri.substr(uri.find(',')+1)) {
            if (c=='=') break;
            const auto v=std::string_view(B64).find(c);
            if (v==std::string_view::npos) return {};
            n=(n<<6)|static_cast<unsigned>(v); bits+=6;
            if (bits>=8) {bits-=8; out.push_back(static_cast<std::uint8_t>(n>>bits));}
        }
        return out;
    }
    static void Big(Bytes& out,std::uint32_t v) {
        for(int i=24;i>=0;i-=8) out.push_back(static_cast<std::uint8_t>(v>>i));
    }
    static void PngChunk(Bytes& out,std::string_view type,const Bytes& data) {
        Big(out,static_cast<std::uint32_t>(data.size()));
        std::uint32_t crc=~0u;
        auto add=[&](std::uint8_t b) {out.push_back(b); crc^=b;
            for(unsigned i=0;i<8;++i) crc=(crc>>1)^((crc&1)?0xedb88320u:0u);};
        for(char c:type) add(static_cast<std::uint8_t>(c));
        for(auto b:data) add(b);
        Big(out,~crc);
    }
    static std::string PngUri(std::uint32_t w,std::uint32_t h,const Bytes& rgba) {
        Bytes raw;
        for(std::size_t y=0;y<h;++y) {
            raw.push_back(0);
            raw.insert(raw.end(),rgba.begin()+y*w*4,rgba.begin()+(y+1)*w*4);
        }
        Bytes z{0x78,0x01};
        std::uint32_t a=1,b=0;
        for(auto byte:raw) {a=(a+byte)%65521;b=(b+a)%65521;}
        for(std::size_t i=0;i<raw.size();) {
            const auto n=std::min<std::size_t>(65535,raw.size()-i);
            z.push_back(static_cast<std::uint8_t>(i+n==raw.size()));
            for(const auto len:{n,n^65535u}) {z.push_back(static_cast<std::uint8_t>(len));z.push_back(static_cast<std::uint8_t>(len>>8));}
            z.insert(z.end(),raw.begin()+i,raw.begin()+i+n);i+=n;
        }
        Big(z,(b<<16)|a);
        Bytes png{137,80,78,71,13,10,26,10}, hdr;
        Big(hdr,w);Big(hdr,h);
        hdr.insert(hdr.end(),{8,6,0,0,0});
        PngChunk(png,"IHDR",hdr);PngChunk(png,"IDAT",z);PngChunk(png,"IEND",{});
        std::string out="data:image/png;base64,";
        for(std::size_t i=0;i<png.size();i+=3) {
            const unsigned a0=png[i], b0=i+1<png.size()?png[i+1]:0, c0=i+2<png.size()?png[i+2]:0;
            out+=B64[a0>>2];out+=B64[((a0&3)<<4)|(b0>>4)];
            out+=i+1<png.size()?B64[((b0&15)<<2)|(c0>>6)]:'=';
            out+=i+2<png.size()?B64[c0&63]:'=';
        }
        return out;
    }

    std::string DrawBitmapMesh(std::size_t node) {
        if (!options.loadBitmap) {
            Warn("A bitmap mesh could not be exported without a project bitmap resolver.");
            return {};
        }
        if (!EnsureSkinSamples()) {
            Warn("Bitmap mesh motion could not be sampled for SVG; image mesh geometry was omitted.");
            return {};
        }
        std::string body;
        for (const auto& mesh : doc.meshes) {
            if (Local(mesh.ownerNodeIdx) != node) continue;
            const auto vertices = Slice(doc.meshVertices,mesh.verticesRange);
            const auto indices = Slice(doc.meshIndices,mesh.indicesRange);
            const auto bones = Slice(doc.skinBones,mesh.skinBonesRange);
            if (indices.size() < 3 || indices.size()%3 || vertices.size() < 3 ||
                bones.size() != mesh.skinBonesRange.count || indices.size()/3 > 20000/skinTimes.size() ||
                meshTriangleFrames + indices.size()/3*skinTimes.size() > 40000) {
                Warn("An invalid or over-budget image mesh was omitted.");
                continue;
            }
            if (std::any_of(indices.begin(),indices.end(),[&](auto idx){ return idx >= vertices.size(); })) {
                Warn("An image mesh with invalid triangle indices was omitted.");
                continue;
            }
            const auto uri = doc.ResolveString(mesh.imageAssetUri);
            auto bitmap = uri.empty() ? MotionVectorBitmap{} : options.loadBitmap(uri);
            if (!PortableBitmap(bitmap) || bitmapDataBytes + bitmap.dataUri.size() > 24u*1024u*1024u) {
                Warn("An image mesh asset is missing, rejected, or over the SVG embedding budget.");
                continue;
            }
            bitmapDataBytes += bitmap.dataUri.size();
            meshTriangleFrames += (indices.size()/3)*skinTimes.size();
            const auto id = prefix + "-bitmap-" + std::to_string(++bitmapId);
            if (!lottie) svgDefs += "<image id=\"" + id + "\" width=\"" + Num(bitmap.width) + "\" height=\"" +
                Num(bitmap.height) + "\" preserveAspectRatio=\"none\" href=\"" + bitmap.dataUri + "\"/>\n";
            auto uv = [&](const MotionMeshVertexDef& v) -> Point {
                return {std::clamp(std::isfinite(v.u) ? v.u : 0.0f, 0.0f, 1.0f)*static_cast<double>(bitmap.width),
                        std::clamp(std::isfinite(v.v) ? v.v : 0.0f, 0.0f, 1.0f)*static_cast<double>(bitmap.height)};
            };
            auto position = [&](const MotionMeshVertexDef& v, const std::vector<MotionMat2D>& mats) -> Point {
                const Point rest{v.x,v.y};
                Point sum;
                double total = 0.0;
                for (unsigned slot = 0; slot < 4; ++slot) {
                    const auto boneIdx = v.boneIdx[slot];
                    const auto weight = v.boneWeight[slot];
                    if (!weight || boneIdx >= bones.size()) continue;
                    const auto& bone = bones[boneIdx];
                    const auto local = Local(bone.boneNodeIdx);
                    const auto deformed = boneIdx == 0 && bone.boneNodeIdx == kMotionInvalidIndex ?
                        Apply(mats[node],rest) :
                        Apply(mats[local < mats.size() ? local : 0],Apply(bone.invBindMulSkinBind,rest));
                    sum.x += deformed.x*weight;
                    sum.y += deformed.y*weight;
                    total += weight;
                }
                return total > 0 ? Point{sum.x/total,sum.y/total} : Apply(mats[node],rest);
            };

            if (lottie) {
                struct RasterBounds { Point origin; std::uint32_t width=0,height=0; };
                std::vector<RasterBounds> frameBounds;
                std::uint64_t totalPixels=0;
                for (std::size_t f=0;f<skinTimes.size() && (f==0 || skinTimes[f]<duration);++f) {
                    Point lo{ab.width,ab.height}, hi;
                    for (const auto& vertex : vertices) {
                        const auto p=position(vertex,skinMatrices[f]);
                        if (!std::isfinite(p.x) || !std::isfinite(p.y)) continue;
                        lo.x=std::min(lo.x,p.x); lo.y=std::min(lo.y,p.y);
                        hi.x=std::max(hi.x,p.x); hi.y=std::max(hi.y,p.y);
                    }
                    lo.x=std::max(0.0,std::floor(lo.x)); lo.y=std::max(0.0,std::floor(lo.y));
                    hi.x=std::min<double>(std::ceil(ab.width),std::ceil(hi.x));
                    hi.y=std::min<double>(std::ceil(ab.height),std::ceil(hi.y));
                    if (hi.x<=lo.x || hi.y<=lo.y) {frameBounds.push_back({});continue;}
                    if (hi.x-lo.x>4096 || hi.y-lo.y>4096) {totalPixels=2000001;break;}
                    const auto w=static_cast<std::uint32_t>(hi.x-lo.x),h=static_cast<std::uint32_t>(hi.y-lo.y);
                    frameBounds.push_back({lo,w,h});
                    totalPixels+=static_cast<std::uint64_t>(w)*h;
                }
                if (totalPixels+rasterPixels>2000000 ||
                    totalPixels*static_cast<double>(indices.size()/3)>50000000) {
                    Warn("Lottie bitmap bake exceeds its raster or triangle budget; mesh omitted."); continue;
                }
                bool opacityAnimated=false;
                double opacity=1;
                for(std::size_t j=node, depth=0;j<nodes.size() && depth<nodes.size();j=Local(nodes[j].parentNodeIdx),++depth) {
                    opacity*=FirstPose(j)[5];
                    opacityAnimated=opacityAnimated || tracks[j][5].size()>1;
                }
                if(opacityAnimated) {Warn("Lottie bitmap mesh opacity animation is omitted; bake skipped.");continue;}
                const auto encoded=DecodeBitmapUri(bitmap.dataUri);
                aero::DecodedImage image;
                if(!aero::DecodeImageFromMemory(encoded.data(),encoded.size(),image) ||
                   image.width!=bitmap.width || image.height!=bitmap.height) {
                    Warn("Lottie bitmap pixels could not be decoded; mesh omitted.");continue;
                }
                rasterPixels+=static_cast<std::size_t>(totalPixels);
                for(std::size_t f=0;f<skinTimes.size() && (f==0 || skinTimes[f]<duration);++f) {
                    const auto [lo,width,height]=frameBounds[f];
                    if (!width || !height) continue;
                    Bytes rgba(static_cast<std::size_t>(width)*height*4);
                    const auto& mats=skinMatrices[f];
                    for(std::size_t i=0;i<indices.size();i+=3) {
                        const auto& va=vertices[indices[i]], &vb=vertices[indices[i+1]], &vc=vertices[indices[i+2]];
                        const auto A=position(va,mats), B=position(vb,mats), C=position(vc,mats);
                        const auto U=uv(va), V=uv(vb), W=uv(vc);
                        const double bx=B.x-A.x,by=B.y-A.y,cx=C.x-A.x,cy=C.y-A.y,det=bx*cy-by*cx;
                        if(!std::isfinite(det) || std::abs(det)<1e-8) continue;
                        auto clamp=[](double x,std::uint32_t max){return static_cast<std::uint32_t>(std::clamp(x,0.0,static_cast<double>(max)));};
                        const auto x0=clamp(std::floor(std::min({A.x,B.x,C.x})-lo.x),width);
                        const auto x1=clamp(std::ceil(std::max({A.x,B.x,C.x})-lo.x),width);
                        const auto y0=clamp(std::floor(std::min({A.y,B.y,C.y})-lo.y),height);
                        const auto y1=clamp(std::ceil(std::max({A.y,B.y,C.y})-lo.y),height);
                        for(auto y=y0;y<y1;++y) for(auto x=x0;x<x1;++x) {
                            const double px=x+lo.x+0.5-A.x,py=y+lo.y+0.5-A.y;
                            const double u=(px*cy-py*cx)/det,v=(bx*py-by*px)/det;
                            if(u<0 || v<0 || u+v>1) continue;
                            const auto sx=clamp(U.x+(V.x-U.x)*u+(W.x-U.x)*v,image.width-1);
                            const auto sy=clamp(U.y+(V.y-U.y)*u+(W.y-U.y)*v,image.height-1);
                            const auto src=(static_cast<std::size_t>(sy)*image.width+sx)*4;
                            const auto dst=(static_cast<std::size_t>(y)*width+x)*4;
                            std::copy_n(image.rgbaPixels.begin()+src,4,rgba.begin()+dst);
                        }
                    }
                    const auto frameId=id+"-"+std::to_string(f);
                    if(!assets.empty()) assets+=',';
                    assets+="{\"id\":"+Json(frameId)+",\"w\":"+Num(width)+",\"h\":"+Num(height)+
                        ",\"u\":\"\",\"p\":"+Json(PngUri(width,height,rgba))+",\"e\":1}";
                    if(!body.empty()) body+=',';
                    body+="{\"ty\":2,\"ind\":"+std::to_string(++rasterLayerId)+",\"refId\":"+Json(frameId)+
                        ",\"ks\":{\"a\":{\"a\":0,\"k\":[0,0,0]},\"p\":{\"a\":0,\"k\":["+Num(lo.x)+","+Num(lo.y)+",0]},\"s\":{\"a\":0,\"k\":[100,100,100]},\"r\":{\"a\":0,\"k\":0},\"o\":{\"a\":0,\"k\":"+
                        Num(std::clamp(opacity,0.0,1.0)*100)+"}},\"ip\":"+Num(skinTimes[f]*fps)+
                        ",\"op\":"+Num((f+1<skinTimes.size()?skinTimes[f+1]:duration)*fps)+",\"sr\":1,\"st\":0,\"bm\":0}";
                }
                continue;
            }

            for (std::size_t i = 0; i < indices.size(); i += 3) {
                const auto& v0 = vertices[indices[i]];
                const auto& v1 = vertices[indices[i+1]];
                const auto& v2 = vertices[indices[i+2]];
                const auto s0 = uv(v0), s1 = uv(v1), s2 = uv(v2);
                const Point a{s1.x-s0.x,s1.y-s0.y}, b{s2.x-s0.x,s2.y-s0.y};
                const double det = a.x*b.y-a.y*b.x;
                if (std::abs(det) < 1e-8) {
                    Warn("Degenerate image mesh UV triangles were omitted.");
                    continue;
                }
                auto matrix = [&](const std::vector<MotionMat2D>& mats) {
                    const auto p0 = position(v0,mats), p1 = position(v1,mats), p2 = position(v2,mats);
                    const Point c{p1.x-p0.x,p1.y-p0.y}, d{p2.x-p0.x,p2.y-p0.y};
                    const Point x{(c.x*b.y-d.x*a.y)/det,(c.y*b.y-d.y*a.y)/det};
                    const Point y{(d.x*a.x-c.x*b.x)/det,(d.y*a.x-c.y*b.x)/det};
                    const Point t{p0.x-x.x*s0.x-y.x*s0.y,p0.y-x.y*s0.x-y.y*s0.y};
                    return "matrix("+Num(x.x)+","+Num(x.y)+","+Num(y.x)+","+Num(y.y)+","+Num(t.x)+","+Num(t.y)+")";
                };
                const auto clipId = id + "-triangle-" + std::to_string(i/3);
                // Triangles are clipped in bitmap pixel coordinates and then moved together
                // with their sampled UV-to-world affine transform. Only one PNG/JPEG is embedded.
                svgDefs += "<clipPath id=\"" + clipId + "\" clipPathUnits=\"userSpaceOnUse\"><path d=\"M" +
                    XY(s0)+"L"+XY(s1)+"L"+XY(s2)+"Z\"/></clipPath>\n";
                body += "<g transform=\"" + matrix(skinMatrices.front()) + "\"";
                if (skinMatrices.size() > 1) {
                    const auto anim = prefix + "-bitmap-anim-" + std::to_string(++animationId);
                    css += "@keyframes " + anim + "{";
                    for (std::size_t j = 0; j < skinTimes.size(); ++j)
                        css += Num(skinTimes[j]*100.0/duration) + "%{transform:" + matrix(skinMatrices[j]) + ";}";
                    css += "}\n";
                    body += " style=\"transform-origin:0 0;animation:" + anim + " " + Num(duration/speed) +
                        "s steps(1,end) " + (loop ? "infinite" : alternate ? "2" : "1") +
                        (alternate ? " alternate" : "") + " both\"";
                }
                body += "><g clip-path=\"url(#" + clipId + ")\"><use href=\"#" + id + "\"/></g></g>";
            }
        }
        if (lottie) return body;
        if (body.empty()) return {};
        // Geometry already includes native world transforms. Apply only the alpha chain;
        // applying transform channels too would displace the sampled mesh twice.
        for (std::size_t visited = 0, i = node; i < nodes.size() && visited < nodes.size();
             ++visited, i = Local(nodes[i].parentNodeIdx)) {
            if (nodes[i].hidden) return {};
            if (nodes[i].blendMode || nodes[i].featherPx != 0.0f)
                Warn("Image mesh blend mode and feather are not represented in portable SVG.");
            body = SvgChannel(5, tracks[i][5], nodes[i].opacity, std::move(body));
        }
        return body;
    }

    void Finish() {

        std::vector<Drawable> drawables;
        const auto background = Slice(doc.paints, ab.bgPaintsRange);
        if (!background.empty()) {
            Path path;
            path.vertices = {{{0,0},{},{}},{{ab.width,0},{},{}},
                {{ab.width,ab.height},{},{}},{{0,ab.height},{},{}}};
            auto body = Styled({std::move(path)}, background);
            if (!body.empty()) drawables.push_back({"Artboard background", std::move(body), {}, {}, {}, {}});
        }
        auto draw = [&](std::size_t n) {
            if (n >= nodes.size()) { Warn("Invalid render-order indices were skipped."); return; }
            const auto& node = nodes[n];
            if (node.kind == MotionNodeKind::NestedArtboard) { DrawNested(n, drawables); return; }
            if (node.kind != MotionNodeKind::Shape && node.kind != MotionNodeKind::ImageMesh) {
                if (node.kind == MotionNodeKind::UiTargetRef)
                    Warn("External UI targets are not exported.");
                return;
            }
            auto body = node.kind == MotionNodeKind::ImageMesh ? DrawBitmapMesh(n) : Draw(n);
            if (!body.empty()) {
                auto masks = ExportMasks(n);
                if (lottie && node.kind == MotionNodeKind::ImageMesh) {
                    const auto id = prefix + "-mesh-comp-" + std::to_string(n);
                    if (!assets.empty()) assets += ',';
                    assets += "{\"id\":"+Json(id)+",\"layers\":["+body+"]}";
                    const auto bounds = ",\"w\":"+Num(std::ceil(ab.width))+",\"h\":"+Num(std::ceil(ab.height));
                    drawables.push_back({std::string(doc.ResolveString(node.name)), {}, std::move(masks.lottie), id,
                        "{\"a\":{\"a\":0,\"k\":[0,0,0]},\"p\":{\"a\":0,\"k\":[0,0,0]},\"s\":{\"a\":0,\"k\":[100,100,100]},\"r\":{\"a\":0,\"k\":0},\"o\":{\"a\":0,\"k\":100}}",
                        bounds});
                    return;
                }
                if (!lottie && !masks.svgOpen.empty()) body = masks.svgOpen + body + masks.svgClose;
                drawables.push_back({std::string(doc.ResolveString(node.name)), std::move(body), std::move(masks.lottie), {}, {}, {}});
            }
        };
        const auto order = Slice(doc.u32Indices, ab.renderOrderRange);
        if (order.empty()) {
            for (std::size_t i = 0; i < nodes.size(); ++i) draw(i);
        } else {
            for (auto n : order) draw(Local(n));
        }
        if (drawables.empty()) {
            result.error = "No supported visible vector shapes or background paints to export.";
            return;
        }
        const auto name = doc.ResolveString(ab.name);
        if (!lottie) {
            result.text = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + Num(ab.width) +
                "\" height=\"" + Num(ab.height) + "\" viewBox=\"0 0 " + Num(ab.width) + " " + Num(ab.height) +
                "\" data-amob-fps=\"" + Num(fps) + "\" data-amob-duration=\"" + Num(duration) +
                "\">\n<title>" + Xml(name) + "</title>\n";
            if (!svgDefs.empty()) result.text += "<defs>\n" + svgDefs + "</defs>\n";
            if (!css.empty()) result.text += "<style>\n" + css + "</style>\n";
            for (const auto& d : drawables)
                result.text += "<g><title>" + Xml(d.name) + "</title>" + d.body + "</g>\n";
            result.text += "</svg>\n";
        } else {
            const auto frames = Num(duration * fps);
            result.text = "{\"v\":\"5.7.4\",\"fr\":" + Num(fps) + ",\"ip\":0,\"op\":" + frames +
                ",\"w\":" + Num(std::max(1.0, std::round(static_cast<double>(ab.width)))) +
                ",\"h\":" + Num(std::max(1.0, std::round(static_cast<double>(ab.height)))) +
                ",\"nm\":" + Json(name) + ",\"ddd\":0,\"assets\":[" + assets + "],\"layers\":[";
            if (std::round(ab.width) != ab.width || std::round(ab.height) != ab.height)
                Warn("Lottie composition dimensions were rounded to whole pixels.");
            std::size_t id = 0;
            for (auto it = drawables.rbegin(); it != drawables.rend(); ++it) {
                if (id) layers += ',';
                layers += "{\"ddd\":0,\"ind\":" + std::to_string(++id) + ",\"nm\":" + Json(it->name) + ",\"sr\":1";
                if (!it->precomp.empty()) {
                    layers += ",\"ty\":0,\"refId\":" + Json(it->precomp) + it->bounds +
                        ",\"ks\":" + it->transform;
                    if (!it->masks.empty()) layers += ",\"hasMask\":true,\"masksProperties\":[" + it->masks + "]";
                } else {
                    layers += ",\"ty\":4,\"ks\":{\"p\":{\"a\":0,\"k\":[0,0,0]},\"a\":{\"a\":0,\"k\":[0,0,0]},"
                        "\"s\":{\"a\":0,\"k\":[100,100,100]},\"r\":{\"a\":0,\"k\":0},\"o\":{\"a\":0,\"k\":100}}";
                    if (!it->masks.empty()) layers += ",\"hasMask\":true,\"masksProperties\":[" + it->masks + "]";
                    layers += ",\"ao\":0,\"shapes\":[" + it->body + "]";
                }
                layers += ",\"ip\":0,\"op\":" + frames + ",\"st\":0,\"bm\":0}";
            }
            result.text += layers;
            result.text += "]}\n";
        }
        result.ok = true;
    }
};

MotionVectorExportResult Export(const MotionDocumentView& doc, std::uint32_t board, std::uint32_t clip, bool lottie, const MotionVectorExportOptions& options) {
    if (board >= doc.artboards.size()) {
        MotionVectorExportResult result;
        result.error = "Artboard index is outside the document.";
        return result;
    }
    Exporter exporter(doc, doc.artboards[board], lottie, options);
    if (exporter.Load(clip)) exporter.Finish();
    return std::move(exporter.result);
}

} // namespace

MotionVectorExportResult ExportMotionSvg(const MotionDocumentView& doc, std::uint32_t board, std::uint32_t clip, const MotionVectorExportOptions& options) {
    return Export(doc, board, clip, false, options);
}

MotionVectorExportResult ExportMotionLottie(const MotionDocumentView& doc, std::uint32_t board, std::uint32_t clip, const MotionVectorExportOptions& options) {
    return Export(doc, board, clip, true, options);
}

} // namespace aero::motion
