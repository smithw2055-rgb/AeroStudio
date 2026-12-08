#pragma once

#include "aero/compiler/XamlDom.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace aero_studio {

struct XamlTemplatePartStatus {
    std::string partName;
    std::string expectedType;
    bool present = false;
    bool typeMatches = false;
    std::int32_t elementId = -1;
    std::string actualType;
};

struct XamlResourceEntry {
    std::string key;
    std::string kind;
    std::string previewValue;
    std::string scopeLabel; // "Local", "App", "Merged"
    std::string absPath;
    std::string relPath;
    int line1Based = 1;
    std::int32_t elementId = -1;
};

struct XamlGradientStop {
    float offset = 0.0f;
    std::string colorHex = "#FFFFFFFF";
};

struct XamlGradientBrushSpec {
    bool isRadial = false;
    float angleDeg = 90.0f;
    float startX = 0.5f;
    float startY = 0.0f;
    float endX = 0.5f;
    float endY = 1.0f;
    std::vector<XamlGradientStop> stops;
};

class XamlResourceGraphIndex {
public:
    XamlResourceGraphIndex() = default;

    void Clear() noexcept;

    void RebuildFromProject(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& activeXamlPath = {},
        std::string_view activeXamlOverrideText = {},
        const std::unordered_map<std::string, std::string>& unsavedBuffers = {},
        const aero::XamlDomDocument* activeDom = nullptr);

    void IndexSingleDocument(
        std::string_view xamlText,
        std::string_view scopeLabel = "Local",
        const std::filesystem::path& absPath = {},
        const std::filesystem::path& projectRoot = {});

    [[nodiscard]] const std::vector<XamlResourceEntry>& Entries() const noexcept { return entries_; }
    [[nodiscard]] std::vector<std::string> AllKeys() const;
    [[nodiscard]] const XamlResourceEntry* FindByKey(std::string_view key) const noexcept;

private:
    void IndexParsedDocument(
        const aero::XamlDomDocument& dom,
        std::string_view scopeLabel,
        const std::filesystem::path& absPath,
        const std::filesystem::path& projectRoot);
    void ScanDocumentAndMergedDictionaries(
        const std::filesystem::path& filePath,
        std::string_view overrideText,
        std::string_view scopeLabel,
        const std::filesystem::path& projectRoot,
        const std::unordered_map<std::string, std::string>& unsavedBuffers,
        std::unordered_set<std::string>& visitedNormPaths,
        const aero::XamlDomDocument* overrideDom = nullptr);

    std::vector<XamlResourceEntry> entries_;
};

class XamlTemplateAndResourceService {
public:
    XamlTemplateAndResourceService() = default;

    // 1. Standard AeroGUI2 ControlTemplate + VSM CommonStates + PART_* synthesizer
    [[nodiscard]] static std::string SynthesizeDefaultControlTemplate(
        std::string_view controlTag,
        std::string_view styleKey = {});

    // Injects synthesized Style+ControlTemplate into <Root.Resources>, binds Style="{StaticResource ...}"
    // on targetControlElemId, and optionally outputs the newly inserted <ControlTemplate> element ID.
    static bool InjectControlTemplateCopy(
        aero::XamlDomDocument& dom,
        std::int32_t targetControlElemId,
        std::string_view styleKey = {},
        std::int32_t* outTemplateElemId = nullptr,
        std::string* outError = nullptr);

    // Synthesizes ItemTemplate (<DataTemplate>) for ItemsControl / ListBox / ComboBox into <Root.Resources>
    static bool InjectDataTemplateCopy(
        aero::XamlDomDocument& dom,
        std::int32_t targetItemsControlId,
        std::string_view templateKey = {},
        std::int32_t* outTemplateElemId = nullptr,
        std::string* outError = nullptr);

    // Configures <Tag.ItemsPanel><ItemsPanelTemplate> (StackPanel / WrapPanel / UniformGrid)
    static bool SetItemsPanelKind(
        aero::XamlDomDocument& dom,
        std::int32_t targetItemsControlId,
        std::string_view panelKind,
        std::string* outError = nullptr);

    // Extracts selected element subtree into a standalone UserControl .xaml document ("Make Into UserControl...")
    static bool ExtractElementToUserControl(
        aero::XamlDomDocument& dom,
        std::int32_t elemId,
        std::string_view componentName,
        std::string& outUserControlXaml,
        std::string* outError = nullptr);

    // 2. PART_* Contract Validation & Auto-Fix
    [[nodiscard]] static std::string ResolveTemplateTargetType(
        const aero::XamlDomDocument& dom,
        std::int32_t templateElemId);

    [[nodiscard]] static std::vector<XamlTemplatePartStatus> ValidateTemplateParts(
        const aero::XamlDomDocument& dom,
        std::int32_t templateElemId);

    [[nodiscard]] static std::string BuildMissingPartSnippet(
        std::string_view partName,
        std::string_view expectedType);

    static bool FixMissingTemplatePart(
        aero::XamlDomDocument& dom,
        std::int32_t templateElemId,
        std::string_view partName,
        std::string* outError = nullptr);

    // 3. Project Resource Graph Index access
    [[nodiscard]] XamlResourceGraphIndex& ResourceIndex() noexcept { return resourceIndex_; }
    [[nodiscard]] const XamlResourceGraphIndex& ResourceIndex() const noexcept { return resourceIndex_; }

    // 4. Lossless DOM Refactorings (Resource / Style Extraction & Gradient Brushes)
    static bool ExtractAttributeToResource(
        aero::XamlDomDocument& dom,
        std::int32_t elemId,
        std::string_view attrName,
        std::string_view resourceKey,
        bool useDynamicResource = true,
        std::string* outError = nullptr);

    static bool ExtractElementToStyle(
        aero::XamlDomDocument& dom,
        std::int32_t elemId,
        std::string_view styleKey,
        std::string* outError = nullptr);

    static bool UpdateResourceValueInDom(
        aero::XamlDomDocument& dom,
        std::string_view resourceKey,
        std::string_view newValue,
        std::string* outError = nullptr);

    [[nodiscard]] static int CountResourceUsagesInDom(
        const aero::XamlDomDocument& dom,
        std::string_view resourceKey);

    static bool SetGradientBrushOnElement(
        aero::XamlDomDocument& dom,
        std::int32_t elemId,
        std::string_view brushPropName,
        bool isRadial,
        float angleDeg,
        const std::vector<XamlGradientStop>& stops,
        std::string* outError = nullptr);

    [[nodiscard]] static bool TryParseGradientBrushOnElement(
        const aero::XamlDomDocument& dom,
        std::int32_t elemId,
        std::string_view brushPropName,
        XamlGradientBrushSpec& outSpec);

    // Wire encoding helpers for `0.00:#FF2563EB;1.00:#FF06B6D4`
    [[nodiscard]] static std::vector<XamlGradientStop> ParseGradientStopsSpec(std::string_view stopsSpec);
    [[nodiscard]] static std::string FormatGradientStopsSpec(const std::vector<XamlGradientStop>& stops);

private:
    XamlResourceGraphIndex resourceIndex_;
};

} // namespace aero_studio
