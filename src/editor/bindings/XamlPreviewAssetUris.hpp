#pragma once

#include "aero/compiler/XamlDom.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace aero_studio::xaml_preview_assets {

inline bool IsInsideProject(const std::filesystem::path& root, const std::filesystem::path& path) {
    const auto relative = path.lexically_relative(root);
    return !relative.empty() && !relative.is_absolute() &&
        relative.begin() != relative.end() && *relative.begin() != "..";
}

// Resolve loose file resources for the edit-only XamlReader mount. Do not change
// the authored document, register process-global project search paths, or alter the
// runtime compiler inputs. Project root is tried before document-local and ui roots.
inline std::string Rewrite(std::string_view markup, const std::filesystem::path& projectRoot,
                           const std::filesystem::path& document,
                           bool preferDocument = false) {
    namespace fs = std::filesystem;
    if (projectRoot.empty()) return std::string(markup);
    std::error_code ec;
    const auto root = fs::canonical(projectRoot, ec);
    if (ec || root.empty()) return std::string(markup);

    const auto docPath = document.is_absolute() ? document : root / document;
    const auto docParent = fs::weakly_canonical(docPath.parent_path(), ec);
    const bool confinedDocument = !ec && docParent != root && IsInsideProject(root, docParent);
    std::vector<fs::path> searchDirs;
    if (preferDocument && confinedDocument) searchDirs.push_back(docParent);
    searchDirs.push_back(root);
    if (!preferDocument && confinedDocument) searchDirs.push_back(docParent);
    if (docParent != root / "ui") searchDirs.push_back(root / "ui");
    // Runtime XamlReader.Parse mounts transient markup with no BaseUri. A
    // dictionary Source must use its declaring document, not the application
    // directory. Its absolute local URI lets the reader also resolve assets
    // relative to that dictionary. Resource.Source paths do not rewrite the
    // authored buffer or register process-wide project lookup roots.
    std::vector<fs::path> dictionaryDirs;
    if (docParent != root && IsInsideProject(root, docParent)) dictionaryDirs.push_back(docParent);
    dictionaryDirs.push_back(root);

    // A missing or confined path receives an absolute, project-scoped file key so
    // a same-named image from the shell or the previously opened project cannot win.
    auto resolve = [&](std::string_view value, bool font, bool dictionary) -> std::string {
        if (value.empty() || value.front() == '{') return std::string(value);
        if (!font && !dictionary && (value.rfind("viewport://", 0) == 0 || value.rfind("pack://", 0) == 0)) {
            return std::string(value);
        }
        std::string_view uri(value);
        std::string_view suffix{};
        if (font) {
            const auto hash = value.find('#');
            if (hash == std::string_view::npos || hash == 0 || value.find(',') != std::string_view::npos) {
                return std::string(value);  // Installed font names and fallback families are not file paths.
            }
            suffix = value.substr(hash);
            uri = value.substr(0, hash);
        }
        if (uri.find("://") != std::string_view::npos || uri.find('%') != std::string_view::npos ||
            uri.rfind("file:", 0) == 0 || uri.rfind("//", 0) == 0 || uri.rfind("\\\\", 0) == 0) {
            return {};
        }
        const auto path = fs::u8path(uri.begin(), uri.end());
        const auto format = [suffix, font](const fs::path& absolute) {
            const auto bytes = absolute.generic_u8string();
            return std::string(bytes.begin(), bytes.end()) +
                (font && !bytes.empty() && bytes.back() != '/' ? "/" : "") + std::string(suffix);
        };
        std::string placeholder;
        for (const auto& dir : (dictionary ? dictionaryDirs : searchDirs)) {
            const auto candidate = path.is_absolute() ? path : dir / path;
            ec.clear();
            const auto confined = fs::weakly_canonical(candidate, ec);
            if (!ec && IsInsideProject(root, confined)) {
                ec.clear();
                if (font ? fs::is_directory(confined, ec) : fs::is_regular_file(confined, ec)) {
                    return format(confined);
                }
                if (placeholder.empty()) placeholder = format(confined);
            }
            if (path.is_absolute()) break;
        }
        // A missing dictionary must not fall back to a same-named shell
        // document. Preserve the image/font placeholders used for painting.
        return dictionary ? std::string{} : placeholder;
    };

    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(markup, dom)) return std::string(markup);
    std::vector<aero::XamlTextPatch> edits;
    std::unordered_map<std::string, std::string> resolved;
    for (const auto& el : dom.Elements()) {
        for (const auto& attr : el.attributes) {
            const auto& prop = attr.localName;
            const bool font = prop == "FontFamily" && attr.prefix.empty() && attr.value.find('#') != std::string::npos;
            const bool file = attr.prefix.empty() && (
                (el.localName == "Image" && prop == "Source") ||
                (el.localName == "ImageBrush" && prop == "ImageSource") ||
                (el.localName == "BitmapImage" && prop == "UriSource"));
            bool fileSetter = false;
            if (el.localName == "Setter" && prop == "Value" && attr.prefix.empty()) {
                const auto target = dom.GetAttributeValue(el.id, "Property");
                fileSetter = target && (*target == "Image.Source" || *target == "ImageBrush.ImageSource" ||
                    *target == "BitmapImage.UriSource");
            }
            const auto* parent = el.localName == "ResourceDictionary" && prop == "Source" && attr.prefix.empty()
                ? dom.GetElement(el.parentId) : nullptr;
            const bool dictionary = parent && parent->localName == "ResourceDictionary.MergedDictionaries";
            if (!font && !file && !fileSetter && !dictionary) continue;
            const auto key = (font ? "font|" : (dictionary ? "dictionary|" : "file|")) + attr.value;
            auto match = resolved.find(key);
            if (match == resolved.end()) match = resolved.emplace(key, resolve(attr.value, font, dictionary)).first;
            if (match->second == attr.value) continue;
            if (auto patch = dom.BuildSetAttributePatch(el.id, attr.rawName, match->second)) {
                edits.push_back(std::move(*patch));
            }
        }
    }
    return aero::XamlDomDocument::ApplyPatches(markup, std::move(edits));
}

} // namespace aero_studio::xaml_preview_assets
