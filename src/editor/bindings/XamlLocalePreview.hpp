#pragma once

#include "SessionInternal.hpp"

#include <algorithm>
#include <fstream>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace aero_studio::xaml_locale_preview {

using Entries = std::vector<std::pair<std::string, std::string>>;

inline bool HasLanguageName(std::string_view name) noexcept {
    constexpr std::string_view prefix = "Language-", suffix = ".xaml";
    if (name.size() <= prefix.size() + suffix.size() ||
        name.substr(0, prefix.size()) != prefix || name.substr(name.size() - suffix.size()) != suffix)
        return false;
    name.remove_prefix(prefix.size());
    name.remove_suffix(suffix.size());
    if (name.front() == '-' || name.back() == '-') return false;
    return std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    });
}

inline std::vector<std::string> ListDictionaries(const AssetDatabase& database) {
    std::vector<std::string> paths;
    for (const auto& record : database.AllAssets()) {
        if (record.kind != AssetKind::Xaml) continue;
        const auto file = detail::U8Path(record.relativePath);
        if (HasLanguageName(detail::ToUtf8GenericStr(file.filename()))) paths.push_back(record.relativePath);
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}

inline std::optional<Entries> ReadDictionary(
    const AssetDatabase& database,
    std::string_view rel,
    const std::unordered_map<std::string, std::string>* openBuffers = nullptr) {
    if (database.ProjectRoot().empty() || rel.empty()) return std::nullopt;
    const auto relative = detail::U8Path(rel);
    if (relative.is_absolute() || relative.has_root_path() ||
        !HasLanguageName(detail::ToUtf8GenericStr(relative.filename()))) return std::nullopt;
    std::error_code err;
    const auto root = std::filesystem::canonical(database.ProjectRoot(), err);
    if (err) return std::nullopt;
    const auto file = std::filesystem::canonical(root / relative, err);
    if (err) return std::nullopt;
    const auto inside = file.lexically_relative(root);
    if (inside.empty() || inside.is_absolute() || *inside.begin() == ".." ||
        !std::filesystem::is_regular_file(file, err)) return std::nullopt;
    constexpr auto maxBytes = 512u * 1024u;
    std::string xml;
    bool loadedFromMemory = false;
    if (openBuffers) {
        const auto tryKey = [&](const std::filesystem::path& p) {
            const auto it = openBuffers->find(detail::ToUtf8GenericStr(p));
            if (it == openBuffers->end() || it->second.empty() || it->second.size() > maxBytes) return false;
            xml = it->second;
            return true;
        };
        loadedFromMemory = tryKey(file) || tryKey(database.ProjectRoot() / relative);
    }
    if (!loadedFromMemory) {
        const auto bytes = std::filesystem::file_size(file, err);
        if (err || bytes == 0 || bytes > maxBytes) return std::nullopt;
        std::ifstream input(file, std::ios::binary);
        xml.assign(static_cast<std::size_t>(bytes), '\0');
        if (!input.read(xml.data(), static_cast<std::streamsize>(bytes)) || input.peek() != std::char_traits<char>::eof())
            return std::nullopt;
    }
    if (xml.rfind("\xef\xbb\xbf", 0) == 0) xml.erase(0, 3);
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(xml, dom, nullptr)) return std::nullopt;
    const auto* rd = dom.GetElement(dom.RootElementId());
    if (!rd || rd->localName != "ResourceDictionary" || dom.FindAttribute(rd->id, "Source")) return std::nullopt;

    // Never run the language dictionary as markup: a standalone ResourceDictionary
    // root would merge it into application resources. Read plain strings only.
    Entries out;
    std::set<std::string> keys;
    for (const auto child : rd->children) {
        const auto* node = dom.GetElement(child);
        if (!node || node->localName != "String" || !node->children.empty()) continue;
        const auto key = dom.GetAttributeValue(child, "x:Key");
        if (!key || key->empty() || !keys.insert(std::string(*key)).second || out.size() >= 4096u)
            return std::nullopt;
        out.emplace_back(std::string(*key), node->innerText);
    }
    return out.empty() ? std::nullopt : std::optional<Entries>(std::move(out));
}

} // namespace aero_studio::xaml_locale_preview
