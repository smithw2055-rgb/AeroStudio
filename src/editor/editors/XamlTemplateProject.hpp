#pragma once

#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"

#include <optional>

namespace aero_studio::xaml_ops {

// This command handles explicit keys reached through project-local
// MergedDictionaries: ControlTemplate, DataTemplate, or a Style containing
// the template inline. It rebases simple image attributes and requires
// StaticResource dependencies to retain their earlier same-file declaration.
// No external implicit styles, BasedOn, dynamic/indirect references, pack
// components, or custom URI bases. An unprovable copy leaves the DOM intact.
//
// Read-only project inputs for one command. DOM-only callers must never
// accidentally resolve an element ID against a different document.
struct TemplateSite {
    std::filesystem::path document;
    std::int32_t templateId = -1;
    std::string documentSource;
    std::vector<std::pair<std::string, std::string>> previewTypography;
};

struct TemplateProject {
    const std::filesystem::path& root;
    const std::filesystem::path& active;
    const std::unordered_map<std::string, std::string>& buffers;
    const XamlResourceGraphIndex& resources;

    [[nodiscard]] std::optional<TemplateSite> Locate(
        const aero::XamlDomDocument& dom, std::int32_t id, bool item, std::string* outError) const;

    // Read-only Design projection of ContentTemplate through a proven
    // explicit Style/Base chain. This does not change Edit Copy rules.
    [[nodiscard]] std::optional<TemplateSite> LocateContent(
        const aero::XamlDomDocument& dom, std::int32_t id) const;
    [[nodiscard]] std::optional<TemplateSite> LocatePreviewControlTemplate(
        const aero::XamlDomDocument& dom, std::int32_t id) const;

    bool Edit(aero::XamlDomDocument& dom, std::int32_t id, bool item,
              std::string_view key, std::int32_t* outId, std::string* outError,
              XamlTemplateAndResourceService::TemplateEdit mode) const;
};

} // namespace aero_studio::xaml_ops
