#pragma once

#include "aero/compiler/XamlDom.hpp"

namespace aero_studio::detail {

// A prefix is local to its declaration. Do not rename a third-party
// MotionView.Source, including one shadowing the official package prefix.
[[nodiscard]] inline const aero::XamlDomAttribute* MotionViewSource(
    const aero::XamlDomDocument& dom, const aero::XamlDomElement& element) {
    if (element.localName != "MotionView") return nullptr;
    const auto* source = dom.FindAttribute(element.id, "Source");
    if (!source || source->rawName != "Source" || source->value.empty() || source->value.front() == '{')
        return nullptr;

    const std::string xmlns = element.prefix.empty() ? "xmlns" : "xmlns:" + element.prefix;
    for (auto* node = &element; node; node = dom.GetElement(node->parentId)) {
        for (const auto& attr : node->attributes) {
            if (attr.rawName != xmlns) continue;
            if (attr.value == "clr-namespace:Aero.UI.Motion;assembly=Aero.UI.Motion" ||
                attr.value == "using:Aero.UI.Motion" || attr.value == "clr-namespace:Aero.UI.Motion" ||
                (element.prefix.empty() && attr.value == "http://schemas.microsoft.com/winfx/2006/xaml/presentation"))
                return source;
            return nullptr;
        }
    }
    return element.prefix.empty() ? source : nullptr; // Legacy unqualified MotionView
}

} // namespace aero_studio::detail
