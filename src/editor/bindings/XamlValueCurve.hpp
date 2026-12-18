#pragma once

#include "../editors/XamlNameScope.hpp"
#include "aero/visual/VisualAnimationEngine.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::xaml_value_curve {

using aero::XamlDomDocument;
using aero::XamlDomElement;

struct Channel {
    std::string target;
    std::string property;
    std::string note;
    std::vector<aero::VisualKeyFrame> keys;
    bool differsInCompiledPlayback = false;
};

inline std::string_view Tag(const XamlDomElement& el) {
    return el.localName.empty() ? std::string_view{el.rawName} : std::string_view{el.localName};
}

inline std::string_view Trim(std::string_view v) {
    const auto first = v.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    return v.substr(first, v.find_last_not_of(" \t\r\n") - first + 1);
}

inline bool Number(std::string_view v, float& out) {
    v = Trim(v);
    if (!v.empty() && v.front() == '+') v.remove_prefix(1);
    if (v.empty()) return false;
    const auto parsed = std::from_chars(v.data(), v.data() + v.size(), out, std::chars_format::general);
    return parsed.ec == std::errc{} && parsed.ptr == v.data() + v.size() &&
        std::isfinite(out) && std::fabs(out) <= 1'000'000.0f;
}

// Restrict the read-only first slice to comparable literal seconds / clock
// values; implicit Uniform/Paced, bindings and other markup stay source-only.
inline bool Time(std::string_view v, float& out) {
    v = Trim(v);
    const auto colon = v.find(':');
    if (colon == std::string_view::npos) {
        float factor = 1.0f;
        if (v.size() > 2 && (v.substr(v.size() - 2) == "ms" || v.substr(v.size() - 2) == "MS")) {
            factor = 0.001f;
            v.remove_suffix(2);
        } else if (v.size() > 1 && (v.back() == 's' || v.back() == 'S')) {
            v.remove_suffix(1);
        }
        if (!Number(v, out)) return false;
        out *= factor;
    } else {
        std::array<float, 3> parts{};
        std::size_t count = 0;
        while (!v.empty()) {
            const auto next = v.find(':');
            if (count == parts.size() || !Number(v.substr(0, next), parts[count]) || parts[count] < 0.0f)
                return false;
            const float component = parts[count++];
            if (next == std::string_view::npos) break;
            if (component != std::floor(component) || next + 1 == v.size()) return false;
            v.remove_prefix(next + 1);
        }
        if (count < 2 || parts[count - 1] >= 60.0f || (count == 3 && parts[1] >= 60.0f)) return false;
        out = count == 2 ? parts[0] * 60.0f + parts[1] : parts[0] * 3600.0f + parts[1] * 60.0f + parts[2];
    }
    return out >= 0.0f && out <= 3600.0f;
}

inline std::string_view Attr(const XamlDomDocument& dom, const XamlDomElement& el, std::string_view name) {
    return dom.GetAttributeValue(el.id, name).value_or(std::string_view{});
}

inline std::string_view Name(const XamlDomDocument& dom, const XamlDomElement& el) {
    return dom.GetAttributeValue(el.id, "x:Name").value_or(Attr(dom, el, "Name"));
}

inline bool CoreElement(const XamlDomDocument& dom, const XamlDomElement& el) {
    if (!el.prefix.empty()) return false;
    for (auto* p = &el; p; p = dom.GetElement(p->parentId)) {
        if (const auto uri = dom.GetAttributeValue(p->id, "xmlns"))
            return *uri == "http://schemas.microsoft.com/winfx/2006/xaml/presentation";
    }
    return false;
}

inline bool OnlyAttributes(const XamlDomElement& el, std::initializer_list<std::string_view> names) {
    for (const auto& attr : el.attributes) {
        if (std::find(names.begin(), names.end(), attr.rawName) == names.end()) return false;
    }
    return true;
}

