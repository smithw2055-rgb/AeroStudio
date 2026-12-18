#pragma once

#include "../editors/XamlNameScope.hpp"
#include "aero_studio/editors/XamlDesignerController.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::xaml_interaction {

using Doc = aero::XamlDomDocument;
using Node = aero::XamlDomElement;
constexpr std::string_view Toolkit = "clr-namespace:Aero.UI.Toolkit;assembly=Aero.UI.Toolkit";

inline bool OneOf(std::string_view text, std::initializer_list<std::string_view> values) {
    return std::find(values.begin(), values.end(), text) != values.end();
}

inline std::string Attr(const Node& node, std::string_view name) {
    for (const auto& a : node.attributes) if (a.rawName == name) return a.value;
    return {};
}

inline bool Only(const Node& node, std::initializer_list<std::string_view> names) {
    for (const auto& a : node.attributes) {
        if (a.prefix != "xmlns" && !OneOf(a.rawName, names)) return false;
    }
    return true;
}

inline std::string Resolve(const Doc& dom, const Node& node, const std::string& prefix) {
    const auto key = prefix.empty() ? std::string("xmlns") : "xmlns:" + prefix;
    for (auto p = &node; p; p = dom.GetElement(p->parentId))
        for (const auto& a : p->attributes) if (a.rawName == key) return a.value;
    return {};
}

inline bool IsToolkit(const Doc& dom, const Node& node) {
    return !node.prefix.empty() && Resolve(dom, node, node.prefix) == Toolkit;
}

// Only ordinary authored controls in the active namescope, not object-valued
// properties, resource definitions, template parts or similarly named user types.
inline bool Visual(const Doc& dom, const Node& node) {
    if (!node.prefix.empty() || !OneOf(node.localName, {
        "Window", "UserControl", "Grid", "StackPanel", "Canvas", "DockPanel", "Border",
        "Button", "ToggleButton", "RadioButton", "CheckBox", "TextBox", "TextBlock",
        "Image", "Rectangle", "Ellipse", "Path", "Slider", "ScrollViewer", "ListBox"})) return false;
    if (!OneOf(Resolve(dom, node, ""), {"", "http://schemas.microsoft.com/winfx/2006/xaml/presentation"}))
        return false;
    for (auto p = &node; p; p = dom.GetElement(p->parentId)) {
        if (p->localName.find('.') != std::string::npos || p->localName == "ResourceDictionary") return false;
    }
    return xaml_ops::NameScopeOf(dom, node.id) == dom.RootElementId();
}

inline bool CanClick(const Node& source) {
    return OneOf(source.localName, {"Button", "CheckBox", "RadioButton", "ToggleButton"});
}

inline bool CanDrag(const Doc& doc, const Node& source) {
    if (source.parentId < 0 || doc.FindAttribute(source.id, "RenderTransform")) return false;
    for (const auto id : source.children) {
        const auto* child = doc.GetElement(id);
        if (child && child->localName.find(".RenderTransform") != std::string::npos) return false;
    }
    return true;
}

inline bool KnownEvent(const Node& source, std::string_view event) {
    return (event == "Click" && CanClick(source)) || OneOf(event, {
        "Loaded", "MouseEnter", "MouseLeave", "MouseLeftButtonDown", "GotFocus",
        "Key.Enter", "Key.Space", "Key.Escape"});
}

struct Action {
    std::string event, property, value, target;
};

inline bool Valid(const Doc& dom, const Node& owner, const Action& action) {
    if (!KnownEvent(owner, action.event) || action.value.empty()) return false;
    if (action.property == "@GoToState" || action.property == "@PlaySound" ||
        action.property == "@ControlStoryboard" || action.property == "@InvokeCommand") {
        return action.value.size() <= 256 &&
            action.value.find_first_not_of(" \t") != std::string::npos &&
            action.value.find_first_of("{}\r\n\t") == std::string::npos;
    }
    const Node* target = &owner;
    if (!action.target.empty()) {
        target = nullptr;
        for (const auto& node : dom.Elements()) {
            if (Attr(node, "x:Name") != action.target && Attr(node, "Name") != action.target) continue;
            if (xaml_ops::NameScopeOf(dom, node.id) != xaml_ops::NameScopeOf(dom, owner.id)) continue;
            if (target || !Visual(dom, node)) return false;
            target = &node;
        }
        if (!target) return false;
    }
    if (action.property == "Text")
        return target->localName == "TextBlock" && action.value.size() <= 512 &&
            action.value.find_first_not_of(" \t") != std::string::npos &&
            action.value.find_first_of("{}\r\n\t") == std::string::npos;
    if (action.property == "Content")
        return OneOf(target->localName, {"Button", "CheckBox", "RadioButton", "ToggleButton"}) &&
            action.value.size() <= 512 && action.value.find_first_not_of(" \t") != std::string::npos &&
            action.value.find_first_of("{}\r\n\t") == std::string::npos;
    if (action.property == "Visibility") return OneOf(action.value, {"Visible", "Collapsed", "Hidden"});
    if (OneOf(action.property, {"Background", "Foreground", "BorderBrush"})) {
        return (action.value.size() == 7 || action.value.size() == 9) && action.value.front() == '#' &&
            action.value.find_first_not_of("0123456789ABCDEFabcdef", 1) == std::string::npos;
    }
    if (action.property == "IsEnabled") return OneOf(action.value, {"True", "False"});
    if (!OneOf(action.property, {"Width", "Height", "Opacity"})) return false;
    const char* end = action.value.data() + action.value.size();
    float number = 0.0f;
    const auto parsed = std::from_chars(action.value.data(), end, number, std::chars_format::fixed);
    return parsed.ec == std::errc{} && parsed.ptr == end && std::isfinite(number) &&
        number >= 0.0f && number <= (action.property == "Opacity" ? 1.0f : 100000.0f);
}

