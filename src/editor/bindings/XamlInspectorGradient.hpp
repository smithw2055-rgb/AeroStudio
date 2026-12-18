#pragma once

#include "XamlNativeDrawingTools.hpp"
#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"

namespace aero_studio::xaml_inspector_gradient {

enum class Kind { Unavailable, New, Existing, ReadOnly };

struct Stop {
    const aero::XamlDomAttribute* offset = nullptr;
    const aero::XamlDomAttribute* color = nullptr;
    double value = 0;
};

struct Edit {
    Kind kind = Kind::Unavailable;
    std::string token;
    std::vector<Stop> stops;
    const aero::XamlDomAttribute* start = nullptr;
    const aero::XamlDomAttribute* end = nullptr;
    std::array<double, 2> p0{0, 0};
    // Aero.UI.LinearGradientBrush defaults to a vertical (0,0) -> (0,1) axis.
    std::array<double, 2> p1{0, 1};
    double angle = 90;
};

inline bool IsSupportedOwner(std::string_view tag, std::string_view prop) {
    if (tag == "Border") return prop == "Background" || prop == "BorderBrush";
    if (tag == "Grid" || tag == "Canvas" || tag == "StackPanel" || tag == "DockPanel" ||
        tag == "WrapPanel" || tag == "UniformGrid")
        return prop == "Background";
    if (tag == "Path" || tag == "Rectangle" || tag == "Ellipse" || tag == "Line" || tag == "Polygon" || tag == "Polyline")
        return prop == "Fill" || prop == "Stroke";
    return false;
}

inline bool Blank(std::string_view text) {
    return text.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

inline bool Plain(const aero::XamlDomAttribute* a) {
    return a && a->value == a->rawValueLiteral;
}

inline Edit Inspect(const XamlDesignerController& designer, const aero::AeroAppHost& host,
    std::string_view docIdentity, std::int32_t element, std::string_view property) {
    Edit out;
    if (docIdentity.empty() || property.empty() || designer.SelectedElementId() != element) return out;
    const auto& dom = designer.Dom();
    const auto* owner = dom.GetElement(element);
    if (!owner) return out;

    const std::string suffix = "." + std::string(property);
    const std::string rawPropertyTag = owner->localName + suffix;
    const aero::XamlDomElement* propertyNode = nullptr;
    bool ambiguous = false;
    bool styled = dom.FindAttribute(element, "Style") != nullptr;
    const aero::XamlDomAttribute* attr = nullptr;
    for (const auto& a : owner->attributes) {
        if (a.localName != property && a.localName != rawPropertyTag) continue;
        if (a.rawName != property || attr) ambiguous = true;
        else attr = &a;
    }
    for (const auto childId : owner->children) {
        const auto* child = dom.GetElement(childId);
        if (!child) continue;
        const auto& name = child->localName;
        if (name == owner->localName + ".Style") styled = true;
        if (name.size() < suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
        if (propertyNode || name != rawPropertyTag || !xaml_drawing::StandardTag(dom, *child)) ambiguous = true;
        else propertyNode = child;
    }
    const bool attrIsMarkup = attr && (!Plain(attr) || (!attr->value.empty() && attr->value.front() == '{'));
    const bool plainNonPropertyBrush = !propertyNode && !ambiguous && !attrIsMarkup;
    out.kind = plainNonPropertyBrush ? Kind::Unavailable : Kind::ReadOnly;
    out.token = std::string(docIdentity) + ":inspector-gradient:" + std::to_string(element) + ":" + std::string(property);
    if (ambiguous || (attr && propertyNode) || !xaml_drawing::StandardTag(dom, *owner) ||
        designer.SelectedElementIds().size() != 1 || designer.IsolatedScopeElementId() >= 0 ||
        designer.ClassifyPropertySource(element, property) == XamlValueSourceKind::AnimatedOrVsm) return out;
    for (auto p = owner; p; p = dom.GetElement(p->parentId)) {
        if (designer.IsElementLocked(p->id) || p->localName.find('.') != std::string::npos ||
            !xaml_drawing::StandardTag(dom, *p)) return out;
    }

    if (!IsSupportedOwner(owner->localName, property)) {
        out.kind = propertyNode ? Kind::ReadOnly : Kind::Unavailable;
        return out;
    }
    if (!propertyNode) {
        if (attr) {
            if (Plain(attr) && xaml_drawing::IsHexColor(attr->value)) out.kind = Kind::New;
            return out;
        }
        // No local value: offer creation only on a real empty Border paint slot.
        // XAML never changes style or resource declarations to create the brush.
        const auto* bounds = designer.FindElementBounds(element);
        const auto* node = bounds ? host.World().GetNode(bounds->visualNodeId) : nullptr;
        const bool hasPaint = !node || (property == "Background"
            ? (node->box.bgRgba != 0u || node->box.bgGradId > 0 || node->Image().HasSource())
            : (node->box.borderRgba != 0u || node->box.borderGradId > 0));
        if (owner->localName == "Border" && !styled && !hasPaint) out.kind = Kind::New;
        return out;
    }

    if (propertyNode->children.size() != 1 || !propertyNode->attributes.empty() || !Blank(propertyNode->innerText)) return out;
    const auto* brush = dom.GetElement(propertyNode->children.front());
    if (!brush || brush->localName != "LinearGradientBrush" ||
        !xaml_drawing::StandardTag(dom, *brush) || !Blank(brush->innerText)) return out;
    for (const auto& a : brush->attributes) {
        const auto& key = a.rawName;
        if (key != "StartPoint" && key != "EndPoint" && key != "Opacity" && key != "SpreadMethod" &&
            key != "MappingMode" && key != "x:Name" && key != "xmlns") return out;
    }
    if (dom.GetAttributeValue(brush->id, "MappingMode").value_or("RelativeToBoundingBox") != "RelativeToBoundingBox") return out;
    const auto spread = dom.GetAttributeValue(brush->id, "SpreadMethod").value_or("Pad");
    if (spread != "Pad" && spread != "Reflect" && spread != "Repeat") return out;

    const auto* start = dom.FindAttribute(brush->id, "StartPoint");
    const auto* end = dom.FindAttribute(brush->id, "EndPoint");
    const auto readPoint = [&](const aero::XamlDomAttribute* a, std::array<double, 2>& p) {
        if (!a) return true;
        const auto xy = Plain(a) ? xaml_drawing::Pair(a->value) : std::nullopt;
        if (!xy || (*xy)[0] < 0 || (*xy)[0] > 1 || (*xy)[1] < 0 || (*xy)[1] > 1) return false;
        p = *xy;
        return true;
    };
    if (!readPoint(start, out.p0) || !readPoint(end, out.p1)) return out;
    if (out.p0 == out.p1) return out;
    out.angle = std::atan2(out.p1[1] - out.p0[1], out.p1[0] - out.p0[0]) * (180.0 / 3.141592653589793);
    if (out.angle < 0) out.angle += 360;
    out.start = start;
    out.end = end;

    const auto* collection = brush;
    if (brush->children.size() == 1) {
        const auto* child = dom.GetElement(brush->children.front());
        if (child && child->localName == "LinearGradientBrush.GradientStops") {
            if (!xaml_drawing::StandardTag(dom, *child) || !child->attributes.empty() || !Blank(child->innerText)) return out;
            collection = child;
        }
    }
    if (collection->children.size() < 2 || collection->children.size() > 24) return out;
    for (const auto id : collection->children) {
        const auto* stop = dom.GetElement(id);
        if (!stop || stop->localName != "GradientStop" || !xaml_drawing::StandardTag(dom, *stop) ||
            !stop->children.empty() || !Blank(stop->innerText)) return out;
        for (const auto& a : stop->attributes) {
            if (a.rawName != "Offset" && a.rawName != "Color" && a.rawName != "x:Name") return out;
        }
        const auto* offset = dom.FindAttribute(id, "Offset");
        const auto* color = dom.FindAttribute(id, "Color");
        if (!Plain(offset) || !Plain(color) || !xaml_drawing::IsHexColor(color->value)) return out;
        const auto value = xaml_drawing::LiteralNumber(offset->value);
        if (!value || *value < 0 || *value > 1) return out;
        out.stops.push_back({offset, color, *value});
    }
    out.kind = Kind::Existing;
    return out;
}

inline std::string StopsForUi(const Edit& edit) {
    std::string result;
    for (const auto& stop : edit.stops) {
        if (!result.empty()) result += ";";
        result += stop.offset->value + ":" + stop.color->value;
    }
    return result;
}

// Each authored stop stays at its original ordinal and identifier. '*' is untouched.
// Existing brush edits never use the create serializer or its sorting.
inline std::optional<std::string> Patch(const aero::XamlDomDocument& dom, const Edit& edit,
    std::string_view stops, std::string_view requestedAngle) {
    if (edit.kind != Kind::Existing || stops.size() > 1000) return std::nullopt;
    std::vector<aero::XamlTextPatch> patches;
    const auto add = [&](const aero::XamlDomAttribute* attr, std::string next) {
        const auto span = attr->valueInnerSpan;
        if (attr->rawValueLiteral != next) patches.push_back({span.startOffset, span.Length(), std::move(next)});
    };
    std::vector<double> nextOffsets;
    for (std::size_t i = 0; i < edit.stops.size(); ++i) {
        const auto separator = stops.find(';');
        if ((separator == std::string_view::npos) != (i + 1 == edit.stops.size())) return std::nullopt;
        const auto item = stops.substr(0, separator);
        const auto colon = item.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        const auto offset = item.substr(0, colon);
        const auto color = item.substr(colon + 1);
        const auto& original = edit.stops[i];
        double value = original.value;
        if (offset != "*") {
            const auto parsed = xaml_drawing::LiteralNumber(offset);
            if (!parsed || *parsed < 0 || *parsed > 1) return std::nullopt;
            value = *parsed;
            if (value != original.value) add(original.offset, std::string(offset));
        }
        nextOffsets.push_back(value);
        if (color != "*") {
            if (!xaml_drawing::IsHexColor(color)) return std::nullopt;
            const auto originalColor = aero::ParseColorLiteral(original.color->value);
            const auto editedColor = aero::ParseColorLiteral(color);
            if (editedColor.r != originalColor.r || editedColor.g != originalColor.g ||
                editedColor.b != originalColor.b || editedColor.a != originalColor.a) add(original.color, std::string(color));
        }
        if (separator != std::string_view::npos) stops.remove_prefix(separator + 1);
    }
    for (std::size_t i = 0; i < edit.stops.size(); ++i) {
        for (std::size_t j = i + 1; j < edit.stops.size(); ++j) {
            const double before = edit.stops[i].value - edit.stops[j].value;
            const double after = nextOffsets[i] - nextOffsets[j];
            // Never move a stop across its authored neighbours or change hard-stop ordering.
            const bool changed = nextOffsets[i] != edit.stops[i].value || nextOffsets[j] != edit.stops[j].value;
            const float beforeNative = static_cast<float>(edit.stops[i].value) - static_cast<float>(edit.stops[j].value);
            const float afterNative = static_cast<float>(nextOffsets[i]) - static_cast<float>(nextOffsets[j]);
            if ((before < 0 && after >= 0) || (before > 0 && after <= 0) || (before == 0 && changed) ||
                (beforeNative < 0 && afterNative >= 0) || (beforeNative > 0 && afterNative <= 0) ||
                (beforeNative == 0 && changed)) return std::nullopt;
        }
    }
    if (!requestedAngle.empty()) {
        const auto angle = xaml_drawing::LiteralNumber(requestedAngle);
        if (!angle || *angle < 0 || *angle >= 360 || !edit.start || !edit.end) return std::nullopt;
        if (std::abs(*angle - edit.angle) > 0.0001) {
            const double radians = *angle * (3.141592653589793 / 180.0);
            const double cx = (edit.p0[0] + edit.p1[0]) / 2;
            const double cy = (edit.p0[1] + edit.p1[1]) / 2;
            const double r = std::hypot(edit.p1[0] - edit.p0[0], edit.p1[1] - edit.p0[1]) / 2;
            const double dx = r * std::cos(radians);
            const double dy = r * std::sin(radians);
            for (auto v : {cx-dx, cy-dy, cx+dx, cy+dy}) if (v < -0.0000005 || v > 1.0000005) return std::nullopt;
            const auto coordinate = [](double value) {
                char buf[32]{};
                const auto number = std::to_chars(buf, buf + sizeof(buf), std::clamp(value, 0.0, 1.0), std::chars_format::fixed, 12);
                if (number.ec != std::errc{}) return std::string{};
                auto* end = number.ptr;
                while (end > buf && end[-1] == '0') --end;
                if (end > buf && end[-1] == '.') --end;
                return std::string(buf, end);
            };
            const auto startText = coordinate(cx-dx) + "," + coordinate(cy-dy);
            const auto endText = coordinate(cx+dx) + "," + coordinate(cy+dy);
            const auto p0 = xaml_drawing::Pair(startText);
            const auto p1 = xaml_drawing::Pair(endText);
            if (!p0 || !p1 || (static_cast<float>((*p0)[0]) == static_cast<float>((*p1)[0]) &&
                static_cast<float>((*p0)[1]) == static_cast<float>((*p1)[1]))) return std::nullopt;
            add(edit.start, startText);
            add(edit.end, endText);
        }
    }
    std::sort(patches.begin(), patches.end(), [](const auto& a, const auto& b) { return a.replaceStart > b.replaceStart; });
    std::string result = dom.SourceText();
    std::size_t previous = result.size();
    for (const auto& patch : patches) {
        if (patch.replaceStart > previous || patch.replaceLength > previous - patch.replaceStart) return std::nullopt;
        result.replace(patch.replaceStart, patch.replaceLength, patch.replacementText);
        previous = patch.replaceStart;
    }
    return result;
}

inline std::optional<std::vector<XamlGradientStop>> ParseNew(std::string_view spec) {
    std::vector<XamlGradientStop> out;
    if (spec.size() > 1000) return std::nullopt;
    while (!spec.empty()) {
        const auto end = spec.find(';');
        const auto item = spec.substr(0, end);
        const auto colon = item.find(':');
        if (colon == std::string_view::npos || out.size() >= 24) return std::nullopt;
        const auto offset = xaml_drawing::LiteralNumber(item.substr(0, colon));
        const auto color = item.substr(colon + 1);
        if (!offset || *offset < 0 || *offset > 1 || !xaml_drawing::IsHexColor(color) ||
            (!out.empty() && *offset - static_cast<double>(out.back().offset) < 0.0000011)) return std::nullopt;
        out.push_back({static_cast<float>(*offset), std::string(color)});
        if (end == std::string_view::npos) break;
        spec.remove_prefix(end + 1);
        if (spec.empty()) return std::nullopt;
    }
    return out.size() >= 2 ? std::optional{std::move(out)} : std::nullopt;
}

} // namespace aero_studio::xaml_inspector_gradient
