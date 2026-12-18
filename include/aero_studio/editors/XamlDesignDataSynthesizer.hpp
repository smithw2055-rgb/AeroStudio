#pragma once

#include "aero/compiler/XamlDom.hpp"
#include "aero_studio/editors/XamlLanguageService.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aero_studio {

struct XamlBindingCandidate {
    std::string vmClassName;
    std::string memberName;
    std::string memberKind;    // "Property" or "Command"
    std::string valueTypeName; // e.g. "float", "int", "string", "bool", "RelayCommand"
    std::string filePath;
    int line1Based = 1;
};

struct XamlDesignTimeMetrics {
    bool hasDesignWidth = false;
    bool hasDesignHeight = false;
    float designWidth = 0.0f;
    float designHeight = 0.0f;
    std::string designDataContext;
};

struct XamlEventHandlerResult {
    std::string updatedCode;
    int line1Based = 1;
    bool inserted = false;
    std::string handlerName;
};

struct XamlCodeBehindMethod {
    std::string methodName;
    std::string signature;
    int line1Based = 1;
};

class XamlDesignDataSynthesizer {
public:
    XamlDesignDataSynthesizer() = default;

    // 1. MVVM ViewModel & RelayCommand Discovery + Markup Formatter
    [[nodiscard]] static std::vector<XamlBindingCandidate> DiscoverViewModelBindings(
        const std::vector<XamlScriptSourceRef>& scripts);

    [[nodiscard]] static std::vector<XamlBindingCandidate> DiscoverViewModelBindingsInProject(
        const std::filesystem::path& projectRoot,
        const std::unordered_map<std::string, std::string>& unsavedBuffers = {});

    [[nodiscard]] static std::string FormatBindingMarkup(
        std::string_view path,
        std::string_view mode = {},
        std::string_view fallbackVal = {},
        std::string_view stringFormat = {},
        std::string_view elementName = {});

    [[nodiscard]] static std::string FormatBindingMarkupEx(
        std::string_view path,
        std::string_view mode = {},
        std::string_view fallbackVal = {},
        std::string_view stringFormat = {},
        std::string_view elementName = {},
        std::string_view relativeSource = {},
        std::string_view converter = {},
        std::string_view converterParam = {},
        std::string_view updateSourceTrigger = {});

    // A source path that can be resolved against the inherited dataset without
    // an explicit source, formatter, fallback or converter.
    [[nodiscard]] static std::optional<std::string> PlainSampleBindingPath(std::string_view markup);

    // Infer a source type only when XAML or a reflected context transition supplies one.
    [[nodiscard]] static std::string ResolveBindingContextType(
        const aero::XamlDomDocument& dom, std::int32_t id,
        const std::vector<XamlBindingCandidate>& candidates);

    // Edit only user-changed clauses of a simple Binding, retaining all other source text.
    // The map uses canonical XAML option names. Empty values remove an optional clause.
    [[nodiscard]] static std::optional<std::string> PatchBindingMarkup(
        std::string_view original,
        const std::unordered_map<std::string, std::string>& edits);

    [[nodiscard]] static bool HasPropertyElement(
        const aero::XamlDomDocument& dom, std::int32_t id, std::string_view property);

    // 2. Design-Time `d:*` Attributes & Sample Data JSON Synthesis / Resolution
    [[nodiscard]] static XamlDesignTimeMetrics ReadDesignMetrics(const aero::XamlDomDocument& dom);

    [[nodiscard]] static std::filesystem::path ResolveSampleDataJsonPath(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& xamlPath,
        std::string_view presetName = "Default");

    [[nodiscard]] static std::string LoadSampleDataJson(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& xamlPath,
        std::string* outDatasetName = nullptr,
        int* outFieldCount = nullptr,
        std::string_view presetName = "Default");

    // Design-time dataset transactions: generation never replaces existing bytes.
    [[nodiscard]] static bool IsSampleDataJsonFile(
        const std::filesystem::path& projectRoot, const std::filesystem::path& file);
    static bool CreateSampleDataJson(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& xamlPath,
        std::string_view jsonText,
        std::filesystem::path* outSavedPath = nullptr,
        std::string* outError = nullptr,
        std::string_view presetName = "Default");

    // Create a distinct authored dataset selected by the visual editor, never replace.
    static bool CreateAuthoredSampleDataJson(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& target,
        std::string_view jsonText,
        std::string* outError = nullptr);

    // Explicit editor save only; fail if the original file changed after opening.
    static bool ReplaceSampleDataJson(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& target,
        std::string_view jsonText,
        std::string_view expected,
        std::string* outError = nullptr);

    enum class DesignDataPreset : std::uint8_t {
        Default = 0,
        Empty = 1,
        Legendary = 2,
        LocalizationLongText = 3,
        Custom = 4,
    };

    [[nodiscard]] static std::string NormalizeDesignDataPresetName(std::string_view presetName);

    [[nodiscard]] static std::string GenerateDefaultSampleJson(
        const aero::XamlDomDocument& dom,
        const std::vector<XamlBindingCandidate>& vmCandidates = {});

    [[nodiscard]] static std::string BuildPresetSampleJson(
        const aero::XamlDomDocument& dom,
        const std::vector<XamlBindingCandidate>& vmCandidates,
        std::string_view presetName,
        std::string_view baseSampleJson = {},
        const std::filesystem::path& projectRoot = {},
        bool* outInvalidDiskJson = nullptr);

    [[nodiscard]] static std::unordered_map<std::string, std::string> ParseSampleJsonValues(
        std::string_view sampleJsonText);

    [[nodiscard]] static std::string MergeOverridesIntoSampleJson(
        std::string_view baseSampleJson,
        const std::unordered_map<std::string, std::string>& overrides);

    [[nodiscard]] static int CountSampleJsonFields(std::string_view sampleJsonText);

    // Resolves `d:*` attributes (`d:DesignWidth`, `d:DesignHeight`, `d:Text`, `d:Value`, `d:Content`, ...)
    // and `{Binding ...}` sample values into a standalone preview XAML string for `XamlReader.Parse`
    // WITHOUT modifying the user's source XAML!
    [[nodiscard]] static std::string BuildDesignTimePreviewXaml(
        std::string_view rawXaml,
        std::string_view sampleJsonText,
        bool enableSampleData);

    // The session may supply the exact authored visual subtree of an
    // external DataTemplate, found using scoped project resource lookup.
    // The callback cannot mutate the working document and does not load runtime.
    using PreviewItemTemplateResolver =
        std::function<std::string(const aero::XamlDomDocument&, std::int32_t)>;
    [[nodiscard]] static std::string BuildDesignTimePreviewXaml(
        std::string_view rawXaml, std::string_view sampleJsonText, bool enableSampleData,
        const PreviewItemTemplateResolver& externalItemTemplate);

    // 3. RealScript Event Handler Code Generation, Discovery & Line Lookup
    [[nodiscard]] static std::vector<XamlCodeBehindMethod> DiscoverCodeBehindMethods(
        std::string_view rsCode);

    [[nodiscard]] static int FindEventHandlerLineInScript(
        std::string_view rsCode,
        std::string_view handlerName);

    [[nodiscard]] static XamlEventHandlerResult EnsureEventHandlerInScript(
        std::string_view rsCode,
        std::string_view eventName,
        std::string_view handlerName);
};

} // namespace aero_studio