inline bool ParseSpline(std::string_view literal, aero::VisualKeyFrame& key) {
    std::array<float, 4> n{};
    std::size_t count = 0;
    literal = Trim(literal);
    while (!literal.empty()) {
        const auto split = literal.find_first_of(", \t\r\n");
        if (count == n.size() || !Number(literal.substr(0, split), n[count]) ||
            n[count] < 0.0f || n[count] > 1.0f)
            return false;
        ++count;
        if (split == std::string_view::npos) break;
        const auto first = literal.find_first_not_of(", \t\r\n", split);
        if (first == std::string_view::npos) break;
        literal.remove_prefix(first);
    }
    if (count != n.size()) return false;
    // AeroGUI2 RuntimeXaml packs both points into the native evaluator's
    // parameter ABI. Reject out-of-range source instead of silently clamping.
    const auto q = [](float v) { return std::floor(v * 4000.0f + 0.5f); };
    key.easingKind = aero::EasingFunctionKind::Spline;
    key.easeParam0 = q(n[0]) * 4096.0f + q(n[1]);
    key.easeParam1 = q(n[2]) * 4096.0f + q(n[3]);
    key.easeParamMask = 16u;
    return true;
}

inline bool ParseEase(const XamlDomDocument& dom, const XamlDomElement& el, aero::VisualKeyFrame& key) {
    using Kind = aero::EasingFunctionKind;
    using Mode = aero::EasingMode;
    struct Entry { std::string_view tag; Kind kind; std::string_view p0; std::string_view p1; };
    constexpr Entry table[] = {
        {"QuadraticEase",Kind::Quadratic,{},{}}, {"CubicEase",Kind::Cubic,{},{}},
        {"QuarticEase",Kind::Quartic,{},{}}, {"QuinticEase",Kind::Quintic,{},{}},
        {"SineEase",Kind::Sine,{},{}}, {"CircleEase",Kind::Circle,{},{}},
        {"BackEase",Kind::Back,"Amplitude",{}},
        {"BounceEase",Kind::Bounce,"Bounces","Bounciness"},
        {"ElasticEase",Kind::Elastic,"Oscillations","Springiness"},
        {"ExponentialEase",Kind::Exponential,"Exponent",{}},
    };
    if (el.children.size() != 1u) return false;
    const auto* property = dom.GetElement(el.children.front());
    if (!property || Tag(*property) != "EasingDoubleKeyFrame.EasingFunction" ||
        !CoreElement(dom, *property) || !property->attributes.empty() ||
        !Trim(property->innerText).empty() || property->children.size() != 1u) return false;
    const auto* ease = dom.GetElement(property->children.front());
    if (!ease || !CoreElement(dom, *ease) || !ease->children.empty() || !Trim(ease->innerText).empty()) return false;
    const auto kind = std::find_if(std::begin(table), std::end(table), [&](const Entry& e) { return e.tag == Tag(*ease); });
    if (kind == std::end(table) || !OnlyAttributes(*ease, {"EasingMode", kind->p0, kind->p1})) return false;
    key.easingKind = kind->kind;
    const auto mode = dom.GetAttributeValue(ease->id, "EasingMode").value_or("EaseOut");
    if (mode == "EaseIn") key.easingMode = Mode::EaseIn;
    else if (mode == "EaseInOut") key.easingMode = Mode::EaseInOut;
    else if (mode != "EaseOut") return false;
    if (!kind->p0.empty()) {
        if (const auto raw = dom.GetAttributeValue(ease->id, kind->p0)) {
            if (!Number(*raw, key.easeParam0) || std::fabs(key.easeParam0) > 64.0f) return false;
            key.easeParamMask |= 1u;
        }
    }
    if (!kind->p1.empty()) {
        if (const auto raw = dom.GetAttributeValue(ease->id, kind->p1)) {
            if (!Number(*raw, key.easeParam1) || std::fabs(key.easeParam1) > 64.0f) return false;
            key.easeParamMask |= 2u;
        }
    }
    return true;
}

