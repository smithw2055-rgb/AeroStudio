#pragma once

#include "aero_studio/editors/XamlDesignerController.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::xaml_vfx {

using Doc = aero::XamlDomDocument;
using Node = aero::XamlDomElement;

enum class Group { Effect, OpacityMask, Projection3D, Clip, Count };

inline constexpr std::array<std::string_view, 4> kNames{"Effect", "OpacityMask", "Projection3D", "Clip"};
inline constexpr std::string_view kPresentation = "http://schemas.microsoft.com/winfx/2006/xaml/presentation";

inline std::string_view GroupName(Group g) { return kNames[static_cast<std::size_t>(g)]; }

inline bool OneOf(std::string_view s, std::initializer_list<std::string_view> allowed) {
    return std::find(allowed.begin(), allowed.end(), s) != allowed.end();
}

inline bool Presentation(const Doc& doc, const Node& node) {
    if (!node.prefix.empty()) return false;
    for (auto n = &node; n; n = doc.GetElement(n->parentId)) {
        for (const auto& a : n->attributes) if (a.rawName == "xmlns") return a.value == kPresentation;
    }
    // AeroGUI's legacy SDK accepts unqualified primitives with no default namespace.
    return true;
}

inline bool BasicNode(const Doc& doc, const Node& node) {
    return Presentation(doc, node) && node.innerText.find_first_not_of(" \r\n\t") == std::string::npos;
}

inline bool AllowedOwner(const Doc& doc, const Node& n) {
    if (!OneOf(n.localName, {"Window","UserControl","Grid","StackPanel","Canvas","DockPanel","WrapPanel",
        "UniformGrid","Viewbox","Border","Button","ToggleButton","RadioButton","CheckBox","TextBox",
        "TextBlock","Image","Rectangle","Ellipse","Path","Slider","ProgressBar","ScrollViewer",
        "ListBox","ItemsControl","TabControl","ComboBox","Expander","MotionView"})) return false;
    for (auto p = &n; p; p = doc.GetElement(p->parentId))
        if (!Presentation(doc, *p) || p->localName.find('.') != std::string::npos ||
            XamlDesignerController::IsNonVisualXamlTag(p->localName)) return false;
    return true;
}

inline bool Number(std::string_view s, float lo, float hi, float* value = nullptr) {
    if (s.empty() || s.size() > 32) return false;
    float v = 0.0f;
    const auto* end = s.data() + s.size();
    const auto parsed = std::from_chars(s.data(), end, v, std::chars_format::general);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(v) || v < lo || v > hi)
        return false;
    if (value) *value = v;
    return true;
}

inline bool Point(std::string_view s) {
    const auto comma = s.find(',');
    return comma != std::string_view::npos && Number(s.substr(0, comma), 0, 1) &&
        Number(s.substr(comma + 1), 0, 1);
}

inline bool AnyPoint(std::string_view s) {
    const auto comma = s.find(',');
    return comma != std::string_view::npos && Number(s.substr(0, comma), -4096, 4096) &&
        Number(s.substr(comma + 1), -4096, 4096);
}

inline bool RectLiteral(std::string_view s) {
    float v[4]{};
    std::size_t pos = 0;
    for (int i = 0; i < 4; ++i) {
        const auto next = (i < 3) ? s.find(',', pos) : std::string_view::npos;
        if (i < 3 && next == std::string_view::npos) return false;
        const auto tok = (i < 3) ? s.substr(pos, next - pos) : s.substr(pos);
        if (!Number(tok, i < 2 ? -4096.0f : 0.0f, 8192.0f, &v[i])) return false;
        if (i < 3) pos = next + 1;
    }
    return v[2] >= 0.0f && v[3] >= 0.0f;
}

inline bool Color(std::string_view s) {
    return (s.size() == 7 || s.size() == 9) && s[0] == '#' &&
        s.find_first_not_of("0123456789ABCDEFabcdef", 1) == std::string_view::npos;
}

struct Field {
    std::string_view key, attribute;
    int node = -1;
    float min = 0, max = 1;
    std::string_view value;
};

