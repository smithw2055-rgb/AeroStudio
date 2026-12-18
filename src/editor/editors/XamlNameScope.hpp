#pragma once

#include "aero/compiler/XamlDom.hpp"

namespace aero_studio::xaml_ops {

// Nested template and style definitions can legally reuse a part name. Resource
// containers and storyboards themselves do not isolate their target names.
[[nodiscard]] inline std::int32_t NameScopeOf(
    const aero::XamlDomDocument& dom, std::int32_t elementId) noexcept {
    for (const auto* node = dom.GetElement(elementId); node; node = dom.GetElement(node->parentId)) {
        const auto& tag = node->localName.empty() ? node->rawName : node->localName;
        if (node->parentId < 0 || tag == "ControlTemplate" || tag == "DataTemplate" ||
            tag == "HierarchicalDataTemplate" || tag == "ItemsPanelTemplate" || tag == "Style") {
            return node->id;
        }
    }
    return -1;
}

[[nodiscard]] inline bool IsDirectionalFocusProperty(std::string_view name) noexcept {
    return name == "XYFocusLeft" || name == "XYFocusRight" ||
           name == "XYFocusUp" || name == "XYFocusDown";
}

} // namespace aero_studio::xaml_ops
