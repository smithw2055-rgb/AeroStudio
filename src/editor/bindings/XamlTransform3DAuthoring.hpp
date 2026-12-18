#pragma once

#include "XamlVfxAuthoring.hpp"

namespace aero_studio::xaml_transform_3d {

using xaml_vfx::Doc;
using xaml_vfx::Node;
inline constexpr std::string_view kExtension = "clr-namespace:AeroGUIExtensions";
inline constexpr std::array<std::string_view, 9> kFields{
    "RotationX", "RotationY", "RotationZ",
    "TranslateX", "TranslateY", "TranslateZ",
    "CenterX", "CenterY", "CenterZ"
};
inline constexpr float kLimit = 100000.0f;

struct Field { std::string value = "0"; bool editable = true; };
enum class Kind { Missing, Composite, SourceOnly };
struct Selection {
    int owner = -1;
    int object = -1;
    Kind kind = Kind::Missing;
    std::string token;
    std::array<Field, kFields.size()> fields;
};

inline std::string_view Namespace(const Doc& doc, const Node& node) {
    const std::string key = node.prefix.empty() ? "xmlns" : "xmlns:" + node.prefix;
    for (auto p = &node; p; p = doc.GetElement(p->parentId))
        for (const auto& attr : p->attributes)
            if (attr.rawName == key) return attr.value;
    return {};
}

inline std::string_view Trim(std::string_view s) {
    const auto begin = s.find_first_not_of(" \r\n\t");
    if (begin == std::string_view::npos) return {};
    return s.substr(begin, s.find_last_not_of(" \r\n\t") - begin + 1);
}

inline std::string_view LastPart(std::string_view name) {
    const auto dot = name.rfind('.');
    return dot == std::string_view::npos ? name : name.substr(dot + 1);
}

inline bool ConflictingTransform(std::string_view name) {
    return xaml_vfx::OneOf(LastPart(name), {"Projection", "Projection3D", "Transform3D",
        "Rotation3DX", "Rotation3DY", "Rotation3DZ", "Translation3DX", "Translation3DY",
        "Translation3DZ", "Scale3DX", "Scale3DY", "Scale3DZ", "CameraDistance"});
}

inline Selection InspectElement(const Doc& doc, const Node& owner) {
    Selection out;
    out.owner = owner.id;
    const auto prop = owner.localName + ".Transform3D";
    for (const auto& attr : owner.attributes)
        if (ConflictingTransform(attr.localName)) {
            out.kind = Kind::SourceOnly;
            return out;
        }
    for (const auto id : owner.children) {
        const auto* p = doc.GetElement(id);
        if (!p || p->localName.find('.') == std::string::npos || !ConflictingTransform(p->localName)) continue;
        if (out.kind != Kind::Missing || p->children.size() != 1 || !Trim(p->innerText).empty() ||
            !((p->localName == prop && xaml_vfx::Presentation(doc, *p)) ||
              (p->localName == "Element.Transform3D" && Namespace(doc, *p) == kExtension))) {
            out.kind = Kind::SourceOnly;
            return out;
        }
        const auto* object = doc.GetElement(p->children[0]);
        if (!object || object->localName != "CompositeTransform3D" || Namespace(doc, *object) != kExtension ||
            !Trim(object->innerText).empty()) {
            out.kind = Kind::SourceOnly;
            return out;
        }
        out.kind = Kind::Composite;
        out.object = object->id;
        for (std::size_t i = 0; i < kFields.size(); ++i) {
            auto& field = out.fields[i];
            if (const auto value = doc.GetAttributeValue(object->id, kFields[i])) {
                auto raw = Trim(*value);
                // std::from_chars does not accept a leading '+'.
                if (!raw.empty() && raw.front() == '+') raw.remove_prefix(1);
                field.value = raw;
                field.editable = xaml_vfx::Number(raw, -kLimit, kLimit);
            }
            for (const auto childId : object->children) {
                const auto* child = doc.GetElement(childId);
                if (child && child->localName.find('.') != std::string::npos &&
                    LastPart(child->localName) == kFields[i]) {
                    field.editable = false;
                    field.value = "XAML property";
                }
            }
        }
    }
    return out;
}

inline Selection Inspect(const XamlDesignerController& designer, std::string_view path) {
    const auto& doc = designer.Dom();
    const auto* owner = doc.GetElement(designer.SelectedElementId());
    if (path.empty() || !owner || !xaml_vfx::AllowedOwner(doc, *owner) ||
        designer.SelectedElementIds().size() != 1 || designer.SourceText() != doc.SourceText() ||
        designer.IsolatedScopeElementId() >= 0) return {};
    for (auto p = owner; p; p = doc.GetElement(p->parentId)) if (designer.IsElementLocked(p->id)) return {};
    auto out = InspectElement(doc, *owner);
    out.token = std::to_string(std::hash<std::string_view>{}(path)) + ":" + std::to_string(out.owner) +
        ":" + std::to_string(std::hash<std::string_view>{}(doc.SourceText()));
    return out;
}

inline bool Edit(Doc& doc, const Selection& selection, std::string_view field, std::string_view value) {
    const auto* owner = doc.GetElement(selection.owner);
    if (!owner) return false;
    const auto current = InspectElement(doc, *owner);
    if (field == "Add" && value.empty() && current.kind == Kind::Missing) {
        const auto property = owner->localName + ".Transform3D";
        const auto nl = doc.SourceText().find("\r\n") == std::string::npos ? "\n" : "\r\n";
        const auto size = owner->leadingLineIndentSpaces;
        return doc.InsertChildInPlace(owner->id, "<" + property + ">" + nl +
            std::string(size + 8u, ' ') +
            R"X(<aero3d:CompositeTransform3D xmlns:aero3d="clr-namespace:AeroGUIExtensions" RotationY="15"/>)X" +
            nl + std::string(size + 4u, ' ') + "</" + property + ">");
    }
    if (current.kind != Kind::Composite) return false;
    const auto it = std::find(kFields.begin(), kFields.end(), field);
    if (it == kFields.end()) return false;
    const auto i = static_cast<std::size_t>(it - kFields.begin());
    if (!current.fields[i].editable || !xaml_vfx::Number(value, -kLimit, kLimit)) return false;
    if (value == current.fields[i].value) return true;
    return doc.SetAttributeInPlace(current.object, field, value);
}

} // namespace aero_studio::xaml_transform_3d