struct Slot {
    std::string_view kind;
    bool sourceOnly = false;
    bool canRemove = false;
    int property = -1;
    std::vector<Field> fields;
};

struct Selection {
    int owner = -1;
    std::string token;
    bool hasClip = false;
    std::array<Slot, static_cast<std::size_t>(Group::Count)> slots;
};

inline bool Literal(const Field& field, std::string_view value) {
    if (field.attribute == "Color") return Color(value);
    if (field.attribute == "StartPoint" || field.attribute == "EndPoint") return Point(value);
    if (field.attribute == "Center") return AnyPoint(value);
    if (field.attribute == "Rect") return RectLiteral(value);
    return Number(value, field.min, field.max);
}

inline Slot InspectSlot(const Doc& doc, const Node& owner, Group group) {
    Slot slot;
    const auto name = GroupName(group);
    const auto ownerKey = owner.localName + "." + std::string(name);
    const auto baseKey = std::string(group == Group::Projection3D ? "Element." : "UIElement.") + std::string(name);

    // Preserve attribute forms, attached aliases, standard Projection, existing
    // transforms that would be clobbered, and binding/resource expressions.
    auto matches = [&](std::string_view local) {
        const auto dot = local.rfind('.');
        local = dot == std::string_view::npos ? local : local.substr(dot + 1);
        if (local == name) return true;
        if (group != Group::Projection3D) return false;
        return OneOf(local, {"Projection", "Transform3D", "Rotation3DX", "Rotation3DY", "Rotation3DZ",
            "Translation3DX", "Translation3DY", "Translation3DZ", "Scale3DX", "Scale3DY", "Scale3DZ",
            "CameraDistance"});
    };
    for (const auto& attr : owner.attributes) if (matches(attr.localName)) slot.sourceOnly = true;
    for (const auto id : owner.children) {
        const auto& node = *doc.GetElement(id);
        if (node.localName.find('.') == std::string::npos || !matches(node.localName)) continue;
        if (slot.property >= 0 || !BasicNode(doc, node) || !node.attributes.empty() ||
            node.children.size() != 1 || (node.localName != ownerKey && node.localName != baseKey)) {
            slot.sourceOnly = true;
            continue;
        }
        slot.property = id;
    }
    if (slot.sourceOnly || slot.property < 0) return slot;
    const auto& property = *doc.GetElement(slot.property);
    const auto& object = *doc.GetElement(property.children[0]);
    slot.kind = object.localName;
    const auto add = [&](const Node& node, std::string_view key, std::string_view attr,
                         std::string_view def, float lo = 0, float hi = 1) {
        auto& field = slot.fields.emplace_back(Field{key, attr, node.id, lo, hi, def});
        for (const auto& a : node.attributes) if (a.rawName == attr) field.value = a.value;
        if (!Literal(field, field.value)) slot.sourceOnly = true;
    };
    if (!BasicNode(doc, object)) slot.sourceOnly = true;
    const bool mask = group == Group::OpacityMask && slot.kind == "LinearGradientBrush";
    if (group == Group::Effect && slot.kind == "BlurEffect") {
        add(object, "Radius", "Radius", "5", 0, 128);
    } else if (group == Group::Effect && slot.kind == "DropShadowEffect") {
        add(object, "BlurRadius", "BlurRadius", "5", 0, 128);
        add(object, "ShadowDepth", "ShadowDepth", "5", 0, 128);
        add(object, "Direction", "Direction", "315", -360, 360);
        add(object, "Color", "Color", "#FF000000");
        add(object, "Opacity", "Opacity", "1");
    } else if (group == Group::Projection3D && slot.kind == "PlaneProjection") {
        add(object, "RotationX", "RotationX", "0", -360, 360);
        add(object, "RotationY", "RotationY", "0", -360, 360);
        add(object, "RotationZ", "RotationZ", "0", -360, 360);
        add(object, "GlobalOffsetX", "GlobalOffsetX", "0", -4096, 4096);
        add(object, "GlobalOffsetY", "GlobalOffsetY", "0", -4096, 4096);
        add(object, "GlobalOffsetZ", "GlobalOffsetZ", "0", -4096, 4096);
        add(object, "LocalOffsetX", "LocalOffsetX", "0", -4096, 4096);
        add(object, "LocalOffsetY", "LocalOffsetY", "0", -4096, 4096);
        add(object, "LocalOffsetZ", "LocalOffsetZ", "0", -4096, 4096);
    } else if (group == Group::Clip && slot.kind == "RectangleGeometry") {
        add(object, "Rect", "Rect", "0,0,160,64", 0, 8192);
        add(object, "RadiusX", "RadiusX", "0", 0, 1024);
        add(object, "RadiusY", "RadiusY", "0", 0, 1024);
    } else if (group == Group::Clip && slot.kind == "EllipseGeometry") {
        add(object, "Center", "Center", "48,48", -4096, 4096);
        add(object, "RadiusX", "RadiusX", "48", 0, 4096);
        add(object, "RadiusY", "RadiusY", "48", 0, 4096);
    } else if (mask && object.children.size() == 2) {
        add(object, "StartPoint", "StartPoint", "0,0");
        add(object, "EndPoint", "EndPoint", "1,1");
        add(object, "Opacity", "Opacity", "1");
        for (int i = 0; i < 2; ++i) {
            const auto& stop = *doc.GetElement(object.children[static_cast<std::size_t>(i)]);
            if (!BasicNode(doc, stop) || stop.localName != "GradientStop" || !stop.children.empty())
                slot.sourceOnly = true;
            add(stop, i == 0 ? "StartColor" : "EndColor", "Color", "");
            add(stop, i == 0 ? "StartOffset" : "EndOffset", "Offset", "");
        }
        float first = 0, second = 0;
        if (!Number(slot.fields[4].value, 0, 1, &first) || !Number(slot.fields[6].value, 0, 1, &second) ||
            first >= second) slot.sourceOnly = true;
    } else {
        slot.sourceOnly = true;
    }
    if (!mask && !object.children.empty()) slot.sourceOnly = true;
    auto hasOpaqueAttrs = [&](const Node& node) {
        for (const auto& a : node.attributes)
            if (std::none_of(slot.fields.begin(), slot.fields.end(),
                [&](const Field& f) { return f.node == node.id && f.attribute == a.rawName; })) return true;
        return false;
    };
    if (hasOpaqueAttrs(object)) slot.sourceOnly = true;
    if (mask) for (const auto id : object.children)
        if (hasOpaqueAttrs(*doc.GetElement(id))) slot.sourceOnly = true;
    const auto span = property.fullSpan;
    const auto source = std::string_view(doc.SourceText()).substr(span.startOffset, span.Length());
    // Field edits preserve comments and processing instructions; clearing their
    // containing object would not. Never offer that destructive fallback.
    slot.canRemove = !slot.sourceOnly && source.find("<!") == std::string_view::npos &&
        source.find("<?") == std::string_view::npos;
    if (slot.sourceOnly) slot.fields.clear();
    return slot;
}

