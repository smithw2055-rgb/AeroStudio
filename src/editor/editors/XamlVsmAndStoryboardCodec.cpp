#include "aero_studio/editors/XamlVsmAndStoryboardCodec.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"
#include "XamlNameScope.hpp"
#include "XamlTimingAuthoring.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace aero_studio {

namespace {

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return s;
}

[[nodiscard]] bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0u; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string FormatFixedFloat(float v, int decimals = 2) {
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, static_cast<double>(v));
    return std::string(buf);
}

[[nodiscard]] std::string FormatDurationTimeSpan(float seconds) {
    const float clamped = std::max(0.0f, seconds);
    if (clamped < 1e-4f) return "0";
    const int totalMinutes = static_cast<int>(clamped / 60.0f);
    const int hours = totalMinutes / 60;
    const int mins = totalMinutes % 60;
    const float remSec = clamped - static_cast<float>(totalMinutes * 60);
    char secBuf[32]{};
    std::snprintf(secBuf, sizeof(secBuf), "%.3f", static_cast<double>(remSec));
    std::string secStr(secBuf);
    while (!secStr.empty() && secStr.back() == '0') secStr.pop_back();
    if (!secStr.empty() && secStr.back() == '.') secStr.pop_back();
    if (secStr.empty()) secStr = "0";
    return std::to_string(hours) + ":" + std::to_string(mins) + ":" + secStr;
}

[[nodiscard]] bool TryParseStrictFloat(std::string_view raw, float& outVal) noexcept {
    raw = TrimSv(raw);
    if (raw.empty()) return false;
    char buf[64]{};
    if (raw.size() >= sizeof(buf)) return false;
    std::copy(raw.begin(), raw.end(), buf);
    char* endPtr = nullptr;
    const float v = std::strtof(buf, &endPtr);
    if (endPtr == buf || *endPtr != '\0' || !std::isfinite(v)) {
        return false;
    }
    outVal = v;
    return true;
}

[[nodiscard]] std::string IndentSubsequentLines(std::string_view multilineSnippet, std::size_t extraSpaces) {
    std::string out;
    out.reserve(multilineSnippet.size() + 64u);
    const std::string pad(extraSpaces, ' ');
    bool firstLine = true;
    std::size_t pos = 0u;
    while (pos <= multilineSnippet.size()) {
        const std::size_t nl = multilineSnippet.find('\n', pos);
        const std::string_view line = (nl == std::string_view::npos)
            ? multilineSnippet.substr(pos)
            : multilineSnippet.substr(pos, nl - pos);
        if (!firstLine) {
            out.push_back('\n');
            if (!TrimSv(line).empty()) {
                out += pad;
            }
        }
        out.append(line.data(), line.size());
        firstLine = false;
        if (nl == std::string_view::npos) break;
        pos = nl + 1u;
    }
    return out;
}

[[nodiscard]] bool InsertMultilineChildClean(
    aero::XamlDomDocument& dom,
    std::int32_t parentId,
    std::string_view snippet,
    bool atFront,
    std::string* outError) {
    const auto* parent = dom.GetElement(parentId);
    if (!parent) {
        if (outError) *outError = "Invalid parent element ID";
        return false;
    }
    const std::size_t childIndent = parent->leadingLineIndentSpaces + 4u;
    const std::string indented = IndentSubsequentLines(TrimSv(snippet), childIndent);
    if (atFront) {
        return xaml_ops::InsertChildAtIndexInPlace(dom, parentId, 0u, indented, 4u, outError);
    }
    return dom.InsertChildInPlace(parentId, indented, 4u, outError);
}

[[nodiscard]] bool IsDescendantOrSame(
    const aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::int32_t ancestorId) noexcept {
    if (ancestorId < 0) return true;
    std::int32_t cur = elemId;
    for (int depth = 0; depth < 64 && cur >= 0; ++depth) {
        if (cur == ancestorId) return true;
        const auto* e = dom.GetElement(cur);
        if (!e) break;
        cur = e->parentId;
    }
    return false;
}

[[nodiscard]] std::int32_t ResolveVsmHostContainerId(
    const aero::XamlDomDocument& dom,
    std::int32_t rootOrTemplateId) noexcept {
    const std::int32_t startId = (rootOrTemplateId >= 0) ? rootOrTemplateId : dom.RootElementId();
    const auto* el = dom.GetElement(startId);
    if (!el) return dom.RootElementId();
    const std::string tag = el->localName.empty() ? el->rawName : el->localName;

    // For ControlTemplate / Window / Page / UserControl, VisualStateManager.VisualStateGroups lives on the visual root child
    if (tag == "ControlTemplate" || tag == "Window" || tag == "Page" || tag == "UserControl") {
        for (std::int32_t chId : el->children) {
            const auto* ch = dom.GetElement(chId);
            if (!ch) continue;
            const std::string ct = ch->localName.empty() ? ch->rawName : ch->localName;
            if (ct.find('.') == std::string::npos) {
                return chId;
            }
        }
    }
    return startId;
}

[[nodiscard]] bool IsSplineDefaultLinearOrUnset(const XamlKeySpline& sp) noexcept {
    return std::fabs(sp.x1) < 1e-4f && std::fabs(sp.y1) < 1e-4f &&
           std::fabs(sp.x2 - 1.0f) < 1e-4f && std::fabs(sp.y2 - 1.0f) < 1e-4f;
}

[[nodiscard]] bool IsColorPropertyOrValue(std::string_view propName, std::string_view val) noexcept {
    if (!val.empty() && val.front() == '#' && (val.size() == 7u || val.size() == 9u || val.size() == 4u)) {
        return true;
    }
    if (propName.find(".Color") != std::string_view::npos || propName == "Color") {
        return true;
    }
    return aero::IsXamlBrushProperty(propName);
}

[[nodiscard]] std::string ToAnimatablePropertyPath(std::string_view propName, bool isColor) {
    if (isColor && propName.find(".Color") == std::string_view::npos && propName != "Color") {
        return std::string(propName) + ".Color";
    }
    return std::string(propName);
}

[[nodiscard]] std::string StripAnimColorSuffix(std::string_view propPath) {
    const std::string norm = aero::NormalizeAnimationTargetPropertyPath(propPath);
    if (norm.size() > 6u && norm.substr(norm.size() - 6u) == ".Color") {
        return norm.substr(0u, norm.size() - 6u);
    }
    return norm;
}

// VSM design preview changes only an inline brush's exact authored stop.
// Do not fake attached properties such as Fill.Stop1Color on the owner,
// mutate a shared resource, or guess through another property/scope.
[[nodiscard]] bool ApplyPreviewGradientStop(aero::XamlDomDocument& dom,
                                              std::int32_t targetId,
                                              std::string_view raw,
                                              std::string_view value) {
    raw = TrimSv(raw);
    constexpr std::string_view marker = ").(GradientBrush.GradientStops)[";
    const auto split = raw.find(marker);
    if (split == std::string_view::npos && raw.find("GradientStop.") == std::string_view::npos)
        return false; // not an indexed gradient track
    if (split == std::string_view::npos || raw.empty() || raw.front() != '(') return true;
    auto owner = raw.substr(1, split - 1u);
    const auto dot = owner.rfind('.');
    if (dot == std::string_view::npos) return true;
    const auto property = owner.substr(dot + 1);
    if (property != "Background" && property != "Fill" && property != "Stroke") return true;
    const auto tail = raw.substr(split + marker.size());
    if (tail.size() < 2 || tail.front() < '0' || tail.front() > '3') return true;
    const int stopIndex = tail.front() - '0';
    const auto leaf = tail.substr(1);
    std::string_view attribute;
    if (leaf == "].(GradientStop.Color)") {
        attribute = "Color";
        if (value.empty() || value.front() == '{') return true;
    } else if (leaf == "].(GradientStop.Offset)") {
        attribute = "Offset";
        float offset = 0.0f;
        if (!TryParseStrictFloat(value, offset) || offset < 0.0f || offset > 1.0f) return true;
    } else {
        return true;
    }

    const auto* target = dom.GetElement(targetId);
    if (!target) return true;
    const auto exactChild = [&](const auto& parent, std::string_view name) -> const aero::XamlDomElement* {
        const aero::XamlDomElement* result = nullptr;
        for (const auto id : parent.children) {
            const auto* child = dom.GetElement(id);
            if (!child || child->localName != name) continue;
            if (result != nullptr) return nullptr;
            result = child;
        }
        return result;
    };
    const auto suffix = std::string(".") + std::string(property);
    const aero::XamlDomElement* prop = nullptr;
    for (const auto id : target->children) {
        const auto* child = dom.GetElement(id);
        if (!child || child->localName.size() <= suffix.size() ||
            child->localName.compare(child->localName.size() - suffix.size(), suffix.size(), suffix) != 0)
            continue;
        if (prop != nullptr) return true;
        prop = child;
    }
    if (!prop || dom.GetAttributeValue(targetId, property) || prop->children.size() != 1u) return true;
    const auto* brush = dom.GetElement(prop->children.front());
    if (!brush || (brush->localName != "LinearGradientBrush" && brush->localName != "RadialGradientBrush"))
        return true;

    const auto* list = exactChild(*brush, brush->localName + ".GradientStops");
    if (list && list->children.size() == 1u) {
        if (const auto* collection = exactChild(*list, "GradientStopCollection")) list = collection;
    }
    if (!list) list = brush;
    int index = 0;
    for (const auto id : list->children) {
        const auto* stop = dom.GetElement(id);
        if (!stop || stop->localName != "GradientStop" || index++ != stopIndex) continue;
        (void)dom.SetAttributeInPlace(id, attribute, value, nullptr);
        break;
    }
    return true;
}

[[nodiscard]] bool IsTransformSubPropertyName(std::string_view name) noexcept {
    return name == "ScaleX" || name == "ScaleY" ||
           name == "TranslateX" || name == "TranslateY" ||
           name == "Rotation" || name == "Angle" ||
           name == "SkewX" || name == "SkewY" ||
           name == "X" || name == "Y";
}

[[nodiscard]] std::string StripWpfParensPropertyPath(std::string_view propPath) {
    // Converts WPF/Noesis paths like "(UIElement.Opacity)",
    // "(Border.Background).(SolidColorBrush.Color)",
    // "(UIElement.RenderTransform).(ScaleTransform.ScaleX)"
    // into simplified dot-separated property segments ("Opacity", "Background.Color", "RenderTransform.ScaleX").
    propPath = TrimSv(propPath);
    if (propPath.empty()) return {};

    // Preserve attached properties like Canvas.Left / Grid.Row when wrapped directly as "(Canvas.Left)"
    if (propPath.size() >= 3u && propPath.front() == '(' && propPath.back() == ')' &&
        propPath.find('(', 1u) == std::string_view::npos) {
        const std::string_view inner = TrimSv(propPath.substr(1u, propPath.size() - 2u));
        if (inner.rfind("Canvas.", 0) == 0 || inner.rfind("Grid.", 0) == 0 ||
            inner.rfind("Panel.", 0) == 0 || inner.rfind("DockPanel.", 0) == 0) {
            return std::string(inner);
        }
    }

    std::string out;
    std::size_t pos = 0u;
    while (pos < propPath.size()) {
        if (propPath[pos] == '.') {
            ++pos;
            continue;
        }
        std::string_view seg;
        if (propPath[pos] == '(') {
            const std::size_t closeP = propPath.find(')', pos + 1u);
            if (closeP == std::string_view::npos) {
                seg = TrimSv(propPath.substr(pos + 1u));
                pos = propPath.size();
            } else {
                seg = TrimSv(propPath.substr(pos + 1u, closeP - (pos + 1u)));
                pos = closeP + 1u;
            }
            // Strip leading type qualifier inside parentheses, e.g. "UIElement.Opacity" -> "Opacity"
            const std::size_t dot = seg.rfind('.');
            if (dot != std::string_view::npos && dot + 1u < seg.size()) {
                seg = seg.substr(dot + 1u);
            }
        } else {
            const std::size_t nextSep = propPath.find_first_of(".(", pos);
            if (nextSep == std::string_view::npos) {
                seg = TrimSv(propPath.substr(pos));
                pos = propPath.size();
            } else {
                seg = TrimSv(propPath.substr(pos, nextSep - pos));
                pos = nextSep;
            }
        }
        if (!seg.empty()) {
            if (!out.empty()) out.push_back('.');
            out.append(seg.data(), seg.size());
        }
    }
    return out;
}

[[nodiscard]] bool EnsureElementHasTargetName(
    aero::XamlDomDocument& dom,
    std::int32_t targetElemId,
    std::string& outName,
    std::string* outError) {
    const auto* targetEl = dom.GetElement(targetElemId);
    if (!targetEl) {
        if (outError) *outError = "Invalid target element ID";
        return false;
    }
    if (const auto xn = dom.GetAttributeValue(targetElemId, "x:Name"); xn && !xn->empty()) {
        outName.assign(*xn);
        return true;
    }
    if (const auto nn = dom.GetAttributeValue(targetElemId, "Name"); nn && !nn->empty()) {
        outName.assign(*nn);
        return true;
    }
    std::string baseTag = targetEl->localName.empty() ? targetEl->rawName : targetEl->localName;
    if (!baseTag.empty()) {
        baseTag[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(baseTag[0])));
    } else {
        baseTag = "elem";
    }
    int suffix = 1;
    while (dom.FindElementByName(baseTag + "_" + std::to_string(suffix)) >= 0) {
        ++suffix;
    }
    outName = baseTag + "_" + std::to_string(suffix);
    return dom.SetAttributeInPlace(targetElemId, "x:Name", outName, outError);
}

