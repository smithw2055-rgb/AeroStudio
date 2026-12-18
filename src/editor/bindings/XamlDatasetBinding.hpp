#pragma once

#include "../editors/XamlDatasetText.hpp"
#include "aero_studio/editors/XamlDesignDataSynthesizer.hpp"

namespace aero_studio::design_dataset {

inline bool IsBindingIdentifier(std::string_view key) {
    const auto alpha = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
    return !key.empty() && alpha(key.front()) && std::all_of(key.begin() + 1, key.end(), [&](char ch) {
        return alpha(ch) || IsDigit(ch);
    });
}

inline std::optional<std::string> DottedPathPointer(std::string_view path) {
    std::string pointer;
    if (path.empty() || path == ".") return pointer;
    while (!path.empty()) {
        const auto dot = path.find('.');
        const auto key = path.substr(0, dot);
        if (!IsBindingIdentifier(key)) return std::nullopt;
        pointer += "/";
        pointer += key;
        if (dot == std::string_view::npos) break;
        path.remove_prefix(dot + 1);
        if (path.empty()) return std::nullopt;
    }
    return pointer;
}

inline bool IsTemplateBoundary(std::string_view tag) {
    return tag == "DataTemplate" || tag == "HierarchicalDataTemplate" ||
           tag == "ControlTemplate" || tag == "ItemsPanelTemplate";
}

inline std::optional<std::string> InheritedDatasetPointer(
    const aero::XamlDomDocument& doc, std::int32_t element, std::int32_t expectedItemTemplate) {
    std::vector<std::string> contexts;
    bool reachedTemplate = false;
    for (const auto* node = doc.GetElement(element); node; node = doc.GetElement(node->parentId)) {
        if (IsTemplateBoundary(node->localName)) {
            if (node->id != expectedItemTemplate) return std::nullopt;
            reachedTemplate = true;
            break;
        }
        if (node->localName == "ResourceDictionary" || node->localName == "Style" ||
            XamlDesignDataSynthesizer::HasPropertyElement(doc, node->id, "DataContext")) return std::nullopt;
        if (const auto context = doc.GetAttributeValue(node->id, "DataContext")) {
            const auto path = XamlDesignDataSynthesizer::PlainSampleBindingPath(*context);
            if (!path) return std::nullopt;
            const auto pointer = DottedPathPointer(*path);
            if (!pointer) return std::nullopt;
            contexts.push_back(*pointer);
        }
    }
    if (expectedItemTemplate >= 0 && !reachedTemplate) return std::nullopt;
    std::string pointer;
    for (auto it = contexts.rbegin(); it != contexts.rend(); ++it) pointer += *it;
    return pointer;
}

inline std::optional<std::string> CollectionPointer(const aero::XamlDomDocument& doc, std::int32_t consumer) {
    const auto source = doc.GetAttributeValue(consumer, "ItemsSource");
    if (!source) return std::nullopt;
    const auto binding = XamlDesignDataSynthesizer::PlainSampleBindingPath(*source);
    if (!binding) return std::nullopt;
    const auto tail = DottedPathPointer(*binding);
    const auto context = InheritedDatasetPointer(doc, consumer, -1);
    if (!tail || !context || (context->empty() && tail->empty())) return std::nullopt;
    return *context + *tail;
}

inline std::optional<std::string> ResolveBindingPath(
    const Index& data, std::size_t sourceRow, std::string_view contextPointer,
    std::string_view isolatedCollectionPointer, bool itemTemplate) {
    if (sourceRow == 0u || sourceRow >= data.rows.size()) return std::nullopt;
    std::string basePointer;
    if (itemTemplate) {
        const auto list = data.Find(isolatedCollectionPointer);
        if (list < 0 || data.rows[static_cast<std::size_t>(list)].kind != Kind::List) return std::nullopt;
        int member = static_cast<int>(sourceRow);
        while (member > 0 && data.rows[static_cast<std::size_t>(member)].parent != list) {
            member = data.rows[static_cast<std::size_t>(member)].parent;
        }
        if (member <= 0 || data.rows[static_cast<std::size_t>(member)].arrayIndex < 0) return std::nullopt;
        basePointer = data.rows[static_cast<std::size_t>(member)].pointer;
    }
    basePointer += contextPointer;
    const auto context = data.Find(basePointer);
    if (context < 0) return std::nullopt;
    int rowId = static_cast<int>(sourceRow);
    std::vector<std::string_view> reversed;
    for (; rowId > 0 && rowId != context; rowId = data.rows[static_cast<std::size_t>(rowId)].parent) {
        const auto& row = data.rows[static_cast<std::size_t>(rowId)];
        // No ordinal baked into a page binding or nested template field. A key
        // that is not a safe identifier is editable in JSON, not drag-bindable.
        if (row.arrayIndex >= 0 || !IsBindingIdentifier(row.label)) return std::nullopt;
        reversed.emplace_back(row.label);
    }
    if (rowId != context) return std::nullopt;
    std::string path;
    for (auto it = reversed.rbegin(); it != reversed.rend(); ++it) {
        if (!path.empty()) path += ".";
        path += *it;
    }
    return path;
}

} // namespace aero_studio::design_dataset