// Each row represents a single action (not an index into a global trigger list).
// Mixed/opaque objects are surfaced, but never offered a destructive fallback.
struct Row {
    int id = -1;
    Action action;
    std::string readOnly;
};

struct Selection {
    int owner = -1;
    int triggers = -1;
    int behaviors = -1;
    bool click = false;
    bool drag = false;
    std::string token;
    std::vector<Row> rows;
};

inline bool Whitespace(std::string_view region) {
    return region.find_first_not_of(" \r\n\t") == std::string_view::npos;
}

inline bool Leaf(const Doc& doc, const Node& node) {
    return node.isSelfClosing || (node.children.empty() && Whitespace(std::string_view(doc.SourceText()).substr(
        node.openTagSpan.endOffset, node.closeTagSpan.startOffset - node.openTagSpan.endOffset)));
}

inline Selection Inspect(const XamlDesignerController& designer, std::string_view document) {
    Selection result;
    const auto& doc = designer.Dom();
    const auto* owner = doc.GetElement(designer.SelectedElementId());
    if (document.empty() || !owner || designer.SelectedElementIds().size() != 1 ||
        designer.IsolatedScopeElementId() >= 0 || !Visual(doc, *owner) ||
        designer.SourceText() != doc.SourceText()) return result;
    for (auto p = owner; p; p = doc.GetElement(p->parentId))
        if (designer.IsElementLocked(p->id)) return result;
    result.owner = owner->id;
    result.click = CanClick(*owner);
    result.drag = CanDrag(doc, *owner);
    result.token = std::to_string(std::hash<std::string_view>{}(document)) + ":" +
        std::to_string(owner->id) + ":" + std::to_string(std::hash<std::string_view>{}(doc.SourceText()));
    for (const auto cid : owner->children) {
        const auto& collection = *doc.GetElement(cid);
        const bool drag = collection.localName == "Interaction.Behaviors";
        if (!drag && collection.localName != "Interaction.Triggers") continue;
        auto& property = drag ? result.behaviors : result.triggers;
        if (property != -1 || !IsToolkit(doc, collection) || !Only(collection, {})) {
            result.token.clear();
            result.rows.push_back({cid, {}, collection.rawName});
            continue;
        }
        property = cid;
        for (const auto entryId : collection.children) {
            const auto& entry = *doc.GetElement(entryId);
            auto readonly = [&]() { result.rows.push_back({entryId, {}, entry.rawName}); };
            if (drag) {
                const bool canAttach = result.drag;
                if (entry.localName == "MouseDragElementBehavior") result.drag = false;
                auto flag = Attr(entry, "ConstrainToParentBounds");
                if (flag.empty() && !doc.FindAttribute(entry.id, "ConstrainToParentBounds")) flag = "False";
                if (canAttach && entry.localName == "MouseDragElementBehavior" && IsToolkit(doc, entry) &&
                    Only(entry, {"ConstrainToParentBounds"}) && Leaf(doc, entry) && OneOf(flag, {"True", "False"}))
                    result.rows.push_back({entryId, {"MouseDrag", {}, flag, {}}, {}});
                else if (entry.localName == "TranslateZoomRotateBehavior" && IsToolkit(doc, entry) && Leaf(doc, entry))
                    result.rows.push_back({entryId, {"TranslateZoomRotate", {}, "True", {}}, {}});
                else readonly();
                continue;
            }
            const bool key = entry.localName == "KeyTrigger";
            const auto event = key ? "Key." + Attr(entry, "Key") : Attr(entry, "EventName");
            if (!IsToolkit(doc, entry) || !KnownEvent(*owner, event) || entry.children.empty() ||
                !(key ? Only(entry, {"Key"}) : (entry.localName == "EventTrigger" &&
                    event.find("Key.") != 0 && Only(entry, {"EventName"})))) {
                readonly();
                continue;
            }
            for (const auto id : entry.children) {
                const auto& act = *doc.GetElement(id);
                if (IsToolkit(doc, act) && act.localName == "ChangePropertyAction" &&
                    Only(act, {"PropertyName", "Value", "TargetName"}) && Leaf(doc, act)) {
                    Action a{event, Attr(act, "PropertyName"), Attr(act, "Value"), Attr(act, "TargetName")};
                    if (Valid(doc, *owner, a)) result.rows.push_back({id, a, {}});
                    else result.rows.push_back({id, {}, act.rawName});
                } else if (IsToolkit(doc, act) && act.localName == "GoToStateAction" && Leaf(doc, act)) {
                    result.rows.push_back({id, {event, "@GoToState", Attr(act, "StateName"), {}}, {}});
                } else if (IsToolkit(doc, act) && act.localName == "PlaySoundAction" && Leaf(doc, act)) {
                    result.rows.push_back({id, {event, "@PlaySound", Attr(act, "Source"), {}}, {}});
                } else if (IsToolkit(doc, act) && act.localName == "ControlStoryboardAction" && Leaf(doc, act)) {
                    const std::string opt = Attr(act, "ControlStoryboardOption").empty() ? "Play" : Attr(act, "ControlStoryboardOption");
                    result.rows.push_back({id, {event, "@ControlStoryboard", opt + ":" + Attr(act, "Storyboard"), {}}, {}});
                } else if (IsToolkit(doc, act) && act.localName == "InvokeCommandAction" && Leaf(doc, act)) {
                    result.rows.push_back({id, {event, "@InvokeCommand", Attr(act, "Command"), {}}, {}});
                } else {
                    result.rows.push_back({id, {}, act.rawName});
                }
            }
        }
    }
    return result;
}