[[nodiscard]] std::int32_t FindEnclosingVsmHostId(
    const aero::XamlDomDocument& dom,
    std::int32_t nodeId) noexcept {
    std::int32_t cur = nodeId;
    for (int depth = 0; depth < 32 && cur >= 0; ++depth) {
        const auto* el = dom.GetElement(cur);
        if (!el) break;
        const std::string tag = el->localName.empty() ? el->rawName : el->localName;
        if (tag == "VisualStateManager.VisualStateGroups" || el->rawName == "VisualStateManager.VisualStateGroups") {
            return el->parentId;
        }
        cur = el->parentId;
    }
    return -1;
}

} // namespace

// ============================================================================
// Wire Helpers & KeySpline / TrackKind Conversions
// ============================================================================

const char* XamlVsmAndStoryboardCodec::TrackValueKindToString(XamlTrackValueKind kind) noexcept {
    switch (kind) {
        case XamlTrackValueKind::Color: return "Color";
        case XamlTrackValueKind::DiscreteObject: return "Discrete";
        case XamlTrackValueKind::Double:
        default: return "Double";
    }
}

XamlTrackValueKind XamlVsmAndStoryboardCodec::ParseTrackValueKind(
    std::string_view kindStr,
    std::string_view targetProperty) noexcept {
    kindStr = TrimSv(kindStr);
    if (EqualsIgnoreCase(kindStr, "Color")) return XamlTrackValueKind::Color;
    if (EqualsIgnoreCase(kindStr, "Discrete") || EqualsIgnoreCase(kindStr, "DiscreteObject") || EqualsIgnoreCase(kindStr, "Object")) {
        return XamlTrackValueKind::DiscreteObject;
    }
    if (EqualsIgnoreCase(kindStr, "Double") || EqualsIgnoreCase(kindStr, "Float")) {
        return XamlTrackValueKind::Double;
    }
    if (targetProperty.find(".Color") != std::string_view::npos || aero::IsXamlBrushProperty(targetProperty)) {
        return XamlTrackValueKind::Color;
    }
    if (targetProperty == "Visibility" || aero::IsXamlBoolProperty(targetProperty) ||
        aero::LookupXamlEnumType(targetProperty) != nullptr) {
        return XamlTrackValueKind::DiscreteObject;
    }
    return XamlTrackValueKind::Double;
}

std::string XamlVsmAndStoryboardCodec::FormatKeySplineSpec(const XamlKeySpline& spline) {
    return FormatFixedFloat(spline.x1, 2) + "," +
           FormatFixedFloat(spline.y1, 2) + "," +
           FormatFixedFloat(spline.x2, 2) + "," +
           FormatFixedFloat(spline.y2, 2);
}

XamlKeySpline XamlVsmAndStoryboardCodec::ParseKeySplineSpec(std::string_view splineSpec) {
    XamlKeySpline sp{};
    std::vector<float> vals;
    std::size_t pos = 0u;
    while (pos <= splineSpec.size()) {
        std::size_t sep = splineSpec.find_first_of(", ", pos);
        if (sep == std::string_view::npos) sep = splineSpec.size();
        const std::string_view tok = TrimSv(splineSpec.substr(pos, sep - pos));
        if (!tok.empty()) {
            float v = 0.0f;
            if (TryParseStrictFloat(tok, v)) {
                vals.push_back(std::clamp(v, 0.0f, 1.0f));
            }
        }
        if (sep == splineSpec.size()) break;
        pos = sep + 1u;
    }
    if (vals.size() >= 4u) {
        // Guard against legacy all-zero uninitialized spline `(0,0,0,0)`
        const bool allZero = vals[0] == 0.0f && vals[1] == 0.0f && vals[2] == 0.0f && vals[3] == 0.0f;
        if (!allZero) {
            sp.x1 = vals[0];
            sp.y1 = vals[1];
            sp.x2 = vals[2];
            sp.y2 = vals[3];
        }
    }
    return sp;
}

std::string XamlVsmAndStoryboardCodec::FormatTrackKeysSpec(const XamlStoryboardTrack& track) {
    std::string out;
    for (std::size_t i = 0u; i < track.keyFrames.size(); ++i) {
        if (i > 0u) out.push_back(',');
        const float absTime = track.beginTimeSec + track.keyFrames[i].timeSec;
        out += FormatFixedFloat(absTime, 3) + ":" + track.keyFrames[i].value;
    }
    return out;
}

std::string XamlVsmAndStoryboardCodec::EncodeTracksSpec(const std::vector<XamlStoryboardTrack>& tracks) {
    std::string out;
    for (std::size_t i = 0u; i < tracks.size(); ++i) {
        if (i > 0u) out.push_back(';');
        const auto& tr = tracks[i];
        std::string relKeys;
        for (std::size_t k = 0u; k < tr.keyFrames.size(); ++k) {
            if (k > 0u) relKeys.push_back(',');
            relKeys += FormatFixedFloat(tr.keyFrames[k].timeSec, 3) + ":" + tr.keyFrames[k].value;
        }
        out += tr.targetName + "|" +
               tr.targetProperty + "|" +
               TrackValueKindToString(tr.valueKind) + "|" +
               FormatFixedFloat(tr.beginTimeSec, 3) + "|" +
               relKeys + "|" +
               FormatKeySplineSpec(tr.trackSpline);
    }
    return out;
}

std::vector<XamlStoryboardTrack> XamlVsmAndStoryboardCodec::DecodeTracksSpec(
    std::string_view tracksSpec,
    std::string_view defaultSplineSpec) {
    std::vector<XamlStoryboardTrack> tracks;
    const XamlKeySpline fallbackSpline = ParseKeySplineSpec(defaultSplineSpec);

    std::size_t pos = 0u;
    while (pos < tracksSpec.size()) {
        std::size_t semi = tracksSpec.find(';', pos);
        if (semi == std::string_view::npos) semi = tracksSpec.size();
        const std::string_view item = TrimSv(tracksSpec.substr(pos, semi - pos));
        pos = semi + 1u;
        if (item.empty()) continue;

        std::vector<std::string_view> fields;
        std::size_t fp = 0u;
        while (fp <= item.size()) {
            const std::size_t bar = item.find('|', fp);
            if (bar == std::string_view::npos) {
                fields.push_back(TrimSv(item.substr(fp)));
                break;
            }
            fields.push_back(TrimSv(item.substr(fp, bar - fp)));
            fp = bar + 1u;
        }
        if (fields.size() < 3u) continue;

        XamlStoryboardTrack tr;
        tr.targetName = std::string(fields[0]);
        tr.targetProperty = std::string(fields[1]);
        tr.valueKind = ParseTrackValueKind({}, tr.targetProperty);
        tr.trackSpline = fallbackSpline;

        bool explicitKind = false;
        bool parsedKeyList = false;
        std::vector<std::string_view> unconsumedScalars;

        for (std::size_t idx = 2u; idx < fields.size(); ++idx) {
            const std::string_view f = fields[idx];
            if (f.empty()) continue;

            if (!explicitKind &&
                (EqualsIgnoreCase(f, "Double") || EqualsIgnoreCase(f, "Color") ||
                 EqualsIgnoreCase(f, "Discrete") || EqualsIgnoreCase(f, "DiscreteObject"))) {
                tr.valueKind = ParseTrackValueKind(f, tr.targetProperty);
                explicitKind = true;
                continue;
            }

            // Keyframe list `t1:v1,t2:v2,...` (distinguished from `0:0:0.25` TimeSpan which has 2 colons and no comma)
            const std::size_t firstColon = f.find(':');
            const std::size_t secondColon = (firstColon != std::string_view::npos) ? f.find(':', firstColon + 1u) : std::string_view::npos;
            const bool isTimeSpanLiteral = (secondColon != std::string_view::npos && f.find(',') == std::string_view::npos);

            if (firstColon != std::string_view::npos && !isTimeSpanLiteral) {
                parsedKeyList = true;
                std::size_t kp = 0u;
                while (kp < f.size()) {
                    std::size_t comma = f.find(',', kp);
                    if (comma == std::string_view::npos) comma = f.size();
                    const std::string_view pairSv = TrimSv(f.substr(kp, comma - kp));
                    kp = comma + 1u;
                    const std::size_t cl = pairSv.find(':');
                    if (cl == std::string_view::npos) continue;
                    float kt = 0.0f;
                    (void)TryParseStrictFloat(pairSv.substr(0u, cl), kt);
                    const std::string kv(TrimSv(pairSv.substr(cl + 1u)));
                    XamlAnimationKeyFrame kf;
                    kf.timeSec = std::max(0.0f, kt);
                    kf.value = kv.empty() ? "0" : kv;
                    tr.keyFrames.push_back(std::move(kf));
                }
                continue;
            }

            // Spline `x1,y1,x2,y2` (3 commas, no colons)
            std::size_t commaCount = 0u;
            for (char ch : f) {
                if (ch == ',') ++commaCount;
            }
            if (commaCount == 3u && firstColon == std::string_view::npos) {
                tr.trackSpline = ParseKeySplineSpec(f);
                continue;
            }

            unconsumedScalars.push_back(f);
        }

        if (parsedKeyList) {
            std::string_view btSv;
            if (unconsumedScalars.size() == 1u) {
                btSv = unconsumedScalars[0];
            } else if (unconsumedScalars.size() >= 4u) {
                btSv = unconsumedScalars[3];
            }
            if (!btSv.empty()) {
                float bt = 0.0f;
                if (TryParseStrictFloat(btSv, bt)) {
                    tr.beginTimeSec = std::max(0.0f, bt);
                } else {
                    tr.beginTimeSec = std::max(0.0f, aero::ParseXamlDurationSeconds(btSv));
                }
            }
            std::sort(tr.keyFrames.begin(), tr.keyFrames.end(), [](const XamlAnimationKeyFrame& a, const XamlAnimationKeyFrame& b) {
                return a.timeSec < b.timeSec;
            });
            // If keyframe times were serialized as absolute timeline times >= beginTimeSec and first key > 0 with explicit beginTime == 0, keep as-is;
            // if explicit beginTime > 0 and all keyframe times >= beginTimeSec, normalize relative to beginTimeSec when first key == beginTimeSec.
            if (tr.beginTimeSec > 1e-4f && !tr.keyFrames.empty() &&
                std::fabs(tr.keyFrames.front().timeSec - tr.beginTimeSec) < 1e-3f) {
                for (auto& kf : tr.keyFrames) {
                    kf.timeSec = std::max(0.0f, kf.timeSec - tr.beginTimeSec);
                }
            }
        } else if (unconsumedScalars.size() >= 3u) {
            // Legacy 5-field format: `target|prop|from|to|dur[|beginTime]`
            const std::string fromVal(unconsumedScalars[0]);
            const std::string toVal(unconsumedScalars[1]);
            float durSec = 0.25f;
            if (!TryParseStrictFloat(unconsumedScalars[2], durSec)) {
                durSec = aero::ParseXamlDurationSeconds(unconsumedScalars[2]);
            }
            durSec = std::max(0.01f, durSec);
            if (unconsumedScalars.size() >= 4u) {
                float bt = 0.0f;
                if (TryParseStrictFloat(unconsumedScalars[3], bt)) tr.beginTimeSec = std::max(0.0f, bt);
            }
            XamlAnimationKeyFrame k0;
            k0.timeSec = 0.0f;
            k0.value = fromVal;
            XamlAnimationKeyFrame k1;
            k1.timeSec = durSec;
            k1.value = toVal;
            tr.keyFrames = {std::move(k0), std::move(k1)};
            if (!explicitKind && IsColorPropertyOrValue(tr.targetProperty, fromVal)) {
                tr.valueKind = XamlTrackValueKind::Color;
            }
        }

        if (tr.keyFrames.empty()) continue;

        for (auto& kf : tr.keyFrames) {
            kf.keySpline = tr.trackSpline;
            if (tr.valueKind == XamlTrackValueKind::DiscreteObject) {
                kf.interp = XamlKeyFrameInterpKind::Discrete;
            } else if (IsSplineDefaultLinearOrUnset(tr.trackSpline)) {
                kf.interp = XamlKeyFrameInterpKind::Linear;
            } else {
                kf.interp = XamlKeyFrameInterpKind::Spline;
            }
        }
        tracks.push_back(std::move(tr));
    }
    return tracks;
}

// ============================================================================
// Storyboard DOM Parsing, Emission & Upsert
// ============================================================================

namespace {

using StoryDom = aero::XamlDomDocument;
using StoryNode = aero::XamlDomElement;
using Codec = XamlVsmAndStoryboardCodec;

std::string_view TagOf(const StoryNode& node) {
    return node.localName.empty() ? node.rawName : node.localName;
}

std::string_view NameOf(const StoryDom& dom, std::int32_t id) {
    return dom.GetAttributeValue(id, "x:Name").value_or(dom.GetAttributeValue(id, "Name").value_or(""));
}

bool IsResourceStoryboardOwner(const StoryNode* owner) {
    if (!owner) return false;
    const auto tag = TagOf(*owner);
    return tag == "ResourceDictionary" || (tag.size() >= 10u && tag.substr(tag.size() - 10u) == ".Resources");
}

std::string_view StoryName(const StoryDom& dom, const StoryNode& node) {
    if (auto k = dom.GetAttributeValue(node.id, "x:Key")) return *k;
    if (const auto n = NameOf(dom, node.id); !n.empty()) return n;
    auto* parent = dom.GetElement(node.parentId);
    if (parent && TagOf(*parent) == "VisualState.Storyboard") parent = dom.GetElement(parent->parentId);
    return parent && TagOf(*parent) == "VisualState" ? NameOf(dom, parent->id) : std::string_view{};
}

} // namespace

