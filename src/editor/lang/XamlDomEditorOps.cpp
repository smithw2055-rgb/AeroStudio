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

std::string ExtractElementNormalizedSnippet(
    const aero::XamlDomDocument& doc,
    std::int32_t elementId) {
    const aero::XamlDomElement* el = doc.GetElement(elementId);
    if (!el) {
        return {};
    }
    const std::string& src = doc.SourceText();
    if (el->fullSpan.endOffset > src.size() || el->fullSpan.startOffset >= el->fullSpan.endOffset) {
        return {};
    }
    const std::string raw = src.substr(el->fullSpan.startOffset, el->fullSpan.Length());
    const std::size_t stripSpaces = el->leadingLineIndentSpaces;
    if (stripSpaces == 0u || raw.find('\n') == std::string::npos) {
        return raw;
    }

    std::string out;
    out.reserve(raw.size());
    std::size_t i = 0u;
    while (i < raw.size()) {
        out.push_back(raw[i]);
        if (raw[i] == '\n') {
            ++i;
            std::size_t removed = 0u;
            while (i < raw.size() && removed < stripSpaces && raw[i] == ' ') {
                ++i;
                ++removed;
            }
            continue;
        }
        ++i;
    }
    return out;
}

std::string ReindentSnippetForParentInsertion(
    const aero::XamlDomDocument& doc,
    std::int32_t parentElementId,
    std::size_t childIndex,
    std::string_view normalizedSnippet,
    std::size_t indentStepSpaces) {
    const aero::XamlDomElement* parent = doc.GetElement(parentElementId);
    if (!parent || normalizedSnippet.empty()) {
        return std::string(normalizedSnippet);
    }

    std::size_t effectiveIndent = parent->leadingLineIndentSpaces + indentStepSpaces;
    if (!parent->isSelfClosing && childIndex < parent->children.size()) {
        if (const aero::XamlDomElement* beforeChild = doc.GetElement(parent->children[childIndex])) {
            if (beforeChild->leadingLineIndentSpaces > 0u) {
                effectiveIndent = beforeChild->leadingLineIndentSpaces;
            }
        }
    }

    if (effectiveIndent == 0u || normalizedSnippet.find('\n') == std::string_view::npos) {
        return std::string(normalizedSnippet);
    }

    const std::string pad(effectiveIndent, ' ');
    std::string out;
    out.reserve(normalizedSnippet.size() + pad.size() * 4u);
    for (std::size_t i = 0u; i < normalizedSnippet.size(); ++i) {
        out.push_back(normalizedSnippet[i]);
        if (normalizedSnippet[i] == '\n') {
            out += pad;
        }
    }
    return out;
}

bool ReorderChildElementInPlace(
    aero::XamlDomDocument& doc,
    std::int32_t elementId,
    std::size_t postRemoveChildIndex,
    std::size_t indentStepSpaces,
    std::string* outError) {
    if (elementId < 0 || elementId == doc.RootElementId()) {
        if (outError) *outError = "Cannot reorder root or invalid element";
        return false;
    }
    const aero::XamlDomElement* el = doc.GetElement(elementId);
    if (!el || el->parentId < 0) {
        if (outError) *outError = "Element has no parent";
        return false;
    }
    const aero::XamlDomElement* parent = doc.GetElement(el->parentId);
    if (!parent || parent->children.size() < 2u) {
        return false;
    }

    std::size_t curIndex = parent->children.size();
    for (std::size_t i = 0u; i < parent->children.size(); ++i) {
        if (parent->children[i] == elementId) {
            curIndex = i;
            break;
        }
    }
    if (curIndex >= parent->children.size()) {
        if (outError) *outError = "Element not found in parent children";
        return false;
    }

    const std::size_t maxPostIdx = parent->children.size() - 1u;
    const std::size_t clampedIdx = std::min(postRemoveChildIndex, maxPostIdx);
    if (clampedIdx == curIndex) {
        return false;
    }

    const std::int32_t parentId = el->parentId;
    const std::string normSnippet = ExtractElementNormalizedSnippet(doc, elementId);
    if (normSnippet.empty()) {
        if (outError) *outError = "Failed to extract element snippet";
        return false;
    }

    aero::XamlDomDocument working = doc;
    if (!working.RemoveElementInPlace(elementId, outError)) {
        return false;
    }
    const std::string reindented = ReindentSnippetForParentInsertion(
        working, parentId, clampedIdx, normSnippet, indentStepSpaces);
    if (!InsertChildAtIndexInPlace(working, parentId, clampedIdx, reindented, indentStepSpaces, outError)) {
        return false;
    }
    doc = std::move(working);
    return true;
}

bool ReparentElementInPlace(
    aero::XamlDomDocument& doc,
    std::int32_t elementId,
    std::int32_t newParentId,
    std::size_t insertChildIndex,
    std::string_view transformedNormalizedSnippet,
    std::size_t indentStepSpaces,
    std::string* outError) {
    if (elementId < 0 || elementId == doc.RootElementId()) {
        if (outError) *outError = "Cannot reparent root or invalid element";
        return false;
    }
    const aero::XamlDomElement* el = doc.GetElement(elementId);
    const aero::XamlDomElement* newParent = doc.GetElement(newParentId);
    if (!el || !newParent || newParentId == elementId) {
        if (outError) *outError = "Invalid element or target parent";
        return false;
    }

    // Reject cycle (cannot reparent an element into any of its own descendants)
    for (std::int32_t cur = newParent->parentId, guard = 0; cur >= 0 && guard < 256; ++guard) {
        if (cur == elementId) {
            if (outError) *outError = "Cannot reparent element into its own descendant";
            return false;
        }
        const aero::XamlDomElement* anc = doc.GetElement(cur);
        if (!anc) break;
        cur = anc->parentId;
    }

    if (newParentId == el->parentId) {
        return ReorderChildElementInPlace(doc, elementId, insertChildIndex, indentStepSpaces, outError);
    }

    const std::string normSnippet = transformedNormalizedSnippet.empty()
        ? ExtractElementNormalizedSnippet(doc, elementId)
        : std::string(transformedNormalizedSnippet);
    if (normSnippet.empty()) {
        if (outError) *outError = "Empty snippet for reparent";
        return false;
    }

    const std::size_t clampedInsertIdx = std::min(insertChildIndex, newParent->children.size());
    const std::string reindented = ReindentSnippetForParentInsertion(
        doc, newParentId, clampedInsertIdx, normSnippet, indentStepSpaces);

    auto remPatch = doc.BuildRemoveElementPatch(elementId);
    auto insPatch = BuildInsertChildAtIndexPatch(doc, newParentId, clampedInsertIdx, reindented, indentStepSpaces);
    if (!remPatch.has_value() || !insPatch.has_value()) {
        if (outError) *outError = "Failed to build reparent patches";
        return false;
    }

    const std::string updated = aero::XamlDomDocument::ApplyPatches(
        doc.SourceText(), {std::move(*remPatch), std::move(*insPatch)});
    return aero::XamlDomDocument::Parse(updated, doc, outError);
}

} // namespace aero_studio::xaml_ops