inline Channel Inspect(const XamlDomDocument& dom, std::int32_t scope,
                       std::int32_t boardId, std::int32_t trackId) {
    Channel out;
    const auto fail = [&](std::string_view why) {
        out.keys.clear();
        out.note = std::string(why);
        return out;
    };
    const auto* board = dom.GetElement(boardId);
    const auto* track = dom.GetElement(trackId);
    if (!board || Tag(*board) != "Storyboard" || xaml_ops::NameScopeOf(dom, boardId) != scope ||
        !track || track->parentId != boardId)
        return fail("Select a track in this exact XAML scope.");
    out.target = std::string(dom.GetAttributeValue(trackId, "Storyboard.TargetName").value_or(Attr(dom, *track, "TargetName")));
    out.property = std::string(dom.GetAttributeValue(trackId, "Storyboard.TargetProperty").value_or(Attr(dom, *track, "TargetProperty")));
    if (out.property != "Opacity" && out.property != "(UIElement.Opacity)" && out.property != "UIElement.Opacity")
        return fail("Value Curves currently support named Opacity tracks only.");
    if (Tag(*track) != "DoubleAnimationUsingKeyFrames" || !CoreElement(dom, *track) || !CoreElement(dom, *board))
        return fail("Requires an authored DoubleAnimationUsingKeyFrames track.");
    if (out.target.empty() || out.target.front() == '{')
        return fail("Value Curves require an explicit named element in this scope.");
    int sameName = 0;
    for (const auto& el : dom.Elements()) {
        if (Name(dom, el) == out.target && xaml_ops::NameScopeOf(dom, el.id) == scope) ++sameName;
    }
    if (sameName != 1) return fail("Target name is missing or ambiguous in this scope.");
    for (const auto otherId : board->children) {
        if (otherId == track->id) continue;
        const auto* other = dom.GetElement(otherId);
        if (!other) continue;
        const auto otherTarget = dom.GetAttributeValue(otherId, "Storyboard.TargetName").value_or(Attr(dom, *other, "TargetName"));
        const auto otherProp = dom.GetAttributeValue(otherId, "Storyboard.TargetProperty").value_or(Attr(dom, *other, "TargetProperty"));
        if (otherTarget == out.target && (otherProp == "Opacity" || otherProp == "(UIElement.Opacity)" || otherProp == "UIElement.Opacity"))
            return fail("Multiple tracks animate this target property; use XAML source.");
    }
    if (!OnlyAttributes(*board, {"x:Key", "x:Name", "Name", "Duration"}) ||
        !OnlyAttributes(*track, {"Storyboard.TargetName","Storyboard.TargetProperty","TargetName","TargetProperty","BeginTime","Duration"}) ||
        (dom.FindAttribute(trackId, "Storyboard.TargetName") && dom.FindAttribute(trackId, "TargetName")) ||
        (dom.FindAttribute(trackId, "Storyboard.TargetProperty") && dom.FindAttribute(trackId, "TargetProperty")) ||
        !Trim(track->innerText).empty())
        return fail("This timeline's timing or target expression is source-only.");
    for (const auto* el : {board, track}) {
        if (const auto duration = dom.GetAttributeValue(el->id, "Duration");
            duration && Trim(*duration) != "Automatic")
            return fail("Custom timeline duration is source-only.");
    }
    float begin = 0.0f;
    if (const auto start = dom.GetAttributeValue(trackId, "BeginTime"); start && !Time(*start, begin))
        return fail("BeginTime must be a literal duration.");
    if (track->children.empty() || track->children.size() > 96u)
        return fail("Value Curves support 1 to 96 authored keys.");
    float lastLocal = -1.0f;
    for (const auto id : track->children) {
        const auto* element = dom.GetElement(id);
        aero::VisualKeyFrame key;
        float local = 0.0f;
        if (!element || !CoreElement(dom, *element) || !Trim(element->innerText).empty() ||
            !Time(Attr(dom, *element, "KeyTime"), local) || !Number(Attr(dom, *element, "Value"), key.scalarValue))
            return fail("Non-literal key time or value is source-only; XAML is unchanged.");
        key.timeSec = begin + local;
        if (out.keys.empty() && local != 0.0f)
            return fail("Implicit value before the first key is source-only. Start with an authored key at 0s.");
        if (!out.keys.empty() && (local - lastLocal <= 1e-6f ||
                key.timeSec - out.keys.back().timeSec <= 1e-6f))
            return fail("Duplicate or unordered key times are source-only.");
        const auto tag = Tag(*element);
        if (tag == "LinearDoubleKeyFrame" || tag == "DiscreteDoubleKeyFrame") {
            if (!OnlyAttributes(*element, {"KeyTime","Value"}) || !element->children.empty())
                return fail("This key includes source-only markup.");
            key.discrete = tag == "DiscreteDoubleKeyFrame";
        } else if (tag == "SplineDoubleKeyFrame") {
            if (!OnlyAttributes(*element, {"KeyTime","Value","KeySpline"}) || !element->children.empty() ||
                !ParseSpline(Attr(dom, *element, "KeySpline"), key))
                return fail("Spline requires four literal KeySpline coordinates in 0..1.");
        } else if (tag == "EasingDoubleKeyFrame") {
            if (!OnlyAttributes(*element, {"KeyTime","Value"}) || !ParseEase(dom, *element, key))
                return fail("Unknown or non-literal easing is source-only; not approximated.");
        } else {
            return fail("This Double key type is source-only; not approximated.");
        }
        // The BAML visual runtime supports these, but the existing V3
        // compiled emitter does not currently preserve either field.
        if (!out.keys.empty() && (key.discrete || key.easingKind == aero::EasingFunctionKind::Spline))
            out.differsInCompiledPlayback = true;
        out.keys.push_back(key);
        lastLocal = local;
    }
    out.note = out.differsInCompiledPlayback
        ? "Design only: compiled Preview may differ for Hold or KeySpline." : "Authored Opacity · read-only";
    return out;
}

