#include "aero_studio/lang/XamlDomEditorOps.hpp"

#include <algorithm>

namespace aero_studio::xaml_ops {

namespace {

[[nodiscard]] constexpr bool IsAsciiSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

[[nodiscard]] std::string DetectNewlineStyle(std::string_view text) {
    const std::size_t nl = text.find('\n');
    if (nl != std::string_view::npos && nl > 0u && text[nl - 1u] == '\r') {
        return "\r\n";
    }
    return "\n";
}

} // namespace

std::optional<aero::XamlTextPatch> BuildInsertChildAtIndexPatch(
    const aero::XamlDomDocument& doc,
    std::int32_t parentElementId,
    std::size_t childIndex,
    std::string_view childXamlSnippet,
    std::size_t indentStepSpaces) {
    const aero::XamlDomElement* parent = doc.GetElement(parentElementId);
    if (!parent || childXamlSnippet.empty()) {
        return std::nullopt;
    }
    if (parent->isSelfClosing || childIndex >= parent->children.size()) {
        return doc.BuildInsertChildPatch(parentElementId, childXamlSnippet, indentStepSpaces);
    }

    const aero::XamlDomElement* beforeChild = doc.GetElement(parent->children[childIndex]);
    if (!beforeChild) {
        return doc.BuildInsertChildPatch(parentElementId, childXamlSnippet, indentStepSpaces);
    }

    std::string trimmedChild(childXamlSnippet);
    while (!trimmedChild.empty() && IsAsciiSpace(trimmedChild.front())) {
        trimmedChild.erase(trimmedChild.begin());
    }
    while (!trimmedChild.empty() && IsAsciiSpace(trimmedChild.back())) {
        trimmedChild.pop_back();
    }
    if (trimmedChild.empty()) {
        return std::nullopt;
    }

    const std::string& source = doc.SourceText();
    const std::string nl = DetectNewlineStyle(source);
    const std::size_t effectiveIndent = beforeChild->leadingLineIndentSpaces > 0u
        ? beforeChild->leadingLineIndentSpaces
        : (parent->leadingLineIndentSpaces + indentStepSpaces);
    const std::string childIndent(effectiveIndent, ' ');

    std::size_t lineStart = beforeChild->fullSpan.startOffset;
    while (lineStart > parent->openTagSpan.endOffset &&
           (source[lineStart - 1u] == ' ' || source[lineStart - 1u] == '\t')) {
        --lineStart;
    }

    aero::XamlTextPatch patch{};
    patch.replaceStart = lineStart;
    patch.replaceLength = 0u;
    if (lineStart == beforeChild->fullSpan.startOffset) {
        patch.replacementText = nl + childIndent + trimmedChild + nl + childIndent;
    } else {
        patch.replacementText = childIndent + trimmedChild + nl;
    }
    return patch;
}

std::vector<aero::XamlTextPatch> BuildWrapElementsPatch(
    const aero::XamlDomDocument& doc,
    const std::vector<std::int32_t>& elementIds,
    std::string_view wrapperTag,
    std::string_view wrapperAttributes,
    std::size_t indentStepSpaces) {
    if (elementIds.empty() || wrapperTag.empty()) {
        return {};
    }

    std::int32_t sharedParent = -1;
    std::vector<const aero::XamlDomElement*> targets;
    targets.reserve(elementIds.size());
    for (const std::int32_t id : elementIds) {
        if (id == doc.RootElementId()) {
            return {};
        }
        const aero::XamlDomElement* el = doc.GetElement(id);
        if (!el || el->parentId < 0) {
            return {};
        }
        if (sharedParent < 0) {
            sharedParent = el->parentId;
        } else if (el->parentId != sharedParent) {
            return {};
        }
        bool dup = false;
        for (const auto* existing : targets) {
            if (existing->id == el->id) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            targets.push_back(el);
        }
    }
    if (targets.empty()) {
        return {};
    }

    std::sort(targets.begin(), targets.end(), [](const aero::XamlDomElement* a, const aero::XamlDomElement* b) {
        return a->fullSpan.startOffset < b->fullSpan.startOffset;
    });

    const std::string& source = doc.SourceText();
    const std::string nl = DetectNewlineStyle(source);
    const aero::XamlDomElement* firstEl = targets.front();
    const std::string baseIndent(firstEl->leadingLineIndentSpaces, ' ');
    const std::string innerStep(indentStepSpaces, ' ');

    std::string trimmedAttrs(wrapperAttributes);
    while (!trimmedAttrs.empty() && IsAsciiSpace(trimmedAttrs.front())) {
        trimmedAttrs.erase(trimmedAttrs.begin());
    }
    while (!trimmedAttrs.empty() && IsAsciiSpace(trimmedAttrs.back())) {
        trimmedAttrs.pop_back();
    }

    std::string wrapped = "<" + std::string(wrapperTag);
    if (!trimmedAttrs.empty()) {
        wrapped += " " + trimmedAttrs;
    }
    wrapped += ">";

    for (const aero::XamlDomElement* el : targets) {
        const std::string rawSlice = source.substr(el->fullSpan.startOffset, el->fullSpan.Length());
        std::string indentedSlice;
        indentedSlice.reserve(rawSlice.size() + 32u);
        for (std::size_t i = 0u; i < rawSlice.size(); ++i) {
            indentedSlice.push_back(rawSlice[i]);
            if (rawSlice[i] == '\n') {
                indentedSlice += innerStep;
            }
        }
        wrapped += nl + baseIndent + innerStep + indentedSlice;
    }
    wrapped += nl + baseIndent + "</" + std::string(wrapperTag) + ">";

    std::vector<aero::XamlTextPatch> patches;
    patches.reserve(targets.size());
    patches.push_back(aero::XamlTextPatch{
        firstEl->fullSpan.startOffset,
        firstEl->fullSpan.Length(),
        std::move(wrapped)});

    for (std::size_t i = 1u; i < targets.size(); ++i) {
        if (auto rem = doc.BuildRemoveElementPatch(targets[i]->id)) {
            patches.push_back(std::move(*rem));
        } else {
            return {};
        }
    }
    return patches;
}

bool InsertChildAtIndexInPlace(
    aero::XamlDomDocument& doc,
    std::int32_t parentElementId,
    std::size_t childIndex,
    std::string_view childXamlSnippet,
    std::size_t indentStepSpaces,
    std::string* outError) {
    const auto patch = BuildInsertChildAtIndexPatch(doc, parentElementId, childIndex, childXamlSnippet, indentStepSpaces);
    if (!patch.has_value()) {
        if (outError) *outError = "Failed to build InsertChildAtIndex patch";
        return false;
    }
    const std::string updated = aero::XamlDomDocument::ApplyPatches(doc.SourceText(), {*patch});
    return aero::XamlDomDocument::Parse(updated, doc, outError);
}

bool WrapElementsInPlace(
    aero::XamlDomDocument& doc,
    const std::vector<std::int32_t>& elementIds,
    std::string_view wrapperTag,
    std::string_view wrapperAttributes,
    std::size_t indentStepSpaces,
    std::string* outError) {
    auto patches = BuildWrapElementsPatch(doc, elementIds, wrapperTag, wrapperAttributes, indentStepSpaces);
    if (patches.empty()) {
        if (outError) *outError = "Failed to build WrapElements patch";
        return false;
    }
    const std::string updated = aero::XamlDomDocument::ApplyPatches(doc.SourceText(), std::move(patches));
    return aero::XamlDomDocument::Parse(updated, doc, outError);
}

} // namespace aero_studio::xaml_ops