std::vector<XamlStoryboardSpec> XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(
    const aero::XamlDomDocument& dom) {
    std::vector<XamlStoryboardSpec> out;

    for (const auto& el : dom.Elements()) {
        const std::string sbTag = el.localName.empty() ? el.rawName : el.localName;
        if (sbTag != "Storyboard") continue;

        XamlStoryboardSpec spec;
        const auto name = StoryName(dom, el);
        if (name.empty()) continue;
        spec.name = name;
        spec.elementId = el.id;
        spec.scopeElementId = xaml_ops::NameScopeOf(dom, el.id);
        if (const auto duration = dom.GetAttributeValue(el.id, "Duration")) {
            spec.explicitDurationSec = std::max(0.f, aero::ParseXamlDurationSeconds(*duration));
        }
        auto* owner = dom.GetElement(el.parentId);
        if (owner && TagOf(*owner) == "VisualState.Storyboard") owner = dom.GetElement(owner->parentId);
        if (owner && TagOf(*owner) == "VisualState") {
            spec.visualStateName = NameOf(dom, owner->id);
            spec.visualStateElementId = owner->id;
            if (const auto* group = dom.GetElement(owner->parentId);
                group && TagOf(*group) == "VisualStateGroup") spec.visualStateGroup = NameOf(dom, group->id);
        } else {
            spec.resourceStoryboard = IsResourceStoryboardOwner(owner);
        }
        if (const auto ar = dom.GetAttributeValue(el.id, "AutoReverse")) {
            spec.autoReverse = EqualsIgnoreCase(*ar, "True");
        }
        if (const auto rb = dom.GetAttributeValue(el.id, "RepeatBehavior")) {
            spec.repeatForever = EqualsIgnoreCase(*rb, "Forever");
        }

        for (std::int32_t tlId : el.children) {
            const auto* tl = dom.GetElement(tlId);
            if (!tl) continue;
            const std::string tlTag = tl->localName.empty() ? tl->rawName : tl->localName;

            XamlStoryboardTrack track;
            track.storyboardName = spec.name;
            track.elementId = tlId;
            if (const auto tn = dom.GetAttributeValue(tlId, "Storyboard.TargetName")) {
                track.targetName.assign(*tn);
            } else if (const auto tn2 = dom.GetAttributeValue(tlId, "TargetName")) {
                track.targetName.assign(*tn2);
            }
            if (const auto tp = dom.GetAttributeValue(tlId, "Storyboard.TargetProperty")) {
                track.targetProperty.assign(*tp);
            } else if (const auto tp2 = dom.GetAttributeValue(tlId, "TargetProperty")) {
                track.targetProperty.assign(*tp2);
            }
            if (const auto bt = dom.GetAttributeValue(tlId, "BeginTime")) {
                track.beginTimeSec = std::max(0.0f, aero::ParseXamlDurationSeconds(*bt));
            }
            if (const auto ar = dom.GetAttributeValue(tlId, "AutoReverse")) {
                track.autoReverse = EqualsIgnoreCase(*ar, "True");
            }
            if (const auto rb = dom.GetAttributeValue(tlId, "RepeatBehavior")) {
                track.repeatForever = EqualsIgnoreCase(*rb, "Forever");
            }

            if (tlTag == "DoubleAnimation" || tlTag == "ColorAnimation") {
                track.valueKind = (tlTag == "ColorAnimation") ? XamlTrackValueKind::Color : XamlTrackValueKind::Double;
                const std::string defVal = (tlTag == "ColorAnimation") ? "#FFFFFFFF" : "0";
                const std::string fromStr = dom.GetAttributeValue(tlId, "From").has_value()
                    ? std::string(*dom.GetAttributeValue(tlId, "From"))
                    : defVal;
                const std::string toStr = dom.GetAttributeValue(tlId, "To").has_value()
                    ? std::string(*dom.GetAttributeValue(tlId, "To"))
                    : fromStr;
                float durSec = 0.25f;
                if (const auto dAttr = dom.GetAttributeValue(tlId, "Duration")) {
                    durSec = std::max(0.0f, aero::ParseXamlDurationSeconds(*dAttr));
                }
                if (dom.GetAttributeValue(tlId, "From").has_value() && durSec > 1e-4f) {
                    XamlAnimationKeyFrame k0;
                    k0.timeSec = 0.0f;
                    k0.value = fromStr;
                    k0.interp = XamlKeyFrameInterpKind::Linear;
                    track.keyFrames.push_back(std::move(k0));
                }
                XamlAnimationKeyFrame k1;
                k1.timeSec = durSec;
                k1.value = toStr;
                k1.interp = XamlKeyFrameInterpKind::Easing;
                track.keyFrames.push_back(std::move(k1));
                spec.tracks.push_back(std::move(track));
            } else if (tlTag == "DoubleAnimationUsingKeyFrames" ||
                       tlTag == "ColorAnimationUsingKeyFrames" ||
                       tlTag == "ObjectAnimationUsingKeyFrames") {
                if (tlTag == "ColorAnimationUsingKeyFrames") {
                    track.valueKind = XamlTrackValueKind::Color;
                } else if (tlTag == "ObjectAnimationUsingKeyFrames") {
                    track.valueKind = XamlTrackValueKind::DiscreteObject;
                } else {
                    track.valueKind = XamlTrackValueKind::Double;
                }

                for (std::int32_t kfId : tl->children) {
                    const auto* kfEl = dom.GetElement(kfId);
                    if (!kfEl) continue;
                    const std::string kfTag = kfEl->localName.empty() ? kfEl->rawName : kfEl->localName;
                    if (kfTag.find("KeyFrame") == std::string::npos) continue;

                    XamlAnimationKeyFrame kf;
                    if (const auto ktAttr = dom.GetAttributeValue(kfId, "KeyTime")) {
                        kf.timeSec = std::max(0.0f, aero::ParseXamlDurationSeconds(*ktAttr));
                    }
                    if (const auto valAttr = dom.GetAttributeValue(kfId, "Value")) {
                        kf.value.assign(*valAttr);
                    }
                    if (kfTag.find("Spline") != std::string::npos) {
                        kf.interp = XamlKeyFrameInterpKind::Spline;
                        if (const auto ksAttr = dom.GetAttributeValue(kfId, "KeySpline")) {
                            kf.keySpline = ParseKeySplineSpec(*ksAttr);
                            track.trackSpline = kf.keySpline;
                        }
                    } else if (kfTag.find("Discrete") != std::string::npos) {
                        kf.interp = XamlKeyFrameInterpKind::Discrete;
                    } else if (kfTag.find("Linear") != std::string::npos) {
                        kf.interp = XamlKeyFrameInterpKind::Linear;
                    } else {
                        kf.interp = XamlKeyFrameInterpKind::Easing;
                        // Inspect optional <EasingDoubleKeyFrame.EasingFunction> child
                        for (std::int32_t subId : kfEl->children) {
                            const auto* sub = dom.GetElement(subId);
                            if (!sub || sub->children.empty()) continue;
                            if (const auto* easeNode = dom.GetElement(sub->children.front())) {
                                kf.easingTypeName = easeNode->localName.empty() ? easeNode->rawName : easeNode->localName;
                                if (const auto em = dom.GetAttributeValue(easeNode->id, "EasingMode")) {
                                    kf.easingMode.assign(*em);
                                }
                            }
                        }
                    }
                    track.keyFrames.push_back(std::move(kf));
                }
                if (!track.keyFrames.empty()) {
                    spec.tracks.push_back(std::move(track));
                }
            }
        }

        float naturalDuration = 0.f;
        for (const auto& track : spec.tracks) {
            float trackEnd = 0.f;
            for (const auto& key : track.keyFrames) trackEnd = std::max(trackEnd, key.timeSec);
            if (const auto duration = dom.GetAttributeValue(track.elementId, "Duration")) {
                const auto sec = aero::ParseXamlDurationSeconds(*duration);
                if (sec > 0.f) trackEnd = sec;
            }
            naturalDuration = std::max(naturalDuration, track.beginTimeSec + trackEnd * (track.autoReverse ? 2.f : 1.f));
        }
        spec.durationSec = spec.explicitDurationSec > 0.f ? spec.explicitDurationSec : naturalDuration;
        if (!spec.tracks.empty() || spec.resourceStoryboard || spec.visualStateElementId >= 0) {
            out.push_back(std::move(spec));
        }
    }
    return out;
}

std::vector<XamlStoryboardTrack> XamlVsmAndStoryboardCodec::ParseAllTracksFromDom(
    const aero::XamlDomDocument& dom) {
    std::vector<XamlStoryboardTrack> all;
    for (auto& sb : ParseStoryboardsFromDom(dom)) {
        for (auto& tr : sb.tracks) {
            all.push_back(std::move(tr));
        }
    }
    return all;
}

namespace {

std::string EmitFrameXml(XamlTrackValueKind kind, const XamlAnimationKeyFrame& kf,
                         std::size_t i, std::size_t count) {
    const bool isColor = kind == XamlTrackValueKind::Color;
    const bool isDiscrete = kind == XamlTrackValueKind::DiscreteObject;
    std::string out;
    const std::string ktStr = FormatDurationTimeSpan(kf.timeSec);
    const std::string valEsc = aero::EncodeXmlAttributeValue(kf.value, '"');

    if (isDiscrete) {
        out += "        <DiscreteObjectKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
    } else if (isColor) {
        if (kf.interp == XamlKeyFrameInterpKind::Linear || i == 0u) {
            out += "        <LinearColorKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
        } else {
            out += "        <EasingColorKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
        }
    } else {
        if (i == 0u && kf.timeSec <= 1e-4f && count > 1u) {
            out += "        <LinearDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
        } else if (kf.interp == XamlKeyFrameInterpKind::Linear) {
            out += "        <LinearDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
        } else if (kf.interp == XamlKeyFrameInterpKind::Discrete) {
            out += "        <DiscreteDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
        } else if (kf.interp == XamlKeyFrameInterpKind::Spline) {
            out += "        <SplineDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc +
                   "\" KeySpline=\"" + XamlVsmAndStoryboardCodec::FormatKeySplineSpec(kf.keySpline) + "\"/>\n";
        } else {
            out += "        <EasingDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\">\n";
            const std::string easeTag = kf.easingTypeName.empty() ? "CubicEase" : kf.easingTypeName;
            const std::string easeMode = kf.easingMode.empty() ? "EaseOut" : kf.easingMode;
            out += "            <EasingDoubleKeyFrame.EasingFunction>\n";
            out += "                <" + easeTag + " EasingMode=\"" + easeMode + "\"/>\n";
            out += "            </EasingDoubleKeyFrame.EasingFunction>\n";
            out += "        </EasingDoubleKeyFrame>\n";
        }
    }
    return out;
}

std::string EmitTrackXml(const XamlStoryboardTrack& tr) {
    std::string out;
    const bool isColor = (tr.valueKind == XamlTrackValueKind::Color);
    const bool isDiscrete = (tr.valueKind == XamlTrackValueKind::DiscreteObject);

    const std::string tlTag = isDiscrete
        ? "ObjectAnimationUsingKeyFrames"
        : (isColor ? "ColorAnimationUsingKeyFrames" : "DoubleAnimationUsingKeyFrames");
    const std::string animProp = ToAnimatablePropertyPath(tr.targetProperty, isColor);

    out += "    <" + tlTag;
    if (!tr.targetName.empty()) {
        out += " Storyboard.TargetName=\"" + aero::EncodeXmlAttributeValue(tr.targetName, '"') + "\"";
    }
    out += " Storyboard.TargetProperty=\"" + aero::EncodeXmlAttributeValue(animProp, '"') + "\"";
    if (tr.beginTimeSec > 1e-4f) {
        out += " BeginTime=\"" + FormatDurationTimeSpan(tr.beginTimeSec) + "\"";
    }
    if (tr.autoReverse) out += " AutoReverse=\"True\"";
    if (tr.repeatForever) out += " RepeatBehavior=\"Forever\"";
    out += ">\n";

    for (std::size_t i = 0; i < tr.keyFrames.size(); ++i) {
        out += EmitFrameXml(tr.valueKind, tr.keyFrames[i], i, tr.keyFrames.size());
    }
    out += "    </" + tlTag + ">\n";
    return out;
}

} // namespace

std::string XamlVsmAndStoryboardCodec::EmitStoryboardXml(
    const XamlStoryboardSpec& spec,
    bool includeResourceKey) {
    std::string out = "<Storyboard";
    if (includeResourceKey && !spec.name.empty()) {
        out += " x:Key=\"" + aero::EncodeXmlAttributeValue(spec.name, '"') + "\"";
    }
    if (spec.autoReverse) out += " AutoReverse=\"True\"";
    if (spec.repeatForever) out += " RepeatBehavior=\"Forever\"";
    out += ">\n";

    for (const auto& tr : spec.tracks) {
        if (!tr.keyFrames.empty()) out += EmitTrackXml(tr);
    }

    out += "</Storyboard>";
    return out;
}

