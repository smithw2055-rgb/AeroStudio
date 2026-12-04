#include "aero_studio/editors/XamlVsmAndStoryboardCodec.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"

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
        out += FormatFixedFloat(absTime, 2) + ":" + track.keyFrames[i].value;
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
            relKeys += FormatFixedFloat(tr.keyFrames[k].timeSec, 2) + ":" + tr.keyFrames[k].value;
        }
        out += tr.targetName + "|" +
               tr.targetProperty + "|" +
               TrackValueKindToString(tr.valueKind) + "|" +
               FormatFixedFloat(tr.beginTimeSec, 2) + "|" +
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

std::vector<XamlStoryboardSpec> XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(
    const aero::XamlDomDocument& dom) {
    std::vector<XamlStoryboardSpec> out;

    for (const auto& el : dom.Elements()) {
        const std::string sbTag = el.localName.empty() ? el.rawName : el.localName;
        if (sbTag != "Storyboard") continue;

        XamlStoryboardSpec spec;
        if (const auto k = dom.GetAttributeValue(el.id, "x:Key"); k && !k->empty()) {
            spec.name.assign(*k);
        } else if (const auto n = dom.GetAttributeValue(el.id, "x:Name"); n && !n->empty()) {
            spec.name.assign(*n);
        } else if (el.parentId >= 0) {
            if (const auto* pEl = dom.GetElement(el.parentId)) {
                if ((pEl->localName.empty() ? pEl->rawName : pEl->localName) == "VisualState") {
                    if (const auto vn = dom.GetAttributeValue(pEl->id, "x:Name"); vn && !vn->empty()) {
                        spec.name.assign(*vn);
                    }
                }
            }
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

        if (!spec.tracks.empty()) {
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
        if (tr.keyFrames.empty()) continue;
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

        for (std::size_t i = 0u; i < tr.keyFrames.size(); ++i) {
            const auto& kf = tr.keyFrames[i];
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
                if (i == 0u && kf.timeSec <= 1e-4f && tr.keyFrames.size() > 1u) {
                    out += "        <LinearDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
                } else if (kf.interp == XamlKeyFrameInterpKind::Linear) {
                    out += "        <LinearDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
                } else if (kf.interp == XamlKeyFrameInterpKind::Discrete) {
                    out += "        <DiscreteDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc + "\"/>\n";
                } else if (kf.interp == XamlKeyFrameInterpKind::Spline) {
                    out += "        <SplineDoubleKeyFrame KeyTime=\"" + ktStr + "\" Value=\"" + valEsc +
                           "\" KeySpline=\"" + FormatKeySplineSpec(kf.keySpline) + "\"/>\n";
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
        }

        out += "    </" + tlTag + ">\n";
    }

    out += "</Storyboard>";
    return out;
}

bool XamlVsmAndStoryboardCodec::UpsertStoryboardInDom(
    aero::XamlDomDocument& dom,
    std::string_view storyboardName,
    const std::vector<XamlStoryboardTrack>& tracks,
    std::string* outError) {
    if (tracks.empty() || dom.RootElementId() < 0) {
        if (outError) *outError = "No storyboard tracks or empty XAML document";
        return false;
    }

    const std::string sbName = TrimSv(storyboardName).empty()
        ? std::string("Normal_Transition")
        : std::string(TrimSv(storyboardName));

    XamlStoryboardSpec spec;
    spec.name = sbName;
    spec.tracks = tracks;

    // Check if an existing `<Storyboard x:Key="sbName">` or `<VisualState x:Name="sbName"><Storyboard>` exists
    std::int32_t existingSbId = -1;
    bool isVisualStateSb = false;
    for (const auto& el : dom.Elements()) {
        const std::string tag = el.localName.empty() ? el.rawName : el.localName;
        if (tag == "Storyboard") {
            const auto k = dom.GetAttributeValue(el.id, "x:Key");
            const auto n = dom.GetAttributeValue(el.id, "x:Name");
            if ((k && *k == sbName) || (n && *n == sbName)) {
                existingSbId = el.id;
                break;
            }
            if (el.parentId >= 0) {
                if (const auto* pEl = dom.GetElement(el.parentId)) {
                    if ((pEl->localName.empty() ? pEl->rawName : pEl->localName) == "VisualState") {
                        if (const auto vn = dom.GetAttributeValue(pEl->id, "x:Name"); vn && *vn == sbName) {
                            existingSbId = el.id;
                            isVisualStateSb = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    const std::string sbXml = EmitStoryboardXml(spec, /*includeResourceKey=*/!isVisualStateSb);

    if (existingSbId >= 0) {
        const auto* sbEl = dom.GetElement(existingSbId);
        const std::int32_t sbParent = sbEl ? sbEl->parentId : -1;
        if (sbParent >= 0) {
            if (!dom.RemoveElementInPlace(existingSbId, outError)) return false;
            return InsertMultilineChildClean(dom, sbParent, sbXml, /*atFront=*/false, outError);
        }
    }

    // Otherwise place in `<Root.Resources>` (or `<ResourceDictionary>` root)
    const std::int32_t rootId = dom.RootElementId();
    const auto* rootEl = dom.GetElement(rootId);
    if (!rootEl) return false;
    const std::string rootLocal = rootEl->localName.empty() ? rootEl->rawName : rootEl->localName;
    if (rootLocal == "ResourceDictionary") {
        return InsertMultilineChildClean(dom, rootId, sbXml, /*atFront=*/false, outError);
    }

    const std::string resPropTag = rootEl->rawName + ".Resources";
    for (std::int32_t chId : rootEl->children) {
        const auto* ch = dom.GetElement(chId);
        if (ch && ch->rawName == resPropTag) {
            return InsertMultilineChildClean(dom, chId, sbXml, /*atFront=*/false, outError);
        }
    }

    const std::string fullResBlock = "<" + resPropTag + ">\n    " + IndentSubsequentLines(sbXml, 4u) + "\n</" + resPropTag + ">";
    return InsertMultilineChildClean(dom, rootId, fullResBlock, /*atFront=*/true, outError);
}

bool XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
    aero::XamlDomDocument& dom,
    std::string_view storyboardName,
    std::int32_t targetElemId,
    std::string_view propName,
    float timeSec,
    std::string_view newValue,
    float epsilonSec,
    std::string* outError) {
    const std::string cleanProp = std::string(TrimSv(propName));
    if (dom.RootElementId() < 0 || dom.GetElement(targetElemId) == nullptr || cleanProp.empty()) {
        if (outError) *outError = "Invalid target element or property name for Storyboard keyframe recording";
        return false;
    }

    // 1. Auto-assign x:Name if needed WITHOUT ever mutating `propName` on target element
    std::string targetXName;
    if (!EnsureElementHasTargetName(dom, targetElemId, targetXName, outError)) {
        return false;
    }

    const std::string sbName = TrimSv(storyboardName).empty()
        ? std::string("Normal_Transition")
        : std::string(TrimSv(storyboardName));
    const float clampedTime = std::max(0.0f, timeSec);
    const float eps = std::max(0.001f, epsilonSec);

    const bool isColor = IsColorPropertyOrValue(cleanProp, newValue);
    float numericVal = 0.0f;
    const bool isNumeric = !isColor && TryParseStrictFloat(newValue, numericVal);
    const XamlTrackValueKind valKind = isColor
        ? XamlTrackValueKind::Color
        : (isNumeric ? XamlTrackValueKind::Double : XamlTrackValueKind::DiscreteObject);
    const std::string animProp = ToAnimatablePropertyPath(cleanProp, isColor);

    // 2. Load existing Storyboard tracks (if any) for `sbName`
    XamlStoryboardSpec targetSpec;
    targetSpec.name = sbName;
    for (auto& sb : ParseStoryboardsFromDom(dom)) {
        if (sb.name == sbName) {
            targetSpec = std::move(sb);
            break;
        }
    }

    // 3. Find matching track for `(targetXName, cleanProp)` or create a new one
    XamlStoryboardTrack* matchedTrack = nullptr;
    for (auto& tr : targetSpec.tracks) {
        if (tr.targetName != targetXName) continue;
        const std::string normTr = StripWpfParensPropertyPath(tr.targetProperty);
        const std::string strippedTr = StripAnimColorSuffix(tr.targetProperty);
        if (tr.targetProperty == animProp ||
            tr.targetProperty == cleanProp ||
            normTr == animProp ||
            normTr == cleanProp ||
            strippedTr == cleanProp) {
            matchedTrack = &tr;
            break;
        }
    }

    if (matchedTrack != nullptr) {
        if (clampedTime < matchedTrack->beginTimeSec - eps) {
            const float shift = matchedTrack->beginTimeSec - clampedTime;
            for (auto& kf : matchedTrack->keyFrames) {
                kf.timeSec += shift;
            }
            matchedTrack->beginTimeSec = clampedTime;
        }

        bool updatedInPlace = false;
        for (auto& kf : matchedTrack->keyFrames) {
            const float absT = matchedTrack->beginTimeSec + kf.timeSec;
            if (std::fabs(absT - clampedTime) <= eps) {
                kf.value.assign(newValue);
                updatedInPlace = true;
                break;
            }
        }
        if (!updatedInPlace) {
            XamlAnimationKeyFrame kf;
            kf.timeSec = std::max(0.0f, clampedTime - matchedTrack->beginTimeSec);
            kf.value.assign(newValue);
            kf.keySpline = matchedTrack->trackSpline;
            if (matchedTrack->valueKind == XamlTrackValueKind::DiscreteObject) {
                kf.interp = XamlKeyFrameInterpKind::Discrete;
            } else if (IsSplineDefaultLinearOrUnset(matchedTrack->trackSpline)) {
                kf.interp = XamlKeyFrameInterpKind::Linear;
            } else {
                kf.interp = XamlKeyFrameInterpKind::Spline;
            }
            matchedTrack->keyFrames.push_back(std::move(kf));
            std::sort(matchedTrack->keyFrames.begin(), matchedTrack->keyFrames.end(),
                [](const XamlAnimationKeyFrame& a, const XamlAnimationKeyFrame& b) {
                    return a.timeSec < b.timeSec;
                });
        }
    } else {
        XamlStoryboardTrack tr;
        tr.storyboardName = sbName;
        tr.targetName = targetXName;
        tr.targetProperty = animProp;
        tr.valueKind = valKind;
        tr.beginTimeSec = 0.0f;

        XamlAnimationKeyFrame kf;
        kf.timeSec = clampedTime;
        kf.value.assign(newValue);
        kf.keySpline = tr.trackSpline;
        kf.interp = (valKind == XamlTrackValueKind::DiscreteObject)
            ? XamlKeyFrameInterpKind::Discrete
            : XamlKeyFrameInterpKind::Spline;
        tr.keyFrames.push_back(std::move(kf));
        targetSpec.tracks.push_back(std::move(tr));
    }

    return UpsertStoryboardInDom(dom, sbName, targetSpec.tracks, outError);
}

bool XamlVsmAndStoryboardCodec::RemoveStoryboardKeyframe(
    aero::XamlDomDocument& dom,
    std::string_view storyboardName,
    std::int32_t targetElemId,
    std::string_view propName,
    float timeSec,
    float epsilonSec,
    std::string* outError) {
    const std::string cleanProp = std::string(TrimSv(propName));
    if (dom.RootElementId() < 0 || dom.GetElement(targetElemId) == nullptr || cleanProp.empty()) {
        if (outError) *outError = "Invalid target element or property name for keyframe removal";
        return false;
    }

    std::string targetXName;
    if (const auto xn = dom.GetAttributeValue(targetElemId, "x:Name"); xn && !xn->empty()) {
        targetXName.assign(*xn);
    } else if (const auto nn = dom.GetAttributeValue(targetElemId, "Name"); nn && !nn->empty()) {
        targetXName.assign(*nn);
    } else {
        if (outError) *outError = "Target element has no x:Name";
        return false;
    }

    const std::string reqSb = std::string(TrimSv(storyboardName));
    const float clampedTime = std::max(0.0f, timeSec);
    const float eps = std::max(0.001f, epsilonSec);

    auto allSbs = ParseStoryboardsFromDom(dom);
    for (auto& sb : allSbs) {
        if (!reqSb.empty() && sb.name != reqSb) continue;
        bool removedAny = false;
        for (auto trIt = sb.tracks.begin(); trIt != sb.tracks.end();) {
            if (trIt->targetName == targetXName &&
                DoesTargetPropertyMatchAttr(trIt->targetProperty, cleanProp)) {
                auto& kfs = trIt->keyFrames;
                const auto prevSize = kfs.size();
                kfs.erase(std::remove_if(kfs.begin(), kfs.end(), [&](const XamlAnimationKeyFrame& kf) {
                    return std::fabs((trIt->beginTimeSec + kf.timeSec) - clampedTime) <= eps;
                }), kfs.end());
                if (kfs.size() != prevSize) {
                    removedAny = true;
                }
                if (kfs.empty()) {
                    trIt = sb.tracks.erase(trIt);
                    continue;
                }
            }
            ++trIt;
        }
        if (!removedAny) continue;

        if (!sb.tracks.empty()) {
            return UpsertStoryboardInDom(dom, sb.name, sb.tracks, outError);
        }

        // All tracks in this storyboard were emptied: remove the `<Storyboard>` element cleanly
        for (const auto& el : dom.Elements()) {
            const std::string tag = el.localName.empty() ? el.rawName : el.localName;
            if (tag != "Storyboard") continue;
            const auto k = dom.GetAttributeValue(el.id, "x:Key");
            const auto n = dom.GetAttributeValue(el.id, "x:Name");
            if ((k && *k == sb.name) || (n && *n == sb.name)) {
                return dom.RemoveElementInPlace(el.id, outError);
            }
            if (el.parentId >= 0) {
                if (const auto* pEl = dom.GetElement(el.parentId)) {
                    if ((pEl->localName.empty() ? pEl->rawName : pEl->localName) == "VisualState") {
                        if (const auto vn = dom.GetAttributeValue(pEl->id, "x:Name"); vn && *vn == sb.name) {
                            return dom.RemoveElementInPlace(el.id, outError);
                        }
                    }
                }
            }
        }
        return true;
    }

    if (outError) *outError = "No matching Storyboard keyframe found to remove";
    return false;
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

    auto targetMatchesElem = [&](std::string_view tn, std::int32_t animNodeId) -> bool {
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

    // 2. Ensure VisualStateGroup + VisualTransition + VisualState exist
    if (!AddVisualState(dom, rootOrTemplateId, cleanGroup, cleanState, transitionSec, outError)) {
        return false;
    }

    // 3. Locate the `<VisualState x:Name="cleanState">` inside `cleanGroup`
    const std::int32_t hostId = ResolveVsmHostContainerId(dom, rootOrTemplateId);
    std::int32_t targetStateElemId = -1;
    for (const auto& el : dom.Elements()) {
        if ((el.localName.empty() ? el.rawName : el.localName) != "VisualState") continue;
        if (!IsDescendantOrSame(dom, el.id, hostId)) continue;
        const auto sn = dom.GetAttributeValue(el.id, "x:Name");
        const auto sn2 = dom.GetAttributeValue(el.id, "Name");
        const std::string_view curStateName = sn ? *sn : (sn2 ? *sn2 : std::string_view{});
        if (curStateName != cleanState) continue;

        if (const auto* grpEl = dom.GetElement(el.parentId)) {
            const auto gn = dom.GetAttributeValue(grpEl->id, "x:Name");
            const auto gn2 = dom.GetAttributeValue(grpEl->id, "Name");
            const std::string_view curGroupName = gn ? *gn : (gn2 ? *gn2 : std::string_view{});
            if (curGroupName.empty() || curGroupName == cleanGroup) {
                targetStateElemId = el.id;
                break;
            }
        }
    }
    if (targetStateElemId < 0) {
        if (outError) *outError = "Failed to locate VisualState '" + cleanState + "'";
        return false;
    }

    // 4. Build single-keyframe delta timeline for `(targetXName, cleanProp, newValue)`
    const bool isColor = IsColorPropertyOrValue(cleanProp, newValue);
    float numericVal = 0.0f;
    const bool isNumeric = !isColor && TryParseStrictFloat(newValue, numericVal);
    const std::string animProp = ToAnimatablePropertyPath(cleanProp, isColor);
    const std::string escapedTarget = aero::EncodeXmlAttributeValue(targetXName, '"');
    const std::string escapedProp = aero::EncodeXmlAttributeValue(animProp, '"');
    const std::string escapedVal = aero::EncodeXmlAttributeValue(newValue, '"');

    std::string timelineXml;
    if (isColor) {
        timelineXml =
            "<ColorAnimationUsingKeyFrames Storyboard.TargetName=\"" + escapedTarget +
            "\" Storyboard.TargetProperty=\"" + escapedProp + "\">\n"
            "    <EasingColorKeyFrame KeyTime=\"0\" Value=\"" + escapedVal + "\"/>\n"
            "</ColorAnimationUsingKeyFrames>";
    } else if (isNumeric) {
        timelineXml =
            "<DoubleAnimationUsingKeyFrames Storyboard.TargetName=\"" + escapedTarget +
            "\" Storyboard.TargetProperty=\"" + escapedProp + "\">\n"
            "    <EasingDoubleKeyFrame KeyTime=\"0\" Value=\"" + escapedVal + "\"/>\n"
            "</DoubleAnimationUsingKeyFrames>";
    } else {
        timelineXml =
            "<ObjectAnimationUsingKeyFrames Storyboard.TargetName=\"" + escapedTarget +
            "\" Storyboard.TargetProperty=\"" + escapedProp + "\">\n"
            "    <DiscreteObjectKeyFrame KeyTime=\"0\" Value=\"" + escapedVal + "\"/>\n"
            "</ObjectAnimationUsingKeyFrames>";
    }

    // 5. Find or create `<Storyboard>` inside `targetStateElemId`, replacing any prior timeline for same (target, prop)
    const auto* stateEl = dom.GetElement(targetStateElemId);
    if (!stateEl) return false;
    std::int32_t sbId = -1;
    for (std::int32_t chId : stateEl->children) {
        const auto* ch = dom.GetElement(chId);
        if (ch && (ch->localName.empty() ? ch->rawName : ch->localName) == "Storyboard") {
            sbId = chId;
            break;
        }
    }

    if (sbId < 0) {
        const std::string sbBlock = "<Storyboard>\n    " + IndentSubsequentLines(timelineXml, 4u) + "\n</Storyboard>";
        return InsertMultilineChildClean(dom, targetStateElemId, sbBlock, /*atFront=*/false, outError);
    }

    if (const auto* sbEl = dom.GetElement(sbId)) {
        for (std::int32_t tlId : sbEl->children) {
            const auto tn = dom.GetAttributeValue(tlId, "Storyboard.TargetName");
            const auto tp = dom.GetAttributeValue(tlId, "Storyboard.TargetProperty");
            if (tn && *tn == targetXName && tp && (*tp == animProp || *tp == cleanProp)) {
                (void)dom.RemoveElementInPlace(tlId, nullptr);
                break;
            }
        }
    }

    return InsertMultilineChildClean(dom, sbId, timelineXml, /*atFront=*/false, outError);
}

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
                    if (const auto toAttr = dom.GetAttributeValue(trId, "To"); toAttr && *toAttr == cleanState) {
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

    if (existingTransitionId >= 0) {
        (void)dom.SetAttributeInPlace(existingTransitionId, "GeneratedDuration", durStr, nullptr);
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
    const std::string_view cleanGroup = TrimSv(groupName);
    const std::string_view cleanState = TrimSv(stateName);
    if (cleanState.empty()) return false;

    const std::int32_t hostId = (rootOrTemplateId >= 0) ? ResolveVsmHostContainerId(dom, rootOrTemplateId) : -1;

    // Remove matching `<VisualTransition To="stateName">` if present
    for (const auto& el : dom.Elements()) {
        if ((el.localName.empty() ? el.rawName : el.localName) != "VisualTransition") continue;
        if (!IsDescendantOrSame(dom, el.id, hostId)) continue;
        if (const auto toVal = dom.GetAttributeValue(el.id, "To"); toVal && *toVal == cleanState) {
            (void)dom.RemoveElementInPlace(el.id, nullptr);
            break;
        }
    }

    // Remove matching `<VisualState x:Name="stateName">`
    for (const auto& el : dom.Elements()) {
        if ((el.localName.empty() ? el.rawName : el.localName) != "VisualState") continue;
        if (!IsDescendantOrSame(dom, el.id, hostId)) continue;
        const auto sn = dom.GetAttributeValue(el.id, "x:Name");
        const auto sn2 = dom.GetAttributeValue(el.id, "Name");
        const std::string_view curS = sn ? *sn : (sn2 ? *sn2 : std::string_view{});
        if (curS != cleanState) continue;

        if (!cleanGroup.empty()) {
            if (const auto* grpEl = dom.GetElement(el.parentId)) {
                const auto gn = dom.GetAttributeValue(grpEl->id, "x:Name");
                const auto gn2 = dom.GetAttributeValue(grpEl->id, "Name");
                const std::string_view curG = gn ? *gn : (gn2 ? *gn2 : std::string_view{});
                if (!curG.empty() && curG != cleanGroup) continue;
            }
        }
        return dom.RemoveElementInPlace(el.id, outError);
    }

    if (outError) *outError = "VisualState '" + std::string(cleanState) + "' not found";
    return false;
}

std::vector<XamlVisualStateInfo> XamlVsmAndStoryboardCodec::ListVisualStates(
    const aero::XamlDomDocument& dom,
    std::int32_t scopeRootId) {
    std::vector<XamlVisualStateInfo> states;

    for (const auto& grpEl : dom.Elements()) {
        if ((grpEl.localName.empty() ? grpEl.rawName : grpEl.localName) != "VisualStateGroup") continue;
        if (!IsDescendantOrSame(dom, grpEl.id, scopeRootId)) continue;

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
    std::string_view stateName) {
    const std::string_view cleanGroup = TrimSv(groupName);
    const std::string_view cleanState = TrimSv(stateName);
    if (cleanState.empty() || cleanState == "Normal") {
        return dom.SourceText();
    }

    aero::XamlDomDocument previewDom = dom;

    // Locate the matching `<VisualState>` in `previewDom`
    std::int32_t stateElemId = -1;
    std::int32_t vsmHostId = previewDom.RootElementId();
    for (const auto& el : previewDom.Elements()) {
        if ((el.localName.empty() ? el.rawName : el.localName) != "VisualState") continue;
        const auto sn = previewDom.GetAttributeValue(el.id, "x:Name");
        const auto sn2 = previewDom.GetAttributeValue(el.id, "Name");
        const std::string_view curS = sn ? *sn : (sn2 ? *sn2 : std::string_view{});
        if (curS != cleanState) continue;

        if (const auto* grpEl = previewDom.GetElement(el.parentId)) {
            const auto gn = previewDom.GetAttributeValue(grpEl->id, "x:Name");
            const auto gn2 = previewDom.GetAttributeValue(grpEl->id, "Name");
            const std::string_view curG = gn ? *gn : (gn2 ? *gn2 : std::string_view{});
            if (!cleanGroup.empty() && !curG.empty() && curG != cleanGroup) {
                continue;
            }
            if (const auto* groupsProp = previewDom.GetElement(grpEl->parentId)) {
                if (groupsProp->parentId >= 0) {
                    vsmHostId = groupsProp->parentId;
                }
            }
        }
        stateElemId = el.id;
        break;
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
        const std::int32_t targetId = d.targetName.empty()
            ? vsmHostId
            : previewDom.FindElementByName(d.targetName);
        if (targetId < 0) continue;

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
    const std::vector<std::pair<std::string, std::string>>& groupStates) {
    std::string curText = dom.SourceText();
    for (const auto& [grp, st] : groupStates) {
        if (st.empty() || st == "Base" || st == "Normal") continue;
        aero::XamlDomDocument stepDom;
        if (!aero::XamlDomDocument::Parse(curText, stepDom, nullptr)) break;
        curText = BuildPreviewXamlForVisualState(stepDom, grp, st);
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
        if (!pEl) return;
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
