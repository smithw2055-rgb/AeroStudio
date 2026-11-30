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

// Extracts an element's lossless XAML source slice normalized to 0 base indentation on continuation lines
// while preserving relative indentation of nested children and comments.
[[nodiscard]] std::string ExtractElementNormalizedSnippet(
    const aero::XamlDomDocument& doc,
    std::int32_t elementId);

// Re-indents a base-0 normalized multi-line XAML snippet for insertion into `parentElementId` at `childIndex`.
[[nodiscard]] std::string ReindentSnippetForParentInsertion(
    const aero::XamlDomDocument& doc,
    std::int32_t parentElementId,
    std::size_t childIndex,
    std::string_view normalizedSnippet,
    std::size_t indentStepSpaces = 4u);

// Losslessly reorders `elementId` within its current parent to `postRemoveChildIndex`.
bool ReorderChildElementInPlace(
    aero::XamlDomDocument& doc,
    std::int32_t elementId,
    std::size_t postRemoveChildIndex,
    std::size_t indentStepSpaces = 4u,
    std::string* outError = nullptr);

// Losslessly moves `elementId` into `newParentId` at `insertChildIndex` (using `transformedNormalizedSnippet`
// if non-empty, otherwise extracting `elementId`'s normalized slice directly).
bool ReparentElementInPlace(
    aero::XamlDomDocument& doc,
    std::int32_t elementId,
    std::int32_t newParentId,
    std::size_t insertChildIndex,
    std::string_view transformedNormalizedSnippet = {},
    std::size_t indentStepSpaces = 4u,
    std::string* outError = nullptr);

} // namespace aero_studio::xaml_ops