namespace {

bool StoryError(std::string* outError, std::string_view description) {
    if (outError) *outError = description;
    return false;
}

// The target's namescope, not the first matching key in document order,
// determines which Storyboard owns the edit. Never guess among duplicates.
bool LocateStoryboard(const StoryDom& dom, std::string_view name, std::int32_t scope,
                      std::int32_t& id, std::string* error, bool resourceOnly = false) {
    id = -1;
    for (const auto& node : dom.Elements()) {
        if (TagOf(node) != "Storyboard" || (!name.empty() && StoryName(dom, node) != name)) continue;
        if (resourceOnly && !IsResourceStoryboardOwner(dom.GetElement(node.parentId))) continue;
        if (scope >= 0 && xaml_ops::NameScopeOf(dom, node.id) != scope) continue;
        if (id >= 0) return StoryError(error, "Ambiguous storyboard name in this scope");
        id = node.id;
    }
    return true;
}

enum class StoryEdit { Record, Remove, Commit, State };

bool PatchTimeline(StoryDom& dom, std::int32_t timelineId, const XamlStoryboardTrack& input,
                   StoryEdit edit, float eps, std::string* error) {
    const auto& node = *dom.GetElement(timelineId);
    const auto tag = TagOf(node);
    const bool simple = tag == "DoubleAnimation" || tag == "ColorAnimation";
    const bool color = tag == "ColorAnimation" || tag == "ColorAnimationUsingKeyFrames";
    const bool discrete = tag == "ObjectAnimationUsingKeyFrames";
    if (!simple && !color && !discrete && tag != "DoubleAnimationUsingKeyFrames") {
        return StoryError(error, "Cannot safely edit this animation type");
    }
    if (edit != StoryEdit::Remove && (color != (input.valueKind == XamlTrackValueKind::Color) ||
        discrete != (input.valueKind == XamlTrackValueKind::DiscreteObject))) {
        return StoryError(error, "Keyframe type does not match the authored animation");
    }

    // UI keys are absolute. Keep BeginTime, authored precision and all
    // unrelated attributes/children intact instead of round-tripping the wire model.
    const auto beginLiteral = dom.GetAttributeValue(timelineId, "BeginTime").value_or("0");
    const auto isTime = [](std::string_view s) {
        return !s.empty() && s.find_first_not_of("0123456789.:") == std::string_view::npos;
    };
    if (!isTime(beginLiteral)) return StoryError(error, "Unsupported animation BeginTime");
    const float begin = aero::ParseXamlDurationSeconds(beginLiteral);
    struct Frame { std::int32_t id; float time; const char* attr; bool touched = false; };
    std::vector<Frame> existing;
    if (simple) {
        const auto duration = dom.GetAttributeValue(timelineId, "Duration").value_or("0:0:0.25");
        if (!isTime(duration) || !dom.FindAttribute(timelineId, "To") || dom.FindAttribute(timelineId, "By")) {
            return StoryError(error, "Cannot safely edit an implicit animation endpoint");
        }
        const float span = aero::ParseXamlDurationSeconds(duration);
        if (span > 1e-4f && dom.FindAttribute(timelineId, "From")) existing.push_back({timelineId, begin, "From"});
        existing.push_back({timelineId, begin + span, "To"});
    } else {
        for (auto id : node.children) {
            const auto* child = dom.GetElement(id);
            const auto kt = dom.GetAttributeValue(id, "KeyTime");
            if (!child || TagOf(*child).find("KeyFrame") == std::string_view::npos ||
                !kt || !isTime(*kt) || !dom.FindAttribute(id, "Value")) {
                return StoryError(error, "Cannot safely edit an implicit or complex keyframe");
            }
            existing.push_back({id, begin + aero::ParseXamlDurationSeconds(*kt), "Value"});
        }
    }

    std::vector<aero::XamlTextPatch> patches;
    auto change = [&](std::int32_t id, const char* attr, const std::string& value) {
        if (dom.GetAttributeValue(id, attr) == value) return true;
        auto patch = dom.BuildSetAttributePatch(id, attr, value);
        if (patch) patches.push_back(std::move(*patch));
        return patch.has_value();
    };
    std::vector<XamlAnimationKeyFrame> insert;
    for (std::size_t i = 0; i < input.keyFrames.size(); ++i) {
        const auto& key = input.keyFrames[i];
        const float time = input.beginTimeSec + key.timeSec;
        Frame* match = nullptr;
        if (edit == StoryEdit::State && !existing.empty()) {
            match = &existing.back();
        } else if (edit == StoryEdit::Commit && existing.size() == input.keyFrames.size()) {
            match = &existing[i]; // Dope-sheet retiming preserves interpolation and easing nodes.
        } else {
            for (auto& frame : existing) {
                if (std::fabs(frame.time - time) > eps) continue;
                if (match) return StoryError(error, "Ambiguous keyframe time");
                match = &frame;
            }
        }
        if (edit == StoryEdit::Remove) {
            if (!match) return StoryError(error, "No matching keyframe");
            if (simple && existing.size() > 1) return StoryError(error, "Cannot remove one endpoint of a From/To animation");
            return dom.RemoveElementInPlace(existing.size() == 1 ? timelineId : match->id, error);
        }
        if (!match) {
            if (time < begin - eps) return StoryError(error, "New key precedes this animation's BeginTime");
            if (simple) {
                // A third point needs keyframe syntax. Only promote plain, explicit
                // linear endpoints: never discard easing functions, By or bindings.
                if (!node.isSelfClosing || !node.prefix.empty() || !dom.FindAttribute(timelineId, "Duration") ||
                    dom.FindAttribute(timelineId, "EasingFunction") || time > existing.back().time + eps) {
                    return StoryError(error, "This From/To animation cannot be safely converted to keyframes");
                }
                std::string xml = "<" + node.rawName + "UsingKeyFrames";
                for (const auto& attr : node.attributes) {
                    if (attr.rawName == "From" || attr.rawName == "To") continue;
                    xml += " " + dom.SourceText().substr(attr.fullSpan.startOffset, attr.fullSpan.Length());
                }
                xml += ">\n";
                for (const auto& endpoint : existing) {
                    XamlAnimationKeyFrame frame;
                    frame.timeSec = endpoint.time - begin;
                    frame.value = *dom.GetAttributeValue(timelineId, endpoint.attr);
                    if (!frame.value.empty() && frame.value.front() == '{') {
                        return StoryError(error, "Cannot promote a bound animation endpoint");
                    }
                    frame.interp = XamlKeyFrameInterpKind::Linear;
                    xml += EmitFrameXml(input.valueKind, frame, 0, existing.size());
                }
                xml += "</" + node.rawName + "UsingKeyFrames>";
                auto text = dom.SourceText();
                text.replace(node.fullSpan.startOffset, node.fullSpan.Length(), xml);
                if (!StoryDom::Parse(text, dom, error)) return false;
                return PatchTimeline(dom, timelineId, input, edit, eps, error);
            }
            auto added = key;
            added.timeSec = std::max(0.f, time - begin);
            insert.push_back(std::move(added));
            continue;
        }
        if (match->touched) return StoryError(error, "Duplicate key in storyboard data");
        match->touched = true;
        if (!change(match->id, match->attr, key.value)) return false;
        if (edit != StoryEdit::Commit) continue;
        if (std::fabs(time - match->time) > eps) {
            if (simple || time < begin - eps) return StoryError(error, "Cannot retime this animation without changing its timing model");
            if (!change(match->id, "KeyTime", FormatDurationTimeSpan(time - begin))) return false;
        }
    }
    if (edit == StoryEdit::Commit) {
        for (auto& frame : existing) {
            if (frame.touched) continue;
            if (simple || !insert.empty()) return StoryError(error, "Ambiguous bulk keyframe edit; apply one time change at a time");
            const auto* el = dom.GetElement(frame.id);
            patches.push_back({el->fullSpan.startOffset, el->fullSpan.Length(), {}});
        }
    }
    if (!patches.empty()) {
        auto text = StoryDom::ApplyPatches(dom.SourceText(), std::move(patches));
        if (!StoryDom::Parse(text, dom, error)) return false;
    }
    for (const auto& key : insert) {
        const auto* current = dom.GetElement(timelineId);
        std::size_t pos = 0;
        for (auto id : current->children) {
            if (aero::ParseXamlDurationSeconds(dom.GetAttributeValue(id, "KeyTime").value_or("0")) > key.timeSec) break;
            ++pos;
        }
        auto xml = EmitFrameXml(input.valueKind, key, pos, current->children.size() + 1);
        if (!xaml_ops::InsertChildAtIndexInPlace(dom, timelineId, pos, TrimSv(xml), 4u, error)) return false;
    }
    return true;
}

bool WriteTrack(StoryDom& dom, std::int32_t storyboardId, const XamlStoryboardTrack& input,
                StoryEdit edit, float epsilon, std::string* error) {
    auto* sb = dom.GetElement(storyboardId);
    if (!sb || input.keyFrames.empty()) return StoryError(error, "Invalid storyboard or empty track");
    std::int32_t matched = -1;
    for (auto id : sb->children) {
        auto target = dom.GetAttributeValue(id, "Storyboard.TargetName").value_or(dom.GetAttributeValue(id, "TargetName").value_or(""));
        auto prop = dom.GetAttributeValue(id, "Storyboard.TargetProperty").value_or(dom.GetAttributeValue(id, "TargetProperty").value_or(""));
        if (target != input.targetName ||
            !(Codec::DoesTargetPropertyMatchAttr(prop, input.targetProperty) ||
              StripWpfParensPropertyPath(prop) == StripWpfParensPropertyPath(input.targetProperty))) continue;
        if (matched >= 0) return StoryError(error, "Multiple timelines target this property");
        matched = id;
    }
    if (matched >= 0) return PatchTimeline(dom, matched, input, edit, epsilon, error);
    if (edit == StoryEdit::Remove) return StoryError(error, "No matching storyboard track");
    return InsertMultilineChildClean(dom, storyboardId, EmitTrackXml(input), false, error);
}

bool WriteStoryboard(StoryDom& dom, const std::string& name, const std::vector<XamlStoryboardTrack>& tracks,
                     std::int32_t scope, StoryEdit edit, float epsilon, std::string* error,
                     bool resourceOnly = false) {
    if (tracks.empty() || dom.RootElementId() < 0) return StoryError(error, "Empty storyboard or document");
    std::int32_t sb = -1;
    if (!LocateStoryboard(dom, name, scope, sb, error, resourceOnly)) return false;
    if (sb >= 0) {
        for (const auto& tr : tracks) {
            if (!WriteTrack(dom, sb, tr, edit, epsilon, error)) return false;
        }
        return true;
    }
    if (edit == StoryEdit::Remove) return StoryError(error, "No matching storyboard");
    const auto rootId = scope < 0 ? dom.RootElementId() : scope;
    const auto* rootEl = dom.GetElement(rootId);
    if (!rootEl) return StoryError(error, "Invalid storyboard scope");
    XamlStoryboardSpec spec;
    spec.name = name;
    spec.tracks = tracks;
    const auto sbXml = Codec::EmitStoryboardXml(spec);
    if (TagOf(*rootEl) == "ResourceDictionary") {
        return InsertMultilineChildClean(dom, rootId, sbXml, false, error);
    }
    const std::string resPropTag = rootEl->rawName + ".Resources";
    for (auto chId : rootEl->children) {
        const auto* ch = dom.GetElement(chId);
        if (!ch || ch->rawName != resPropTag) continue;
        if (ch->children.size() == 1 && TagOf(*dom.GetElement(ch->children.front())) == "ResourceDictionary") {
            chId = ch->children.front();
            if (dom.FindAttribute(chId, "Source")) return StoryError(error, "Cannot add a storyboard to an external dictionary");
        }
        return InsertMultilineChildClean(dom, chId, sbXml, false, error);
    }
    const std::string block = "<" + resPropTag + ">\n    " + IndentSubsequentLines(sbXml, 4u) + "\n</" + resPropTag + ">";
    return InsertMultilineChildClean(dom, rootId, block, true, error);
}

bool EditFrame(StoryDom& dom, std::string_view storyboardName, std::int32_t targetId,
               std::string_view property, float time, std::string_view value,
               StoryEdit edit, float epsilon, std::string* error, bool resourceOnly) {
    const auto scope = xaml_ops::NameScopeOf(dom, targetId);
    property = TrimSv(property);
    if (scope < 0 || property.empty()) return StoryError(error, "Invalid storyboard target or property");
    StoryDom working = dom;
    XamlStoryboardTrack track;
    track.targetName = NameOf(working, targetId);
    if (track.targetName.empty()) {
        if (edit == StoryEdit::Remove) return StoryError(error, "Target element has no name");
        if (!EnsureElementHasTargetName(working, targetId, track.targetName, error)) return false;
    }
    track.storyboardName = TrimSv(storyboardName);
    if (track.storyboardName.empty() && edit != StoryEdit::Remove) track.storyboardName = "Normal_Transition";
    const bool color = IsColorPropertyOrValue(property, value);
    float number = 0.f;
    track.valueKind = color ? XamlTrackValueKind::Color : (TryParseStrictFloat(value, number)
        ? XamlTrackValueKind::Double : XamlTrackValueKind::DiscreteObject);
    track.targetProperty = ToAnimatablePropertyPath(property, color);
    XamlAnimationKeyFrame key;
    key.timeSec = std::max(0.f, time);
    key.value = value;
    if (property.find("CompositeTransform3D.") != std::string_view::npos)
        key.interp = XamlKeyFrameInterpKind::Linear;
    track.keyFrames.push_back(std::move(key));
    for (const auto& node : working.Elements()) {
        if (node.id != targetId && NameOf(working, node.id) == track.targetName &&
            xaml_ops::NameScopeOf(working, node.id) == scope) {
            return StoryError(error, "Duplicate storyboard target name in this scope");
        }
    }
    if (!WriteStoryboard(working, track.storyboardName, {track}, scope, edit, std::max(0.001f, epsilon), error, resourceOnly)) return false;
    dom = std::move(working);
    return true;
}

} // namespace

bool XamlVsmAndStoryboardCodec::UpsertStoryboardInDom(
    aero::XamlDomDocument& dom, std::string_view storyboardName,
    const std::vector<XamlStoryboardTrack>& tracks, std::string* outError, std::int32_t scope) {
    const std::string name(TrimSv(storyboardName).empty() ? "Normal_Transition" : TrimSv(storyboardName));
    auto working = dom;
    if (!WriteStoryboard(working, name, tracks, scope, StoryEdit::Commit, 0.00051f, outError)) return false;
    dom = std::move(working);
    return true;
}

