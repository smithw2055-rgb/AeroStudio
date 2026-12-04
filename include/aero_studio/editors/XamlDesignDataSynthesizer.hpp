#pragma once

#include "aero/compiler/XamlDom.hpp"
#include "aero_studio/editors/XamlLanguageService.hpp"

#include <cstdint>
#include <filesystem>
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

    // 2. Design-Time `d:*` Attributes & Sample Data JSON Synthesis / Resolution
    [[nodiscard]] static XamlDesignTimeMetrics ReadDesignMetrics(const aero::XamlDomDocument& dom);

    [[nodiscard]] static std::filesystem::path ResolveSampleDataJsonPath(
        const std::filesystem::path& projectRoot,
        std::string_view docStem);

    [[nodiscard]] static std::string LoadSampleDataJson(
        const std::filesystem::path& projectRoot,
        std::string_view docStem,
        std::string* outDatasetName = nullptr,
        int* outFieldCount = nullptr);

    static bool SaveSampleDataJson(
        const std::filesystem::path& projectRoot,
        std::string_view docStem,
        std::string_view jsonText,
        std::filesystem::path* outSavedPath = nullptr,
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
