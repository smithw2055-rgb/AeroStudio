#pragma once

#include "aero/compiler/XamlDom.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::xaml_ops {

// Editor-side lossless XAML CST/DOM structural refactoring operations built strictly on top of
// AeroGUI2's stable public aero::XamlDomDocument API (keeping AeroGUI2 clean of editor-only features).

[[nodiscard]] std::optional<aero::XamlTextPatch> BuildInsertChildAtIndexPatch(
    const aero::XamlDomDocument& doc,
    std::int32_t parentElementId,
    std::size_t childIndex,
    std::string_view childXamlSnippet,
    std::size_t indentStepSpaces = 4u);

[[nodiscard]] std::vector<aero::XamlTextPatch> BuildWrapElementsPatch(
    const aero::XamlDomDocument& doc,
    const std::vector<std::int32_t>& elementIds,
    std::string_view wrapperTag,
    std::string_view wrapperAttributes = {},
    std::size_t indentStepSpaces = 4u);

bool InsertChildAtIndexInPlace(
    aero::XamlDomDocument& doc,
    std::int32_t parentElementId,
    std::size_t childIndex,
    std::string_view childXamlSnippet,
    std::size_t indentStepSpaces = 4u,
    std::string* outError = nullptr);

bool WrapElementsInPlace(
    aero::XamlDomDocument& doc,
    const std::vector<std::int32_t>& elementIds,
    std::string_view wrapperTag,
    std::string_view wrapperAttributes = {},
    std::size_t indentStepSpaces = 4u,
    std::string* outError = nullptr);

} // namespace aero_studio::xaml_ops