inline float SegmentValue(const aero::VisualKeyFrame& from, const aero::VisualKeyFrame& to, float u) {
    return from.scalarValue + (to.scalarValue - from.scalarValue) *
        aero::EvaluateEasing(to.easingKind, to.easingMode, u, to.easeParam0, to.easeParam1, to.easeParamMask);
}

inline std::optional<float> Sample(const Channel& channel, float sec) {
    if (channel.keys.empty() || !std::isfinite(sec) || sec < channel.keys.front().timeSec) return std::nullopt;
    const auto it = std::lower_bound(channel.keys.begin(), channel.keys.end(), sec,
        [](const auto& key, float t) { return key.timeSec < t; });
    if (it == channel.keys.end()) return channel.keys.back().scalarValue;
    if (it == channel.keys.begin() || it->timeSec == sec) return it->scalarValue;
    const auto& from = *(it - 1);
    if (it->discrete) return from.scalarValue;
    return SegmentValue(from, *it, (sec - from.timeSec) / (it->timeSec - from.timeSec));
}

// Visualization samples only; the live value always comes from Sample.
inline void AppendPoint(std::string& out, float sec, float value) {
    auto append = [&out](float scalar) {
        char buf[48];
        const auto result = std::to_chars(buf, buf + sizeof(buf), scalar,
            std::chars_format::general, std::numeric_limits<float>::max_digits10);
        if (result.ec == std::errc{}) out.append(buf, result.ptr);
    };
    if (!out.empty()) out.push_back(',');
    append(sec);
    out.push_back(':');
    append(value);
}

inline std::string EncodePoints(const Channel& channel, bool sampled) {
    std::string out;
    if (channel.keys.empty()) return out;
    AppendPoint(out, channel.keys.front().timeSec, channel.keys.front().scalarValue);
    for (std::size_t i = 1; i < channel.keys.size(); ++i) {
        const auto& from = channel.keys[i - 1];
        const auto& to = channel.keys[i];
        if (sampled && to.discrete) {
            AppendPoint(out, to.timeSec, from.scalarValue); // Preserve the vertical jump.
        } else if (sampled && to.easingKind != aero::EasingFunctionKind::Linear) {
            constexpr int steps = 48;
            for (int n = 1; n < steps; ++n) {
                const float u = static_cast<float>(n) / steps;
                AppendPoint(out, from.timeSec + (to.timeSec - from.timeSec) * u, SegmentValue(from, to, u));
            }
        }
        AppendPoint(out, to.timeSec, to.scalarValue);
    }
    return out;
}

inline bool ActiveBoard(const XamlDomDocument& dom, std::int32_t scope,
                        std::int32_t boardId, std::int32_t stateId,
                        std::string_view resource, std::string_view activeGroup, std::string_view activeState) {
    const auto* board = dom.GetElement(boardId);
    if (!board || Tag(*board) != "Storyboard" || xaml_ops::NameScopeOf(dom, boardId) != scope) return false;
    auto* parent = dom.GetElement(board->parentId);
    if (parent && Tag(*parent) == "VisualState.Storyboard") parent = dom.GetElement(parent->parentId);
    if (stateId >= 0) {
        if (!resource.empty() || activeGroup.empty() || !parent || parent->id != stateId ||
            Tag(*parent) != "VisualState" || Name(dom, *parent) != activeState) return false;
        const auto* group = dom.GetElement(parent->parentId);
        return group && Tag(*group) == "VisualStateGroup" && Name(dom, *group) == activeGroup;
    }
    if (resource.empty() || !activeGroup.empty() || !parent ||
        Attr(dom, *board, "x:Key") != resource) return false;
    const auto parentTag = Tag(*parent);
    return parentTag == "ResourceDictionary" ||
        (parentTag.size() >= 10 && parentTag.substr(parentTag.size() - 10) == ".Resources");
}

} // namespace aero_studio::xaml_value_curve