bool XamlVsmAndStoryboardCodec::CommitTimelineDraft(
    StoryDom& dom, std::int32_t boardId, std::int32_t stateId,
    std::string_view name, std::int32_t scope,
    const std::vector<XamlStoryboardTrack>& changes,
    const std::vector<std::int32_t>& removals, std::string* error) {
    if (changes.empty() && removals.empty()) return StoryError(error, "No timeline changes");
    auto working = dom;
    if (boardId < 0) {
        if (!removals.empty() || changes.empty()) return StoryError(error, "No authored timeline to remove");
        if (stateId < 0) {
            const std::string resourceName(TrimSv(name).empty() ? "Normal_Transition" : TrimSv(name));
            if (!WriteStoryboard(working, resourceName, changes, scope, StoryEdit::Commit, 0.00051f, error, true)) return false;
            dom = std::move(working);
            return true;
        }
        const auto* state = working.GetElement(stateId);
        if (!state || TagOf(*state) != "VisualState" || xaml_ops::NameScopeOf(working, stateId) != scope)
            return StoryError(error, "The selected VisualState has changed");
        for (auto childId : state->children) {
            const auto* child = working.GetElement(childId);
            if (child && (TagOf(*child) == "Storyboard" || TagOf(*child) == "VisualState.Storyboard"))
                return StoryError(error, "The VisualState already owns a storyboard");
        }
        XamlStoryboardSpec spec;
        spec.tracks = changes;
        if (!InsertMultilineChildClean(working, stateId, EmitStoryboardXml(spec, false), false, error)) return false;
        dom = std::move(working);
        return true;
    }

    const auto* board = working.GetElement(boardId);
    if (!board || TagOf(*board) != "Storyboard" || xaml_ops::NameScopeOf(working, boardId) != scope)
        return StoryError(error, "The selected storyboard has changed");
    const auto original = ParseStoryboardsFromDom(dom);
    const auto match = std::find_if(original.begin(), original.end(),
        [boardId](const auto& candidate) { return candidate.elementId == boardId; });
    if (match == original.end()) return StoryError(error, "No editable storyboard at this selection");
    const auto isEditableTrack = [&](std::int32_t id) {
        return std::any_of(match->tracks.begin(), match->tracks.end(),
                           [id](const auto& authored) { return authored.elementId == id; });
    };

    // Apply updates from later source positions first. Inserting/removing keys
    // can change element IDs; earlier track IDs remain valid up to their patch.
    std::vector<std::int32_t> affected = removals;
    for (const auto& change : changes) if (change.elementId >= 0) affected.push_back(change.elementId);
    std::sort(affected.begin(), affected.end(), std::greater<std::int32_t>());
    if (std::adjacent_find(affected.begin(), affected.end()) != affected.end())
        return StoryError(error, "A track was edited twice");
    for (const auto id : affected) {
        const auto* track = working.GetElement(id);
        if (!track || track->parentId != boardId || !isEditableTrack(id))
            return StoryError(error, "A changed track is missing or source-only");
        const auto change = std::find_if(changes.begin(), changes.end(),
                                         [id](const auto& entry) { return entry.elementId == id; });
        if (change == changes.end()) {
            if (!working.RemoveElementInPlace(id, error)) return false;
        } else {
            const auto authored = std::find_if(match->tracks.begin(), match->tracks.end(),
                                              [id](const auto& entry) { return entry.elementId == id; });
            const auto canUseDraftWire = [](const XamlAnimationKeyFrame& key) {
                return key.value.find_first_of("{|;,") == std::string::npos;
            };
            if (authored == match->tracks.end() ||
                !std::all_of(authored->keyFrames.begin(), authored->keyFrames.end(), canUseDraftWire)) {
                return StoryError(error, "A bound or complex keyframe value requires XAML source editing.");
            }
            if (!PatchTimeline(working, id, *change, StoryEdit::Commit, 0.00051f, error)) return false;
        }
    }
    for (const auto& change : changes) {
        if (change.elementId >= 0) continue;
        const auto current = ParseStoryboardsFromDom(working);
        const auto updated = std::find_if(current.begin(), current.end(), [boardId](const auto& candidate) {
            return candidate.elementId == boardId;
        });
        if (updated != current.end() && std::any_of(updated->tracks.begin(), updated->tracks.end(), [&](const auto& track) {
                return track.targetName == change.targetName &&
                    (DoesTargetPropertyMatchAttr(track.targetProperty, change.targetProperty) ||
                     StripWpfParensPropertyPath(track.targetProperty) == StripWpfParensPropertyPath(change.targetProperty));
            })) return StoryError(error, "This element already has an animation for that property");
        if (!InsertMultilineChildClean(working, boardId, EmitTrackXml(change), false, error)) return false;
    }
    dom = std::move(working);
    return true;
}

bool XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
    aero::XamlDomDocument& dom, std::string_view name, std::int32_t target,
    std::string_view prop, float time, std::string_view value, float eps, std::string* error, bool resourceOnly) {
    return EditFrame(dom, name, target, prop, time, value, StoryEdit::Record, eps, error, resourceOnly);
}

bool XamlVsmAndStoryboardCodec::RemoveStoryboardKeyframe(
    aero::XamlDomDocument& dom, std::string_view name, std::int32_t target,
    std::string_view prop, float time, float eps, std::string* error, bool resourceOnly) {
    return EditFrame(dom, name, target, prop, time, {}, StoryEdit::Remove, eps, error, resourceOnly);
}

bool XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr(
    std::string_view targetProperty,
    std::string_view attrName) noexcept {
    targetProperty = TrimSv(targetProperty);
    attrName = TrimSv(attrName);
    if (targetProperty.empty() || attrName.empty()) return false;
    if (targetProperty == attrName) return true;

    const std::string parenStripped = StripWpfParensPropertyPath(targetProperty);
    if (parenStripped == attrName) return true;

    const std::string norm = aero::NormalizeAnimationTargetPropertyPath(targetProperty);
    if (norm == attrName) return true;

    const std::string stripped = StripAnimColorSuffix(targetProperty);
    if (stripped == attrName) return true;

    // Brush color path e.g. `Background.Color`, `Fill.Color`, `Stroke.Color`
    if (parenStripped.size() > 6u && parenStripped.substr(parenStripped.size() - 6u) == ".Color") {
        if (parenStripped.substr(0u, parenStripped.size() - 6u) == attrName) {
            return true;
        }
    }

    // Transform property / sub-property matching (`RenderTransform`, `ScaleX`, `TranslateX`, `Rotation`, etc.)
    const auto matchesTransformLeaf = [&](std::string_view leaf) -> bool {
        if (leaf == attrName) return true;
        if ((attrName == "Rotation" || attrName == "Angle") &&
            (leaf == "Rotation" || leaf == "Angle")) {
            return true;
        }
        if (attrName == "TranslateX" && leaf == "X") return true;
        if (attrName == "TranslateY" && leaf == "Y") return true;
        return false;
    };

    const std::string_view candidatePath = !parenStripped.empty() ? std::string_view(parenStripped) : std::string_view(norm);
    const bool isRenderTransformPath =
        candidatePath == "RenderTransform" ||
        candidatePath.rfind("RenderTransform.", 0) == 0 ||
        IsTransformSubPropertyName(candidatePath);

    if (attrName == "RenderTransform" && isRenderTransformPath) {
        return true;
    }
    if (IsTransformSubPropertyName(attrName) && isRenderTransformPath) {
        const std::size_t lastDot = candidatePath.rfind('.');
        const std::string_view leaf = (lastDot != std::string_view::npos)
            ? candidatePath.substr(lastDot + 1u)
            : candidatePath;
        if (matchesTransformLeaf(leaf)) {
            return true;
        }
    }

    return false;
}

std::vector<std::string> XamlVsmAndStoryboardCodec::CollectAnimatedPropertyPathsForElement(
    const aero::XamlDomDocument& dom,
    std::int32_t elemId) {
    std::vector<std::string> paths;
    const auto* el = dom.GetElement(elemId);
    if (!el) return paths;

    std::string elXName;
    std::string elName;
    if (const auto xn = dom.GetAttributeValue(elemId, "x:Name"); xn && !xn->empty()) {
        elXName.assign(*xn);
    }
    if (const auto nn = dom.GetAttributeValue(elemId, "Name"); nn && !nn->empty()) {
        elName.assign(*nn);
    }

    const auto scope = xaml_ops::NameScopeOf(dom, elemId);
    auto targetMatchesElem = [&](std::string_view tn, std::int32_t animNodeId) -> bool {
        if (xaml_ops::NameScopeOf(dom, animNodeId) != scope) return false;
        if (!tn.empty()) {
            return (!elXName.empty() && tn == elXName) || (!elName.empty() && tn == elName);
        }
        const std::int32_t vsmHost = FindEnclosingVsmHostId(dom, animNodeId);
        if (vsmHost >= 0) {
            return vsmHost == elemId;
        }
        return elemId == dom.RootElementId();
    };

    auto pushUnique = [&](std::string_view prop) {
        prop = TrimSv(prop);
        if (prop.empty()) return;
        for (const auto& existing : paths) {
            if (existing == prop) return;
        }
        paths.emplace_back(prop);
    };

    for (const auto& node : dom.Elements()) {
        const std::string tag = node.localName.empty() ? node.rawName : node.localName;
        if (tag.find("Animation") != std::string::npos) {
            std::string_view tn;
            if (const auto a = dom.GetAttributeValue(node.id, "Storyboard.TargetName")) tn = *a;
            else if (const auto b = dom.GetAttributeValue(node.id, "TargetName")) tn = *b;

            std::string_view tp;
            if (const auto a = dom.GetAttributeValue(node.id, "Storyboard.TargetProperty")) tp = *a;
            else if (const auto b = dom.GetAttributeValue(node.id, "TargetProperty")) tp = *b;

            if (!tp.empty() && targetMatchesElem(tn, node.id)) {
                pushUnique(tp);
            }
        } else if (tag == "Setter") {
            // Only treat Setters inside VisualState.Setters as VSM-driven animations
            const auto* parent = dom.GetElement(node.parentId);
            if (!parent) continue;
            const std::string pTag = parent->localName.empty() ? parent->rawName : parent->localName;
            if (pTag != "VisualState.Setters") continue;

            if (const auto targetAttr = dom.GetAttributeValue(node.id, "Target"); targetAttr && !targetAttr->empty()) {
                const std::size_t dot = targetAttr->find('.');
                if (dot != std::string_view::npos && dot > 0u && dot + 1u < targetAttr->size()) {
                    const std::string_view tName = targetAttr->substr(0u, dot);
                    const std::string_view tProp = targetAttr->substr(dot + 1u);
                    if (targetMatchesElem(tName, node.id)) {
                        pushUnique(tProp);
                    }
                }
            }
            const auto propAttr = dom.GetAttributeValue(node.id, "Property");
            if (propAttr && !propAttr->empty()) {
                std::string_view tn;
                if (const auto a = dom.GetAttributeValue(node.id, "TargetName")) tn = *a;
                if (targetMatchesElem(tn, node.id)) {
                    pushUnique(*propAttr);
                }
            }
        }
    }

    return paths;
}