inline Selection Inspect(const XamlDesignerController& designer, std::string_view path) {
    Selection s;
    const auto& doc = designer.Dom();
    const auto* owner = doc.GetElement(designer.SelectedElementId());
    if (path.empty() || !owner || !AllowedOwner(doc, *owner) || designer.SelectedElementIds().size() != 1 ||
        designer.SourceText() != doc.SourceText() || designer.IsolatedScopeElementId() >= 0) return s;
    for (auto p = owner; p; p = doc.GetElement(p->parentId)) if (designer.IsElementLocked(p->id)) return s;
    s.owner = owner->id;
    s.token = std::to_string(std::hash<std::string_view>{}(path)) + ":" + std::to_string(s.owner) +
        ":" + std::to_string(std::hash<std::string_view>{}(doc.SourceText()));
    for (std::size_t i = 0; i < s.slots.size(); ++i)
        s.slots[i] = InspectSlot(doc, *owner, static_cast<Group>(i));
    for (const auto& a : owner->attributes) if (a.localName == "Clip") s.hasClip = true;
    for (const auto id : owner->children) {
        const auto& tag = doc.GetElement(id)->localName;
        if (tag.size() > 5 && tag.compare(tag.size() - 5, 5, ".Clip") == 0) s.hasClip = true;
    }
    return s;
}

