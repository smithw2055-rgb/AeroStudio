#pragma once

#include "XamlInteractivityAuthoring.hpp"

namespace aero_studio::xaml_drag_drop {

using xaml_interaction::Attr;
using xaml_interaction::Doc;
using xaml_interaction::Node;
using xaml_interaction::OneOf;
using xaml_interaction::Resolve;
using xaml_interaction::Toolkit;

inline std::string_view Trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    return first == std::string_view::npos ? std::string_view{} :
        s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

inline bool Standard(const Doc& dom, const Node& n) {
    const auto ns = Resolve(dom, n, n.prefix);
    return ns == "http://schemas.microsoft.com/winfx/2006/xaml/presentation" || (n.prefix.empty() && ns.empty());
}

inline bool ToolkitName(const Doc& dom, const Node& n, std::string_view raw, std::string_view local) {
    const auto colon = raw.find(':');
    return colon != std::string_view::npos && raw.substr(colon + 1) == local &&
        Resolve(dom, n, std::string(raw.substr(0, colon))) == Toolkit;
}

inline std::string XamlKey(const Doc& dom, const Node& node) {
    for (const auto& a : node.attributes)
        if (a.localName == "Key" && !a.prefix.empty() &&
            Resolve(dom, node, a.prefix) == "http://schemas.microsoft.com/winfx/2006/xaml") return a.value;
    return {};
}

inline bool IsPanel(std::string_view type) {
    return OneOf(type, {"Grid", "StackPanel", "Canvas", "DockPanel", "WrapPanel", "UniformGrid", "VirtualizingStackPanel"});
}

inline bool IsSlot(std::string_view type) {
    return OneOf(type, {"ContentControl", "ListBoxItem", "ListViewItem", "TreeViewItem", "TabItem", "ListBox",
        "ListView", "ItemsControl", "TreeView", "Button", "ToggleButton", "RadioButton", "CheckBox"});
}

// Follow only an explicit inline Style or an unambiguous, same-document StaticResource
// in the selected list's resource ancestry. Never guess cross-file or dynamic scope.
inline const Node* ItemStyle(const Doc& dom, const Node& list, std::string& caption) {
    const auto val = dom.GetAttributeValue(list.id, "ItemContainerStyle");
    if (val) {
        const auto expr = Trim(*val);
        constexpr std::string_view prefix = "{StaticResource ";
        if (expr.rfind(prefix, 0) != 0 || expr.back() != '}') return nullptr;
        const auto key = Trim(expr.substr(prefix.size(), expr.size() - prefix.size() - 1u));
        if (key.empty() || key.find_first_of("{}, \t\r\n") != std::string_view::npos) return nullptr;
        for (auto scope = &list; scope; scope = dom.GetElement(scope->parentId)) {
            const Node* match = nullptr;
            bool mayResolveExternally = false;
            for (const auto id : scope->children) {
                const auto* resources = dom.GetElement(id);
                if (!resources || !Standard(dom, *resources) || resources->localName != scope->localName + ".Resources") continue;
                for (const auto childId : resources->children) {
                    const auto* child = dom.GetElement(childId);
                    if (!child) continue;
                    if (child->localName == "ResourceDictionary" && Standard(dom, *child)) {
                        // A dictionary with Source uses external content; never edit through it.
                        if (dom.FindAttribute(childId, "Source")) return nullptr;
                        for (const auto memberId : child->children) {
                            const auto* member = dom.GetElement(memberId);
                            if (member && member->localName == "ResourceDictionary.MergedDictionaries")
                                mayResolveExternally = true;
                            if (member && XamlKey(dom, *member) == key) {
                                if (match) return nullptr;
                                match = member;
                            }
                        }
                    } else if (XamlKey(dom, *child) == key) {
                        if (match) return nullptr;
                        match = child;
                    }
                }
            }
            if (match) {
                caption = "Shared item style: " + std::string(key);
                return match;
            }
            if (mayResolveExternally) return nullptr;
        }
        return nullptr;
    }
    const Node* match = nullptr;
    for (const auto id : list.children) {
        const auto* holder = dom.GetElement(id);
        if (!holder || !Standard(dom, *holder) || holder->localName != list.localName + ".ItemContainerStyle") continue;
        if (match || holder->children.size() != 1u) return nullptr;
        match = dom.GetElement(holder->children.front());
    }
    if (match) caption = "Inline item style";
    return match;
}

struct Field {
    std::string key, name, value;
    std::int32_t target = -1; // visual or Style where an absent field can be added
    std::int32_t setter = -1;
    bool editable = true;
    bool configured = false;
};

inline Field InspectField(const Doc& dom, const Node& owner, std::string key, bool style, bool editable) {
    Field f{key, {}, {}, owner.id, -1, editable};
    const std::string local = "DragDrop." + key;
    for (const auto& attr : owner.attributes) {
        if (style || !ToolkitName(dom, owner, attr.rawName, local)) continue;
        if (f.configured) f.editable = false;
        f.configured = true;
        f.name = attr.rawName;
        f.value = attr.value;
    }
    for (const auto cid : owner.children) {
        const auto* child = dom.GetElement(cid);
        if (!child) continue;
        if (style && child->localName == "Setter" && Standard(dom, *child) &&
            ToolkitName(dom, *child, Attr(*child, "Property"), local)) {
            if (f.configured || !child->isSelfClosing || !xaml_interaction::Only(*child, {"Property", "Value"}))
                f.editable = false;
            f.configured = true;
            f.setter = cid;
            f.value = Attr(*child, "Value");
            if (!dom.FindAttribute(cid, "Value")) { f.value = "Property element / object"; f.editable = false; }
        } else if (!style && ToolkitName(dom, *child, child->rawName, local)) {
            f.configured = true;
            f.editable = false;
            f.value = "Property element / object";
        }
    }
    return f;
}

// An ItemContainerStyle may occur before its ListBox in the source. Inserting
// a Setter renumbers later DOM IDs but does not change the selected visual's path.
inline std::vector<std::size_t> ChildPath(const Doc& dom, std::int32_t selected) {
    std::vector<std::size_t> path;
    for (auto n = dom.GetElement(selected); n && n->parentId >= 0;) {
        const auto* parent = dom.GetElement(n->parentId);
        if (!parent) return {};
        const auto at = std::find(parent->children.begin(), parent->children.end(), n->id);
        if (at == parent->children.end()) return {};
        path.push_back(static_cast<std::size_t>(at - parent->children.begin()));
        n = parent;
    }
    return path;
}

inline std::int32_t ResolveChildPath(const Doc& dom, const std::vector<std::size_t>& path) {
    auto id = dom.RootElementId();
    for (auto at = path.rbegin(); at != path.rend(); ++at) {
        const auto* n = dom.GetElement(id);
        if (!n || *at >= n->children.size()) return -1;
        id = n->children[*at];
    }
    return id;
}

inline bool Valid(std::string_view key, std::string_view value);

struct Selection {
    std::string token, caption, chosenHost;
    bool panel = false, slot = false, style = false, collectionTarget = false;
    std::vector<Field> fields;
};

inline Selection Inspect(const XamlDesignerController& designer, std::string_view document) {
    const auto& dom = designer.Dom();
    const auto* owner = dom.GetElement(designer.SelectedElementId());
    if (!owner || document.empty() || designer.SourceText() != dom.SourceText() ||
        designer.SelectedElementIds().size() != 1 || designer.IsolatedScopeElementId() >= 0 ||
        !Standard(dom, *owner)) return {};
    for (auto p = owner; p; p = dom.GetElement(p->parentId)) {
        if (designer.IsElementLocked(p->id) || p->localName == "ResourceDictionary" ||
            p->localName.find('.') != std::string::npos) return {};
    }

    Selection out;
    out.panel = IsPanel(owner->localName);
    out.slot = IsSlot(owner->localName);
    if (!out.panel && !out.slot) return {};
    const Node* itemsOwner = owner;
    if (owner->localName == "ListBox" || owner->localName == "ListView" || owner->localName == "ItemsControl") {
        std::string caption;
        const auto* style = ItemStyle(dom, *owner, caption);
        if (style && !designer.IsElementLocked(style->id) && style->localName == "Style" && Standard(dom, *style) &&
            OneOf(Trim(Attr(*style, "TargetType")), {"ListBoxItem", "ListViewItem", "ContentControl",
                "{x:Type ListBoxItem}", "{x:Type ListViewItem}", "{x:Type ContentControl}"})) {
            itemsOwner = style;
            out.style = true;
            out.caption = std::move(caption);
        } else if (dom.FindAttribute(owner->id, "ItemContainerStyle")) {
            out.caption = "ItemContainerStyle is source-only here; fields below affect this element only.";
        }
    }
    out.collectionTarget = !out.style && OneOf(owner->localName, {"ListBox", "ListView", "ItemsControl", "TreeView"});
    if (out.caption.empty()) out.caption = "Local settings on " + owner->localName;
    if (out.collectionTarget) out.caption += " The collection is a drop target; source roles belong on its items.";

    for (auto p = owner; p; p = dom.GetElement(p->parentId)) {
        if (!IsPanel(p->localName) || !Standard(dom, *p)) continue;
        const auto host = InspectField(dom, *p, "IsOverlayHost", false, true);
        if (host.value != "True" && host.value != "true" && host.value != "1") continue;
        const auto name = Attr(*p, "x:Name");
        out.chosenHost = name.empty() ? p->localName : name;
        break;
    }
    out.token = std::to_string(std::hash<std::string_view>{}(document)) + ":" +
        std::to_string(owner->id) + ":" + std::to_string(std::hash<std::string_view>{}(dom.SourceText()));

    if (out.panel) {
        auto host = InspectField(dom, *owner, "IsOverlayHost", false, true);
        const auto trimmed = Trim(host.value);
        if (!trimmed.empty() && trimmed.front() == '{') host.editable = false;
        out.fields.push_back(std::move(host));
    }
    if (out.slot) {
        for (const char* key : {"Role", "Kind", "MatchKind"}) {
            auto field = InspectField(dom, *itemsOwner, key, out.style, true);
            const auto trimmed = Trim(field.value);
            // Complex authored alternatives, including bindings on boolean/enums,
            // are shown intact rather than destroyed by a literal-only control.
            if (!trimmed.empty() && trimmed.front() == '{' && !Valid(field.key, trimmed)) field.editable = false;
            out.fields.push_back(std::move(field));
        }
        out.fields.push_back(InspectField(dom, *itemsOwner, "Transfer", out.style, false));
    }
    return out;
}

inline bool Valid(std::string_view key, std::string_view value) {
    if (value.empty()) return key != "Transfer";
    if (key == "IsOverlayHost" || key == "MatchKind") return OneOf(value, {"True", "False"});
    if (key == "Role") return OneOf(value, {"None", "Drag", "Drop", "DragAndDrop"});
    if (key != "Kind" || value.size() > 256u || value.find_first_of("\r\n\t") != std::string_view::npos) return false;
    if (value.front() != '{') return value.find_first_of("{}") == std::string_view::npos;
    // Allow an explicit Binding markup extension, not arbitrary property objects.
    return value.rfind("{Binding ", 0) == 0 && value.back() == '}' &&
        value.find_first_of("{}", 1) == value.size() - 1u && !Trim(value.substr(9, value.size() - 10)).empty();
}

// The current AeroGUI compiler emits DragDrop.EnsureInstalled for attached
// values, but does not import Aero.UI.Toolkit for those values alone. A proven
// Toolkit property element in the page causes its normal import path to run.
inline bool EnsureToolkitImport(Doc& dom, std::int32_t visual) {
    for (auto n = dom.GetElement(visual); n; n = dom.GetElement(n->parentId)) {
        for (const auto id : n->children) {
            const auto* prop = dom.GetElement(id);
            if (prop && OneOf(prop->localName, {"Interaction.Triggers", "Interaction.Behaviors"}) &&
                ToolkitName(dom, *prop, prop->rawName, prop->localName)) return true;
        }
    }
    const auto rootId = dom.RootElementId();
    const auto* root = dom.GetElement(rootId);
    if (!root) return false;
    bool triggers = false, behaviors = false;
    for (const auto id : root->children) {
        const auto* child = dom.GetElement(id);
        if (!child) continue;
        triggers |= child->localName == "Interaction.Triggers";
        behaviors |= child->localName == "Interaction.Behaviors";
    }
    if (triggers && behaviors) return false;
    std::string prefix;
    for (const auto& a : root->attributes)
        if (a.prefix == "xmlns" && a.value == Toolkit) { prefix = a.localName; break; }
    if (prefix.empty()) {
        prefix = "tk";
        for (int n = 1; !Resolve(dom, *root, prefix).empty(); ++n) prefix = "tk" + std::to_string(n);
        if (!dom.SetAttributeInPlace(rootId, "xmlns:" + prefix, Toolkit)) return false;
    }
    const std::string prop = triggers ? "Interaction.Behaviors" : "Interaction.Triggers";
    return dom.InsertChildInPlace(rootId, "<" + prefix + ":" + prop + "/>");
}

inline bool Apply(Doc& dom, const Selection& s, std::string_view key, std::string_view rawValue) {
    const auto it = std::find_if(s.fields.begin(), s.fields.end(), [&](const Field& f) { return f.key == key; });
    const auto value = Trim(rawValue);
    if (it == s.fields.end() || !it->editable || !Valid(key, value)) return false;
    if (s.collectionTarget && key == "Role" && !OneOf(value, {"", "None", "Drop"})) return false;
    const auto& f = *it;
    const auto* owner = dom.GetElement(f.target);
    if (!owner) return false;
    if (value.empty()) {
        if (!f.configured) return true;
        return f.setter >= 0 ? dom.RemoveElementInPlace(f.setter) : dom.RemoveAttributeInPlace(f.target, f.name);
    }
    bool patched = false;
    if (f.configured) {
        patched = f.setter >= 0 ? dom.SetAttributeInPlace(f.setter, "Value", value) :
            dom.SetAttributeInPlace(f.target, f.name, value);
    } else {
        std::string prefix;
        for (auto p = owner; p && prefix.empty(); p = dom.GetElement(p->parentId))
            for (const auto& a : p->attributes)
                if (a.prefix == "xmlns" && a.value == Toolkit && Resolve(dom, *owner, a.localName) == Toolkit)
                    prefix = a.localName;
        if (prefix.empty()) {
            prefix = "tk";
            for (int n = 1; !Resolve(dom, *owner, prefix).empty(); ++n) prefix = "tk" + std::to_string(n);
            // Keep new aliases on the root whenever no descendant shadows the
            // name. Existing, unrelated aliases and bindings remain unchanged.
            if (!dom.SetAttributeInPlace(dom.RootElementId(), "xmlns:" + prefix, Toolkit)) return false;
        }
        const auto property = prefix + ":DragDrop." + std::string(key);
        if (s.style && key != "IsOverlayHost")
            patched = dom.InsertChildInPlace(f.target, "<Setter Property=\"" + property + "\" Value=\"" +
                aero::EncodeXmlAttributeValue(value) + "\"/>");
        else
            patched = dom.SetAttributeInPlace(f.target, property, value);
    }
    return patched && EnsureToolkitImport(dom, f.target);
}

} // namespace aero_studio::xaml_drag_drop