bool XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(
    const aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view attrName) noexcept {
    const auto paths = CollectAnimatedPropertyPathsForElement(dom, elemId);
    for (const auto& p : paths) {
        if (DoesTargetPropertyMatchAttr(p, attrName)) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// True VSM Delta Recorder & Live State Preview
// ============================================================================

bool XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
    aero::XamlDomDocument& dom,
    std::int32_t rootOrTemplateId,
    std::string_view groupName,
    std::string_view stateName,
    float transitionSec,
    std::int32_t targetElemId,
    std::string_view propName,
    std::string_view newValue,
    std::string* outError) {
    const auto* initialTarget = dom.GetElement(targetElemId);
    const std::string cleanGroup = TrimSv(groupName).empty() ? "CommonStates" : std::string(TrimSv(groupName));
    const std::string cleanState = std::string(TrimSv(stateName));
    const std::string cleanProp = std::string(TrimSv(propName));
    if (!initialTarget || cleanState.empty() || cleanProp.empty()) {
        if (outError) *outError = "Invalid target element, visual state name, or property name";
        return false;
    }

    // 1. Ensure target element has `x:Name` WITHOUT mutating `propName` on target element
    std::string targetXName;
    if (!EnsureElementHasTargetName(dom, targetElemId, targetXName, outError)) {
        return false;
    }

    const auto scope = xaml_ops::NameScopeOf(dom, targetElemId);
    if (scope != xaml_ops::NameScopeOf(dom, rootOrTemplateId < 0 ? dom.RootElementId() : rootOrTemplateId)) {
        return StoryError(outError, "Target is outside the active visual-state scope");
    }
    // Adding an already-existing state would also rewrite its transition duration.
    auto findState = [&]() -> std::int32_t {
        std::int32_t found = -1;
        for (const auto& state : ListVisualStates(dom, scope)) {
            if (state.groupName != cleanGroup || state.stateName != cleanState) continue;
            if (found >= 0) return -2;
            found = state.stateElementId;
        }
        return found;
    };
    auto stateId = findState();
    if (stateId == -1) {
        if (!AddVisualState(dom, rootOrTemplateId, cleanGroup, cleanState, transitionSec, outError)) return false;
        stateId = findState();
    }
    if (stateId < 0) return StoryError(outError, "Cannot locate a unique VisualState in this scope");

    std::int32_t sb = -1;
    for (auto childId : dom.GetElement(stateId)->children) {
        auto* child = dom.GetElement(childId);
        if (TagOf(*child) == "VisualState.Storyboard") {
            if (child->children.size() != 1) return StoryError(outError, "Cannot resolve VisualState.Storyboard");
            child = dom.GetElement(child->children.front());
        }
        if (TagOf(*child) != "Storyboard") continue;
        if (sb >= 0) return StoryError(outError, "Ambiguous VisualState storyboard");
        sb = child->id;
    }
    XamlStoryboardTrack track;
    track.targetName = targetXName;
    const bool color = IsColorPropertyOrValue(cleanProp, newValue);
    float numeric = 0;
    track.targetProperty = ToAnimatablePropertyPath(cleanProp, color);
    track.valueKind = color ? XamlTrackValueKind::Color : (TryParseStrictFloat(newValue, numeric)
        ? XamlTrackValueKind::Double : XamlTrackValueKind::DiscreteObject);
    XamlAnimationKeyFrame key;
    key.value = newValue;
    key.interp = XamlKeyFrameInterpKind::Linear;
    track.keyFrames.push_back(std::move(key));
    if (sb >= 0) return WriteTrack(dom, sb, track, StoryEdit::State, 0.f, outError);
    XamlStoryboardSpec spec;
    spec.tracks.push_back(std::move(track));
    return InsertMultilineChildClean(dom, stateId, EmitStoryboardXml(spec, false), false, outError);
}

#include "XamlTimingAuthoring.inl"

bool XamlVsmAndStoryboardCodec::AddVisualState(
    aero::XamlDomDocument& dom,
    std::int32_t rootOrTemplateId,
    std::string_view groupName,
    std::string_view stateName,
    float transitionSec,
    std::string* outError) {
    const std::string cleanGroup = TrimSv(groupName).empty() ? "CommonStates" : std::string(TrimSv(groupName));
    const std::string cleanState = std::string(TrimSv(stateName));
    if (cleanState.empty()) {
        if (outError) *outError = "VisualState name cannot be empty";
        return false;
    }

    const std::int32_t hostId = ResolveVsmHostContainerId(dom, rootOrTemplateId);
    const auto* hostEl = dom.GetElement(hostId);
    if (!hostEl) {
        if (outError) *outError = "Invalid VSM host container element";
        return false;
    }

    const std::string durStr = FormatDurationTimeSpan(std::max(0.01f, transitionSec));
    const std::string escGroup = aero::EncodeXmlAttributeValue(cleanGroup, '"');
    const std::string escState = aero::EncodeXmlAttributeValue(cleanState, '"');

    // 1. Find `<VisualStateManager.VisualStateGroups>` under `hostId`
    std::int32_t vsmGroupsId = -1;
    for (std::int32_t chId : hostEl->children) {
        const auto* ch = dom.GetElement(chId);
        if (ch && (ch->rawName == "VisualStateManager.VisualStateGroups" ||
                   ch->localName == "VisualStateManager.VisualStateGroups")) {
            vsmGroupsId = chId;
            break;
        }
    }

    if (vsmGroupsId < 0) {
        std::string fullBlock =
            "<VisualStateManager.VisualStateGroups>\n"
            "    <VisualStateGroup x:Name=\"" + escGroup + "\">\n"
            "        <VisualStateGroup.Transitions>\n"
            "            <VisualTransition To=\"" + escState + "\" GeneratedDuration=\"" + durStr + "\"/>\n"
            "        </VisualStateGroup.Transitions>\n";
        if (cleanGroup == "CommonStates" && cleanState != "Normal") {
            fullBlock += "        <VisualState x:Name=\"Normal\"/>\n";
        }
        fullBlock +=
            "        <VisualState x:Name=\"" + escState + "\"/>\n"
            "    </VisualStateGroup>\n"
            "</VisualStateManager.VisualStateGroups>";
        return InsertMultilineChildClean(dom, hostId, fullBlock, /*atFront=*/true, outError);
    }

    // 2. Find `<VisualStateGroup x:Name="cleanGroup">`
    std::int32_t groupId = -1;
    if (const auto* groupsEl = dom.GetElement(vsmGroupsId)) {
        for (std::int32_t gId : groupsEl->children) {
            const auto* gEl = dom.GetElement(gId);
            if (!gEl || (gEl->localName.empty() ? gEl->rawName : gEl->localName) != "VisualStateGroup") continue;
            const auto gn = dom.GetAttributeValue(gId, "x:Name");
            const auto gn2 = dom.GetAttributeValue(gId, "Name");
            const std::string_view curName = gn ? *gn : (gn2 ? *gn2 : std::string_view{});
            if (curName == cleanGroup) {
                groupId = gId;
                break;
            }
        }
    }

    if (groupId < 0) {
        const std::string groupXml =
            "<VisualStateGroup x:Name=\"" + escGroup + "\">\n"
            "    <VisualStateGroup.Transitions>\n"
            "        <VisualTransition To=\"" + escState + "\" GeneratedDuration=\"" + durStr + "\"/>\n"
            "    </VisualStateGroup.Transitions>\n"
            "    <VisualState x:Name=\"" + escState + "\"/>\n"
            "</VisualStateGroup>";
        return InsertMultilineChildClean(dom, vsmGroupsId, groupXml, /*atFront=*/false, outError);
    }

    // 3. Ensure `<VisualStateGroup.Transitions>` has `<VisualTransition To="cleanState" GeneratedDuration="..."/>`
    std::int32_t transitionsId = -1;
    std::int32_t existingTransitionId = -1;
    std::int32_t existingStateId = -1;

    if (const auto* gEl = dom.GetElement(groupId)) {
        for (std::int32_t chId : gEl->children) {
            const auto* ch = dom.GetElement(chId);
            if (!ch) continue;
            const std::string tag = ch->localName.empty() ? ch->rawName : ch->localName;
            if (tag == "VisualStateGroup.Transitions") {
                transitionsId = chId;
                for (std::int32_t trId : ch->children) {
                    const auto* transition = dom.GetElement(trId);
                    const auto to = dom.GetAttributeValue(trId, "To").value_or("");
                    if (transition && TagOf(*transition) == "VisualTransition" && to == cleanState &&
                        dom.GetAttributeValue(trId, "From").value_or("").empty()) {
                        existingTransitionId = trId;
                        break;
                    }
                }
            } else if (tag == "VisualState") {
                const auto sn = dom.GetAttributeValue(chId, "x:Name");
                const auto sn2 = dom.GetAttributeValue(chId, "Name");
                const std::string_view curS = sn ? *sn : (sn2 ? *sn2 : std::string_view{});
                if (curS == cleanState) {
                    existingStateId = chId;
                }
            }
        }
    }

    if (existingStateId >= 0) return true; // Duplicate Add is not a timing edit.
    if (existingTransitionId >= 0) {
        // An authored fallback already exists. Adding its destination state
        // must not rewrite that transition's timing.
    } else if (transitionsId >= 0) {
        const std::string trSnippet = "<VisualTransition To=\"" + escState + "\" GeneratedDuration=\"" + durStr + "\"/>";
        (void)InsertMultilineChildClean(dom, transitionsId, trSnippet, /*atFront=*/false, nullptr);
    } else {
        const std::string trBlock =
            "<VisualStateGroup.Transitions>\n"
            "    <VisualTransition To=\"" + escState + "\" GeneratedDuration=\"" + durStr + "\"/>\n"
            "</VisualStateGroup.Transitions>";
        (void)InsertMultilineChildClean(dom, groupId, trBlock, /*atFront=*/true, nullptr);
    }

    // Re-lookup `existingStateId` in case inserting transitions shifted element indices
    existingStateId = -1;
    if (const auto* gEl = dom.GetElement(groupId)) {
        for (std::int32_t chId : gEl->children) {
            const auto* ch = dom.GetElement(chId);
            if (!ch || (ch->localName.empty() ? ch->rawName : ch->localName) != "VisualState") continue;
            const auto sn = dom.GetAttributeValue(chId, "x:Name");
            const auto sn2 = dom.GetAttributeValue(chId, "Name");
            const std::string_view curS = sn ? *sn : (sn2 ? *sn2 : std::string_view{});
            if (curS == cleanState) {
                existingStateId = chId;
                break;
            }
        }
    }

    if (existingStateId >= 0) {
        return true;
    }

    const std::string stateSnippet = "<VisualState x:Name=\"" + escState + "\"/>";
    return InsertMultilineChildClean(dom, groupId, stateSnippet, /*atFront=*/false, outError);
}

bool XamlVsmAndStoryboardCodec::RemoveVisualState(
    aero::XamlDomDocument& dom,
    std::int32_t rootOrTemplateId,
    std::string_view groupName,
    std::string_view stateName,
    std::string* outError) {
    const auto groupNameOrDefault = TrimSv(groupName).empty() ? std::string_view{"CommonStates"} : TrimSv(groupName);
    const auto stateNameClean = TrimSv(stateName);
    const auto scope = rootOrTemplateId < 0 ? dom.RootElementId() : xaml_ops::NameScopeOf(dom, rootOrTemplateId);
    const auto states = ListVisualStates(dom, scope);
    std::int32_t stateId = -1;
    for (const auto& state : states) {
        if (state.groupName != groupNameOrDefault || state.stateName != stateNameClean) continue;
        if (stateId >= 0) return StoryError(outError, "Ambiguous VisualState in this scope.");
        stateId = state.stateElementId;
    }
    const auto* state = dom.GetElement(stateId);
    if (!state) return StoryError(outError, "VisualState not found in this group.");
    const auto* group = dom.GetElement(state->parentId);
    if (!group) return StoryError(outError, "VisualStateGroup not found.");
    std::vector<aero::XamlTextPatch> patches;
    auto remove = [&](const aero::XamlDomElement& element) {
        patches.push_back({element.fullSpan.startOffset, element.fullSpan.Length(), {}});
    };
    for (const auto id : group->children) {
        const auto* container = dom.GetElement(id);
        if (!container || TagOf(*container) != "VisualStateGroup.Transitions") continue;
        for (const auto trId : container->children) {
            const auto* tr = dom.GetElement(trId);
            if (!tr || TagOf(*tr) != "VisualTransition") continue;
            const auto from = dom.GetAttributeValue(trId, "From").value_or("");
            const auto to = dom.GetAttributeValue(trId, "To").value_or("");
            if (from != stateNameClean && to != stateNameClean) continue;
            const bool authored = !from.empty() || !tr->children.empty() || !TrimSv(tr->innerText).empty() ||
                std::any_of(tr->attributes.begin(), tr->attributes.end(), [](const auto& attribute) {
                    return attribute.rawName != "To" && attribute.rawName != "GeneratedDuration";
                }) ||
                std::any_of(dom.Comments().begin(), dom.Comments().end(), [&](const auto& comment) {
                    return comment.span.startOffset >= tr->fullSpan.startOffset && comment.span.endOffset <= tr->fullSpan.endOffset;
                });
            if (authored) return StoryError(outError, "An authored transition references this state. Edit the transition in XAML before deleting its state.");
            remove(*tr);
        }
    }
    remove(*state);
    return StoryDom::Parse(StoryDom::ApplyPatches(dom.SourceText(), std::move(patches)), dom, outError);
}

std::vector<XamlVisualStateInfo> XamlVsmAndStoryboardCodec::ListVisualStates(
    const aero::XamlDomDocument& dom,
    std::int32_t scopeRootId) {
    std::vector<XamlVisualStateInfo> states;

    for (const auto& grpEl : dom.Elements()) {
        if ((grpEl.localName.empty() ? grpEl.rawName : grpEl.localName) != "VisualStateGroup") continue;
        if (!IsDescendantOrSame(dom, grpEl.id, scopeRootId)) continue;
        if (scopeRootId >= 0 && xaml_ops::NameScopeOf(dom, grpEl.id) != xaml_ops::NameScopeOf(dom, scopeRootId)) continue;

        std::string groupName = "CommonStates";
        if (const auto gn = dom.GetAttributeValue(grpEl.id, "x:Name"); gn && !gn->empty()) {
            groupName.assign(*gn);
        } else if (const auto gn2 = dom.GetAttributeValue(grpEl.id, "Name"); gn2 && !gn2->empty()) {
            groupName.assign(*gn2);
        }

        float defaultDurSec = 0.18f;
        std::unordered_map<std::string, float> toDurationByState;

        for (std::int32_t chId : grpEl.children) {
            const auto* ch = dom.GetElement(chId);
            if (!ch) continue;
            if ((ch->localName.empty() ? ch->rawName : ch->localName) == "VisualStateGroup.Transitions") {
                for (std::int32_t trId : ch->children) {
                    const auto gd = dom.GetAttributeValue(trId, "GeneratedDuration");
                    const float sec = gd ? aero::ParseXamlDurationSeconds(*gd) : 0.18f;
                    if (const auto toS = dom.GetAttributeValue(trId, "To"); toS && !toS->empty()) {
                        toDurationByState[std::string(*toS)] = sec;
                    } else {
                        defaultDurSec = sec;
                    }
                }
            }
        }

        for (std::int32_t chId : grpEl.children) {
            const auto* stEl = dom.GetElement(chId);
            if (!stEl || (stEl->localName.empty() ? stEl->rawName : stEl->localName) != "VisualState") continue;
            const auto sn = dom.GetAttributeValue(chId, "x:Name");
            const auto sn2 = dom.GetAttributeValue(chId, "Name");
            const std::string_view stName = sn ? *sn : (sn2 ? *sn2 : std::string_view{});
            if (stName.empty()) continue;

            XamlVisualStateInfo info;
            info.groupName = groupName;
            info.stateName.assign(stName);
            info.stateElementId = chId;
            if (const auto it = toDurationByState.find(info.stateName); it != toDurationByState.end()) {
                info.transitionSec = it->second;
            } else {
                info.transitionSec = defaultDurSec;
            }
            info.transitionLabel = FormatFixedFloat(info.transitionSec, 2) + "s";

            for (std::int32_t subId : stEl->children) {
                const auto* sub = dom.GetElement(subId);
                if (!sub) continue;
                const std::string subTag = sub->localName.empty() ? sub->rawName : sub->localName;
                if (subTag == "Storyboard" || subTag == "VisualState.Setters") {
                    info.setterCount += sub->children.size();
                }
            }
            states.push_back(std::move(info));
        }
    }
    return states;
}

std::string XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualState(
    const aero::XamlDomDocument& dom,
    std::string_view groupName,
    std::string_view stateName,
    std::int32_t scopeRootId) {
    const std::string_view cleanGroup = TrimSv(groupName);
    const std::string_view cleanState = TrimSv(stateName);
    if (cleanState.empty() || cleanState == "Normal") {
        return dom.SourceText();
    }

    aero::XamlDomDocument previewDom = dom;

    // Use the same scope as the state panel and recorder. Reused part names
    // in sibling templates are legal and must never be resolved globally.
    const auto scope = scopeRootId < 0 ? dom.RootElementId() : xaml_ops::NameScopeOf(dom, scopeRootId);
    if (scope < 0) return dom.SourceText();
    std::int32_t stateElemId = -1;
    std::int32_t vsmHostId = scope;
    for (const auto& state : ListVisualStates(dom, scope)) {
        if (state.stateName != cleanState || (!cleanGroup.empty() && state.groupName != cleanGroup)) continue;
        if (stateElemId >= 0) return dom.SourceText(); // ambiguous in this scope
        stateElemId = state.stateElementId;
        const auto* group = dom.GetElement(dom.GetElement(stateElemId)->parentId);
        if (const auto* groups = dom.GetElement(group->parentId); groups && groups->parentId >= 0)
            vsmHostId = groups->parentId;
    }

    if (stateElemId < 0) {
        return dom.SourceText();
    }

    struct PendingDelta {
        std::string targetName;
        std::string propPath;
        std::string finalValue;
    };
    std::vector<PendingDelta> deltas;

    const auto* stateEl = previewDom.GetElement(stateElemId);
    if (!stateEl) return dom.SourceText();

    for (std::int32_t subId : stateEl->children) {
        const auto* sub = previewDom.GetElement(subId);
        if (!sub) continue;
        const std::string subTag = sub->localName.empty() ? sub->rawName : sub->localName;
        if (subTag == "Storyboard") {
            for (std::int32_t tlId : sub->children) {
                const auto* tl = previewDom.GetElement(tlId);
                if (!tl) continue;
                PendingDelta pd;
                if (const auto tn = previewDom.GetAttributeValue(tlId, "Storyboard.TargetName")) pd.targetName.assign(*tn);
                else if (const auto tn2 = previewDom.GetAttributeValue(tlId, "TargetName")) pd.targetName.assign(*tn2);

                if (const auto tp = previewDom.GetAttributeValue(tlId, "Storyboard.TargetProperty")) pd.propPath.assign(*tp);
                else if (const auto tp2 = previewDom.GetAttributeValue(tlId, "TargetProperty")) pd.propPath.assign(*tp2);

                if (const auto toAttr = previewDom.GetAttributeValue(tlId, "To")) {
                    pd.finalValue.assign(*toAttr);
                } else if (!tl->children.empty()) {
                    for (auto it = tl->children.rbegin(); it != tl->children.rend(); ++it) {
                        if (const auto vAttr = previewDom.GetAttributeValue(*it, "Value")) {
                            pd.finalValue.assign(*vAttr);
                            break;
                        }
                    }
                }
                if (!pd.propPath.empty() && !pd.finalValue.empty()) {
                    deltas.push_back(std::move(pd));
                }
            }
        } else if (subTag == "VisualState.Setters") {
            for (std::int32_t stId : sub->children) {
                const auto p = previewDom.GetAttributeValue(stId, "Property");
                const auto v = previewDom.GetAttributeValue(stId, "Value");
                if (p && v) {
                    PendingDelta pd;
                    if (const auto tn = previewDom.GetAttributeValue(stId, "TargetName")) pd.targetName.assign(*tn);
                    pd.propPath.assign(*p);
                    pd.finalValue.assign(*v);
                    deltas.push_back(std::move(pd));
                }
            }
        }
    }

    for (const auto& d : deltas) {
        std::int32_t targetId = vsmHostId;
        if (!d.targetName.empty()) {
            targetId = -1;
            for (const auto& node : previewDom.Elements()) {
                if (NameOf(previewDom, node.id) != d.targetName ||
                    xaml_ops::NameScopeOf(previewDom, node.id) != scope) continue;
                if (targetId >= 0) { targetId = -1; break; }
                targetId = node.id;
            }
        }
        if (targetId < 0) continue;

        if (ApplyPreviewGradientStop(previewDom, targetId, d.propPath, d.finalValue)) continue;
        const std::string cleanProp = StripAnimColorSuffix(d.propPath);
        if (cleanProp == "ScaleX" || cleanProp == "ScaleY" || cleanProp == "Rotation" ||
            cleanProp == "TranslateX" || cleanProp == "TranslateY") {
            continue;
        }
        (void)previewDom.SetAttributeInPlace(targetId, cleanProp, d.finalValue, nullptr);
    }

    return previewDom.SourceText();
}

std::string XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualStates(
    const aero::XamlDomDocument& dom,
    const std::vector<std::pair<std::string, std::string>>& groupStates,
    std::int32_t scopeRootId) {
    std::string curText = dom.SourceText();
    for (const auto& [grp, st] : groupStates) {
        if (st.empty() || st == "Base" || st == "Normal") continue;
        aero::XamlDomDocument stepDom;
        if (!aero::XamlDomDocument::Parse(curText, stepDom, nullptr)) break;
        curText = BuildPreviewXamlForVisualState(stepDom, grp, st, scopeRootId);
    }
    return curText;
}

// ============================================================================
// Real DOM Triggers CRUD
// ============================================================================

namespace {

[[nodiscard]] std::vector<std::int32_t> CollectTriggerElementsForScope(
    const aero::XamlDomDocument& dom,
    std::int32_t elemId) {
    std::vector<std::int32_t> triggerIds;

    auto collectFromTriggersProp = [&](std::int32_t propElemId) {
        const auto* pEl = dom.GetElement(propElemId);
        if (!pEl || pEl->localName == "Interaction.Triggers") return;
        for (std::int32_t chId : pEl->children) {
            const auto* ch = dom.GetElement(chId);
            if (!ch) continue;
            const std::string t = ch->localName.empty() ? ch->rawName : ch->localName;
            if (t == "Trigger" || t == "DataTrigger") {
                if (std::find(triggerIds.begin(), triggerIds.end(), chId) == triggerIds.end()) {
                    triggerIds.push_back(chId);
                }
            }
        }
    };

    if (elemId >= 0) {
        if (const auto* el = dom.GetElement(elemId)) {
            const std::string tag = el->localName.empty() ? el->rawName : el->localName;
            for (std::int32_t chId : el->children) {
                const auto* ch = dom.GetElement(chId);
                if (!ch) continue;
                const std::string ct = ch->localName.empty() ? ch->rawName : ch->localName;
                if (ct.size() > 9u && ct.substr(ct.size() - 9u) == ".Triggers") {
                    collectFromTriggersProp(chId);
                } else if (ct == (tag + ".Style") || ct == (el->rawName + ".Style")) {
                    for (std::int32_t stId : ch->children) {
                        const auto* stEl = dom.GetElement(stId);
                        if (!stEl) continue;
                        for (std::int32_t stCh : stEl->children) {
                            const auto* sc = dom.GetElement(stCh);
                            if (sc && (sc->localName == "Style.Triggers" || sc->rawName == "Style.Triggers")) {
                                collectFromTriggersProp(stCh);
                            }
                        }
                    }
                }
            }
            // If element references `Style="{StaticResource Key}"`, also show that Style's triggers when local list is empty
            if (triggerIds.empty()) {
                if (const auto stRef = dom.GetAttributeValue(elemId, "Style")) {
                    std::string_view sv = TrimSv(*stRef);
                    if (sv.size() > 16u && sv.front() == '{' && sv.back() == '}') {
                        const std::size_t sp = sv.find(' ');
                        if (sp != std::string_view::npos) {
                            const std::string_view key = TrimSv(sv.substr(sp + 1u, sv.size() - sp - 2u));
                            for (const auto& cand : dom.Elements()) {
                                if ((cand.localName.empty() ? cand.rawName : cand.localName) == "Style") {
                                    if (const auto ck = dom.GetAttributeValue(cand.id, "x:Key"); ck && *ck == key) {
                                        for (std::int32_t stCh : cand.children) {
                                            const auto* sc = dom.GetElement(stCh);
                                            if (sc && (sc->localName == "Style.Triggers" || sc->rawName == "Style.Triggers")) {
                                                collectFromTriggersProp(stCh);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Document-wide fallback when no specific element triggers matched (e.g. root selected or template/style triggers)
    if (triggerIds.empty()) {
        for (const auto& el : dom.Elements()) {
            const std::string t = el.localName.empty() ? el.rawName : el.localName;
            if (t == "Trigger" || t == "DataTrigger") {
                const auto* parent = dom.GetElement(el.parentId);
                if (parent && parent->localName == "Interaction.Triggers") continue;
                triggerIds.push_back(el.id);
            }
        }
    }
    return triggerIds;
}

} // namespace

std::vector<XamlTriggerInfo> XamlVsmAndStoryboardCodec::ListTriggers(
    const aero::XamlDomDocument& dom,
    std::int32_t elemId) {
    std::vector<XamlTriggerInfo> items;
    const auto trigElemIds = CollectTriggerElementsForScope(dom, elemId);

    int idx = 0;
    for (std::int32_t trId : trigElemIds) {
        const auto* trEl = dom.GetElement(trId);
        if (!trEl) continue;

        XamlTriggerInfo info;
        info.triggerIndex = idx++;
        info.elementId = trId;
        info.kind = trEl->localName.empty() ? trEl->rawName : trEl->localName;
        info.isDataTrigger = (info.kind == "DataTrigger");

        if (info.isDataTrigger) {
            if (const auto b = dom.GetAttributeValue(trId, "Binding")) {
                info.propOrBinding.assign(*b);
            }
        } else {
            if (const auto p = dom.GetAttributeValue(trId, "Property")) {
                info.propOrBinding.assign(*p);
            }
        }
        if (const auto v = dom.GetAttributeValue(trId, "Value")) {
            info.matchValue.assign(*v);
        }

        info.conditionText = info.propOrBinding + " == " + (info.matchValue.empty() ? "True" : info.matchValue);

        auto collectSetter = [&](std::int32_t sId) {
            const auto* sEl = dom.GetElement(sId);
            if (!sEl || (sEl->localName.empty() ? sEl->rawName : sEl->localName) != "Setter") return;
            XamlTriggerSetter ts;
            if (const auto sp = dom.GetAttributeValue(sId, "Property")) ts.property.assign(*sp);
            if (const auto sv = dom.GetAttributeValue(sId, "Value")) ts.value.assign(*sv);
            if (const auto stn = dom.GetAttributeValue(sId, "TargetName")) ts.targetName.assign(*stn);
            if (!ts.property.empty()) {
                if (!info.settersSummary.empty()) info.settersSummary += ", ";
                if (!ts.targetName.empty()) info.settersSummary += ts.targetName + ".";
                info.settersSummary += ts.property + " = " + ts.value;
                info.setters.push_back(std::move(ts));
            }
        };

        for (std::int32_t chId : trEl->children) {
            const auto* ch = dom.GetElement(chId);
            if (!ch) continue;
            const std::string ct = ch->localName.empty() ? ch->rawName : ch->localName;
            if (ct == "Setter") {
                collectSetter(chId);
            } else if (ct.find(".Setters") != std::string::npos) {
                for (std::int32_t subId : ch->children) {
                    collectSetter(subId);
                }
            } else if (ct.find(".EnterActions") != std::string::npos) {
                for (std::int32_t actId : ch->children) {
                    const auto* aEl = dom.GetElement(actId);
                    if (!aEl) continue;
                    const std::string at = aEl->localName.empty() ? aEl->rawName : aEl->localName;
                    std::string actDesc;
                    if (at == "BeginStoryboard") {
                        for (std::int32_t sbCh : aEl->children) {
                            if (const auto* sbe = dom.GetElement(sbCh)) {
                                if (const auto sk = dom.GetAttributeValue(sbe->id, "Storyboard")) {
                                    actDesc = "Play " + std::string(*sk);
                                }
                            }
                        }
                        if (actDesc.empty()) {
                            if (const auto sbAttr = dom.GetAttributeValue(actId, "Storyboard")) {
                                actDesc = "Play " + std::string(*sbAttr);
                            } else {
                                actDesc = "Play Storyboard";
                            }
                        }
                    } else if (at == "StopStoryboard") {
                        const auto nm = dom.GetAttributeValue(actId, "BeginStoryboardName");
                        actDesc = "Stop " + (nm ? std::string(*nm) : std::string("Storyboard"));
                    } else if (at == "GoToStateAction") {
                        const auto sn = dom.GetAttributeValue(actId, "StateName");
                        actDesc = "GoToState " + (sn ? std::string(*sn) : std::string("Normal"));
                    } else if (at == "PlaySoundAction") {
                        const auto src = dom.GetAttributeValue(actId, "Source");
                        actDesc = "Sound " + (src ? std::string(*src) : std::string("Click"));
                    }
                    if (!actDesc.empty()) {
                        if (!info.settersSummary.empty()) info.settersSummary += ", ";
                        info.settersSummary += "[" + actDesc + "]";
                    }
                }
            }
        }
        items.push_back(std::move(info));
    }
    return items;
}

bool XamlVsmAndStoryboardCodec::UpsertTrigger(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    bool isDataTrigger,
    std::string_view propOrBinding,
    std::string_view matchValue,
    std::string_view setterProp,
    std::string_view setterValue,
    std::string* outError) {
    const std::int32_t targetId = (elemId >= 0) ? elemId : dom.RootElementId();
    const auto* el = dom.GetElement(targetId);
    if (!el) {
        if (outError) *outError = "No target element for trigger";
        return false;
    }

    const std::string cleanCond = std::string(TrimSv(propOrBinding));
    const std::string cleanMatch = TrimSv(matchValue).empty() ? "True" : std::string(TrimSv(matchValue));
    const std::string cleanSetterProp = std::string(TrimSv(setterProp));
    const std::string cleanSetterVal = std::string(TrimSv(setterValue));
    if (cleanCond.empty() || cleanSetterProp.empty()) {
        if (outError) *outError = "Trigger condition and setter property are required";
        return false;
    }

    std::string bindingExpr = cleanCond;
    if (isDataTrigger && (bindingExpr.empty() || bindingExpr.front() != '{')) {
        bindingExpr = "{Binding " + bindingExpr + "}";
    }

    std::string triggerSnippet;
    if (isDataTrigger) {
        triggerSnippet =
            "<DataTrigger Binding=\"" + aero::EncodeXmlAttributeValue(bindingExpr, '"') +
            "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanMatch, '"') + "\">\n"
            "    <Setter Property=\"" + aero::EncodeXmlAttributeValue(cleanSetterProp, '"') +
            "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanSetterVal, '"') + "\"/>\n"
            "</DataTrigger>";
    } else {
        triggerSnippet =
            "<Trigger Property=\"" + aero::EncodeXmlAttributeValue(cleanCond, '"') +
            "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanMatch, '"') + "\">\n"
            "    <Setter Property=\"" + aero::EncodeXmlAttributeValue(cleanSetterProp, '"') +
            "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanSetterVal, '"') + "\"/>\n"
            "</Trigger>";
    }

    // Check if an identical condition Trigger already exists in this element's trigger scope -> upsert Setter inside it!
    for (std::int32_t trId : CollectTriggerElementsForScope(dom, targetId)) {
        const auto* trEl = dom.GetElement(trId);
        if (!trEl) continue;
        // Only mutate triggers physically owned by `targetId` (or when `targetId` IS the Style/ControlTemplate)
        if (!IsDescendantOrSame(dom, trId, targetId)) continue;

        const std::string trTag = trEl->localName.empty() ? trEl->rawName : trEl->localName;
        if (isDataTrigger && trTag == "DataTrigger") {
            const auto b = dom.GetAttributeValue(trId, "Binding");
            const auto v = dom.GetAttributeValue(trId, "Value");
            if (b && *b == bindingExpr && v && *v == cleanMatch) {
                for (std::int32_t chId : trEl->children) {
                    if (const auto sp = dom.GetAttributeValue(chId, "Property"); sp && *sp == cleanSetterProp) {
                        return dom.SetAttributeInPlace(chId, "Value", cleanSetterVal, outError);
                    }
                }
                const std::string setterLine =
                    "<Setter Property=\"" + aero::EncodeXmlAttributeValue(cleanSetterProp, '"') +
                    "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanSetterVal, '"') + "\"/>";
                return InsertMultilineChildClean(dom, trId, setterLine, /*atFront=*/false, outError);
            }
        } else if (!isDataTrigger && trTag == "Trigger") {
            const auto p = dom.GetAttributeValue(trId, "Property");
            const auto v = dom.GetAttributeValue(trId, "Value");
            if (p && *p == cleanCond && v && *v == cleanMatch) {
                for (std::int32_t chId : trEl->children) {
                    if (const auto sp = dom.GetAttributeValue(chId, "Property"); sp && *sp == cleanSetterProp) {
                        return dom.SetAttributeInPlace(chId, "Value", cleanSetterVal, outError);
                    }
                }
                const std::string setterLine =
                    "<Setter Property=\"" + aero::EncodeXmlAttributeValue(cleanSetterProp, '"') +
                    "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanSetterVal, '"') + "\"/>";
                return InsertMultilineChildClean(dom, trId, setterLine, /*atFront=*/false, outError);
            }
        }
    }

    const std::string localTag = el->localName.empty() ? el->rawName : el->localName;

    // Case A: `targetId` is directly `<Style>` or `<ControlTemplate>`
    if (localTag == "Style" || localTag == "ControlTemplate") {
        const std::string trigPropTag = el->rawName + ".Triggers";
        for (std::int32_t chId : el->children) {
            const auto* ch = dom.GetElement(chId);
            if (ch && (ch->rawName == trigPropTag || ch->localName == (localTag + ".Triggers"))) {
                return InsertMultilineChildClean(dom, chId, triggerSnippet, /*atFront=*/false, outError);
            }
        }
        const std::string block = "<" + trigPropTag + ">\n    " + IndentSubsequentLines(triggerSnippet, 4u) + "\n</" + trigPropTag + ">";
        return InsertMultilineChildClean(dom, targetId, block, /*atFront=*/false, outError);
    }

    // Case B: `targetId` is a UIElement -> place inside `<Tag.Style><Style TargetType="Tag"><Style.Triggers>` (valid WPF + AeroGUI2 XamlReader!)
    const std::string stylePropTag = el->rawName + ".Style";
    for (std::int32_t chId : el->children) {
        const auto* ch = dom.GetElement(chId);
        if (!ch || (ch->rawName != stylePropTag && ch->localName != (localTag + ".Style"))) continue;
        for (std::int32_t stId : ch->children) {
            const auto* stEl = dom.GetElement(stId);
            if (!stEl || (stEl->localName.empty() ? stEl->rawName : stEl->localName) != "Style") continue;
            for (std::int32_t stCh : stEl->children) {
                const auto* sc = dom.GetElement(stCh);
                if (sc && (sc->rawName == "Style.Triggers" || sc->localName == "Style.Triggers")) {
                    return InsertMultilineChildClean(dom, stCh, triggerSnippet, /*atFront=*/false, outError);
                }
            }
            const std::string trigBlock = "<Style.Triggers>\n    " + IndentSubsequentLines(triggerSnippet, 4u) + "\n</Style.Triggers>";
            return InsertMultilineChildClean(dom, stId, trigBlock, /*atFront=*/false, outError);
        }
    }

    std::string basedOnAttr;
    if (const auto existingStyleAttr = dom.GetAttributeValue(targetId, "Style");
        existingStyleAttr && !existingStyleAttr->empty()) {
        basedOnAttr = " BasedOn=\"" + aero::EncodeXmlAttributeValue(*existingStyleAttr, '"') + "\"";
        (void)dom.RemoveAttributeInPlace(targetId, "Style", nullptr);
    }

    const std::string fullStyleProp =
        "<" + stylePropTag + ">\n"
        "    <Style TargetType=\"" + localTag + "\"" + basedOnAttr + ">\n"
        "        <Style.Triggers>\n"
        "            " + IndentSubsequentLines(triggerSnippet, 12u) + "\n"
        "        </Style.Triggers>\n"
        "    </Style>\n"
        "</" + stylePropTag + ">";
    return InsertMultilineChildClean(dom, targetId, fullStyleProp, /*atFront=*/true, outError);
}

bool XamlVsmAndStoryboardCodec::UpsertTriggerAction(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    bool isDataTrigger,
    std::string_view propOrBinding,
    std::string_view matchValue,
    std::string_view actionKind,
    std::string_view actionTarget,
    std::string* outError) {
    const std::int32_t targetId = (elemId >= 0) ? elemId : dom.RootElementId();
    const auto* el = dom.GetElement(targetId);
    if (!el) {
        if (outError) *outError = "No target element for trigger action";
        return false;
    }

    const std::string cleanCond(TrimSv(propOrBinding));
    const std::string cleanMatch = TrimSv(matchValue).empty() ? "True" : std::string(TrimSv(matchValue));
    const std::string cleanKind(TrimSv(actionKind));
    const std::string cleanTarget = TrimSv(actionTarget).empty() ? "Intro_Transition" : std::string(TrimSv(actionTarget));
    if (cleanCond.empty() || cleanKind.empty()) {
        if (outError) *outError = "Trigger condition and action kind are required";
        return false;
    }

    std::string actionInner;
    if (cleanKind == "PlayStoryboard") {
        const std::string sbRef = (cleanTarget.front() == '{') ? cleanTarget : ("{StaticResource " + cleanTarget + "}");
        actionInner = "<BeginStoryboard Storyboard=\"" + aero::EncodeXmlAttributeValue(sbRef, '"') + "\"/>";
    } else if (cleanKind == "StopStoryboard") {
        actionInner = "<StopStoryboard BeginStoryboardName=\"" + aero::EncodeXmlAttributeValue(cleanTarget, '"') + "\"/>";
    } else if (cleanKind == "GoToState") {
        actionInner = "<GoToStateAction StateName=\"" + aero::EncodeXmlAttributeValue(cleanTarget, '"') + "\"/>";
    } else if (cleanKind == "PlaySound") {
        actionInner = "<PlaySoundAction Source=\"" + aero::EncodeXmlAttributeValue(cleanTarget, '"') + "\"/>";
    } else {
        if (outError) *outError = "Unsupported trigger action kind";
        return false;
    }

    std::string bindingExpr = cleanCond;
    if (isDataTrigger && (bindingExpr.empty() || bindingExpr.front() != '{')) {
        bindingExpr = "{Binding " + bindingExpr + "}";
    }
    const std::string trKindTag = isDataTrigger ? "DataTrigger" : "Trigger";
    const std::string enterTag = trKindTag + ".EnterActions";
    const std::string triggerSnippet =
        (isDataTrigger
            ? ("<DataTrigger Binding=\"" + aero::EncodeXmlAttributeValue(bindingExpr, '"') +
               "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanMatch, '"') + "\">\n")
            : ("<Trigger Property=\"" + aero::EncodeXmlAttributeValue(cleanCond, '"') +
               "\" Value=\"" + aero::EncodeXmlAttributeValue(cleanMatch, '"') + "\">\n")) +
        "    <" + enterTag + ">\n"
        "        " + actionInner + "\n"
        "    </" + enterTag + ">\n"
        "</" + trKindTag + ">";

    const std::string localTag = el->localName.empty() ? el->rawName : el->localName;
    if (localTag == "Style" || localTag == "ControlTemplate") {
        const std::string trigPropTag = el->rawName + ".Triggers";
        for (std::int32_t chId : el->children) {
            const auto* ch = dom.GetElement(chId);
            if (ch && (ch->rawName == trigPropTag || ch->localName == (localTag + ".Triggers"))) {
                return InsertMultilineChildClean(dom, chId, triggerSnippet, /*atFront=*/false, outError);
            }
        }
        const std::string block = "<" + trigPropTag + ">\n    " + IndentSubsequentLines(triggerSnippet, 4u) + "\n</" + trigPropTag + ">";
        return InsertMultilineChildClean(dom, targetId, block, /*atFront=*/false, outError);
    }

    const std::string stylePropTag = el->rawName + ".Style";
    for (std::int32_t chId : el->children) {
        const auto* ch = dom.GetElement(chId);
        if (!ch || (ch->rawName != stylePropTag && ch->localName != (localTag + ".Style"))) continue;
        for (std::int32_t stId : ch->children) {
            const auto* stEl = dom.GetElement(stId);
            if (!stEl || (stEl->localName.empty() ? stEl->rawName : stEl->localName) != "Style") continue;
            for (std::int32_t stCh : stEl->children) {
                const auto* sc = dom.GetElement(stCh);
                if (sc && (sc->rawName == "Style.Triggers" || sc->localName == "Style.Triggers")) {
                    return InsertMultilineChildClean(dom, stCh, triggerSnippet, /*atFront=*/false, outError);
                }
            }
            const std::string trigBlock = "<Style.Triggers>\n    " + IndentSubsequentLines(triggerSnippet, 4u) + "\n</Style.Triggers>";
            return InsertMultilineChildClean(dom, stId, trigBlock, /*atFront=*/false, outError);
        }
    }

    std::string basedOnAttr;
    if (const auto existingStyleAttr = dom.GetAttributeValue(targetId, "Style");
        existingStyleAttr && !existingStyleAttr->empty()) {
        basedOnAttr = " BasedOn=\"" + aero::EncodeXmlAttributeValue(*existingStyleAttr, '"') + "\"";
        (void)dom.RemoveAttributeInPlace(targetId, "Style", nullptr);
    }
    const std::string fullStyleProp =
        "<" + stylePropTag + ">\n"
        "    <Style TargetType=\"" + localTag + "\"" + basedOnAttr + ">\n"
        "        <Style.Triggers>\n"
        "            " + IndentSubsequentLines(triggerSnippet, 12u) + "\n"
        "        </Style.Triggers>\n"
        "    </Style>\n"
        "</" + stylePropTag + ">";
    return InsertMultilineChildClean(dom, targetId, fullStyleProp, /*atFront=*/true, outError);
}

bool XamlVsmAndStoryboardCodec::RemoveTrigger(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    int triggerIndex,
    std::string* outError) {
    const auto trigIds = CollectTriggerElementsForScope(dom, elemId);
    if (triggerIndex < 0 || static_cast<std::size_t>(triggerIndex) >= trigIds.size()) {
        if (outError) *outError = "Trigger index out of range";
        return false;
    }
    const std::int32_t removeId = trigIds[static_cast<std::size_t>(triggerIndex)];
    const auto* trEl = dom.GetElement(removeId);
    const std::int32_t parentTriggersId = trEl ? trEl->parentId : -1;
    if (!dom.RemoveElementInPlace(removeId, outError)) {
        return false;
    }
    // Clean up empty `<Style.Triggers>` wrapper if that was the last trigger
    if (const auto* pEl = dom.GetElement(parentTriggersId); pEl && pEl->children.empty()) {
        (void)dom.RemoveElementInPlace(parentTriggersId, nullptr);
    }
    return true;
}

} // namespace aero_studio