inline bool Edit(Doc& doc, const Selection& s, std::string_view group, std::string_view key, std::string_view value) {
    if (s.token.empty() || !doc.GetElement(s.owner)) return false;
    if (group == "Clip" && key == "Add" && !s.hasClip) {
        const auto size = doc.GetElement(s.owner)->leadingLineIndentSpaces;
        const std::string nl = doc.SourceText().find("\r\n") == std::string::npos ? "\n" : "\r\n";
        const auto inner = nl + std::string(size + 8u, ' ');
        const auto close = nl + std::string(size + 4u, ' ');
        std::string snippet;
        if (value == "RectangleGeometry") snippet = R"X(<RectangleGeometry Rect="0,0,160,64" RadiusX="0" RadiusY="0"/>)X";
        else if (value == "EllipseGeometry") snippet = R"X(<EllipseGeometry Center="48,48" RadiusX="48" RadiusY="48"/>)X";
        else return false;
        return doc.InsertChildInPlace(s.owner, "<UIElement.Clip>" + inner + snippet + close + "</UIElement.Clip>");
    }
    const auto it = std::find(kNames.begin(), kNames.end(), group);
    if (it == kNames.end()) return false;
    const auto& slot = s.slots[static_cast<std::size_t>(it - kNames.begin())];
    if (slot.sourceOnly) return false;
    if (key == "Add" && slot.property < 0) {
        const auto size = doc.GetElement(s.owner)->leadingLineIndentSpaces;
        const std::string nl = doc.SourceText().find("\r\n") == std::string::npos ? "\n" : "\r\n";
        const auto inner = nl + std::string(size + 8u, ' ');
        const auto stop = nl + std::string(size + 12u, ' ');
        const auto close = nl + std::string(size + 4u, ' ');
        std::string prop, snippet;
        if (group == "Effect") {
            prop = "UIElement.Effect";
            if (value == "BlurEffect") snippet = R"X(<BlurEffect Radius="8"/>)X";
            else if (value == "DropShadowEffect") snippet =
                R"X(<DropShadowEffect BlurRadius="8" ShadowDepth="4" Direction="315" Color="#FF000000" Opacity="0.6"/>)X";
            else return false;
        } else if (group == "OpacityMask" && value == "LinearGradientBrush") {
            prop = "UIElement.OpacityMask";
            snippet = "<LinearGradientBrush StartPoint=\"0,0\" EndPoint=\"0,1\">" + stop +
                "<GradientStop Offset=\"0\" Color=\"#FFFFFFFF\"/>" + stop +
                "<GradientStop Offset=\"1\" Color=\"#00FFFFFF\"/>" + inner + "</LinearGradientBrush>";
        } else if (group == "Projection3D" && value == "PlaneProjection") {
            prop = "Element.Projection3D";
            snippet = R"X(<PlaneProjection RotationY="25"/>)X";
        } else return false;
        return doc.InsertChildInPlace(s.owner, "<" + prop + ">" + inner + snippet + close + "</" + prop + ">");
    }
    if (key == "Remove" && slot.canRemove && value.empty())
        return doc.RemoveElementInPlace(slot.property);
    const auto f = std::find_if(slot.fields.begin(), slot.fields.end(),
        [&](const Field& field) { return field.key == key; });
    if (f == slot.fields.end() || !Literal(*f, value)) return false;
    if (key == "StartOffset" || key == "EndOffset") {
        float first = 0, second = 0;
        if (!Number(key == "StartOffset" ? value : slot.fields[4].value, 0, 1, &first) ||
            !Number(key == "EndOffset" ? value : slot.fields[6].value, 0, 1, &second) || first >= second) return false;
    }
    if (f->value == value) return true;
    return doc.SetAttributeInPlace(f->node, f->attribute, value);
}

} // namespace aero_studio::xaml_vfx