// Preserve comments, whitespace, custom namespaces and unknown siblings. A
// container can be removed with its only child only when it is otherwise empty.
inline bool SoleContent(const Doc& doc, const Node& parent, const Node& child) {
    const std::string_view text(doc.SourceText());
    return parent.children.size() == 1 && Whitespace(text.substr(parent.openTagSpan.endOffset,
        child.fullSpan.startOffset - parent.openTagSpan.endOffset)) && Whitespace(text.substr(
        child.fullSpan.endOffset, parent.closeTagSpan.startOffset - child.fullSpan.endOffset));
}

inline bool Edit(Doc& doc, const Selection& s, std::string_view operation, std::int64_t rowId, const Action& a) {
    const auto* owner = doc.GetElement(s.owner);
    if (s.token.empty() || !owner) return false;
    const auto row = std::find_if(s.rows.begin(), s.rows.end(), [&](const Row& r) { return r.id == rowId; });
    const bool add = operation == "add";
    if (add ? rowId != -1 : row == s.rows.end() || !row->readOnly.empty()) return false;
    if (operation == "remove") {
        const auto* node = doc.GetElement(row->id);
        const auto* parent = doc.GetElement(node->parentId);
        if (parent->id != s.behaviors && SoleContent(doc, *parent, *node)) {
            node = parent;
            parent = doc.GetElement(node->parentId);
        }
        if ((parent->id == s.behaviors || parent->id == s.triggers) && SoleContent(doc, *parent, *node))
            node = parent;
        const auto span = node->fullSpan;
        auto text = doc.SourceText();
        text.erase(span.startOffset, span.Length());
        return Doc::Parse(text, doc);
    }

    const bool drag = a.event == "MouseDrag" || a.event == "TranslateZoomRotate";
    if (drag ? (!OneOf(a.value, {"True", "False"}) || !a.property.empty() || !a.target.empty()) :
        !Valid(doc, *owner, a)) return false;
    if (!add && a.event != row->action.event) return false;
    if (operation == "update") {
        const int id = row->id;
        auto set = [&](const char* key, const std::string& value) {
            const auto old = doc.GetAttributeValue(id, key);
            if (old && *old == value) return true;
            if (value.empty() && !old) return true;
            if (value.empty()) {
                const auto patch = doc.BuildRemoveAttributePatch(id, key);
                return patch && Doc::Parse(Doc::ApplyPatches(doc.SourceText(), {*patch}), doc);
            }
            return doc.SetAttributeInPlace(id, key, value);
        };
        if (a.event == "MouseDrag") return set("ConstrainToParentBounds", a.value);
        if (a.event == "TranslateZoomRotate") return true;
        if (a.property == "@GoToState") return set("StateName", a.value);
        if (a.property == "@PlaySound") return set("Source", a.value);
        if (a.property == "@InvokeCommand") {
            const std::string cmd = a.value.find("{Binding") == 0 ? a.value : ("{Binding " + a.value + "}");
            return set("Command", cmd);
        }
        if (a.property == "@ControlStoryboard") {
            const auto sep = a.value.find(':');
            const std::string opt = sep == std::string::npos ? "Play" : a.value.substr(0, sep);
            const std::string sb = sep == std::string::npos ? a.value : a.value.substr(sep + 1);
            const std::string sbRef = sb.find("{StaticResource") == 0 ? sb : ("{StaticResource " + sb + "}");
            return set("ControlStoryboardOption", opt) && set("Storyboard", sbRef);
        }
        return set("PropertyName", a.property) && set("Value", a.value) && set("TargetName", a.target);
    }

    const bool append = operation == "append";
    if ((!add && !append) || (drag && ((a.event == "MouseDrag" && !s.drag) || append))) return false;
    const int collection = drag ? s.behaviors : s.triggers;
    const int parentId = append ? doc.GetElement(row->id)->parentId : (collection < 0 ? s.owner : collection);
    const auto& parent = *doc.GetElement(parentId);
    std::string prefix;
    for (auto p = &parent; p && prefix.empty(); p = doc.GetElement(p->parentId))
        for (const auto& attr : p->attributes)
            if (attr.prefix == "xmlns" && attr.value == Toolkit && Resolve(doc, parent, attr.localName) == Toolkit)
                prefix = attr.localName;
    if (prefix.empty()) {
        // A local declaration avoids rebinding any existing tk: references.
        prefix = "tk";
        for (int i = 1; !Resolve(doc, parent, prefix).empty(); ++i) prefix = "tk" + std::to_string(i);
    }
    const auto ns = Resolve(doc, parent, prefix) == Toolkit ? std::string{} :
        " xmlns:" + prefix + "=\"" + std::string(Toolkit) + "\"";
    const auto q = prefix + ":";
    const auto nl = doc.SourceText().find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const auto indent = [&](std::size_t depth) {
        return nl + std::string(parent.leadingLineIndentSpaces + 4 * depth, ' ');
    };
    const auto wrap = [&](const std::string& tag, const std::string& attrs, const std::string& body, int depth) {
        return "<" + q + tag + attrs + ">" + indent(depth + 1) + body + indent(depth) + "</" + q + tag + ">";
    };
    std::string markup;
    if (a.event == "MouseDrag") {
        markup = "<" + q + "MouseDragElementBehavior ConstrainToParentBounds=\"" + a.value + "\"/>";
    } else if (a.event == "TranslateZoomRotate") {
        markup = "<" + q + "TranslateZoomRotateBehavior/>";
    } else {
        if (a.property == "@GoToState") {
            markup = "<" + q + "GoToStateAction StateName=\"" + aero::EncodeXmlAttributeValue(a.value) + "\" UseTransitions=\"True\"/>";
        } else if (a.property == "@PlaySound") {
            markup = "<" + q + "PlaySoundAction Source=\"" + aero::EncodeXmlAttributeValue(a.value) + "\"/>";
        } else if (a.property == "@InvokeCommand") {
            const std::string cmd = a.value.find("{Binding") == 0 ? a.value : ("{Binding " + a.value + "}");
            markup = "<" + q + "InvokeCommandAction Command=\"" + aero::EncodeXmlAttributeValue(cmd) + "\"/>";
        } else if (a.property == "@ControlStoryboard") {
            const auto sep = a.value.find(':');
            const std::string opt = sep == std::string::npos ? "Play" : a.value.substr(0, sep);
            const std::string sb = sep == std::string::npos ? a.value : a.value.substr(sep + 1);
            const std::string sbRef = sb.find("{StaticResource") == 0 ? sb : ("{StaticResource " + sb + "}");
            markup = "<" + q + "ControlStoryboardAction ControlStoryboardOption=\"" + aero::EncodeXmlAttributeValue(opt) +
                "\" Storyboard=\"" + aero::EncodeXmlAttributeValue(sbRef) + "\"/>";
        } else {
            markup = "<" + q + "ChangePropertyAction PropertyName=\"" + a.property +
                "\" Value=\"" + aero::EncodeXmlAttributeValue(a.value) + "\"";
            if (!a.target.empty()) markup += " TargetName=\"" + aero::EncodeXmlAttributeValue(a.target) + "\"";
            markup += "/>";
        }
        if (!append) {
            const bool key = a.event.find("Key.") == 0;
            markup = wrap(key ? "KeyTrigger" : "EventTrigger",
                key ? " Key=\"" + a.event.substr(4) + "\"" : " EventName=\"" + a.event + "\"",
                markup, collection < 0 ? 2 : 1);
        }
    }
    if (collection < 0)
        markup = wrap(drag ? "Interaction.Behaviors" : "Interaction.Triggers", ns, markup, 1);
    else if (!ns.empty()) return false;
    return doc.InsertChildInPlace(parentId, markup);
}

} // namespace aero_studio::xaml_interaction
