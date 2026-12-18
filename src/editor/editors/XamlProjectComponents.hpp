#pragma once

#include "aero/compiler/AeroCompilerV3.hpp"
#include "aero/compiler/XamlDom.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aero_studio::xaml_components {

inline std::string Utf8(const std::filesystem::path& path) {
    const auto text = path.generic_u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

inline bool Ident(std::string_view text) noexcept {
    if (text.empty() || (text.front() >= '0' && text.front() <= '9')) return false;
    for (auto c : text) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            return false;
    }
    return true;
}

inline bool QualifiedName(std::string_view text) noexcept {
    while (true) {
        const auto dot = text.find('.');
        if (!Ident(text.substr(0, dot))) return false;
        if (dot == std::string_view::npos) return true;
        text.remove_prefix(dot + 1);
    }
}

inline std::string ProjectClassOf(const aero::XamlDomDocument& dom, const aero::XamlDomElement& el) {
    if (!Ident(el.localName)) return {};
    // Trust the actual XML namespace at the use site, not its prefix or a
    // guessed short class name. External assemblies are not a project match.
    const std::string decl = el.prefix.empty() ? "xmlns" : "xmlns:" + el.prefix;
    for (const auto* scope = &el; scope; scope = dom.GetElement(scope->parentId)) {
        const auto uri = dom.GetAttributeValue(scope->id, decl);
        if (!uri) continue;
        constexpr std::string_view local = "clr-namespace:";
        if (uri->substr(0, local.size()) != local || !QualifiedName(uri->substr(local.size())))
            return {};
        return std::string(uri->substr(local.size())) + "." + el.localName;
    }
    return {};
}

inline std::set<std::string> References(const aero::XamlDomDocument& dom) {
    std::set<std::string> result;
    for (const auto& el : dom.Elements()) {
        auto type = ProjectClassOf(dom, el);
        if (!type.empty()) result.insert(std::move(type));
    }
    return result;
}

inline std::string ReadBounded(const std::filesystem::path& file) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec || size == 0 || size > 512u * 1024u) return {};
    std::ifstream in(file, std::ios::binary);
    std::string text(static_cast<std::size_t>(size), '\0');
    if (!in.read(text.data(), static_cast<std::streamsize>(size))) return {};
    return text;
}

struct Component {
    std::string type;
    std::filesystem::path file;
    aero::SourceFile xaml;
    std::set<std::string> dependencies;
};

inline std::filesystem::path ScriptFor(const Component& component) {
    auto path = component.file;
    path.replace_extension(".rs");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec))) return {};
    return path;
}

using Index = std::map<std::string, std::vector<Component>>;

inline Index LoadIndex(const std::filesystem::path& project) {
    Index defs;
    if (project.empty()) return defs;
    std::error_code ec;
    const auto root = std::filesystem::canonical(project, ec);
    if (ec) return defs;
    const auto dir = root / "ui" / "components";
    if (std::filesystem::canonical(dir, ec) != dir || ec) return defs;
    std::size_t files = 0, bytes = 0;
    for (auto it = std::filesystem::recursive_directory_iterator(
             dir, std::filesystem::directory_options::skip_permission_denied, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        const auto path = it->path();
        if (path.extension() != ".xaml" || !std::filesystem::is_regular_file(it->symlink_status(ec))) continue;
        if (++files > 512u) return {}; // Do not choose a partial index or miss a duplicate.
        auto src = ReadBounded(path);
        bytes += src.size();
        if (bytes > 16u * 1024u * 1024u) return {};
        aero::XamlDomDocument dom;
        if (src.empty() || !aero::XamlDomDocument::Parse(src, dom, nullptr)) continue;
        const auto* el = dom.GetElement(dom.RootElementId());
        if (!el || el->localName != "UserControl") continue;
        const auto type = dom.GetAttributeValue(el->id, "x:Class").value_or("");
        if (type.find('.') == std::string_view::npos || !QualifiedName(type)) continue;
        defs[std::string(type)].push_back({std::string(type), path, {Utf8(path), std::move(src)}, References(dom)});
    }
    return ec ? Index{} : defs;
}

struct Reachable {
    std::vector<Component> components;
    std::string diagnostic;
};

inline Reachable Collect(const std::filesystem::path& project, std::string_view source) {
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(source, dom, nullptr)) return {};
    const auto refs = References(dom);
    if (refs.empty()) return {};
    auto defs = LoadIndex(project);
    if (defs.empty()) return {};
    Reachable result;
    std::set<std::string> active, finished;
    const auto entry = dom.GetAttributeValue(dom.RootElementId(), "x:Class").value_or("");
    if (!entry.empty()) active.emplace(entry);
    const auto visit = [&](auto&& self, const std::string& type) -> bool {
        const auto it = defs.find(type);
        if (it == defs.end() || finished.count(type)) return true;
        if (it->second.size() != 1) {
            result.diagnostic = "Multiple project UserControls declare " + type + ".";
            return false;
        }
        if (!active.insert(type).second) {
            result.diagnostic = "A project UserControl recursively contains " + type + ".";
            return false;
        }
        auto& def = it->second.front();
        for (const auto& dependency : def.dependencies)
            if (!self(self, dependency)) return false;
        active.erase(type);
        finished.insert(type);
        result.components.push_back(std::move(def));
        return true;
    };
    for (const auto& type : refs) {
        if (!visit(visit, type)) {
            result.components.clear();
            break;
        }
    }
    return result;
}

} // namespace aero_studio::xaml_components
